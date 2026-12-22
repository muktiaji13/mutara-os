// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use serde::{Deserialize, Serialize};

pub const CATALOG_SCHEMA_VERSION: u32 = 1;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub enum CatalogCategory {
    #[serde(rename = "Mutara Ecosystem")]
    MutaraEcosystem,
    Internet,
    Browser,
    Communication,
    Multimedia,
    Graphics,
    Office,
    Development,
    Education,
    Games,
    #[serde(rename = "System Tools")]
    SystemTools,
    Utilities,
    Security,
    #[serde(rename = "File Management")]
    FileManagement,
    Productivity,
}

impl CatalogCategory {
    pub const ALL: [CatalogCategory; 15] = [
        Self::MutaraEcosystem,
        Self::Internet,
        Self::Browser,
        Self::Communication,
        Self::Multimedia,
        Self::Graphics,
        Self::Office,
        Self::Development,
        Self::Education,
        Self::Games,
        Self::SystemTools,
        Self::Utilities,
        Self::Security,
        Self::FileManagement,
        Self::Productivity,
    ];

    pub fn label(self) -> &'static str {
        match self {
            Self::MutaraEcosystem => "Mutara Ecosystem",
            Self::Internet => "Internet",
            Self::Browser => "Browser",
            Self::Communication => "Communication",
            Self::Multimedia => "Multimedia",
            Self::Graphics => "Graphics",
            Self::Office => "Office",
            Self::Development => "Development",
            Self::Education => "Education",
            Self::Games => "Games",
            Self::SystemTools => "System Tools",
            Self::Utilities => "Utilities",
            Self::Security => "Security",
            Self::FileManagement => "File Management",
            Self::Productivity => "Productivity",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum CatalogBackendTag {
    Apt,
    Flatpak,
    Pacman,
    Mutara,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct CatalogSourceSpec {
    pub backend: CatalogBackendTag,
    pub package_id: String,
    #[serde(default)]
    pub remote: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct CatalogApp {
    pub id: String,
    pub name: String,
    pub summary: String,
    pub description: String,
    #[serde(default)]
    pub developer: Option<String>,
    pub categories: Vec<CatalogCategory>,
    pub icon: String,
    #[serde(default)]
    pub screenshots: Vec<String>,
    #[serde(default)]
    pub homepage: Option<String>,
    #[serde(default)]
    pub license: Option<String>,
    pub sources: Vec<CatalogSourceSpec>,
    #[serde(default)]
    pub featured: bool,
    #[serde(default)]
    pub recommended: bool,
    #[serde(default)]
    pub verified_metadata: bool,
    #[serde(default)]
    pub compatibility_notes: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct CatalogDocument {
    pub schema_version: u32,
    pub catalog_version: String,
    pub apps: Vec<CatalogApp>,
}
