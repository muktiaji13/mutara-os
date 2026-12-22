// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::{CatalogBackendTag, CatalogCategory, CatalogDocument};
use crate::config::settings::SourcePreference;
use crate::package::model::{
    BackendIndex, BackendKind, InstallState, OriginNote, PackageKind, PackageRecord,
};
use serde::{Deserialize, Serialize};
use std::collections::{HashMap, HashSet};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum SourceAvailability {
    Available,
    RequiresFlathubRemote,
    UnavailableInRepositories,
}

impl SourceAvailability {
    pub fn is_installable(self) -> bool {
        self == Self::Available
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct AppSourceOption {
    pub backend: BackendKind,
    pub package_id: String,
    pub version: String,
    pub repository: String,
    pub availability: SourceAvailability,
    pub origin_note: OriginNote,
    pub install_state: InstallState,
    pub download_size_bytes: Option<u64>,
    pub installed_size_bytes: Option<u64>,
    pub dependencies: Vec<String>,
    pub user_scope: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UnifiedAppEntry {
    pub id: String,
    pub name: String,
    pub summary: String,
    pub description: String,
    pub developer: Option<String>,
    pub categories: Vec<CatalogCategory>,
    pub raw_categories: Vec<String>,
    pub icon_name: Option<String>,
    pub icon_path: Option<String>,
    pub screenshots: Vec<String>,
    pub homepage: Option<String>,
    pub license: Option<String>,
    pub compatibility_notes: Option<String>,
    pub kind: PackageKind,
    pub curated: bool,
    pub featured: bool,
    pub recommended: bool,
    pub verified_metadata: bool,
    pub sources: Vec<AppSourceOption>,
    pub default_source_idx: Option<usize>,
}

impl UnifiedAppEntry {
    pub fn is_installed(&self) -> bool {
        self.sources.iter().any(|s| s.install_state.is_installed())
    }

    pub fn has_update(&self) -> bool {
        self.sources
            .iter()
            .any(|s| matches!(s.install_state, InstallState::UpdateAvailable { .. }))
    }

    pub fn default_source(&self) -> Option<&AppSourceOption> {
        self.default_source_idx.and_then(|i| self.sources.get(i))
    }

    pub fn best_installable_source(&self) -> Option<&AppSourceOption> {
        self.default_source()
            .filter(|s| s.availability.is_installable())
            .or_else(|| {
                self.sources
                    .iter()
                    .find(|s| s.availability.is_installable())
            })
    }
}

pub fn map_raw_category(raw: &str) -> Option<CatalogCategory> {
    match raw.trim().to_ascii_lowercase().as_str() {
        "mutara ecosystem" | "mutara" => Some(CatalogCategory::MutaraEcosystem),
        "network" | "internet" | "p2p" | "remoteaccess" | "filetransfer" => {
            Some(CatalogCategory::Internet)
        }
        "webbrowser" | "browser" => Some(CatalogCategory::Browser),
        "instantmessaging" | "chat" | "email" | "telephony" | "videoconference"
        | "communication" => Some(CatalogCategory::Communication),
        "audiovideo" | "audio" | "video" | "player" | "recorder" | "multimedia" | "music" => {
            Some(CatalogCategory::Multimedia)
        }
        "graphics" | "2dgraphics" | "3dgraphics" | "vectorgraphics" | "rastergraphics"
        | "photography" => Some(CatalogCategory::Graphics),
        "office" | "wordprocessor" | "spreadsheet" | "presentation" | "viewer" => {
            Some(CatalogCategory::Office)
        }
        "development" | "ide" | "texteditor" | "debugger" | "revisioncontrol" => {
            Some(CatalogCategory::Development)
        }
        "education" | "science" | "astronomy" | "math" => Some(CatalogCategory::Education),
        "game" | "games" | "arcadegame" | "actiongame" | "strategygame" => {
            Some(CatalogCategory::Games)
        }
        "system" | "system tools" | "monitor" | "terminalemulator" | "filesystem" | "hardware" => {
            Some(CatalogCategory::SystemTools)
        }
        "utility" | "utilities" | "accessories" | "archiving" => Some(CatalogCategory::Utilities),
        "security" => Some(CatalogCategory::Security),
        "filemanager" | "filetools" | "file management" => Some(CatalogCategory::FileManagement),
        "productivity" | "calendar" | "projectmanagement" | "timeutility" => {
            Some(CatalogCategory::Productivity)
        }
        _ => None,
    }
}

fn source_priority_score(src: &AppSourceOption, pref: SourcePreference) -> i32 {
    let mut score = match pref {
        SourcePreference::OfficialNativeFirst => match (src.backend, src.origin_note) {
            (BackendKind::Apt, OriginNote::None) => 320,
            (BackendKind::Mutara, _) => 300,
            (BackendKind::Pacman, _) => 290,
            (BackendKind::Flatpak, _) => 200,
            (BackendKind::Apt, OriginNote::UbuntuSnapTransition) => 50,
        },
        SourcePreference::FlatpakFirst => match (src.backend, src.origin_note) {
            (BackendKind::Flatpak, _) => 300,
            (BackendKind::Mutara, _) => 250,
            (BackendKind::Apt, OriginNote::None) | (BackendKind::Pacman, _) => 200,
            (BackendKind::Apt, OriginNote::UbuntuSnapTransition) => 50,
        },
    };
    if src.install_state.is_installed() {
        score += 1_000;
    }
    score
}

pub fn select_default_source(sources: &[AppSourceOption], pref: SourcePreference) -> Option<usize> {
    if sources.is_empty() {
        return None;
    }
    let any_usable = sources
        .iter()
        .any(|s| s.availability.is_installable() || s.install_state.is_installed());

    sources
        .iter()
        .enumerate()
        .filter(|(_, s)| {
            !any_usable || s.availability.is_installable() || s.install_state.is_installed()
        })
        .max_by_key(|(_, s)| source_priority_score(s, pref))
        .map(|(idx, _)| idx)
}

fn record_to_source(rec: &PackageRecord) -> AppSourceOption {
    AppSourceOption {
        backend: rec.backend,
        package_id: rec.package_id.clone(),
        version: rec.version.clone(),
        repository: rec.repository.clone(),
        availability: SourceAvailability::Available,
        origin_note: rec.origin_note,
        install_state: rec.install_state.clone(),
        download_size_bytes: rec.download_size_bytes,
        installed_size_bytes: rec.installed_size_bytes,
        dependencies: rec.dependencies.clone(),
        user_scope: rec.user_scope,
    }
}

pub fn merge_catalog_and_backends(
    catalog: &CatalogDocument,
    indices: &[BackendIndex],
    pref: SourcePreference,
) -> Vec<UnifiedAppEntry> {
    let mut pkg_lookup: HashMap<(BackendKind, String), &PackageRecord> = HashMap::new();
    let mut has_flatpak_index = false;
    let mut has_pacman = std::path::Path::new("/usr/bin/pacman").is_file();
    let mut flathub_configured = false;

    for idx in indices {
        let Some(bk) = idx.backend else {
            continue;
        };
        if bk == BackendKind::Pacman {
            has_pacman = true;
        }
        if bk == BackendKind::Flatpak {
            has_flatpak_index = true;
            if idx.configured_sources.iter().any(|r| r == "flathub") {
                flathub_configured = true;
            }
        }
        for rec in &idx.packages {
            pkg_lookup.insert((bk, rec.package_id.clone()), rec);
        }
    }

    let mut consumed: HashSet<(BackendKind, String)> = HashSet::new();
    let mut unified: Vec<UnifiedAppEntry> = Vec::with_capacity(catalog.apps.len() + 256);

    for app in &catalog.apps {
        let mut sources = Vec::with_capacity(app.sources.len());
        let mut enriched_icon_path: Option<String> = None;
        let mut enriched_screenshots = app.screenshots.clone();

        for spec in &app.sources {
            let bk = match spec.backend {
                CatalogBackendTag::Apt => BackendKind::Apt,
                CatalogBackendTag::Flatpak => BackendKind::Flatpak,
                CatalogBackendTag::Pacman => BackendKind::Pacman,
                CatalogBackendTag::Mutara => BackendKind::Mutara,
            };
            let key = (bk, spec.package_id.clone());
            if let Some(rec) = pkg_lookup.get(&key) {
                consumed.insert(key);
                if enriched_icon_path.is_none() {
                    enriched_icon_path.clone_from(&rec.icon_path);
                }
                if enriched_screenshots.is_empty() && !rec.screenshots.is_empty() {
                    enriched_screenshots.clone_from(&rec.screenshots);
                }
                sources.push(record_to_source(rec));
            } else {
                if bk == BackendKind::Pacman && !has_pacman && app.sources.len() > 1 {
                    continue;
                }
                let remote_label = spec
                    .remote
                    .clone()
                    .unwrap_or_else(|| bk.as_str().to_string());
                let availability = if bk == BackendKind::Flatpak
                    && has_flatpak_index
                    && remote_label == "flathub"
                    && !flathub_configured
                {
                    SourceAvailability::RequiresFlathubRemote
                } else {
                    SourceAvailability::UnavailableInRepositories
                };
                sources.push(AppSourceOption {
                    backend: bk,
                    package_id: spec.package_id.clone(),
                    version: "Unknown".to_string(),
                    repository: remote_label,
                    availability,
                    origin_note: OriginNote::None,
                    install_state: InstallState::NotInstalled,
                    download_size_bytes: None,
                    installed_size_bytes: None,
                    dependencies: Vec::new(),
                    user_scope: false,
                });
            }
        }

        let default_source_idx = select_default_source(&sources, pref);
        let raw_categories = app
            .categories
            .iter()
            .map(|c| c.label().to_string())
            .collect();

        unified.push(UnifiedAppEntry {
            id: app.id.clone(),
            name: app.name.clone(),
            summary: app.summary.clone(),
            description: app.description.clone(),
            developer: app.developer.clone(),
            categories: app.categories.clone(),
            raw_categories,
            icon_name: Some(app.icon.clone()),
            icon_path: enriched_icon_path,
            screenshots: enriched_screenshots,
            homepage: app.homepage.clone(),
            license: app.license.clone(),
            compatibility_notes: app.compatibility_notes.clone(),
            kind: PackageKind::DesktopApp,
            curated: true,
            featured: app.featured,
            recommended: app.recommended,
            verified_metadata: app.verified_metadata,
            sources,
            default_source_idx,
        });
    }

    let mut dynamic_desktop_by_slug: HashMap<String, usize> = HashMap::new();

    for idx in indices {
        let Some(bk) = idx.backend else {
            continue;
        };
        for rec in &idx.packages {
            let key = (bk, rec.package_id.clone());
            if consumed.contains(&key) {
                continue;
            }

            if rec.kind == PackageKind::DesktopApp {
                let slug = rec
                    .package_id
                    .rsplit('.')
                    .next()
                    .unwrap_or(&rec.package_id)
                    .to_ascii_lowercase();
                if let Some(&existing_idx) = dynamic_desktop_by_slug.get(&slug) {
                    let existing = &mut unified[existing_idx];
                    if !existing.sources.iter().any(|s| s.backend == bk) {
                        if existing.icon_path.is_none() && rec.icon_path.is_some() {
                            existing.icon_path.clone_from(&rec.icon_path);
                        }
                        if existing.screenshots.is_empty() && !rec.screenshots.is_empty() {
                            existing.screenshots.clone_from(&rec.screenshots);
                        }
                        existing.sources.push(record_to_source(rec));
                        existing.default_source_idx =
                            select_default_source(&existing.sources, pref);
                        continue;
                    }
                }
            }

            let mut mapped_cats = Vec::new();
            for rc in &rec.categories {
                if let Some(mc) = map_raw_category(rc) {
                    if !mapped_cats.contains(&mc) {
                        mapped_cats.push(mc);
                    }
                }
            }

            let entry_id = if let Some(aid) = &rec.app_id {
                aid.clone()
            } else {
                format!("{}:{}", bk.as_str(), rec.package_id)
            };

            let sources = vec![record_to_source(rec)];
            let default_source_idx = select_default_source(&sources, pref);
            let pos = unified.len();
            if rec.kind == PackageKind::DesktopApp {
                let slug = rec
                    .package_id
                    .rsplit('.')
                    .next()
                    .unwrap_or(&rec.package_id)
                    .to_ascii_lowercase();
                dynamic_desktop_by_slug.entry(slug).or_insert(pos);
            }

            unified.push(UnifiedAppEntry {
                id: entry_id,
                name: rec.display_name.clone(),
                summary: rec.summary.clone(),
                description: rec.description.clone(),
                developer: rec.developer.clone(),
                categories: mapped_cats,
                raw_categories: rec.categories.clone(),
                icon_name: rec.icon_name.clone(),
                icon_path: rec.icon_path.clone(),
                screenshots: rec.screenshots.clone(),
                homepage: rec.homepage.clone(),
                license: rec.license.clone(),
                compatibility_notes: None,
                kind: rec.kind,
                curated: false,
                featured: false,
                recommended: false,
                verified_metadata: false,
                sources,
                default_source_idx,
            });
        }
    }

    unified
}
