// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::{BackendKind, BackendMutation};
use serde::{Deserialize, Serialize};

pub type OperationId = u64;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum OperationStatus {
    Pending,
    Preparing,
    WaitingForAuthorization,
    Downloading,
    Installing,
    Removing,
    Updating,
    Completed,
    Failed,
    Cancelled,
}

impl OperationStatus {
    pub fn is_terminal(self) -> bool {
        matches!(self, Self::Completed | Self::Failed | Self::Cancelled)
    }

    pub fn label(self) -> &'static str {
        match self {
            Self::Pending => "Pending",
            Self::Preparing => "Preparing",
            Self::WaitingForAuthorization => "Waiting for Authorization",
            Self::Downloading => "Downloading",
            Self::Installing => "Installing",
            Self::Removing => "Removing",
            Self::Updating => "Updating",
            Self::Completed => "Completed",
            Self::Failed => "Failed",
            Self::Cancelled => "Cancelled",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
pub enum ProgressMode {
    Indeterminate,
    Determinate(f32),
}

#[derive(Debug, Clone, PartialEq)]
pub struct OperationSnapshot {
    pub id: OperationId,
    pub title: String,
    pub backend: BackendKind,
    pub mutation: BackendMutation,
    pub status: OperationStatus,
    pub progress: ProgressMode,
    pub message: String,
    pub can_cancel: bool,
    pub error: Option<String>,
    pub log_lines: Vec<String>,
}

#[derive(Debug, Clone)]
pub enum OperationEvent {
    Updated(OperationSnapshot),
    BackendMutated(BackendKind),
}
