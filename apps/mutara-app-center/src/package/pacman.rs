// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::cache::{file_mtime_size_fingerprint, VersionedCacheStore};
use crate::error::AppCenterError;
use crate::package::apt::scan_desktop_entries;
use crate::package::backend::{
    classify_helper_exit, CommandRunner, HelperJsonEvent, PackageBackend, SystemCommandRunner,
};
use crate::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, CancelToken, InstallState,
    MutationOutcome, OriginNote, PackageDetails, PackageKind, PackageRecord, PackageUpdate,
    ProgressPhase, ProgressUpdate,
};
use crate::security::authorization::{
    build_pkexec_helper_argv, HelperSubcommand, DEFAULT_HELPER_PATH,
};
use crate::security::validation::{validate_package_id, IdDomain};
use flate2::read::GzDecoder;
use std::cmp::Ordering;
use std::collections::{HashMap, HashSet};
use std::fs::{self, File};
use std::io::Read;
use std::path::PathBuf;
use std::sync::Arc;

const PACMAN_CACHE_FILENAME: &str = "pacman_index_v1.json";

fn compare_alpm_segments(a: &str, b: &str) -> Ordering {
    let ab = a.as_bytes();
    let bb = b.as_bytes();
    let mut ia = 0usize;
    let mut ib = 0usize;

    while ia < ab.len() || ib < bb.len() {
        let sep_start_a = ia;
        while ia < ab.len() && !ab[ia].is_ascii_alphanumeric() {
            ia += 1;
        }
        let sep_start_b = ib;
        while ib < bb.len() && !bb[ib].is_ascii_alphanumeric() {
            ib += 1;
        }

        if ia >= ab.len() || ib >= bb.len() {
            break;
        }

        let sep_len_a = ia - sep_start_a;
        let sep_len_b = ib - sep_start_b;
        if (sep_len_a == 0) != (sep_len_b == 0) {
            return if sep_len_a == 0 {
                Ordering::Less
            } else {
                Ordering::Greater
            };
        }

        let is_num_a = ab[ia].is_ascii_digit();
        let is_num_b = bb[ib].is_ascii_digit();
        if is_num_a != is_num_b {
            return if is_num_a {
                Ordering::Greater
            } else {
                Ordering::Less
            };
        }

        if is_num_a {
            while ia < ab.len() && ab[ia] == b'0' {
                ia += 1;
            }
            while ib < bb.len() && bb[ib] == b'0' {
                ib += 1;
            }
            let s_a = ia;
            while ia < ab.len() && ab[ia].is_ascii_digit() {
                ia += 1;
            }
            let s_b = ib;
            while ib < bb.len() && bb[ib].is_ascii_digit() {
                ib += 1;
            }
            let da = &ab[s_a..ia];
            let db = &bb[s_b..ib];
            let ord = da.len().cmp(&db.len()).then_with(|| da.cmp(db));
            if ord != Ordering::Equal {
                return ord;
            }
        } else {
            let s_a = ia;
            while ia < ab.len() && ab[ia].is_ascii_alphabetic() {
                ia += 1;
            }
            let s_b = ib;
            while ib < bb.len() && bb[ib].is_ascii_alphabetic() {
                ib += 1;
            }
            let ord = ab[s_a..ia].cmp(&bb[s_b..ib]);
            if ord != Ordering::Equal {
                return ord;
            }
        }
    }

    if ia >= ab.len() && ib >= bb.len() {
        Ordering::Equal
    } else if ia >= ab.len() {
        if bb[ib].is_ascii_alphabetic() {
            Ordering::Greater
        } else {
            Ordering::Less
        }
    } else if ab[ia].is_ascii_alphabetic() {
        Ordering::Less
    } else {
        Ordering::Greater
    }
}

fn split_alpm_version(v: &str) -> (u64, &str, Option<&str>) {
    let (epoch, rest) = if let Some((ep, r)) = v.split_once(':') {
        (ep.parse::<u64>().unwrap_or(0), r)
    } else {
        (0, v)
    };
    if let Some((ver, rel)) = rest.rsplit_once('-') {
        (epoch, ver, Some(rel))
    } else {
        (epoch, rest, None)
    }
}

pub fn alpm_vercmp(a: &str, b: &str) -> Ordering {
    let (ea, va, ra) = split_alpm_version(a.trim());
    let (eb, vb, rb) = split_alpm_version(b.trim());
    let ord = ea.cmp(&eb).then_with(|| compare_alpm_segments(va, vb));
    if ord != Ordering::Equal {
        return ord;
    }
    match (ra, rb) {
        (Some(x), Some(y)) => compare_alpm_segments(x, y),
        _ => Ordering::Equal,
    }
}

pub fn build_pacman_direct_argv(sub: &str, pkg: Option<&str>) -> Vec<String> {
    match (sub, pkg) {
        ("pacman-install", Some(p)) => vec![
            "-S".to_string(),
            "--noconfirm".to_string(),
            "--needed".to_string(),
            "--".to_string(),
            p.to_string(),
        ],
        ("pacman-remove", Some(p)) => vec![
            "-R".to_string(),
            "--noconfirm".to_string(),
            "--".to_string(),
            p.to_string(),
        ],
        ("pacman-sync-upgrade", None) => vec!["-Syu".to_string(), "--noconfirm".to_string()],
        _ => Vec::new(),
    }
}

pub fn parse_pacman_progress_line(line: &str) -> Option<ProgressUpdate> {
    parse_pacman_progress_line_for_op(line, false)
}

pub fn parse_pacman_progress_line_for_op(line: &str, is_remove: bool) -> Option<ProgressUpdate> {
    let trimmed = line.trim();
    let lower = trimmed.to_ascii_lowercase();
    if lower.contains("retrieving packages") || lower.contains("downloading") {
        Some(ProgressUpdate {
            phase: ProgressPhase::Downloading,
            percent: None,
            message: trimmed.to_string(),
            can_cancel: true,
        })
    } else if lower.contains("removing ")
        || (is_remove && lower.contains("processing package changes"))
    {
        Some(ProgressUpdate {
            phase: ProgressPhase::Removing,
            percent: None,
            message: trimmed.to_string(),
            can_cancel: false,
        })
    } else if lower.contains("processing package changes") || lower.contains("installing ") {
        Some(ProgressUpdate {
            phase: ProgressPhase::Installing,
            percent: None,
            message: trimmed.to_string(),
            can_cancel: false,
        })
    } else if lower.contains("upgrading ") || lower.contains("synchronizing package databases") {
        Some(ProgressUpdate {
            phase: ProgressPhase::Updating,
            percent: None,
            message: trimmed.to_string(),
            can_cancel: lower.contains("synchronizing package databases"),
        })
    } else {
        None
    }
}

#[derive(Default, Clone)]
struct RawPacmanDesc {
    name: String,
    version: String,
    desc: String,
    url: Option<String>,
    license: Option<String>,
    csize: Option<u64>,
    isize: Option<u64>,
    depends: Vec<String>,
}

fn parse_pacman_desc(raw: &str) -> RawPacmanDesc {
    let mut out = RawPacmanDesc::default();
    let mut section = "";

    for line in raw.lines() {
        let trimmed = line.trim();
        if trimmed.is_empty() {
            section = "";
            continue;
        }
        if trimmed.starts_with('%') && trimmed.ends_with('%') && trimmed.len() > 2 {
            section = trimmed;
            continue;
        }
        match section {
            "%NAME%" if out.name.is_empty() => out.name = trimmed.to_string(),
            "%VERSION%" if out.version.is_empty() => out.version = trimmed.to_string(),
            "%DESC%" if out.desc.is_empty() => out.desc = trimmed.to_string(),
            "%URL%" if out.url.is_none() => out.url = Some(trimmed.to_string()),
            "%LICENSE%" => {
                if let Some(existing) = &mut out.license {
                    existing.push_str(" AND ");
                    existing.push_str(trimmed);
                } else {
                    out.license = Some(trimmed.to_string());
                }
            }
            "%CSIZE%" => out.csize = trimmed.parse::<u64>().ok(),
            "%ISIZE%" | "%SIZE%" if out.isize.is_none() => out.isize = trimmed.parse::<u64>().ok(),
            "%DEPENDS%" => {
                let bare = trimmed
                    .split(['>', '<', '='])
                    .next()
                    .unwrap_or(trimmed)
                    .trim();
                if !bare.is_empty() {
                    out.depends.push(bare.to_string());
                }
            }
            _ => {}
        }
    }
    out
}

fn classify_pacman_kind(pkg: &str, has_desktop: bool) -> PackageKind {
    if has_desktop {
        PackageKind::DesktopApp
    } else if pkg.starts_with("ttf-") || pkg.starts_with("otf-") || pkg.starts_with("noto-fonts") {
        PackageKind::Font
    } else if pkg.ends_with("-headers") || pkg.ends_with("-docs") {
        PackageKind::Development
    } else if pkg.starts_with("xf86-video-")
        || pkg.starts_with("vulkan-")
        || pkg.starts_with("nvidia")
    {
        PackageKind::Driver
    } else if pkg.starts_with("lib") && !pkg.starts_with("libreoffice") {
        PackageKind::Library
    } else {
        PackageKind::CliTool
    }
}

pub struct PacmanBackend {
    sysroot: PathBuf,
    cache_store: VersionedCacheStore,
    runner: Arc<dyn CommandRunner>,
    helper_path: PathBuf,
}

impl PacmanBackend {
    pub fn new_host(cache_dir: PathBuf) -> Self {
        Self::with_sysroot(PathBuf::from("/"), cache_dir, Arc::new(SystemCommandRunner))
    }

    pub fn with_sysroot(
        sysroot: PathBuf,
        cache_dir: PathBuf,
        runner: Arc<dyn CommandRunner>,
    ) -> Self {
        Self {
            sysroot,
            cache_store: VersionedCacheStore::new(cache_dir),
            runner,
            helper_path: PathBuf::from(DEFAULT_HELPER_PATH),
        }
    }

    fn compute_fingerprint(&self) -> String {
        let mut parts = Vec::new();
        let local_dir = self.sysroot.join("var/lib/pacman/local");
        if let Some(fp) = file_mtime_size_fingerprint(&local_dir) {
            parts.push(format!("local:{fp}"));
        }
        let sync_dir = self.sysroot.join("var/lib/pacman/sync");
        if let Ok(rd) = fs::read_dir(&sync_dir) {
            let mut dbs: Vec<PathBuf> = rd.flatten().map(|e| e.path()).collect();
            dbs.sort();
            for p in dbs {
                if p.extension().and_then(|s| s.to_str()) == Some("db") {
                    if let Some(fp) = file_mtime_size_fingerprint(&p) {
                        let name = p.file_name().and_then(|s| s.to_str()).unwrap_or("");
                        parts.push(format!("{name}:{fp}"));
                    }
                }
            }
        }
        parts.join("|")
    }
}

impl PackageBackend for PacmanBackend {
    fn kind(&self) -> BackendKind {
        BackendKind::Pacman
    }

    fn is_available(&self) -> bool {
        self.sysroot.join("etc/arch-release").is_file()
            && self.sysroot.join("usr/bin/pacman").is_file()
    }

    fn status_summary(&self) -> BackendStatus {
        let avail = self.is_available();
        let configured_sources = if avail {
            self.load_index()
                .map(|i| i.configured_sources)
                .unwrap_or_default()
        } else {
            Vec::new()
        };
        BackendStatus {
            backend: BackendKind::Pacman,
            available: avail,
            configured_sources,
            requires_setup_note: if avail {
                None
            } else {
                Some("Pacman is only active on Arch Linux hosts.".to_string())
            },
        }
    }

    fn load_index(&self) -> Result<BackendIndex, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Pacman is not available on this host".to_string(),
            ));
        }

        let fp = self.compute_fingerprint();
        if !fp.is_empty() {
            if let Some(cached) = self.cache_store.read_entry_if_fresh::<BackendIndex>(
                PACMAN_CACHE_FILENAME,
                &fp,
                3600,
            ) {
                return Ok(cached);
            }
        }

        let desktop_hints = scan_desktop_entries(&self.sysroot.join("usr/share/applications"));

        let mut installed_map: HashMap<String, (RawPacmanDesc, bool)> = HashMap::new();
        let local_dir = self.sysroot.join("var/lib/pacman/local");
        if local_dir.is_dir() {
            let rd = fs::read_dir(&local_dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
            for entry in rd.flatten() {
                let dir = entry.path();
                if !dir.is_dir() {
                    continue;
                }
                let desc_path = dir.join("desc");
                let Ok(raw_desc) = fs::read_to_string(&desc_path) else {
                    continue;
                };
                let parsed = parse_pacman_desc(&raw_desc);
                if parsed.name.is_empty() {
                    continue;
                }
                let has_desktop_file = fs::read_to_string(dir.join("files"))
                    .map(|f| {
                        f.lines().any(|l| {
                            l.starts_with("usr/share/applications/") && l.ends_with(".desktop")
                        })
                    })
                    .unwrap_or(false);
                installed_map.insert(parsed.name.clone(), (parsed, has_desktop_file));
            }
        }

        let mut records_by_id: HashMap<String, PackageRecord> = HashMap::new();
        let mut repos_set: HashSet<String> = HashSet::new();
        let sync_dir = self.sysroot.join("var/lib/pacman/sync");
        if sync_dir.is_dir() {
            let rd = fs::read_dir(&sync_dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
            let mut db_paths: Vec<PathBuf> = rd.flatten().map(|e| e.path()).collect();
            db_paths.sort();

            for db_path in db_paths {
                if db_path.extension().and_then(|e| e.to_str()) != Some("db") {
                    continue;
                }
                let repo_name = db_path
                    .file_stem()
                    .and_then(|s| s.to_str())
                    .unwrap_or("arch")
                    .to_string();
                repos_set.insert(repo_name.clone());

                let Ok(file) = File::open(&db_path) else {
                    continue;
                };
                let gz = GzDecoder::new(file);
                let mut archive = tar::Archive::new(gz);
                let Ok(entries) = archive.entries() else {
                    continue;
                };

                for entry_res in entries {
                    let Ok(mut entry) = entry_res else {
                        break;
                    };
                    let is_desc = entry
                        .path()
                        .ok()
                        .and_then(|p| p.file_name().map(|n| n == "desc"))
                        .unwrap_or(false);
                    if !is_desc {
                        continue;
                    }
                    let mut raw = String::new();
                    if entry.read_to_string(&mut raw).is_err() {
                        continue;
                    }
                    let st = parse_pacman_desc(&raw);
                    if validate_package_id(IdDomain::Pacman, &st.name).is_err() {
                        continue;
                    }
                    if records_by_id.contains_key(&st.name) {
                        continue;
                    }

                    let inst_entry = installed_map.get(&st.name);
                    let hint = desktop_hints.get(&st.name);
                    let has_desktop =
                        hint.is_some() || inst_entry.map(|(_, d)| *d).unwrap_or(false);
                    let kind = classify_pacman_kind(&st.name, has_desktop);

                    let install_state = if let Some((inst, _)) = inst_entry {
                        if alpm_vercmp(&st.version, &inst.version) == Ordering::Greater {
                            InstallState::UpdateAvailable {
                                installed: inst.version.clone(),
                                available: st.version.clone(),
                            }
                        } else {
                            InstallState::Installed {
                                version: inst.version.clone(),
                            }
                        }
                    } else {
                        InstallState::NotInstalled
                    };

                    records_by_id.insert(
                        st.name.clone(),
                        PackageRecord {
                            backend: BackendKind::Pacman,
                            package_id: st.name.clone(),
                            app_id: None,
                            display_name: hint.map(|h| h.name.clone()).unwrap_or(st.name),
                            summary: st.desc.clone(),
                            description: st.desc,
                            version: st.version,
                            repository: repo_name.clone(),
                            license: st.license,
                            homepage: st.url,
                            developer: None,
                            categories: hint.map(|h| h.categories.clone()).unwrap_or_default(),
                            icon_name: hint.and_then(|h| h.icon.clone()),
                            icon_path: None,
                            screenshots: Vec::new(),
                            download_size_bytes: st.csize,
                            installed_size_bytes: st.isize,
                            dependencies: st.depends,
                            kind,
                            origin_note: OriginNote::None,
                            install_state,
                            user_scope: false,
                        },
                    );
                }
            }
        }

        for (pkg_name, (st, has_desktop_file)) in installed_map {
            if records_by_id.contains_key(&pkg_name)
                || validate_package_id(IdDomain::Pacman, &pkg_name).is_err()
            {
                continue;
            }
            let hint = desktop_hints.get(&pkg_name);
            let kind = classify_pacman_kind(&pkg_name, has_desktop_file || hint.is_some());
            records_by_id.insert(
                pkg_name.clone(),
                PackageRecord {
                    backend: BackendKind::Pacman,
                    package_id: pkg_name.clone(),
                    app_id: None,
                    display_name: hint.map(|h| h.name.clone()).unwrap_or(pkg_name),
                    summary: st.desc.clone(),
                    description: st.desc,
                    version: st.version.clone(),
                    repository: "local".to_string(),
                    license: st.license,
                    homepage: st.url,
                    developer: None,
                    categories: hint.map(|h| h.categories.clone()).unwrap_or_default(),
                    icon_name: hint.and_then(|h| h.icon.clone()),
                    icon_path: None,
                    screenshots: Vec::new(),
                    download_size_bytes: st.csize,
                    installed_size_bytes: st.isize,
                    dependencies: st.depends,
                    kind,
                    origin_note: OriginNote::None,
                    install_state: InstallState::Installed {
                        version: st.version,
                    },
                    user_scope: false,
                },
            );
        }

        let mut packages: Vec<PackageRecord> = records_by_id.into_values().collect();
        packages.sort_by(|a, b| a.package_id.cmp(&b.package_id));
        let mut configured_sources: Vec<String> = repos_set.into_iter().collect();
        configured_sources.sort();

        let index = BackendIndex {
            backend: Some(BackendKind::Pacman),
            packages,
            configured_sources,
        };
        if !fp.is_empty() {
            let _ = self
                .cache_store
                .write_entry(PACMAN_CACHE_FILENAME, &fp, &index);
        }
        Ok(index)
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
                    backend: BackendKind::Pacman,
                    package_id: p.package_id,
                    display_name: p.display_name,
                    installed_version: installed,
                    available_version: available,
                    repository: p.repository,
                    user_scope: false,
                });
            }
        }
        Ok(out)
    }

    fn get_details(&self, package_id: &str) -> Result<Option<PackageDetails>, AppCenterError> {
        validate_package_id(IdDomain::Pacman, package_id)?;
        let idx = self.load_index()?;
        let Some(rec) = idx
            .packages
            .iter()
            .find(|p| p.package_id == package_id)
            .cloned()
        else {
            return Ok(None);
        };
        let rev_deps: Vec<String> = idx
            .packages
            .iter()
            .filter(|p| {
                p.install_state.is_installed()
                    && p.package_id != package_id
                    && p.dependencies.iter().any(|d| d == package_id)
            })
            .map(|p| p.package_id.clone())
            .collect();
        Ok(Some(PackageDetails {
            record: rec,
            reverse_dependencies: rev_deps,
            runtime: None,
        }))
    }

    fn execute_mutation(
        &self,
        op: BackendMutation,
        cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<MutationOutcome, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Pacman is not available on this host".to_string(),
            ));
        }

        let is_remove = matches!(op, BackendMutation::Remove { .. });
        let sub = match op {
            BackendMutation::Install { package_id, .. } => {
                validate_package_id(IdDomain::Pacman, &package_id)?;
                HelperSubcommand::PacmanInstall(package_id)
            }
            BackendMutation::Remove { package_id, .. } => {
                validate_package_id(IdDomain::Pacman, &package_id)?;
                HelperSubcommand::PacmanRemove(package_id)
            }
            BackendMutation::UpdateOne { .. } | BackendMutation::UpdateAll { .. } => {
                HelperSubcommand::PacmanSyncUpgrade
            }
            BackendMutation::RefreshMetadata => {
                return Err(AppCenterError::BackendUnavailable(
                    "Standalone Pacman sync (-Sy) is disabled to prevent partial upgrades; use Update All (-Syu)."
                        .to_string(),
                ));
            }
            BackendMutation::InstallLocalDeb { .. }
            | BackendMutation::ConfigureFlathub { .. }
            | BackendMutation::ConfigureMutaraAptRepo => {
                return Err(AppCenterError::BackendUnavailable(
                    "External repository or .deb operation does not apply to Pacman".to_string(),
                ));
            }
        };

        progress(ProgressUpdate {
            phase: ProgressPhase::WaitingForAuthorization,
            percent: None,
            message: "Waiting for PolicyKit authorization...".to_string(),
            can_cancel: true,
        });

        let full_argv = build_pkexec_helper_argv(&self.helper_path, &sub);
        let program = full_argv
            .first()
            .and_then(|s| s.to_str())
            .unwrap_or("pkexec");
        let args = &full_argv[1..];

        let mut logs = Vec::new();
        let cancel_gate = cancel.clone();
        let out = self
            .runner
            .run_streaming(program, args, cancel, &mut |line| {
                if let Ok(evt) = serde_json::from_str::<HelperJsonEvent>(line) {
                    match evt {
                        HelperJsonEvent::Phase {
                            phase,
                            percent,
                            can_cancel,
                            detail,
                        } => {
                            if !can_cancel {
                                cancel_gate.disallow_cancel();
                            }
                            logs.push(detail.clone());
                            progress(ProgressUpdate {
                                phase,
                                percent,
                                message: detail,
                                can_cancel,
                            });
                        }
                        HelperJsonEvent::Log { line: l } => logs.push(l),
                        HelperJsonEvent::Error { message } => {
                            logs.push(format!("Error: {message}"))
                        }
                    }
                } else if let Some(upd) = parse_pacman_progress_line_for_op(line, is_remove) {
                    if !upd.can_cancel {
                        cancel_gate.disallow_cancel();
                    }
                    logs.push(upd.message.clone());
                    progress(upd);
                } else {
                    logs.push(line.to_string());
                }
            })?;

        let _ = self.cache_store.remove_entry(PACMAN_CACHE_FILENAME);
        classify_helper_exit("Pacman", out, logs)
    }
}
