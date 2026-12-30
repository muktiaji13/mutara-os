// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::cache::{file_mtime_size_fingerprint, VersionedCacheStore};
use crate::config::fs_safe::check_not_symlink;
use crate::error::AppCenterError;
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
use crate::security::validation::{validate_local_deb_path, validate_package_id, IdDomain};
use flate2::read::GzDecoder;
use std::cmp::Ordering;
use std::collections::{HashMap, HashSet};
use std::fs::{self, File};
use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Arc;

const APT_CACHE_FILENAME: &str = "apt_index_v1.json";
pub const MUTARA_APT_SOURCE_NAME: &str = "mutara-apt-repo";

#[derive(Debug, Clone, Default)]
pub struct DesktopEntryHint {
    pub name: String,
    pub icon: Option<String>,
    pub categories: Vec<String>,
}

pub fn scan_desktop_entries(apps_dir: &Path) -> HashMap<String, DesktopEntryHint> {
    let mut map = HashMap::new();
    let Ok(rd) = fs::read_dir(apps_dir) else {
        return map;
    };
    for entry in rd.flatten() {
        let path = entry.path();
        if path.extension().and_then(|e| e.to_str()) != Some("desktop") {
            continue;
        }
        let Ok(content) = fs::read_to_string(&path) else {
            continue;
        };
        let mut in_desktop = false;
        let mut no_display = false;
        let mut name = String::new();
        let mut exec_bin = String::new();
        let mut icon = None;
        let mut categories = Vec::new();

        for line in content.lines() {
            let trimmed = line.trim();
            if trimmed.starts_with('[') {
                in_desktop = trimmed == "[Desktop Entry]";
                continue;
            }
            if !in_desktop {
                continue;
            }
            if let Some((k, v)) = trimmed.split_once('=') {
                match k.trim() {
                    "NoDisplay" | "Hidden" if v.trim().eq_ignore_ascii_case("true") => {
                        no_display = true;
                    }
                    "Name" if name.is_empty() => name = v.trim().to_string(),
                    "Icon" => icon = Some(v.trim().to_string()),
                    "Exec" => {
                        let parts: Vec<&str> = v.split_whitespace().collect();
                        let bin_tok = if parts.first().copied() == Some("env") {
                            parts
                                .iter()
                                .skip(1)
                                .find(|t| !t.contains('='))
                                .copied()
                                .unwrap_or("")
                        } else {
                            parts.first().copied().unwrap_or("")
                        };
                        let cleaned = bin_tok.trim_matches('"');
                        exec_bin = Path::new(cleaned)
                            .file_name()
                            .and_then(|s| s.to_str())
                            .unwrap_or("")
                            .to_ascii_lowercase();
                    }
                    "Categories" => {
                        categories = v
                            .split(';')
                            .filter(|s| !s.trim().is_empty())
                            .map(|s| s.trim().to_string())
                            .collect();
                    }
                    _ => {}
                }
            }
        }
        if no_display || name.is_empty() {
            continue;
        }
        let hint = DesktopEntryHint {
            name,
            icon,
            categories,
        };
        if let Some(stem) = path.file_stem().and_then(|s| s.to_str()) {
            map.insert(stem.to_ascii_lowercase(), hint.clone());
            if let Some(last_dot) = stem.rsplit('.').next() {
                map.entry(last_dot.to_ascii_lowercase())
                    .or_insert_with(|| hint.clone());
            }
        }
        if !exec_bin.is_empty() {
            map.entry(exec_bin).or_insert(hint);
        }
    }
    map
}

fn deb_char_order(c: Option<u8>) -> i32 {
    match c {
        Some(b'~') => -1,
        None => 0,
        Some(b) if b.is_ascii_alphabetic() => i32::from(b),
        Some(b) => i32::from(b) + 256,
    }
}

fn compare_deb_part(a: &str, b: &str) -> Ordering {
    let ab = a.as_bytes();
    let bb = b.as_bytes();
    let mut ia = 0usize;
    let mut ib = 0usize;

    while ia < ab.len() || ib < bb.len() {
        while (ia < ab.len() && !ab[ia].is_ascii_digit())
            || (ib < bb.len() && !bb[ib].is_ascii_digit())
        {
            let ca = if ia < ab.len() && !ab[ia].is_ascii_digit() {
                let c = ab[ia];
                ia += 1;
                Some(c)
            } else {
                None
            };
            let cb = if ib < bb.len() && !bb[ib].is_ascii_digit() {
                let c = bb[ib];
                ib += 1;
                Some(c)
            } else {
                None
            };
            let ord = deb_char_order(ca).cmp(&deb_char_order(cb));
            if ord != Ordering::Equal {
                return ord;
            }
        }

        while ia < ab.len() && ab[ia] == b'0' {
            ia += 1;
        }
        while ib < bb.len() && bb[ib] == b'0' {
            ib += 1;
        }

        let start_a = ia;
        while ia < ab.len() && ab[ia].is_ascii_digit() {
            ia += 1;
        }
        let start_b = ib;
        while ib < bb.len() && bb[ib].is_ascii_digit() {
            ib += 1;
        }

        let digits_a = &ab[start_a..ia];
        let digits_b = &bb[start_b..ib];
        let len_ord = digits_a.len().cmp(&digits_b.len());
        if len_ord != Ordering::Equal {
            return len_ord;
        }
        let lex_ord = digits_a.cmp(digits_b);
        if lex_ord != Ordering::Equal {
            return lex_ord;
        }
    }
    Ordering::Equal
}

fn split_deb_version(v: &str) -> (u64, &str, &str) {
    let (epoch, rest) = if let Some((ep, r)) = v.split_once(':') {
        (ep.parse::<u64>().unwrap_or(0), r)
    } else {
        (0, v)
    };
    if let Some((up, rev)) = rest.rsplit_once('-') {
        (epoch, up, rev)
    } else {
        (epoch, rest, "0")
    }
}

pub fn deb_vercmp(a: &str, b: &str) -> Ordering {
    let (ea, ua, ra) = split_deb_version(a.trim());
    let (eb, ub, rb) = split_deb_version(b.trim());
    ea.cmp(&eb)
        .then_with(|| compare_deb_part(ua, ub))
        .then_with(|| compare_deb_part(ra, rb))
}

pub fn parse_apt_status_fd_line(line: &str) -> Option<ProgressUpdate> {
    let trimmed = line.trim();
    let mut parts = trimmed.splitn(4, ':');
    let tag = parts.next()?;
    let _pkg_or_id = parts.next()?;
    let pct_raw = parts.next()?;
    let msg = parts.next().unwrap_or("").trim().to_string();
    let pct = pct_raw.trim().parse::<f32>().ok()?.clamp(0.0, 100.0);

    match tag {
        "dlstatus" => Some(ProgressUpdate {
            phase: ProgressPhase::Downloading,
            percent: Some(pct),
            message: msg,
            can_cancel: true,
        }),
        "pmstatus" => {
            let lower = msg.to_ascii_lowercase();
            let phase = if lower.contains("remov") {
                ProgressPhase::Removing
            } else {
                ProgressPhase::Installing
            };
            Some(ProgressUpdate {
                phase,
                percent: Some(pct),
                message: msg,
                can_cancel: false,
            })
        }
        _ => None,
    }
}

#[derive(Default)]
struct RawDebStanza {
    package: String,
    version: String,
    status: String,
    section: String,
    installed_size_kb: Option<u64>,
    size_bytes: Option<u64>,
    homepage: Option<String>,
    depends: String,
    pre_depends: String,
    summary: String,
    description: String,
}

fn parse_deb_stanzas<R: BufRead>(
    mut reader: R,
    mut on_stanza: impl FnMut(RawDebStanza),
) -> Result<(), AppCenterError> {
    let mut cur = RawDebStanza::default();
    let mut in_desc = false;
    let mut has_any = false;
    let mut raw_buf = Vec::with_capacity(512);

    loop {
        raw_buf.clear();
        let Ok(n) = reader.read_until(b'\n', &mut raw_buf) else {
            break;
        };
        if n == 0 {
            break;
        }
        while matches!(raw_buf.last(), Some(b'\n' | b'\r')) {
            raw_buf.pop();
        }
        let line_cow = String::from_utf8_lossy(&raw_buf);
        let line = line_cow.as_ref();

        if line.trim().is_empty() {
            if has_any && !cur.package.is_empty() {
                on_stanza(std::mem::take(&mut cur));
            } else {
                cur = RawDebStanza::default();
            }
            in_desc = false;
            has_any = false;
            continue;
        }
        if let Some(cont) = line.strip_prefix(' ').or_else(|| line.strip_prefix('\t')) {
            if in_desc {
                let clean = cont.trim();
                if clean == "." {
                    cur.description.push('\n');
                } else {
                    if !cur.description.is_empty() && !cur.description.ends_with('\n') {
                        cur.description.push(' ');
                    }
                    cur.description.push_str(clean);
                }
            }
            continue;
        }
        in_desc = false;
        if let Some((key, val)) = line.split_once(':') {
            let v = val.trim();
            has_any = true;
            match key.trim() {
                "Package" => cur.package = v.to_string(),
                "Version" => cur.version = v.to_string(),
                "Status" => cur.status = v.to_string(),
                "Section" => cur.section = v.to_string(),
                "Installed-Size" => cur.installed_size_kb = v.parse::<u64>().ok(),
                "Size" => cur.size_bytes = v.parse::<u64>().ok(),
                "Homepage" if !v.is_empty() => cur.homepage = Some(v.to_string()),
                "Depends" => cur.depends = v.to_string(),
                "Pre-Depends" => cur.pre_depends = v.to_string(),
                "Description" => {
                    cur.summary = v.to_string();
                    in_desc = true;
                }
                _ => {}
            }
        }
    }
    if has_any && !cur.package.is_empty() {
        on_stanza(cur);
    }
    Ok(())
}

fn parse_dep_names(raw: &str) -> Vec<String> {
    let mut out = Vec::new();
    for group in raw.split(',') {
        let first_alt = group.split('|').next().unwrap_or("").trim();
        let name = first_alt.split_whitespace().next().unwrap_or("").trim();
        let bare = name.split(':').next().unwrap_or("").trim();
        if !bare.is_empty() && !out.iter().any(|x| x == bare) {
            out.push(bare.to_string());
        }
    }
    out
}

fn detect_ubuntu_snap_transition(st: &RawDebStanza, deps: &[String]) -> OriginNote {
    let requires_snapd = deps.iter().any(|d| d == "snapd");
    let summary_lower = st.summary.to_ascii_lowercase();
    let desc_lower = st.description.to_ascii_lowercase();
    let mentions_transitional_snap = (summary_lower.contains("transitional")
        || desc_lower.contains("transitional"))
        && (summary_lower.contains("snap") || desc_lower.contains("snap"));
    if requires_snapd || mentions_transitional_snap {
        OriginNote::UbuntuSnapTransition
    } else {
        OriginNote::None
    }
}

fn classify_apt_kind(pkg: &str, section: &str, has_desktop: bool) -> PackageKind {
    if has_desktop {
        return PackageKind::DesktopApp;
    }
    let sec = section.rsplit('/').next().unwrap_or(section);
    if sec == "fonts" || pkg.starts_with("fonts-") {
        PackageKind::Font
    } else if sec == "libdevel" || pkg.ends_with("-dev") {
        PackageKind::Development
    } else if sec == "libs"
        || sec == "oldlibs"
        || (pkg.starts_with("lib") && !pkg.contains("libreoffice"))
    {
        PackageKind::Library
    } else if sec == "kernel" || pkg.ends_with("-dkms") || pkg.contains("-driver") {
        PackageKind::Driver
    } else if matches!(
        sec,
        "gnome" | "kde" | "xfce" | "x11" | "games" | "graphics" | "video" | "sound"
    ) {
        PackageKind::DesktopApp
    } else if matches!(
        sec,
        "utils" | "admin" | "net" | "editors" | "shells" | "vcs"
    ) {
        PackageKind::CliTool
    } else {
        PackageKind::SystemPackage
    }
}

fn is_apt_packages_list(filename: &str) -> bool {
    filename.ends_with("_Packages")
        || filename.ends_with("_Packages.gz")
        || filename.ends_with("_Packages.lz4")
        || filename.ends_with("_Packages.zst")
        || filename.ends_with("_Packages.xz")
        || filename.ends_with("_Packages.bz2")
}

fn is_apt_helper_compressed_list(filename: &str) -> bool {
    filename.ends_with("_Packages.lz4")
        || filename.ends_with("_Packages.zst")
        || filename.ends_with("_Packages.xz")
        || filename.ends_with("_Packages.bz2")
}

pub fn derive_apt_repo_label(filename: &str) -> String {
    if filename.contains("apt.mutaras.my.id") || filename.contains("mutara-apt-repo") {
        return MUTARA_APT_SOURCE_NAME.to_string();
    }
    let stem = filename
        .trim_end_matches(".gz")
        .trim_end_matches(".lz4")
        .trim_end_matches(".zst")
        .trim_end_matches(".xz")
        .trim_end_matches(".bz2")
        .trim_end_matches("_Packages");
    let parts: Vec<&str> = stem.split('_').collect();
    if let Some(dists_pos) = parts.iter().position(|p| *p == "dists") {
        let tail: Vec<&str> = parts
            .iter()
            .skip(dists_pos + 1)
            .copied()
            .filter(|p| !p.starts_with("binary-"))
            .collect();
        if !tail.is_empty() {
            return tail.join("-");
        }
    }
    "apt".to_string()
}

pub struct AptBackend {
    sysroot: PathBuf,
    cache_store: VersionedCacheStore,
    runner: Arc<dyn CommandRunner>,
    helper_path: PathBuf,
}

impl AptBackend {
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
        let dpkg_status = self.sysroot.join("var/lib/dpkg/status");
        if let Some(fp) = file_mtime_size_fingerprint(&dpkg_status) {
            parts.push(format!("dpkg:{fp}"));
        }
        let lists_dir = self.sysroot.join("var/lib/apt/lists");
        if let Ok(rd) = fs::read_dir(&lists_dir) {
            let mut names: Vec<PathBuf> = rd.flatten().map(|e| e.path()).collect();
            names.sort();
            for p in names {
                let fname = p.file_name().and_then(|s| s.to_str()).unwrap_or("");
                if is_apt_packages_list(fname) {
                    if let Some(fp) = file_mtime_size_fingerprint(&p) {
                        parts.push(format!("{fname}:{fp}"));
                    }
                }
            }
        }
        parts.join("|")
    }
}

impl PackageBackend for AptBackend {
    fn kind(&self) -> BackendKind {
        BackendKind::Apt
    }

    fn is_available(&self) -> bool {
        self.sysroot.join("etc/debian_version").is_file()
            && self.sysroot.join("usr/bin/apt-get").is_file()
            && self.sysroot.join("usr/bin/dpkg-query").is_file()
    }

    fn status_summary(&self) -> BackendStatus {
        let avail = self.is_available();
        let mut sources_set: HashSet<String> = HashSet::new();
        if avail {
            let lists_dir = self.sysroot.join("var/lib/apt/lists");
            if lists_dir.is_dir() {
                if let Ok(rd) = fs::read_dir(&lists_dir) {
                    for entry in rd.flatten() {
                        let path = entry.path();
                        let fname = path.file_name().and_then(|s| s.to_str()).unwrap_or("");
                        if is_apt_packages_list(fname) && check_not_symlink(&path).unwrap_or(false)
                        {
                            sources_set.insert(derive_apt_repo_label(fname));
                        }
                    }
                }
            }
        }
        let mut configured_sources: Vec<String> = sources_set.into_iter().collect();
        configured_sources.sort();
        if avail
            && !configured_sources
                .iter()
                .any(|s| s == MUTARA_APT_SOURCE_NAME)
        {
            let list_file = self.sysroot.join("etc/apt/sources.list.d/mutara.list");
            let has_valid_entry = fs::read_to_string(&list_file).ok().is_some_and(|raw| {
                raw.lines().any(|ln| {
                    let t = ln.trim();
                    !t.starts_with('#')
                        && t.starts_with("deb ")
                        && (t.contains("apt.mutaras.my.id") || t.contains("mutara-apt-repo"))
                })
            });
            if has_valid_entry {
                configured_sources.push(MUTARA_APT_SOURCE_NAME.to_string());
            }
        }
        BackendStatus {
            backend: BackendKind::Apt,
            available: avail,
            configured_sources,
            requires_setup_note: if avail {
                None
            } else {
                Some("APT is only active on Debian/Ubuntu/MutaraOS hosts.".to_string())
            },
        }
    }

    fn load_index(&self) -> Result<BackendIndex, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "APT is not available on this host".to_string(),
            ));
        }

        let fp = self.compute_fingerprint();
        if !fp.is_empty() {
            if let Some(cached) =
                self.cache_store
                    .read_entry_if_fresh::<BackendIndex>(APT_CACHE_FILENAME, &fp, 3600)
            {
                return Ok(cached);
            }
        }

        let desktop_hints = scan_desktop_entries(&self.sysroot.join("usr/share/applications"));

        let mut installed_map: HashMap<String, RawDebStanza> = HashMap::new();
        let dpkg_path = self.sysroot.join("var/lib/dpkg/status");
        if dpkg_path.is_file() {
            let file = File::open(&dpkg_path).map_err(|e| AppCenterError::Io(e.to_string()))?;
            parse_deb_stanzas(BufReader::new(file), |st| {
                if st.status.split_whitespace().last() == Some("installed") {
                    installed_map.insert(st.package.clone(), st);
                }
            })?;
        }

        let mut records_by_id: HashMap<String, PackageRecord> = HashMap::new();
        let mut sources_set: HashSet<String> = HashSet::new();
        let lists_dir = self.sysroot.join("var/lib/apt/lists");
        if lists_dir.is_dir() {
            let rd = fs::read_dir(&lists_dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
            let mut list_paths: Vec<PathBuf> = rd.flatten().map(|e| e.path()).collect();
            list_paths.sort();

            for path in list_paths {
                let fname = path.file_name().and_then(|s| s.to_str()).unwrap_or("");
                if !is_apt_packages_list(fname) || !check_not_symlink(&path).unwrap_or(false) {
                    continue;
                }
                let is_gz = fname.ends_with("_Packages.gz");
                let is_helper_comp = is_apt_helper_compressed_list(fname);
                let repo_label = derive_apt_repo_label(fname);
                sources_set.insert(repo_label.clone());

                let mut process_stanza = |st: RawDebStanza| {
                    if validate_package_id(IdDomain::Apt, &st.package).is_err() {
                        return;
                    }
                    if let Some(existing) = records_by_id.get(&st.package) {
                        if deb_vercmp(&st.version, &existing.version) != Ordering::Greater {
                            return;
                        }
                    }

                    let mut deps = parse_dep_names(&st.pre_depends);
                    for d in parse_dep_names(&st.depends) {
                        if !deps.contains(&d) {
                            deps.push(d);
                        }
                    }
                    let origin_note = detect_ubuntu_snap_transition(&st, &deps);
                    let hint = desktop_hints.get(&st.package);
                    let kind = classify_apt_kind(&st.package, &st.section, hint.is_some());

                    let install_state = if let Some(inst) = installed_map.get(&st.package) {
                        if deb_vercmp(&st.version, &inst.version) == Ordering::Greater {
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

                    let display_name = hint
                        .map(|h| h.name.clone())
                        .unwrap_or_else(|| st.package.clone());
                    let desc = if st.description.trim().is_empty() {
                        st.summary.clone()
                    } else {
                        st.description.clone()
                    };

                    records_by_id.insert(
                        st.package.clone(),
                        PackageRecord {
                            backend: BackendKind::Apt,
                            package_id: st.package,
                            app_id: None,
                            display_name,
                            summary: st.summary,
                            description: desc,
                            version: st.version,
                            repository: repo_label.clone(),
                            license: None,
                            homepage: st.homepage,
                            developer: None,
                            categories: hint.map(|h| h.categories.clone()).unwrap_or_default(),
                            icon_name: hint.and_then(|h| h.icon.clone()),
                            icon_path: None,
                            screenshots: Vec::new(),
                            download_size_bytes: st.size_bytes,
                            installed_size_bytes: st.installed_size_kb.map(|k| k * 1024),
                            dependencies: deps,
                            kind,
                            origin_note,
                            install_state,
                            user_scope: false,
                        },
                    );
                };

                if is_helper_comp {
                    let apt_helper = self.sysroot.join("usr/lib/apt/apt-helper");
                    if !apt_helper.is_file() {
                        continue;
                    }
                    let Ok(mut child) = Command::new(&apt_helper)
                        .arg("cat-file")
                        .arg(&path)
                        .stdin(Stdio::null())
                        .stdout(Stdio::piped())
                        .stderr(Stdio::null())
                        .spawn()
                    else {
                        continue;
                    };
                    if let Some(stdout) = child.stdout.take() {
                        let _ = parse_deb_stanzas(BufReader::new(stdout), &mut process_stanza);
                    }
                    let _ = child.wait();
                } else {
                    let file = File::open(&path).map_err(|e| AppCenterError::Io(e.to_string()))?;
                    if is_gz {
                        let gz = GzDecoder::new(file);
                        parse_deb_stanzas(BufReader::new(gz), &mut process_stanza)?;
                    } else {
                        parse_deb_stanzas(BufReader::new(file), &mut process_stanza)?;
                    }
                }
            }
        }

        for (pkg_name, st) in installed_map {
            if records_by_id.contains_key(&pkg_name)
                || validate_package_id(IdDomain::Apt, &pkg_name).is_err()
            {
                continue;
            }
            let mut deps = parse_dep_names(&st.pre_depends);
            for d in parse_dep_names(&st.depends) {
                if !deps.contains(&d) {
                    deps.push(d);
                }
            }
            let origin_note = detect_ubuntu_snap_transition(&st, &deps);
            let hint = desktop_hints.get(&pkg_name);
            let kind = classify_apt_kind(&pkg_name, &st.section, hint.is_some());
            records_by_id.insert(
                pkg_name.clone(),
                PackageRecord {
                    backend: BackendKind::Apt,
                    package_id: pkg_name.clone(),
                    app_id: None,
                    display_name: hint.map(|h| h.name.clone()).unwrap_or(pkg_name),
                    summary: st.summary.clone(),
                    description: if st.description.is_empty() {
                        st.summary
                    } else {
                        st.description
                    },
                    version: st.version.clone(),
                    repository: "installed-local".to_string(),
                    license: None,
                    homepage: st.homepage,
                    developer: None,
                    categories: hint.map(|h| h.categories.clone()).unwrap_or_default(),
                    icon_name: hint.and_then(|h| h.icon.clone()),
                    icon_path: None,
                    screenshots: Vec::new(),
                    download_size_bytes: None,
                    installed_size_bytes: st.installed_size_kb.map(|k| k * 1024),
                    dependencies: deps,
                    kind,
                    origin_note,
                    install_state: InstallState::Installed {
                        version: st.version,
                    },
                    user_scope: false,
                },
            );
        }

        let mut packages: Vec<PackageRecord> = records_by_id.into_values().collect();
        packages.sort_by(|a, b| a.package_id.cmp(&b.package_id));
        let mut configured_sources: Vec<String> = sources_set.into_iter().collect();
        configured_sources.sort();

        let index = BackendIndex {
            backend: Some(BackendKind::Apt),
            packages,
            configured_sources,
        };
        if !fp.is_empty() {
            let _ = self
                .cache_store
                .write_entry(APT_CACHE_FILENAME, &fp, &index);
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
                    backend: BackendKind::Apt,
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
        validate_package_id(IdDomain::Apt, package_id)?;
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
                "APT is not available on this host".to_string(),
            ));
        }

        let staged_cleanup: Option<PathBuf> = match &op {
            BackendMutation::InstallLocalDeb { deb_path } => {
                let p = PathBuf::from(deb_path);
                let stage_dir = self.cache_store.cache_dir().join("deb-stage");
                if p.starts_with(&stage_dir) {
                    Some(p)
                } else {
                    None
                }
            }
            _ => None,
        };

        let sub = match op {
            BackendMutation::RefreshMetadata => HelperSubcommand::AptRefresh,
            BackendMutation::Install { package_id, .. } => {
                validate_package_id(IdDomain::Apt, &package_id)?;
                HelperSubcommand::AptInstall(package_id)
            }
            BackendMutation::InstallLocalDeb { deb_path } => {
                let valid = validate_local_deb_path(&deb_path)?;
                HelperSubcommand::AptInstallLocalDeb(valid.to_string_lossy().into_owned())
            }
            BackendMutation::Remove { package_id, .. } => {
                validate_package_id(IdDomain::Apt, &package_id)?;
                HelperSubcommand::AptRemove(package_id)
            }
            BackendMutation::UpdateOne { package_id, .. } => {
                validate_package_id(IdDomain::Apt, &package_id)?;
                HelperSubcommand::AptUpgradeOne(package_id)
            }
            BackendMutation::UpdateAll { .. } => HelperSubcommand::AptUpgradeAll,
            BackendMutation::ConfigureMutaraAptRepo => HelperSubcommand::AptConfigureMutaraRepo,
            BackendMutation::ConfigureFlathub { .. } => {
                return Err(AppCenterError::BackendUnavailable(
                    "Flathub configuration does not apply to APT".to_string(),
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
                } else if let Some(upd) = parse_apt_status_fd_line(line) {
                    if !upd.can_cancel {
                        cancel_gate.disallow_cancel();
                    }
                    logs.push(upd.message.clone());
                    progress(upd);
                } else {
                    logs.push(line.to_string());
                }
            })?;

        if let Some(staged_file) = staged_cleanup {
            let _ = fs::remove_file(staged_file);
        }
        let _ = self.cache_store.remove_entry(APT_CACHE_FILENAME);
        classify_helper_exit("APT", out, logs)
    }
}
