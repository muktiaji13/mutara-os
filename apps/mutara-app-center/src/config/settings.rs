// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::config::fs_safe::{check_not_symlink, read_regular_nofollow, write_atomic_nofollow};
use crate::error::AppCenterError;
use crate::security::validation::validate_https_url;
use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

pub const SETTINGS_SCHEMA_VERSION: u32 = 1;
pub const SETTINGS_FILE_NAME: &str = "settings.toml";
pub const SETTINGS_BACKUP_FILE_NAME: &str = "settings.toml.bak";
const MAX_SETTINGS_BYTES: usize = 64 * 1024;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum SourcePreference {
    #[default]
    OfficialNativeFirst,
    FlatpakFirst,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct AppSettings {
    pub schema_version: u32,
    #[serde(default)]
    pub source_preference: SourcePreference,
    #[serde(default)]
    pub show_all_packages: bool,
    #[serde(default)]
    pub custom_catalog_url: String,
}

impl Default for AppSettings {
    fn default() -> Self {
        Self {
            schema_version: SETTINGS_SCHEMA_VERSION,
            source_preference: SourcePreference::OfficialNativeFirst,
            show_all_packages: false,
            custom_catalog_url: String::new(),
        }
    }
}

#[derive(Debug, Clone)]
pub struct SettingsLoadReport {
    pub settings: AppSettings,
    pub warnings: Vec<String>,
    pub had_corrupt_existing: bool,
}

#[derive(Debug, Clone)]
pub struct SettingsStore {
    config_dir: PathBuf,
}

impl SettingsStore {
    pub fn new(config_dir: PathBuf) -> Self {
        Self { config_dir }
    }

    pub fn default_user_store() -> Self {
        let base = std::env::var_os("XDG_CONFIG_HOME")
            .map(PathBuf::from)
            .or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".config")))
            .unwrap_or_else(|| PathBuf::from("/tmp"));
        Self::new(base.join("mutara-app-center"))
    }

    pub fn config_dir(&self) -> &Path {
        &self.config_dir
    }

    pub fn settings_path(&self) -> PathBuf {
        self.config_dir.join(SETTINGS_FILE_NAME)
    }

    pub fn load(&self) -> Result<SettingsLoadReport, AppCenterError> {
        let path = self.settings_path();
        if !check_not_symlink(&path)? {
            return Ok(SettingsLoadReport {
                settings: AppSettings::default(),
                warnings: Vec::new(),
                had_corrupt_existing: false,
            });
        }

        let raw_bytes = match read_regular_nofollow(&path, MAX_SETTINGS_BYTES) {
            Ok(b) => b,
            Err(AppCenterError::UnsafePath(e)) => return Err(AppCenterError::UnsafePath(e)),
            Err(e) => {
                return Ok(SettingsLoadReport {
                    settings: AppSettings::default(),
                    warnings: vec![format!(
                        "Could not read settings.toml ({e}); using defaults."
                    )],
                    had_corrupt_existing: true,
                });
            }
        };

        let Ok(raw_str) = std::str::from_utf8(&raw_bytes) else {
            return Ok(SettingsLoadReport {
                settings: AppSettings::default(),
                warnings: vec![
                    "settings.toml is not valid UTF-8; recovered default settings.".to_string(),
                ],
                had_corrupt_existing: true,
            });
        };

        let mut parsed: AppSettings = match toml::from_str(raw_str) {
            Ok(cfg) => cfg,
            Err(e) => {
                return Ok(SettingsLoadReport {
                    settings: AppSettings::default(),
                    warnings: vec![format!(
                        "Malformed settings.toml ({e}); recovered default settings."
                    )],
                    had_corrupt_existing: true,
                });
            }
        };

        if parsed.schema_version != SETTINGS_SCHEMA_VERSION {
            return Ok(SettingsLoadReport {
                settings: AppSettings::default(),
                warnings: vec![format!(
                    "Unsupported settings schema_version={}; recovered default settings.",
                    parsed.schema_version
                )],
                had_corrupt_existing: true,
            });
        }

        let mut warnings = Vec::new();
        if !parsed.custom_catalog_url.trim().is_empty() {
            if let Err(e) = validate_https_url(&parsed.custom_catalog_url) {
                warnings.push(format!("Cleared invalid custom_catalog_url ({e})."));
                parsed.custom_catalog_url.clear();
            }
        }

        Ok(SettingsLoadReport {
            settings: parsed,
            warnings,
            had_corrupt_existing: false,
        })
    }

    pub fn save(&self, settings: &AppSettings, backup_corrupt: bool) -> Result<(), AppCenterError> {
        if !settings.custom_catalog_url.trim().is_empty() {
            validate_https_url(&settings.custom_catalog_url)?;
        }
        let path = self.settings_path();
        let exists = check_not_symlink(&path)?;
        if backup_corrupt && exists {
            if let Ok(old_bytes) = read_regular_nofollow(&path, MAX_SETTINGS_BYTES) {
                let _ = write_atomic_nofollow(
                    &self.config_dir,
                    SETTINGS_BACKUP_FILE_NAME,
                    &old_bytes,
                    0o600,
                );
            }
        }
        let serialized =
            toml::to_string_pretty(settings).map_err(|e| AppCenterError::Io(e.to_string()))?;
        write_atomic_nofollow(
            &self.config_dir,
            SETTINGS_FILE_NAME,
            serialized.as_bytes(),
            0o600,
        )
    }
}
