// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use std::fs::{self, File};
use std::io::Read;
use std::path::{Component, Path, PathBuf};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum IdDomain {
    Apt,
    Pacman,
    FlatpakApp,
}

pub fn ensure_not_root(euid: u32) -> Result<(), AppCenterError> {
    if euid == 0 {
        Err(AppCenterError::RootForbidden)
    } else {
        Ok(())
    }
}

pub fn validate_package_id(domain: IdDomain, raw: &str) -> Result<(), AppCenterError> {
    if raw.is_empty() || raw.len() > 255 {
        return Err(AppCenterError::InvalidPackageId(
            "identifier must be 1..=255 bytes".to_string(),
        ));
    }
    if raw.starts_with('-') || raw.starts_with('.') || raw.contains('/') || raw.contains('\\') {
        return Err(AppCenterError::InvalidPackageId(format!(
            "option or path prefix forbidden in '{}'",
            sanitize_display_text(raw)
        )));
    }
    if raw.bytes().any(|b| b.is_ascii_control() || b == b' ') {
        return Err(AppCenterError::InvalidPackageId(
            "whitespace or control characters forbidden".to_string(),
        ));
    }

    match domain {
        IdDomain::Apt => validate_apt_id(raw),
        IdDomain::Pacman => validate_pacman_id(raw),
        IdDomain::FlatpakApp => validate_flatpak_app_id(raw),
    }
}

fn validate_apt_id(raw: &str) -> Result<(), AppCenterError> {
    if raw.len() > 128 {
        return Err(AppCenterError::InvalidPackageId(
            "APT package name exceeds 128 bytes".to_string(),
        ));
    }
    let mut bytes = raw.bytes();
    let Some(first) = bytes.next() else {
        return Err(AppCenterError::InvalidPackageId("empty APT id".to_string()));
    };
    if !(first.is_ascii_lowercase() || first.is_ascii_digit()) {
        return Err(AppCenterError::InvalidPackageId(format!(
            "APT package '{}' must start with [a-z0-9]",
            sanitize_display_text(raw)
        )));
    }
    for b in bytes {
        if !(b.is_ascii_lowercase() || b.is_ascii_digit() || matches!(b, b'+' | b'.' | b'-')) {
            return Err(AppCenterError::InvalidPackageId(format!(
                "invalid character in APT package '{}'",
                sanitize_display_text(raw)
            )));
        }
    }
    Ok(())
}

fn validate_pacman_id(raw: &str) -> Result<(), AppCenterError> {
    if raw.len() > 128 {
        return Err(AppCenterError::InvalidPackageId(
            "Pacman package name exceeds 128 bytes".to_string(),
        ));
    }
    let mut bytes = raw.bytes();
    let Some(first) = bytes.next() else {
        return Err(AppCenterError::InvalidPackageId(
            "empty Pacman id".to_string(),
        ));
    };
    if !(first.is_ascii_lowercase()
        || first.is_ascii_digit()
        || matches!(first, b'@' | b'_' | b'+'))
    {
        return Err(AppCenterError::InvalidPackageId(format!(
            "Pacman package '{}' has invalid leading character",
            sanitize_display_text(raw)
        )));
    }
    for b in bytes {
        if !(b.is_ascii_lowercase()
            || b.is_ascii_digit()
            || matches!(b, b'@' | b'.' | b'_' | b'+' | b'-'))
        {
            return Err(AppCenterError::InvalidPackageId(format!(
                "invalid character in Pacman package '{}'",
                sanitize_display_text(raw)
            )));
        }
    }
    Ok(())
}

fn validate_flatpak_app_id(raw: &str) -> Result<(), AppCenterError> {
    let segments: Vec<&str> = raw.split('.').collect();
    if segments.len() < 3 {
        return Err(AppCenterError::InvalidPackageId(format!(
            "Flatpak app ID '{}' must have at least 3 reverse-DNS segments",
            sanitize_display_text(raw)
        )));
    }
    for (idx, seg) in segments.iter().enumerate() {
        if seg.is_empty() {
            return Err(AppCenterError::InvalidPackageId(
                "Flatpak app ID contains empty segment".to_string(),
            ));
        }
        let mut bytes = seg.bytes();
        let Some(first) = bytes.next() else {
            return Err(AppCenterError::InvalidPackageId(
                "Flatpak app ID contains empty segment".to_string(),
            ));
        };
        if !(first.is_ascii_alphabetic() || first == b'_') {
            return Err(AppCenterError::InvalidPackageId(format!(
                "Flatpak segment '{}' must start with ASCII letter or '_'",
                sanitize_display_text(seg)
            )));
        }
        let is_last = idx + 1 == segments.len();
        for b in bytes {
            let ok = b.is_ascii_alphanumeric() || b == b'_' || (b == b'-' && (is_last || idx > 0));
            if !ok {
                return Err(AppCenterError::InvalidPackageId(format!(
                    "invalid character in Flatpak segment '{}'",
                    sanitize_display_text(seg)
                )));
            }
        }
    }
    Ok(())
}

pub fn validate_flatpak_remote(raw: &str) -> Result<(), AppCenterError> {
    if raw.is_empty() || raw.len() > 64 {
        return Err(AppCenterError::InvalidRemoteName(
            "remote name must be 1..=64 bytes".to_string(),
        ));
    }
    let mut bytes = raw.bytes();
    let Some(first) = bytes.next() else {
        return Err(AppCenterError::InvalidRemoteName(
            "empty remote".to_string(),
        ));
    };
    if !first.is_ascii_alphanumeric() {
        return Err(AppCenterError::InvalidRemoteName(format!(
            "remote '{}' must start with [A-Za-z0-9]",
            sanitize_display_text(raw)
        )));
    }
    for b in bytes {
        if !(b.is_ascii_alphanumeric() || matches!(b, b'.' | b'_' | b'-')) {
            return Err(AppCenterError::InvalidRemoteName(format!(
                "invalid character in remote '{}'",
                sanitize_display_text(raw)
            )));
        }
    }
    Ok(())
}

pub fn validate_local_deb_path(raw: &str) -> Result<PathBuf, AppCenterError> {
    let trimmed = raw.trim();
    if trimmed.is_empty() || trimmed.len() > 1024 {
        return Err(AppCenterError::UnsafePath(
            "local .deb path must be 1..=1024 bytes".to_string(),
        ));
    }
    if trimmed.bytes().any(|b| b == 0 || b == b'\n' || b == b'\r') {
        return Err(AppCenterError::UnsafePath(
            "local .deb path contains forbidden control bytes".to_string(),
        ));
    }
    let p = Path::new(trimmed);
    if !p.is_absolute() {
        return Err(AppCenterError::UnsafePath(
            "local .deb path must be absolute".to_string(),
        ));
    }
    if p.components()
        .any(|c| matches!(c, Component::ParentDir | Component::CurDir))
    {
        return Err(AppCenterError::UnsafePath(
            "local .deb path must not contain relative dot segments".to_string(),
        ));
    }
    let ext_ok = p
        .extension()
        .and_then(|e| e.to_str())
        .is_some_and(|e| e.eq_ignore_ascii_case("deb"));
    if !ext_ok {
        return Err(AppCenterError::UnsafePath(
            "local installer file must have a .deb extension".to_string(),
        ));
    }
    let meta = fs::symlink_metadata(p).map_err(|e| {
        AppCenterError::UnsafePath(format!(
            "cannot inspect {}: {e}",
            sanitize_display_text(trimmed)
        ))
    })?;
    if meta.file_type().is_symlink() || !meta.is_file() {
        return Err(AppCenterError::UnsafePath(format!(
            "refusing non-regular or symlinked package file: {}",
            sanitize_display_text(trimmed)
        )));
    }
    if meta.len() < 32 {
        return Err(AppCenterError::UnsafePath(
            "local .deb file is truncated or empty".to_string(),
        ));
    }
    let mut f = File::open(p)
        .map_err(|e| AppCenterError::UnsafePath(format!("cannot open local .deb: {e}")))?;
    let mut magic = [0u8; 8];
    f.read_exact(&mut magic)
        .map_err(|e| AppCenterError::UnsafePath(format!("failed reading .deb header: {e}")))?;
    if &magic != b"!<arch>\n" {
        return Err(AppCenterError::UnsafePath(
            "file does not have a valid Debian archive signature".to_string(),
        ));
    }
    Ok(p.to_path_buf())
}

pub fn validate_https_url(raw: &str) -> Result<(), AppCenterError> {
    let trimmed = raw.trim();
    if trimmed.len() < 10 || trimmed.len() > 512 {
        return Err(AppCenterError::InvalidUrl(
            "URL length must be 10..=512 bytes".to_string(),
        ));
    }
    let Some(rest) = trimmed.strip_prefix("https://") else {
        return Err(AppCenterError::InvalidUrl(
            "only https:// URLs are permitted".to_string(),
        ));
    };
    if trimmed
        .bytes()
        .any(|b| b.is_ascii_control() || b.is_ascii_whitespace())
    {
        return Err(AppCenterError::InvalidUrl(
            "URL must not contain whitespace or control characters".to_string(),
        ));
    }
    let host = rest.split('/').next().unwrap_or("");
    if host.is_empty()
        || !host.contains('.')
        || host.starts_with('.')
        || host.ends_with('.')
        || host.contains('@')
    {
        return Err(AppCenterError::InvalidUrl(format!(
            "invalid HTTPS host in '{}'",
            sanitize_display_text(trimmed)
        )));
    }
    Ok(())
}

pub fn sanitize_display_text(raw: &str) -> String {
    let mut out = String::with_capacity(raw.len());
    for ch in raw.chars() {
        if ch == '\n' || ch == '\t' || !ch.is_control() {
            out.push(ch);
        }
    }
    out
}
