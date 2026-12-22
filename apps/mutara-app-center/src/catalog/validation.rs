// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::{CatalogBackendTag, CatalogDocument, CATALOG_SCHEMA_VERSION};
use crate::error::AppCenterError;
use crate::security::validation::{
    validate_flatpak_remote, validate_https_url, validate_package_id, IdDomain,
};
use std::collections::HashSet;

fn is_valid_catalog_app_id(raw: &str) -> bool {
    if raw.len() < 3 || raw.len() > 128 {
        return false;
    }
    if raw.starts_with('.')
        || raw.ends_with('.')
        || raw.starts_with('-')
        || raw.ends_with('-')
        || raw.contains("..")
    {
        return false;
    }
    raw.bytes()
        .all(|b| b.is_ascii_alphanumeric() || matches!(b, b'.' | b'_' | b'-'))
}

fn check_text_field(
    field_name: &str,
    val: &str,
    max_chars: usize,
    allow_newlines: bool,
) -> Result<(), AppCenterError> {
    let trimmed = val.trim();
    if trimmed.is_empty() {
        return Err(AppCenterError::InvalidCatalog(format!(
            "field '{field_name}' must not be empty"
        )));
    }
    if val.chars().count() > max_chars {
        return Err(AppCenterError::InvalidCatalog(format!(
            "field '{field_name}' exceeds {max_chars} characters"
        )));
    }
    for ch in val.chars() {
        if ch.is_control() && !(allow_newlines && ch == '\n') {
            return Err(AppCenterError::InvalidCatalog(format!(
                "field '{field_name}' contains forbidden control characters"
            )));
        }
    }
    Ok(())
}

pub fn validate_catalog(doc: &CatalogDocument) -> Result<(), AppCenterError> {
    if doc.schema_version != CATALOG_SCHEMA_VERSION {
        return Err(AppCenterError::UnsupportedCatalogSchema(doc.schema_version));
    }
    check_text_field("catalog_version", &doc.catalog_version, 32, false)?;
    if doc.apps.is_empty() || doc.apps.len() > 5_000 {
        return Err(AppCenterError::InvalidCatalog(
            "catalog must contain between 1 and 5000 applications".to_string(),
        ));
    }

    let mut seen_ids = HashSet::with_capacity(doc.apps.len());
    for app in &doc.apps {
        if !is_valid_catalog_app_id(&app.id) {
            return Err(AppCenterError::InvalidCatalog(format!(
                "invalid catalog app id '{}'",
                app.id
            )));
        }
        if !seen_ids.insert(app.id.as_str()) {
            return Err(AppCenterError::InvalidCatalog(format!(
                "duplicate catalog app id '{}'",
                app.id
            )));
        }

        check_text_field("name", &app.name, 80, false)?;
        check_text_field("summary", &app.summary, 160, false)?;
        check_text_field("description", &app.description, 4_000, true)?;
        check_text_field("icon", &app.icon, 128, false)?;
        if app.icon.contains('/') || app.icon.contains('\\') || app.icon.contains("..") {
            return Err(AppCenterError::InvalidCatalog(format!(
                "app '{}' icon must be a bare theme icon name, not a path",
                app.id
            )));
        }

        if let Some(dev) = &app.developer {
            check_text_field("developer", dev, 120, false)?;
        }
        if let Some(lic) = &app.license {
            check_text_field("license", lic, 120, false)?;
        }
        if let Some(notes) = &app.compatibility_notes {
            check_text_field("compatibility_notes", notes, 240, false)?;
        }

        if app.categories.is_empty() || app.categories.len() > 4 {
            return Err(AppCenterError::InvalidCatalog(format!(
                "app '{}' must list 1..=4 canonical categories",
                app.id
            )));
        }

        if let Some(hp) = &app.homepage {
            validate_https_url(hp)?;
        }
        if app.screenshots.len() > 8 {
            return Err(AppCenterError::InvalidCatalog(format!(
                "app '{}' exceeds 8 screenshots",
                app.id
            )));
        }
        for shot in &app.screenshots {
            validate_https_url(shot)?;
        }

        if app.sources.is_empty() || app.sources.len() > 6 {
            return Err(AppCenterError::InvalidCatalog(format!(
                "app '{}' must define 1..=6 package sources",
                app.id
            )));
        }
        for src in &app.sources {
            let domain = match src.backend {
                CatalogBackendTag::Apt | CatalogBackendTag::Mutara => IdDomain::Apt,
                CatalogBackendTag::Pacman => IdDomain::Pacman,
                CatalogBackendTag::Flatpak => IdDomain::FlatpakApp,
            };
            validate_package_id(domain, &src.package_id)?;
            if let Some(remote) = &src.remote {
                validate_flatpak_remote(remote)?;
            }
        }
    }

    Ok(())
}
