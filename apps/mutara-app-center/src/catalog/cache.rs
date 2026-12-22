// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::config::fs_safe::{
    check_not_symlink, read_regular_nofollow, remove_regular_nofollow, write_atomic_nofollow,
};
use crate::error::AppCenterError;
use serde::de::DeserializeOwned;
use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

pub const CACHE_SCHEMA_VERSION: u32 = 1;
const MAX_CACHE_FILE_BYTES: usize = 32 * 1024 * 1024;

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct CacheEnvelope<T> {
    pub schema_version: u32,
    pub created_unix_secs: u64,
    pub source_fingerprint: String,
    pub payload: T,
}

fn now_unix_secs() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0)
}

#[derive(Debug, Clone)]
pub struct VersionedCacheStore {
    cache_dir: PathBuf,
}

impl VersionedCacheStore {
    pub fn new(cache_dir: PathBuf) -> Self {
        Self { cache_dir }
    }

    pub fn default_user_store() -> Self {
        let base = std::env::var_os("XDG_CACHE_HOME")
            .map(PathBuf::from)
            .or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".cache")))
            .unwrap_or_else(|| PathBuf::from("/tmp"));
        Self::new(base.join("mutara-app-center"))
    }

    pub fn cache_dir(&self) -> &Path {
        &self.cache_dir
    }

    pub fn write_entry<T: Serialize>(
        &self,
        filename: &str,
        fingerprint: &str,
        payload: &T,
    ) -> Result<(), AppCenterError> {
        let env = CacheEnvelope {
            schema_version: CACHE_SCHEMA_VERSION,
            created_unix_secs: now_unix_secs(),
            source_fingerprint: fingerprint.to_string(),
            payload,
        };
        let bytes = serde_json::to_vec(&env).map_err(|e| AppCenterError::Io(e.to_string()))?;
        write_atomic_nofollow(&self.cache_dir, filename, &bytes, 0o600)
    }

    pub fn read_entry_if_fresh<T: DeserializeOwned>(
        &self,
        filename: &str,
        expected_fingerprint: &str,
        max_age_secs: u64,
    ) -> Option<T> {
        let path = self.cache_dir.join(filename);
        let bytes = read_regular_nofollow(&path, MAX_CACHE_FILE_BYTES).ok()?;
        let env: CacheEnvelope<T> = serde_json::from_slice(&bytes).ok()?;
        if env.schema_version != CACHE_SCHEMA_VERSION {
            return None;
        }
        if env.source_fingerprint != expected_fingerprint {
            return None;
        }
        let now = now_unix_secs();
        if max_age_secs > 0 && now.saturating_sub(env.created_unix_secs) > max_age_secs {
            return None;
        }
        Some(env.payload)
    }

    pub fn remove_entry(&self, filename: &str) -> Result<(), AppCenterError> {
        remove_regular_nofollow(&self.cache_dir, filename)
    }

    pub fn clear_all(&self) -> Result<(), AppCenterError> {
        if !check_not_symlink(&self.cache_dir)? {
            return Ok(());
        }
        let rd =
            std::fs::read_dir(&self.cache_dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
        for entry in rd.flatten() {
            if let Ok(ft) = entry.file_type() {
                if !ft.is_dir() {
                    if let Some(name) = entry.file_name().to_str() {
                        let _ = remove_regular_nofollow(&self.cache_dir, name);
                    }
                }
            }
        }
        Ok(())
    }
}

pub fn file_mtime_size_fingerprint(path: &Path) -> Option<String> {
    let meta = std::fs::metadata(path).ok()?;
    let mtime = meta
        .modified()
        .ok()
        .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
        .map(|d| d.as_secs())
        .unwrap_or(0);
    Some(format!("mtime:{mtime}:size:{}", meta.len()))
}
