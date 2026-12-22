// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use serde::{Deserialize, Serialize};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum BackendKind {
    Apt,
    Flatpak,
    Pacman,
    Mutara,
}

impl BackendKind {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Apt => "apt",
            Self::Flatpak => "flatpak",
            Self::Pacman => "pacman",
            Self::Mutara => "mutara",
        }
    }

    pub fn display_label(self) -> &'static str {
        match self {
            Self::Apt => "APT",
            Self::Flatpak => "Flatpak",
            Self::Pacman => "Pacman",
            Self::Mutara => "Mutara Official",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum PackageKind {
    DesktopApp,
    CliTool,
    Library,
    Development,
    Font,
    Plugin,
    Driver,
    Runtime,
    SystemPackage,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum OriginNote {
    None,
    UbuntuSnapTransition,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum InstallState {
    NotInstalled,
    Installed {
        version: String,
    },
    UpdateAvailable {
        installed: String,
        available: String,
    },
}

impl InstallState {
    pub fn is_installed(&self) -> bool {
        matches!(self, Self::Installed { .. } | Self::UpdateAvailable { .. })
    }

    pub fn installed_version(&self) -> Option<&str> {
        match self {
            Self::Installed { version } => Some(version),
            Self::UpdateAvailable { installed, .. } => Some(installed),
            Self::NotInstalled => None,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct PackageRecord {
    pub backend: BackendKind,
    pub package_id: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub app_id: Option<String>,
    pub display_name: String,
    pub summary: String,
    pub description: String,
    pub version: String,
    pub repository: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub license: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub homepage: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub developer: Option<String>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub categories: Vec<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub icon_name: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub icon_path: Option<String>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub screenshots: Vec<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub download_size_bytes: Option<u64>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub installed_size_bytes: Option<u64>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub dependencies: Vec<String>,
    pub kind: PackageKind,
    pub origin_note: OriginNote,
    pub install_state: InstallState,
    pub user_scope: bool,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct PackageDetails {
    pub record: PackageRecord,
    pub reverse_dependencies: Vec<String>,
    pub runtime: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct PackageUpdate {
    pub backend: BackendKind,
    pub package_id: String,
    pub display_name: String,
    pub installed_version: String,
    pub available_version: String,
    pub repository: String,
    pub user_scope: bool,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct BackendStatus {
    pub backend: BackendKind,
    pub available: bool,
    pub configured_sources: Vec<String>,
    pub requires_setup_note: Option<String>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct BackendIndex {
    pub backend: Option<BackendKind>,
    pub packages: Vec<PackageRecord>,
    pub configured_sources: Vec<String>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum BackendMutation {
    RefreshMetadata,
    Install {
        package_id: String,
        remote: Option<String>,
        user_scope: bool,
    },
    InstallLocalDeb {
        deb_path: String,
    },
    Remove {
        package_id: String,
        user_scope: bool,
    },
    UpdateOne {
        package_id: String,
        user_scope: bool,
    },
    UpdateAll {
        user_scope: bool,
    },
    ConfigureFlathub {
        user_scope: bool,
    },
    ConfigureMutaraAptRepo,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum ProgressPhase {
    Preparing,
    WaitingForAuthorization,
    Downloading,
    Installing,
    Removing,
    Updating,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ProgressUpdate {
    pub phase: ProgressPhase,
    pub percent: Option<f32>,
    pub message: String,
    pub can_cancel: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MutationOutcome {
    pub summary: String,
    pub log_lines: Vec<String>,
}

#[derive(Debug, Clone)]
pub struct CancelToken {
    flag: Arc<AtomicBool>,
    allow_cancel: Arc<AtomicBool>,
}

impl Default for CancelToken {
    fn default() -> Self {
        Self::new()
    }
}

impl CancelToken {
    pub fn new() -> Self {
        Self {
            flag: Arc::new(AtomicBool::new(false)),
            allow_cancel: Arc::new(AtomicBool::new(true)),
        }
    }

    pub fn disallow_cancel(&self) {
        self.allow_cancel.store(false, Ordering::SeqCst);
    }

    pub fn can_cancel_now(&self) -> bool {
        self.allow_cancel.load(Ordering::SeqCst)
    }

    pub fn try_request_cancel(&self) -> Result<(), crate::error::AppCenterError> {
        if !self.allow_cancel.load(Ordering::SeqCst) {
            return Err(crate::error::AppCenterError::CancellationUnsafe);
        }
        self.flag.store(true, Ordering::SeqCst);
        if !self.allow_cancel.load(Ordering::SeqCst) {
            self.flag.store(false, Ordering::SeqCst);
            return Err(crate::error::AppCenterError::CancellationUnsafe);
        }
        Ok(())
    }

    pub fn request_cancel(&self) {
        let _ = self.try_request_cancel();
    }

    pub fn is_cancelled(&self) -> bool {
        self.flag.load(Ordering::SeqCst) && self.allow_cancel.load(Ordering::SeqCst)
    }
}
