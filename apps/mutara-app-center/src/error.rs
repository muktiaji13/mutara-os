// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use std::fmt;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum AppCenterError {
    RootForbidden,
    InvalidPackageId(String),
    InvalidRemoteName(String),
    InvalidUrl(String),
    InvalidCatalog(String),
    UnsupportedCatalogSchema(u32),
    UnsafePath(String),
    BackendUnavailable(String),
    RequiresFlathubRemote,
    AuthorizationFailed(String),
    NetworkError(String),
    TransactionFailed {
        backend: String,
        exit_code: Option<i32>,
        stderr: String,
    },
    CancellationUnsafe,
    Cancelled,
    Io(String),
}

impl fmt::Display for AppCenterError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::RootForbidden => write!(
                f,
                "Mutara App Center GUI must not be executed directly as root."
            ),
            Self::InvalidPackageId(msg) => write!(f, "Invalid package identifier: {msg}"),
            Self::InvalidRemoteName(msg) => write!(f, "Invalid remote name: {msg}"),
            Self::InvalidUrl(msg) => write!(f, "Invalid HTTPS URL: {msg}"),
            Self::InvalidCatalog(msg) => write!(f, "Invalid catalog metadata: {msg}"),
            Self::UnsupportedCatalogSchema(v) => {
                write!(f, "Unsupported catalog schema_version={v}")
            }
            Self::UnsafePath(msg) => write!(f, "Unsafe filesystem path rejected: {msg}"),
            Self::BackendUnavailable(msg) => write!(f, "Package backend unavailable: {msg}"),
            Self::RequiresFlathubRemote => write!(
                f,
                "Flathub remote is not configured yet; explicit user approval is required."
            ),
            Self::AuthorizationFailed(msg) => write!(f, "Authorization failed: {msg}"),
            Self::NetworkError(msg) => write!(f, "Network error: {msg}"),
            Self::TransactionFailed {
                backend,
                exit_code,
                stderr,
            } => write!(
                f,
                "{backend} operation failed (code={exit_code:?}): {stderr}"
            ),
            Self::CancellationUnsafe => write!(
                f,
                "Cannot safely cancel while package database commit is active."
            ),
            Self::Cancelled => write!(f, "Operation cancelled by user."),
            Self::Io(msg) => write!(f, "I/O error: {msg}"),
        }
    }
}

impl std::error::Error for AppCenterError {}
