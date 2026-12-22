// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::CatalogDocument;
use crate::catalog::validation::validate_catalog;
use crate::config::fs_safe::{check_not_symlink, read_regular_nofollow, write_atomic_nofollow};
use crate::error::AppCenterError;
use crate::security::validation::validate_https_url;
use std::path::Path;
use std::process::Command;

pub const REMOTE_CATALOG_CACHE_FILE: &str = "remote_catalog_v1.json";
const MAX_CATALOG_BYTES: usize = 2 * 1024 * 1024;
const BUNDLED_CATALOG_JSON: &str = include_str!("../../catalog/apps.json");

#[derive(Debug, Clone)]
pub struct CatalogLoadResult {
    pub document: CatalogDocument,
    pub from_remote_cache: bool,
    pub warnings: Vec<String>,
}

pub fn parse_and_validate_catalog_json(raw: &[u8]) -> Result<CatalogDocument, AppCenterError> {
    if raw.len() > MAX_CATALOG_BYTES {
        return Err(AppCenterError::InvalidCatalog(
            "catalog JSON exceeds 2 MiB size limit".to_string(),
        ));
    }
    let doc: CatalogDocument =
        serde_json::from_slice(raw).map_err(|e| AppCenterError::InvalidCatalog(e.to_string()))?;
    validate_catalog(&doc)?;
    Ok(doc)
}

pub fn bundled_catalog() -> Result<CatalogDocument, AppCenterError> {
    parse_and_validate_catalog_json(BUNDLED_CATALOG_JSON.as_bytes())
}

pub fn load_effective_catalog(cache_dir: &Path) -> Result<CatalogLoadResult, AppCenterError> {
    let remote_path = cache_dir.join(REMOTE_CATALOG_CACHE_FILE);
    let mut warnings = Vec::new();

    match check_not_symlink(&remote_path) {
        Ok(true) => match read_regular_nofollow(&remote_path, MAX_CATALOG_BYTES) {
            Ok(bytes) => match parse_and_validate_catalog_json(&bytes) {
                Ok(doc) => {
                    return Ok(CatalogLoadResult {
                        document: doc,
                        from_remote_cache: true,
                        warnings,
                    });
                }
                Err(e) => {
                    warnings.push(format!(
                        "Cached remote catalog rejected ({e}); falling back to bundled Mutara catalog."
                    ));
                }
            },
            Err(e) => {
                warnings.push(format!(
                    "Could not read cached remote catalog ({e}); falling back to bundled Mutara catalog."
                ));
            }
        },
        Ok(false) => {}
        Err(e) => {
            warnings.push(format!(
                "Unsafe remote catalog path ignored ({e}); falling back to bundled Mutara catalog."
            ));
        }
    }

    let document = bundled_catalog()?;
    Ok(CatalogLoadResult {
        document,
        from_remote_cache: false,
        warnings,
    })
}

pub fn fetch_and_cache_public_catalog(
    https_url: &str,
    cache_dir: &Path,
) -> Result<CatalogDocument, AppCenterError> {
    validate_https_url(https_url)?;
    let out = Command::new("curl")
        .args([
            "-4",
            "--proto",
            "=https",
            "--proto-redir",
            "=https",
            "--tlsv1.2",
            "-fsSL",
            "--max-filesize",
            "2097152",
            "--connect-timeout",
            "5",
            "--max-time",
            "15",
            "--",
            https_url.trim(),
        ])
        .output()
        .map_err(|e| AppCenterError::NetworkError(format!("Failed to invoke curl: {e}")))?;

    if !out.status.success() {
        let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
        return Err(AppCenterError::NetworkError(format!(
            "Public catalog download failed: {stderr}"
        )));
    }

    let doc = parse_and_validate_catalog_json(&out.stdout)?;
    write_atomic_nofollow(cache_dir, REMOTE_CATALOG_CACHE_FILE, &out.stdout, 0o600)?;
    Ok(doc)
}
