// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use crate::package::backend::PackageBackend;
use crate::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, CancelToken, InstallState,
    MutationOutcome, OriginNote, PackageDetails, PackageKind, PackageRecord, PackageUpdate,
    ProgressPhase, ProgressUpdate,
};
use flate2::read::GzDecoder;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::env;
use std::fs;
use std::io::Read;
use std::os::unix::fs::{DirBuilderExt, PermissionsExt};
use std::path::{Component, Path, PathBuf};
use std::process::{Command, Stdio};

pub const MUTARA_APT_REPO_URL: &str = "https://apt.mutaras.my.id";

#[derive(Debug, Clone)]
pub struct OfficialMutaraAppSpec {
    pub package_id: &'static str,
    pub app_id: &'static str,
    pub display_name: &'static str,
    pub summary: &'static str,
    pub description: &'static str,
    pub github_repo: &'static str,
    pub binary_names: &'static [&'static str],
    pub categories: &'static [&'static str],
    pub fallback_version: &'static str,
}

pub const OFFICIAL_MUTARA_APPS: &[OfficialMutaraAppSpec] = &[
    OfficialMutaraAppSpec {
        package_id: "mutara-control-center",
        app_id: "org.mutara.ControlCenter",
        display_name: "Mutara Control Center",
        summary: "Centralized system settings, performance tuner, and hardware control for MutaraOS",
        description: "Native Rust + GTK4 system settings hub managing Mutara performance profiles, CPU/zram tuner, Bluetooth & Android/Windows runtimes, developer packs, and backup recovery.",
        github_repo: "muktiaji13/mutara-system",
        binary_names: &["mutara-control-center", "mutara-tuner"],
        categories: &["Mutara Ecosystem", "System Tools", "Utilities"],
        fallback_version: "0.5.0",
    },
    OfficialMutaraAppSpec {
        package_id: "mutara-app-center",
        app_id: "org.mutara.AppCenter",
        display_name: "Mutara App Center",
        summary: "Native application store, local .deb installer, and package updater for MutaraOS",
        description: "Lightweight Rust + GTK4 application center uniting the Mutara Official APT Repository, Ubuntu APT sources, optional Flatpak remotes, and verified local .deb installation.",
        github_repo: "muktiaji13/mutara-app-center",
        binary_names: &["mutara-app-center"],
        categories: &["Mutara Ecosystem", "System Tools", "Utilities"],
        fallback_version: "0.5.0",
    },
    OfficialMutaraAppSpec {
        package_id: "mutara-remote",
        app_id: "org.mutara.Remote",
        display_name: "Mutara Remote",
        summary: "Encrypted desktop remote control, file transfer, and PTY terminal client",
        description: "Fast peer-to-peer remote desktop, pure-Rust VT/PTY terminal shell, SFTP-grade file transfer, and Android companion controller tailored for MutaraOS.",
        github_repo: "muktiaji13/mutara-remote",
        binary_names: &["mutara-remote-gtk", "mutara-remote", "mutara-remote-host"],
        categories: &["Mutara Ecosystem", "Internet", "System Tools"],
        fallback_version: "0.5.0",
    },
    OfficialMutaraAppSpec {
        package_id: "mutara-files",
        app_id: "org.mutara.FileManager",
        display_name: "Mutara Files",
        summary: "Lightweight dual-pane native Rust + GTK4 alternative file manager",
        description: "Compact Rust + GTK4 file manager offering F3 dual-pane split view, virtualized directory lists, Trash restoration, and Mutara Slate Dark integration.",
        github_repo: "muktiaji13/mutara-files",
        binary_names: &["mutara-files"],
        categories: &["Mutara Ecosystem", "File Management", "Utilities"],
        fallback_version: "0.5.0",
    },
    OfficialMutaraAppSpec {
        package_id: "mutara-pterodactyl",
        app_id: "org.mutara.Pterodactyl",
        display_name: "Mutara Pterodactyl",
        summary: "Local Pterodactyl Panel and Wings daemon controller with native GTK4 UI",
        description: "One-click desktop controller to start, stop, monitor, and manage local Pterodactyl Panel services and optional Wings game server daemon.",
        github_repo: "muktiaji13/mutara-os",
        binary_names: &["mutara-pterodactyl"],
        categories: &["Mutara Ecosystem", "System Tools", "Development"],
        fallback_version: "0.5.0",
    },
    OfficialMutaraAppSpec {
        package_id: "rust-gravity",
        app_id: "com.rustgravity.app",
        display_name: "RustGravity",
        summary: "Ultra-lightweight desktop UI wrapper for Google Antigravity CLI",
        description: "Native Rust + Tauri desktop frontend providing quick session launch, monochrome icons, and token usage analytics for the agy CLI.",
        github_repo: "muktiaji13/rustgravity",
        binary_names: &["rustgravity"],
        categories: &["Mutara Ecosystem", "Development", "Productivity"],
        fallback_version: "0.1.3",
    },
];

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
struct CachedReleaseEntry {
    version: String,
    tarball_url: Option<String>,
    tarball_name: Option<String>,
    sha256sums_url: Option<String>,
    download_size: Option<u64>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
struct CachedReleaseMap {
    entries: HashMap<String, CachedReleaseEntry>,
}

pub struct MutaraReleaseBackend {
    cache_dir: PathBuf,
    curl_available: bool,
}

impl MutaraReleaseBackend {
    pub fn new_host(cache_dir: PathBuf) -> Self {
        let curl_available =
            Path::new("/usr/bin/curl").is_file() || which_in_path("curl").is_some();
        Self {
            cache_dir,
            curl_available,
        }
    }

    fn cache_file(&self) -> PathBuf {
        self.cache_dir.join("mutara-official-releases.json")
    }

    fn load_cached_releases(&self) -> CachedReleaseMap {
        fs::read_to_string(self.cache_file())
            .ok()
            .and_then(|raw| serde_json::from_str::<CachedReleaseMap>(&raw).ok())
            .unwrap_or_default()
    }

    fn save_cached_releases(&self, map: &CachedReleaseMap) {
        let _ = fs::create_dir_all(&self.cache_dir);
        if let Ok(json) = serde_json::to_string_pretty(map) {
            let tmp = self.cache_file().with_extension("json.tmp");
            if fs::write(&tmp, json.as_bytes()).is_ok() {
                let _ = fs::rename(&tmp, self.cache_file());
            }
        }
    }

    fn refresh_remote_releases(
        &self,
        cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<CachedReleaseMap, AppCenterError> {
        if !self.curl_available {
            return Err(AppCenterError::BackendUnavailable(
                "curl is required to query Mutara GitHub Releases".into(),
            ));
        }
        let mut map = self.load_cached_releases();
        let total = OFFICIAL_MUTARA_APPS.len() as f32;

        for (idx, spec) in OFFICIAL_MUTARA_APPS.iter().enumerate() {
            if cancel.is_cancelled() {
                return Err(AppCenterError::Cancelled);
            }
            progress(ProgressUpdate {
                phase: ProgressPhase::Downloading,
                percent: Some((idx as f32 / total) * 100.0),
                message: format!("Checking latest release for {}...", spec.display_name),
                can_cancel: true,
            });

            let url = format!(
                "https://api.github.com/repos/{}/releases/latest",
                spec.github_repo
            );
            let out = Command::new("curl")
                .args([
                    "-4",
                    "-fsSL",
                    "--max-time",
                    "12",
                    "-H",
                    "Accept: application/vnd.github+json",
                    "-H",
                    "User-Agent: mutara-app-center/0.3",
                    &url,
                ])
                .stdin(Stdio::null())
                .output();

            let Ok(res) = out else {
                continue;
            };
            if !res.status.success() {
                continue;
            }
            let Ok(val) = serde_json::from_slice::<serde_json::Value>(&res.stdout) else {
                continue;
            };
            let Some(tag) = val.get("tag_name").and_then(|v| v.as_str()) else {
                continue;
            };
            let ver = tag.trim().trim_start_matches('v').to_string();
            let mut tarball_url = None;
            let mut tarball_name = None;
            let mut sha256sums_url = None;
            let mut download_size = None;

            if let Some(assets) = val.get("assets").and_then(|v| v.as_array()) {
                for a in assets {
                    let name = a.get("name").and_then(|v| v.as_str()).unwrap_or("");
                    let dl = a
                        .get("browser_download_url")
                        .and_then(|v| v.as_str())
                        .unwrap_or("");
                    if name.ends_with(".tar.gz") && !dl.is_empty() {
                        tarball_url = Some(dl.to_string());
                        tarball_name = Some(name.to_string());
                        download_size = a.get("size").and_then(|v| v.as_u64());
                    } else if matches!(name, "SHA256SUMS" | "SHA256SUMS.txt") && !dl.is_empty() {
                        sha256sums_url = Some(dl.to_string());
                    }
                }
            }

            map.entries.insert(
                spec.package_id.to_string(),
                CachedReleaseEntry {
                    version: ver,
                    tarball_url,
                    tarball_name,
                    sha256sums_url,
                    download_size,
                },
            );
        }

        self.save_cached_releases(&map);
        Ok(map)
    }

    fn build_record(
        &self,
        spec: &OfficialMutaraAppSpec,
        cached: Option<&CachedReleaseEntry>,
    ) -> PackageRecord {
        let installed_opt = detect_installed_mutara_binary(spec);
        let avail_ver = cached
            .map(|c| c.version.clone())
            .unwrap_or_else(|| spec.fallback_version.to_string());

        let (install_state, user_scope) = match installed_opt {
            Some((inst_ver, is_user_local)) => {
                if is_newer_semver(&inst_ver, &avail_ver) {
                    (
                        InstallState::UpdateAvailable {
                            installed: inst_ver,
                            available: avail_ver.clone(),
                        },
                        is_user_local,
                    )
                } else {
                    (InstallState::Installed { version: inst_ver }, is_user_local)
                }
            }
            None => (InstallState::NotInstalled, true),
        };

        PackageRecord {
            backend: BackendKind::Mutara,
            package_id: spec.package_id.to_string(),
            app_id: Some(spec.app_id.to_string()),
            display_name: spec.display_name.to_string(),
            summary: spec.summary.to_string(),
            description: spec.description.to_string(),
            version: avail_ver,
            repository: "mutara-official".to_string(),
            license: Some("GPL-3.0-or-later".to_string()),
            homepage: Some(format!("https://github.com/{}", spec.github_repo)),
            developer: Some("MutaraOS".to_string()),
            categories: spec.categories.iter().map(|c| (*c).to_string()).collect(),
            icon_name: Some(spec.app_id.to_string()),
            icon_path: None,
            screenshots: Vec::new(),
            download_size_bytes: cached.and_then(|c| c.download_size),
            installed_size_bytes: None,
            dependencies: Vec::new(),
            kind: PackageKind::DesktopApp,
            origin_note: OriginNote::None,
            install_state,
            user_scope,
        }
    }

    fn install_or_update_one(
        &self,
        package_id: &str,
        cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<MutationOutcome, AppCenterError> {
        let Some(spec) = OFFICIAL_MUTARA_APPS
            .iter()
            .find(|s| s.package_id == package_id)
        else {
            return Err(AppCenterError::InvalidPackageId(package_id.to_string()));
        };

        let mut cached_map = self.load_cached_releases();
        if !cached_map.entries.contains_key(package_id)
            || cached_map
                .entries
                .get(package_id)
                .and_then(|e| e.tarball_url.as_ref())
                .is_none()
        {
            cached_map = self.refresh_remote_releases(cancel, progress)?;
        }

        let entry = cached_map.entries.get(package_id).ok_or_else(|| {
            AppCenterError::NetworkError(format!(
                "No published GitHub Release tarball found yet for {}",
                spec.github_repo
            ))
        })?;
        let tarball_url = entry.tarball_url.as_deref().ok_or_else(|| {
            AppCenterError::NetworkError(format!(
                "Release v{} of {} does not expose a portable .tar.gz asset yet",
                entry.version, spec.github_repo
            ))
        })?;
        let tarball_name = Path::new(
            entry
                .tarball_name
                .as_deref()
                .unwrap_or("release-linux-x86_64.tar.gz"),
        )
        .file_name()
        .and_then(|n| n.to_str())
        .filter(|s| !s.is_empty() && *s != "." && *s != "..")
        .unwrap_or("release-linux-x86_64.tar.gz");

        let staging_parent = self.cache_dir.join("staging");
        fs::DirBuilder::new()
            .mode(0o700)
            .recursive(true)
            .create(&staging_parent)
            .map_err(|e| AppCenterError::Io(format!("Failed to create staging parent: {e}")))?;
        let staging_dir = staging_parent.join(format!(
            "mutara-ac-stage-{}-{}",
            spec.package_id,
            std::process::id()
        ));
        if let Ok(meta) = fs::symlink_metadata(&staging_dir) {
            if meta.file_type().is_symlink() {
                return Err(AppCenterError::UnsafePath(format!(
                    "Refusing symlinked staging directory {}",
                    staging_dir.display()
                )));
            }
            let _ = fs::remove_dir_all(&staging_dir);
        }
        fs::DirBuilder::new()
            .mode(0o700)
            .create(&staging_dir)
            .map_err(|e| AppCenterError::Io(format!("Failed to create staging dir: {e}")))?;

        let archive_path = staging_dir.join(tarball_name);
        progress(ProgressUpdate {
            phase: ProgressPhase::Downloading,
            percent: Some(25.0),
            message: format!("Downloading {} v{}...", spec.display_name, entry.version),
            can_cancel: true,
        });

        let dl_status = Command::new("curl")
            .args([
                "-4",
                "--proto",
                "=https",
                "--proto-redir",
                "=https",
                "-fL",
                "--retry",
                "3",
                "-o",
                &archive_path.to_string_lossy(),
                "--",
                tarball_url,
            ])
            .stdin(Stdio::null())
            .status()
            .map_err(|e| AppCenterError::Io(format!("Failed to run curl: {e}")))?;
        if !dl_status.success() {
            let _ = fs::remove_dir_all(&staging_dir);
            return Err(AppCenterError::NetworkError(format!(
                "Failed to download {tarball_url}"
            )));
        }

        let sums_url = entry.sha256sums_url.as_deref().ok_or_else(|| {
            let _ = fs::remove_dir_all(&staging_dir);
            AppCenterError::NetworkError(format!(
                "Release v{} of {} is missing SHA256SUMS verification manifest",
                entry.version, spec.github_repo
            ))
        })?;
        let sums_out = Command::new("curl")
            .args([
                "-4",
                "--proto",
                "=https",
                "--proto-redir",
                "=https",
                "-fsSL",
                "--max-time",
                "15",
                "--",
                sums_url,
            ])
            .stdin(Stdio::null())
            .output()
            .map_err(|e| {
                let _ = fs::remove_dir_all(&staging_dir);
                AppCenterError::NetworkError(format!("Failed to download SHA256SUMS: {e}"))
            })?;
        if !sums_out.status.success() {
            let _ = fs::remove_dir_all(&staging_dir);
            return Err(AppCenterError::NetworkError(format!(
                "SHA256SUMS download failed for {} v{}",
                spec.github_repo, entry.version
            )));
        }
        let sums_txt = String::from_utf8_lossy(&sums_out.stdout);
        let expected = find_expected_sha256(&sums_txt, tarball_name).ok_or_else(|| {
            let _ = fs::remove_dir_all(&staging_dir);
            AppCenterError::Io(format!(
                "No SHA-256 entry matching {tarball_name} inside release SHA256SUMS"
            ))
        })?;
        let actual = compute_file_sha256(&archive_path)?;
        if actual != expected {
            let _ = fs::remove_dir_all(&staging_dir);
            return Err(AppCenterError::Io(format!(
                "SHA-256 mismatch for {tarball_name}: expected {expected}, got {actual}"
            )));
        }

        cancel.disallow_cancel();
        progress(ProgressUpdate {
            phase: ProgressPhase::Installing,
            percent: Some(75.0),
            message: format!("Installing {} to ~/.local...", spec.display_name),
            can_cancel: false,
        });

        let extract_dir = staging_dir.join("extracted");
        extract_tar_gz_safely(&archive_path, &extract_dir)?;

        let home = env::var("HOME").unwrap_or_else(|_| "/tmp".to_string());
        let user_prefix = PathBuf::from(&home).join(".local");
        let install_res = install_extracted_bundle_to_prefix_versioned(
            &extract_dir,
            &user_prefix,
            spec,
            &entry.version,
        );
        let _ = fs::remove_dir_all(&staging_dir);
        let logs = install_res?;

        Ok(MutationOutcome {
            summary: format!(
                "Installed {} v{} to ~/.local.",
                spec.display_name, entry.version
            ),
            log_lines: logs,
        })
    }

    fn remove_user_local(&self, package_id: &str) -> Result<MutationOutcome, AppCenterError> {
        let Some(spec) = OFFICIAL_MUTARA_APPS
            .iter()
            .find(|s| s.package_id == package_id)
        else {
            return Err(AppCenterError::InvalidPackageId(package_id.to_string()));
        };
        let home = env::var("HOME").map_err(|_| AppCenterError::Io("HOME not set".into()))?;
        let local = PathBuf::from(home).join(".local");
        let mut removed = Vec::new();
        for bin in spec.binary_names {
            let bp = local.join("bin").join(bin);
            if bp.exists() && fs::remove_file(&bp).is_ok() {
                removed.push(bp.display().to_string());
            }
        }
        let desktop = local
            .join("share/applications")
            .join(format!("{}.desktop", spec.app_id));
        if desktop.exists() && fs::remove_file(&desktop).is_ok() {
            removed.push(desktop.display().to_string());
        }
        let app_share = local.join("share").join(spec.package_id);
        if app_share.is_dir() {
            let _ = fs::remove_dir_all(&app_share);
            removed.push(app_share.display().to_string());
        }
        let app_lib = local.join("lib").join(spec.package_id);
        if app_lib.is_dir() {
            let _ = fs::remove_dir_all(&app_lib);
            removed.push(app_lib.display().to_string());
        }
        if removed.is_empty() {
            return Err(AppCenterError::Io(format!(
                "No user-local (~/.local) files found for {}; system /usr/bin installations are managed via APT.",
                spec.display_name
            )));
        }
        Ok(MutationOutcome {
            summary: format!("Removed user-local installation of {}.", spec.display_name),
            log_lines: removed,
        })
    }
}

impl PackageBackend for MutaraReleaseBackend {
    fn kind(&self) -> BackendKind {
        BackendKind::Mutara
    }

    fn is_available(&self) -> bool {
        self.curl_available
    }

    fn status_summary(&self) -> BackendStatus {
        BackendStatus {
            backend: BackendKind::Mutara,
            available: self.curl_available,
            configured_sources: vec![
                "github.com/muktiaji13/mutara-*".to_string(),
                MUTARA_APT_REPO_URL.to_string(),
            ],
            requires_setup_note: None,
        }
    }

    fn load_index(&self) -> Result<BackendIndex, AppCenterError> {
        let cached = self.load_cached_releases();
        let packages = OFFICIAL_MUTARA_APPS
            .iter()
            .map(|spec| self.build_record(spec, cached.entries.get(spec.package_id)))
            .collect();
        Ok(BackendIndex {
            backend: Some(BackendKind::Mutara),
            packages,
            configured_sources: vec!["mutara-official".to_string()],
        })
    }

    fn list_installed(&self) -> Result<Vec<PackageRecord>, AppCenterError> {
        let idx = self.load_index()?;
        Ok(idx
            .packages
            .into_iter()
            .filter(|p| p.install_state.is_installed())
            .collect())
    }

    fn list_updates(&self) -> Result<Vec<PackageUpdate>, AppCenterError> {
        let idx = self.load_index()?;
        let mut out = Vec::new();
        for p in idx.packages {
            if let InstallState::UpdateAvailable {
                installed,
                available,
            } = p.install_state
            {
                out.push(PackageUpdate {
                    backend: BackendKind::Mutara,
                    package_id: p.package_id,
                    display_name: p.display_name,
                    installed_version: installed,
                    available_version: available,
                    repository: p.repository,
                    user_scope: p.user_scope,
                });
            }
        }
        Ok(out)
    }

    fn get_details(&self, package_id: &str) -> Result<Option<PackageDetails>, AppCenterError> {
        let cached = self.load_cached_releases();
        let Some(spec) = OFFICIAL_MUTARA_APPS
            .iter()
            .find(|s| s.package_id == package_id)
        else {
            return Ok(None);
        };
        Ok(Some(PackageDetails {
            record: self.build_record(spec, cached.entries.get(spec.package_id)),
            reverse_dependencies: Vec::new(),
            runtime: Some("Native Rust + GTK4 (MutaraOS Ecosystem)".to_string()),
        }))
    }

    fn execute_mutation(
        &self,
        op: BackendMutation,
        cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<MutationOutcome, AppCenterError> {
        match op {
            BackendMutation::RefreshMetadata => {
                let map = self.refresh_remote_releases(cancel, progress)?;
                Ok(MutationOutcome {
                    summary: format!(
                        "Refreshed {} official Mutara release channel(s).",
                        map.entries.len()
                    ),
                    log_lines: Vec::new(),
                })
            }
            BackendMutation::Install { package_id, .. }
            | BackendMutation::UpdateOne { package_id, .. } => {
                self.install_or_update_one(&package_id, cancel, progress)
            }
            BackendMutation::UpdateAll { .. } => {
                let updates = self.list_updates()?;
                let mut logs = Vec::new();
                for u in &updates {
                    let res = self.install_or_update_one(&u.package_id, cancel, progress)?;
                    logs.push(res.summary);
                }
                Ok(MutationOutcome {
                    summary: format!("Updated {} Mutara application(s).", updates.len()),
                    log_lines: logs,
                })
            }
            BackendMutation::Remove { package_id, .. } => self.remove_user_local(&package_id),
            BackendMutation::InstallLocalDeb { .. }
            | BackendMutation::ConfigureFlathub { .. }
            | BackendMutation::ConfigureMutaraAptRepo => Err(AppCenterError::InvalidPackageId(
                "Unsupported repository mutation for MutaraReleaseBackend".into(),
            )),
        }
    }
}

fn which_in_path(bin: &str) -> Option<PathBuf> {
    let path_var = env::var_os("PATH")?;
    for dir in env::split_paths(&path_var) {
        let p = dir.join(bin);
        if p.is_file() {
            return Some(p);
        }
    }
    None
}

pub fn detect_installed_mutara_binary_in_home(
    spec: &OfficialMutaraAppSpec,
    home_dir: &Path,
) -> Option<(String, bool)> {
    // Strictly inspect ~/.local/bin user-scope tarball installations only so system /usr/bin
    // APT packages are never double-reported or fake-removed by MutaraReleaseBackend.
    let local_bin = home_dir.join(".local/bin");
    let has_user_bin = spec
        .binary_names
        .iter()
        .any(|b| local_bin.join(b).is_file());
    if !has_user_bin {
        return None;
    }

    let version_file = home_dir
        .join(".local/share")
        .join(spec.package_id)
        .join("VERSION");
    if let Ok(raw) = fs::read_to_string(&version_file) {
        let trimmed = raw.trim();
        if !trimmed.is_empty() {
            return Some((trimmed.to_string(), true));
        }
    }
    Some((spec.fallback_version.to_string(), true))
}

pub fn install_extracted_bundle_to_prefix_versioned(
    extract_root: &Path,
    prefix: &Path,
    spec: &OfficialMutaraAppSpec,
    version: &str,
) -> Result<Vec<String>, AppCenterError> {
    let mut logs = install_extracted_bundle_to_prefix(extract_root, prefix, spec)?;
    let ver_clean = version.trim().trim_start_matches('v');
    if !ver_clean.is_empty() {
        let app_share = prefix.join("share").join(spec.package_id);
        fs::create_dir_all(&app_share).map_err(|e| {
            AppCenterError::Io(format!("Cannot create {}: {e}", app_share.display()))
        })?;
        let ver_path = app_share.join("VERSION");
        let tmp_path = app_share.join(format!("VERSION.tmp.{}", std::process::id()));
        fs::write(&tmp_path, format!("{ver_clean}\n").as_bytes())
            .map_err(|e| AppCenterError::Io(format!("Cannot write VERSION stamp: {e}")))?;
        let _ = fs::set_permissions(&tmp_path, fs::Permissions::from_mode(0o644));
        fs::rename(&tmp_path, &ver_path)
            .map_err(|e| AppCenterError::Io(format!("Cannot commit VERSION stamp: {e}")))?;
        logs.push(ver_path.display().to_string());
    }
    Ok(logs)
}

pub fn detect_installed_mutara_binary(spec: &OfficialMutaraAppSpec) -> Option<(String, bool)> {
    let home = env::var("HOME").ok()?;
    let trimmed = home.trim();
    if trimmed.is_empty() {
        return None;
    }
    detect_installed_mutara_binary_in_home(spec, Path::new(trimmed))
}

fn parse_semver_tuple(v: &str) -> Option<(u32, u32, u32)> {
    let clean = v.trim().trim_start_matches('v');
    let core = clean.split('-').next().unwrap_or(clean);
    let parts: Vec<&str> = core.split('.').collect();
    if parts.len() == 3 {
        Some((
            parts[0].parse().ok()?,
            parts[1].parse().ok()?,
            parts[2].parse().ok()?,
        ))
    } else {
        None
    }
}

pub fn is_newer_semver(installed: &str, available: &str) -> bool {
    match (parse_semver_tuple(installed), parse_semver_tuple(available)) {
        (Some(inst), Some(avail)) => avail > inst,
        _ => false,
    }
}

fn find_expected_sha256(sums_txt: &str, filename: &str) -> Option<String> {
    for line in sums_txt.lines() {
        let parts: Vec<&str> = line.split_whitespace().collect();
        if parts.len() >= 2 && parts[0].len() == 64 {
            let entry_name = parts[1].trim_start_matches('*');
            let base = Path::new(entry_name)
                .file_name()
                .and_then(|n| n.to_str())
                .unwrap_or(entry_name);
            if base == filename {
                return Some(parts[0].to_ascii_lowercase());
            }
        }
    }
    None
}

fn compute_file_sha256(path: &Path) -> Result<String, AppCenterError> {
    let mut f = fs::File::open(path)
        .map_err(|e| AppCenterError::Io(format!("Cannot open archive: {e}")))?;
    let mut hasher = Sha256::new();
    let mut buf = [0u8; 64 * 1024];
    loop {
        let n = f
            .read(&mut buf)
            .map_err(|e| AppCenterError::Io(format!("Read error: {e}")))?;
        if n == 0 {
            break;
        }
        hasher.update(&buf[..n]);
    }
    Ok(format!("{:x}", hasher.finalize()))
}

pub fn extract_tar_gz_safely(archive_path: &Path, dst_dir: &Path) -> Result<(), AppCenterError> {
    if let Ok(meta) = fs::symlink_metadata(dst_dir) {
        if meta.file_type().is_symlink() {
            return Err(AppCenterError::UnsafePath(format!(
                "Refusing symlinked extract directory: {}",
                dst_dir.display()
            )));
        }
    }
    fs::create_dir_all(dst_dir)
        .map_err(|e| AppCenterError::Io(format!("Cannot create extract dir: {e}")))?;
    let f = fs::File::open(archive_path)
        .map_err(|e| AppCenterError::Io(format!("Cannot open tarball: {e}")))?;
    let gz = GzDecoder::new(f);
    let mut archive = tar::Archive::new(gz);
    let entries = archive
        .entries()
        .map_err(|e| AppCenterError::Io(format!("Invalid tar archive: {e}")))?;
    for entry_res in entries {
        let mut entry =
            entry_res.map_err(|e| AppCenterError::Io(format!("Corrupt tar entry: {e}")))?;
        let entry_type = entry.header().entry_type();
        if matches!(
            entry_type,
            tar::EntryType::XHeader | tar::EntryType::XGlobalHeader
        ) {
            continue;
        }
        let rel = entry
            .path()
            .map_err(|e| AppCenterError::Io(format!("Invalid entry path: {e}")))?
            .into_owned();
        if !matches!(
            entry_type,
            tar::EntryType::Regular | tar::EntryType::Directory
        ) {
            return Err(AppCenterError::UnsafePath(format!(
                "Blocked non-regular tar entry {:?}: {}",
                entry_type,
                rel.display()
            )));
        }
        if rel.is_absolute()
            || rel
                .components()
                .any(|c| matches!(c, Component::ParentDir | Component::RootDir))
        {
            return Err(AppCenterError::UnsafePath(format!(
                "Archive path traversal blocked: {}",
                rel.display()
            )));
        }
        entry
            .unpack_in(dst_dir)
            .map_err(|e| AppCenterError::Io(format!("Unpack error: {e}")))?;
    }
    Ok(())
}

pub fn install_extracted_bundle_to_prefix(
    extract_root: &Path,
    prefix: &Path,
    spec: &OfficialMutaraAppSpec,
) -> Result<Vec<String>, AppCenterError> {
    let bundle_root = unwrap_single_subdir(extract_root);
    let bin_dir = prefix.join("bin");
    let libexec_dir = prefix.join("libexec");
    let app_dir = prefix.join("share/applications");
    let icon_dir = prefix.join("share/icons/hicolor");
    fs::create_dir_all(&bin_dir)
        .map_err(|e| AppCenterError::Io(format!("Cannot create bin dir: {e}")))?;
    fs::create_dir_all(&app_dir)
        .map_err(|e| AppCenterError::Io(format!("Cannot create applications dir: {e}")))?;

    let mut installed_logs = Vec::new();
    let mut installed_any_bin = false;

    let usr_dir = bundle_root.join("usr");
    if usr_dir.is_dir() {
        copy_tree_preserving_modes(&usr_dir, prefix, &mut installed_logs)?;
        for b in spec.binary_names {
            if bin_dir.join(b).is_file() {
                installed_any_bin = true;
            }
        }
    }

    if let Ok(rd) = fs::read_dir(&bundle_root) {
        for ent in rd.flatten() {
            let p = ent.path();
            if !p.is_file() {
                continue;
            }
            let Some(fname) = p.file_name().and_then(|n| n.to_str()) else {
                continue;
            };
            if (fname.starts_with("mutara-") || fname == "rustgravity") && is_elf_binary(&p) {
                let target_dir = if fname.ends_with("-helper") {
                    fs::create_dir_all(&libexec_dir).map_err(|e| {
                        AppCenterError::Io(format!("Cannot create libexec dir: {e}"))
                    })?;
                    &libexec_dir
                } else {
                    &bin_dir
                };
                let dst = target_dir.join(fname);
                copy_file_atomic(&p, &dst, 0o755)?;
                installed_logs.push(dst.display().to_string());
                installed_any_bin = true;
            }
        }
    }

    for sub_bin_dir in [bundle_root.join("bin"), bundle_root.join("target/release")] {
        if sub_bin_dir.is_dir() {
            for b in spec.binary_names {
                let candidate = sub_bin_dir.join(b);
                if candidate.is_file() && is_elf_binary(&candidate) {
                    let dst = bin_dir.join(b);
                    copy_file_atomic(&candidate, &dst, 0o755)?;
                    installed_logs.push(dst.display().to_string());
                    installed_any_bin = true;
                }
            }
        }
    }

    if !installed_any_bin {
        return Err(AppCenterError::Io(format!(
            "No verified ELF binary found inside release archive for {}",
            spec.package_id
        )));
    }

    let desktop_name = format!("{}.desktop", spec.app_id);
    for candidate in [
        bundle_root.join("data").join(&desktop_name),
        bundle_root.join("resources").join(&desktop_name),
        bundle_root.join("resources/desktop").join(&desktop_name),
        bundle_root.join("packaging/desktop").join(&desktop_name),
        app_dir.join(&desktop_name),
    ] {
        if candidate.is_file() {
            let dst = app_dir.join(&desktop_name);
            install_desktop_entry_with_prefix(&candidate, &dst, &bin_dir, spec.binary_names)?;
            installed_logs.push(dst.display().to_string());
            break;
        }
    }

    for icon_src in [
        bundle_root.join("data/icons/hicolor"),
        bundle_root.join("resources/icons/hicolor"),
    ] {
        if icon_src.is_dir() {
            copy_tree_preserving_modes(&icon_src, &icon_dir, &mut installed_logs)?;
        }
    }

    let app_share = prefix.join("share").join(spec.package_id);
    for (src_rel, dst_rel) in [("catalog", "catalog"), ("resources", "resources")] {
        let s = bundle_root.join(src_rel);
        if s.is_dir() {
            copy_tree_preserving_modes(&s, &app_share.join(dst_rel), &mut installed_logs)?;
        }
    }

    let _ = Command::new("update-desktop-database")
        .arg(&app_dir)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
    let _ = Command::new("gtk-update-icon-cache")
        .args(["-f", "-t"])
        .arg(&icon_dir)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();

    Ok(installed_logs)
}

fn unwrap_single_subdir(root: &Path) -> PathBuf {
    let Ok(rd) = fs::read_dir(root) else {
        return root.to_path_buf();
    };
    let entries: Vec<PathBuf> = rd.flatten().map(|e| e.path()).collect();
    if entries.len() == 1 && entries[0].is_dir() {
        entries[0].clone()
    } else {
        root.to_path_buf()
    }
}

fn is_elf_binary(path: &Path) -> bool {
    let Ok(mut f) = fs::File::open(path) else {
        return false;
    };
    let mut magic = [0u8; 4];
    f.read_exact(&mut magic).is_ok() && &magic == b"\x7fELF"
}

fn copy_file_atomic(src: &Path, dst: &Path, mode: u32) -> Result<(), AppCenterError> {
    if let Some(parent) = dst.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| AppCenterError::Io(format!("Cannot create {}: {e}", parent.display())))?;
    }
    let tmp = dst.with_extension(format!("ac-tmp-{}", std::process::id()));
    fs::copy(src, &tmp)
        .map_err(|e| AppCenterError::Io(format!("Copy failed to {}: {e}", dst.display())))?;
    let _ = fs::set_permissions(&tmp, fs::Permissions::from_mode(mode));
    fs::rename(&tmp, dst).map_err(|e| {
        AppCenterError::Io(format!("Atomic rename failed to {}: {e}", dst.display()))
    })?;
    Ok(())
}

fn copy_tree_preserving_modes(
    src_dir: &Path,
    dst_dir: &Path,
    logs: &mut Vec<String>,
) -> Result<(), AppCenterError> {
    fs::create_dir_all(dst_dir)
        .map_err(|e| AppCenterError::Io(format!("Cannot create {}: {e}", dst_dir.display())))?;
    let rd = fs::read_dir(src_dir)
        .map_err(|e| AppCenterError::Io(format!("Cannot read {}: {e}", src_dir.display())))?;
    for ent in rd.flatten() {
        let sp = ent.path();
        let dp = dst_dir.join(ent.file_name());
        let Ok(ft) = ent.file_type() else {
            continue;
        };
        if ft.is_symlink() {
            return Err(AppCenterError::UnsafePath(format!(
                "Refusing symlink inside bundle: {}",
                sp.display()
            )));
        }
        if ft.is_dir() {
            copy_tree_preserving_modes(&sp, &dp, logs)?;
        } else if ft.is_file() {
            let is_exec = sp
                .parent()
                .and_then(|p| p.file_name())
                .and_then(|n| n.to_str())
                .is_some_and(|n| matches!(n, "bin" | "libexec"))
                || is_elf_binary(&sp);
            let mode = if is_exec { 0o755 } else { 0o644 };
            copy_file_atomic(&sp, &dp, mode)?;
            logs.push(dp.display().to_string());
        }
    }
    Ok(())
}

fn install_desktop_entry_with_prefix(
    src_desktop: &Path,
    dst_desktop: &Path,
    bin_dir: &Path,
    binary_names: &[&str],
) -> Result<(), AppCenterError> {
    let raw = fs::read_to_string(src_desktop)
        .map_err(|e| AppCenterError::Io(format!("Cannot read desktop entry: {e}")))?;
    let mut out = String::with_capacity(raw.len() + 64);
    for line in raw.lines() {
        let mut replaced = None;
        for bin in binary_names {
            let exec_prefix = format!("Exec={bin}");
            let try_prefix = format!("TryExec={bin}");
            if let Some(rest) = line.strip_prefix(&exec_prefix) {
                if rest.is_empty() || rest.starts_with(' ') {
                    replaced = Some(format!("Exec={}{rest}", bin_dir.join(bin).display()));
                    break;
                }
            } else if line == try_prefix {
                replaced = Some(format!("TryExec={}", bin_dir.join(bin).display()));
                break;
            }
        }
        out.push_str(replaced.as_deref().unwrap_or(line));
        out.push('\n');
    }
    let tmp = dst_desktop.with_extension("desktop.tmp");
    fs::write(&tmp, out.as_bytes())
        .map_err(|e| AppCenterError::Io(format!("Cannot write desktop entry: {e}")))?;
    let _ = fs::set_permissions(&tmp, fs::Permissions::from_mode(0o644));
    fs::rename(&tmp, dst_desktop)
        .map_err(|e| AppCenterError::Io(format!("Cannot commit desktop entry: {e}")))?;
    Ok(())
}
