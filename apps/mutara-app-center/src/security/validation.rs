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

pub fn is_user_fuse_deb_path(path: &Path) -> bool {
    let s = path.to_string_lossy();
    if s.starts_with("/run/user/") || s.contains("/gvfs/") {
        return true;
    }
    if let Ok(rt) = std::env::var("XDG_RUNTIME_DIR") {
        let rt_trim = rt.trim().trim_end_matches('/');
        if !rt_trim.is_empty() && s.starts_with(rt_trim) && s[rt_trim.len()..].starts_with("/doc/")
        {
            return true;
        }
    }
    false
}

fn sanitize_deb_filename(raw: &str) -> String {
    let mut out = String::with_capacity(raw.len().min(128));
    for ch in raw.chars().take(120) {
        if ch.is_ascii_alphanumeric() || matches!(ch, '.' | '_' | '+' | '-') {
            out.push(ch);
        } else {
            out.push('_');
        }
    }
    while out.starts_with('.') || out.starts_with('-') {
        out.remove(0);
    }
    if out.is_empty() {
        out.push_str("package.deb");
    } else if !out.to_ascii_lowercase().ends_with(".deb") {
        out.push_str(".deb");
    }
    out
}

pub fn prepare_local_deb_for_helper(
    input: &Path,
    staging_root: &Path,
    force_stage: bool,
) -> Result<PathBuf, AppCenterError> {
    use std::io::{self, Write};
    use std::os::unix::fs::PermissionsExt;
    use std::time::{SystemTime, UNIX_EPOCH};

    let ext_ok = input
        .extension()
        .and_then(|e| e.to_str())
        .is_some_and(|e| e.eq_ignore_ascii_case("deb"));
    if !ext_ok {
        return Err(AppCenterError::UnsafePath(
            "local installer file must have a .deb extension".to_string(),
        ));
    }

    let resolved = fs::canonicalize(input).unwrap_or_else(|_| {
        if input.is_absolute() {
            input.to_path_buf()
        } else {
            std::env::current_dir()
                .unwrap_or_else(|_| PathBuf::from("/"))
                .join(input)
        }
    });

    let src_meta = fs::metadata(&resolved).map_err(|e| {
        AppCenterError::UnsafePath(format!(
            "cannot read {}: {e}",
            sanitize_display_text(&input.to_string_lossy())
        ))
    })?;
    if !src_meta.is_file() {
        return Err(AppCenterError::UnsafePath(
            "local .deb path does not point to a regular file".to_string(),
        ));
    }
    if src_meta.len() < 32 {
        return Err(AppCenterError::UnsafePath(
            "local .deb file is truncated or empty".to_string(),
        ));
    }

    let mut src_file = File::open(&resolved)
        .map_err(|e| AppCenterError::UnsafePath(format!("cannot open local .deb: {e}")))?;
    let mut magic = [0u8; 8];
    src_file
        .read_exact(&mut magic)
        .map_err(|e| AppCenterError::UnsafePath(format!("failed reading .deb header: {e}")))?;
    if &magic != b"!<arch>\n" {
        return Err(AppCenterError::UnsafePath(
            "file does not have a valid Debian archive signature".to_string(),
        ));
    }

    let resolved_str = resolved.to_string_lossy().into_owned();
    let must_stage = force_stage
        || is_user_fuse_deb_path(input)
        || is_user_fuse_deb_path(&resolved)
        || validate_local_deb_path(&resolved_str).is_err();

    if !must_stage {
        return validate_local_deb_path(&resolved_str);
    }

    if let Ok(st_meta) = fs::symlink_metadata(staging_root) {
        if st_meta.file_type().is_symlink() {
            return Err(AppCenterError::UnsafePath(
                "refusing symlinked .deb staging directory".to_string(),
            ));
        }
    }
    fs::create_dir_all(staging_root).map_err(|e| {
        AppCenterError::Io(format!(
            "failed creating .deb staging directory {}: {e}",
            staging_root.display()
        ))
    })?;
    let _ = fs::set_permissions(staging_root, fs::Permissions::from_mode(0o755));

    let raw_fname = input
        .file_name()
        .or_else(|| resolved.file_name())
        .and_then(|n| n.to_str())
        .unwrap_or("package.deb");
    let clean_fname = sanitize_deb_filename(raw_fname);
    let dst_path = staging_root.join(&clean_fname);
    if let Ok(dm) = fs::symlink_metadata(&dst_path) {
        if dm.file_type().is_symlink() {
            let _ = fs::remove_file(&dst_path);
        }
    }

    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_nanos();
    let tmp_path = staging_root.join(format!(".stage-{}-{nanos}.tmp", std::process::id()));
    let mut dst_file = File::create(&tmp_path)
        .map_err(|e| AppCenterError::Io(format!("failed creating staged .deb file: {e}")))?;
    dst_file
        .write_all(&magic)
        .and_then(|()| io::copy(&mut src_file, &mut dst_file).map(|_| ()))
        .and_then(|()| dst_file.sync_all())
        .map_err(|e| {
            let _ = fs::remove_file(&tmp_path);
            AppCenterError::Io(format!("failed copying .deb into staging area: {e}"))
        })?;
    drop(dst_file);
    let _ = fs::set_permissions(&tmp_path, fs::Permissions::from_mode(0o644));
    fs::rename(&tmp_path, &dst_path).map_err(|e| {
        let _ = fs::remove_file(&tmp_path);
        AppCenterError::Io(format!("failed finalizing staged .deb file: {e}"))
    })?;

    validate_local_deb_path(&dst_path.to_string_lossy())
}
