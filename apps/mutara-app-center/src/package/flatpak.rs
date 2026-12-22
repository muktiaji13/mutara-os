// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::cache::{file_mtime_size_fingerprint, VersionedCacheStore};
use crate::error::AppCenterError;
use crate::package::backend::{
    classify_helper_exit, CommandRunner, PackageBackend, SystemCommandRunner,
};
use crate::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, CancelToken, InstallState,
    MutationOutcome, OriginNote, PackageDetails, PackageKind, PackageRecord, PackageUpdate,
    ProgressPhase, ProgressUpdate,
};
use crate::security::validation::{
    validate_flatpak_remote, validate_https_url, validate_package_id, IdDomain,
};
use flate2::read::GzDecoder;
use quick_xml::events::{BytesStart, Event};
use quick_xml::reader::Reader;
use serde::{Deserialize, Serialize};
use std::collections::{HashMap, HashSet};
use std::ffi::OsString;
use std::fs::{self, File};
use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

const FLATPAK_APPSTREAM_CACHE_FILE: &str = "flatpak_appstream_v1.json";
const FLATPAK_FULL_INDEX_CACHE_FILE: &str = "flatpak_index_v1.json";
const FLATHUB_REPO_URL: &str = "https://dl.flathub.org/repo/flathub.flatpakrepo";

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct FlatpakRemoteInfo {
    pub name: String,
    pub title: String,
    pub url: String,
    pub user_scope: bool,
}

fn attr_value(e: &BytesStart<'_>, key: &[u8]) -> Option<String> {
    for attr in e.attributes().flatten() {
        if attr.key.as_ref() == key {
            if let Ok(v) = String::from_utf8(attr.value.into_owned()) {
                return Some(v);
            }
        }
    }
    None
}

fn has_xml_lang(e: &BytesStart<'_>) -> bool {
    e.attributes()
        .flatten()
        .any(|a| a.key.as_ref() == b"xml:lang")
}

#[derive(Default)]
struct RawComponent {
    comp_type: String,
    id: String,
    name: String,
    summary: String,
    description_paras: Vec<String>,
    current_para: String,
    license: Option<String>,
    developer: Option<String>,
    homepage: Option<String>,
    categories: Vec<String>,
    screenshots: Vec<String>,
    version: String,
}

pub fn parse_appstream_xml_reader<R: BufRead>(
    reader: R,
    remote: &str,
    icons_root: Option<&Path>,
) -> Result<Vec<PackageRecord>, AppCenterError> {
    let mut xml = Reader::from_reader(reader);
    xml.config_mut().trim_text(true);

    let mut buf = Vec::with_capacity(4096);
    let mut out = Vec::new();
    let mut cur: Option<RawComponent> = None;
    let mut skip_lang_depth: usize = 0;
    let mut in_developer = false;
    let mut in_releases = false;
    let mut in_description = false;
    let mut in_desc_para = false;
    let mut active_tag = String::new();
    let mut active_url_is_homepage = false;

    loop {
        match xml.read_event_into(&mut buf) {
            Ok(Event::Start(ref e)) => {
                if skip_lang_depth > 0 {
                    skip_lang_depth += 1;
                    buf.clear();
                    continue;
                }
                let qn = e.name();
                let tag = qn.as_ref();

                if tag == b"component" {
                    let ctype = attr_value(e, b"type").unwrap_or_default();
                    cur = Some(RawComponent {
                        comp_type: ctype,
                        ..RawComponent::default()
                    });
                } else if cur.is_some() {
                    if has_xml_lang(e) {
                        skip_lang_depth = 1;
                        buf.clear();
                        continue;
                    }
                    match tag {
                        b"developer" => in_developer = true,
                        b"releases" => in_releases = true,
                        b"description" if !in_releases => in_description = true,
                        b"p" | b"li" if in_description && !in_releases => {
                            if let Some(c) = cur.as_mut() {
                                c.current_para.clear();
                            }
                            in_desc_para = true;
                        }
                        b"url" if !in_releases => {
                            active_url_is_homepage =
                                attr_value(e, b"type").as_deref() == Some("homepage");
                            active_tag = "url".to_string();
                        }
                        b"release" => {
                            if let Some(c) = cur.as_mut() {
                                if c.version.is_empty() {
                                    if let Some(v) = attr_value(e, b"version") {
                                        c.version = v;
                                    }
                                }
                            }
                        }
                        _ => {
                            if !in_desc_para && !in_releases {
                                if let Ok(s) = std::str::from_utf8(tag) {
                                    active_tag = s.to_string();
                                }
                            }
                        }
                    }
                }
            }
            Ok(Event::Empty(ref e)) => {
                if skip_lang_depth == 0 && e.name().as_ref() == b"release" {
                    if let Some(c) = cur.as_mut() {
                        if c.version.is_empty() {
                            if let Some(v) = attr_value(e, b"version") {
                                c.version = v;
                            }
                        }
                    }
                }
            }
            Ok(Event::Text(ref t)) => {
                if skip_lang_depth == 0 && !in_releases {
                    if let (Some(c), Ok(txt_cow)) = (cur.as_mut(), t.unescape()) {
                        let txt = txt_cow.trim();
                        if !txt.is_empty() {
                            if in_desc_para && in_description {
                                let starts_with_punct =
                                    txt.starts_with(['.', ',', ';', ':', '!', '?', ')', ']']);
                                let ends_with_open = c.current_para.ends_with(['(', '[']);
                                if !c.current_para.is_empty()
                                    && !starts_with_punct
                                    && !ends_with_open
                                {
                                    c.current_para.push(' ');
                                }
                                c.current_para.push_str(txt);
                            } else {
                                match active_tag.as_str() {
                                    "id" if c.id.is_empty() => c.id = txt.to_string(),
                                    "name" => {
                                        if in_developer {
                                            if c.developer.is_none() {
                                                c.developer = Some(txt.to_string());
                                            }
                                        } else if c.name.is_empty() {
                                            c.name = txt.to_string();
                                        }
                                    }
                                    "summary" if c.summary.is_empty() => {
                                        c.summary = txt.to_string()
                                    }
                                    "project_license" if c.license.is_none() => {
                                        c.license = Some(txt.to_string());
                                    }
                                    "category" if c.categories.len() < 8 => {
                                        c.categories.push(txt.to_string());
                                    }
                                    "url"
                                        if active_url_is_homepage
                                            && c.homepage.is_none()
                                            && validate_https_url(txt).is_ok() =>
                                    {
                                        c.homepage = Some(txt.to_string());
                                    }
                                    "image"
                                        if c.screenshots.len() < 4
                                            && validate_https_url(txt).is_ok()
                                            && !c.screenshots.iter().any(|u| u == txt) =>
                                    {
                                        c.screenshots.push(txt.to_string());
                                    }
                                    _ => {}
                                }
                            }
                        }
                    }
                }
            }
            Ok(Event::End(ref e)) => {
                if skip_lang_depth > 0 {
                    skip_lang_depth -= 1;
                    buf.clear();
                    continue;
                }
                let qn = e.name();
                let tag = qn.as_ref();
                match tag {
                    b"developer" => in_developer = false,
                    b"releases" => in_releases = false,
                    b"description" if !in_releases => {
                        in_description = false;
                        in_desc_para = false;
                    }
                    b"p" | b"li" if in_description && !in_releases => {
                        if let Some(c) = cur.as_mut() {
                            if !c.current_para.is_empty() && c.description_paras.len() < 6 {
                                c.description_paras
                                    .push(std::mem::take(&mut c.current_para));
                            } else {
                                c.current_para.clear();
                            }
                        }
                        in_desc_para = false;
                    }
                    b"url" if !in_releases => {
                        active_url_is_homepage = false;
                        active_tag.clear();
                    }
                    b"component" => {
                        if let Some(raw) = cur.take() {
                            if let Some(rec) = finalize_component(raw, remote, icons_root) {
                                out.push(rec);
                            }
                        }
                        in_developer = false;
                        in_releases = false;
                        in_description = false;
                        in_desc_para = false;
                        active_tag.clear();
                    }
                    _ => {
                        if !in_desc_para {
                            active_tag.clear();
                        }
                    }
                }
            }
            Ok(Event::Eof) => break,
            Err(e) => {
                return Err(AppCenterError::Io(format!(
                    "Malformed AppStream XML stream: {e}"
                )));
            }
            _ => {}
        }
        buf.clear();
    }

    Ok(out)
}

pub fn parse_appstream_xml_gzip<R: BufRead>(
    reader: R,
    remote: &str,
    icons_root: Option<&Path>,
) -> Result<Vec<PackageRecord>, AppCenterError> {
    let gz = GzDecoder::new(reader);
    parse_appstream_xml_reader(BufReader::new(gz), remote, icons_root)
}

fn finalize_component(
    raw: RawComponent,
    remote: &str,
    icons_root: Option<&Path>,
) -> Option<PackageRecord> {
    let normalized_id = raw
        .id
        .strip_suffix(".desktop")
        .unwrap_or(&raw.id)
        .trim()
        .to_string();
    if validate_package_id(IdDomain::FlatpakApp, &normalized_id).is_err() {
        return None;
    }

    let kind = match raw.comp_type.as_str() {
        "desktop-application" | "desktop" => PackageKind::DesktopApp,
        "console-application" => PackageKind::CliTool,
        "addon" => PackageKind::Plugin,
        "font" => PackageKind::Font,
        _ => PackageKind::Runtime,
    };

    let display_name = if raw.name.is_empty() {
        normalized_id.clone()
    } else {
        raw.name
    };
    let mut description = if raw.description_paras.is_empty() {
        raw.summary.clone()
    } else {
        raw.description_paras.join("\n\n")
    };
    let max_desc_bytes = if kind == PackageKind::DesktopApp {
        800
    } else {
        280
    };
    if description.len() > max_desc_bytes {
        let mut cut = max_desc_bytes;
        while cut > 0 && !description.is_char_boundary(cut) {
            cut -= 1;
        }
        description.truncate(cut);
        description.push_str("...");
    }
    let version = if raw.version.is_empty() {
        "Unknown".to_string()
    } else {
        raw.version
    };

    let icon_path = icons_root.and_then(|root| {
        for dir in ["128x128", "64x64"] {
            let p = root.join(dir).join(format!("{normalized_id}.png"));
            if p.is_file() {
                return p.to_str().map(ToOwned::to_owned);
            }
        }
        None
    });

    Some(PackageRecord {
        backend: BackendKind::Flatpak,
        package_id: normalized_id.clone(),
        app_id: Some(normalized_id.clone()),
        display_name,
        summary: raw.summary,
        description,
        version,
        repository: remote.to_string(),
        license: raw.license,
        homepage: raw.homepage,
        developer: raw.developer,
        categories: raw.categories,
        icon_name: Some(normalized_id),
        icon_path,
        screenshots: raw.screenshots,
        download_size_bytes: None,
        installed_size_bytes: None,
        dependencies: Vec::new(),
        kind,
        origin_note: OriginNote::None,
        install_state: InstallState::NotInstalled,
        user_scope: false,
    })
}

pub fn parse_flatpak_progress_line(line: &str) -> Option<f32> {
    for token in line.split_whitespace() {
        let cleaned = token.trim_matches(|c: char| !c.is_ascii_digit() && c != '%' && c != '.');
        if let Some(num) = cleaned.strip_suffix('%') {
            if let Ok(pct) = num.parse::<f32>() {
                return Some(pct.clamp(0.0, 100.0));
            }
        }
    }
    None
}

pub struct FlatpakBackend {
    sysroot: PathBuf,
    user_flatpak_dir: Option<PathBuf>,
    cache_store: VersionedCacheStore,
    runner: Arc<dyn CommandRunner>,
    mem_cache: Mutex<Option<(String, BackendIndex)>>,
}

impl FlatpakBackend {
    pub fn new_host(cache_dir: PathBuf) -> Self {
        let user_dir =
            std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".local/share/flatpak"));
        Self::with_paths(
            PathBuf::from("/"),
            user_dir,
            cache_dir,
            Arc::new(SystemCommandRunner),
        )
    }

    pub fn with_paths(
        sysroot: PathBuf,
        user_flatpak_dir: Option<PathBuf>,
        cache_dir: PathBuf,
        runner: Arc<dyn CommandRunner>,
    ) -> Self {
        Self {
            sysroot,
            user_flatpak_dir,
            cache_store: VersionedCacheStore::new(cache_dir),
            runner,
            mem_cache: Mutex::new(None),
        }
    }

    fn flatpak_bin(&self) -> String {
        if self.sysroot == Path::new("/") {
            "/usr/bin/flatpak".to_string()
        } else {
            self.sysroot
                .join("usr/bin/flatpak")
                .to_string_lossy()
                .into_owned()
        }
    }

    pub fn list_remotes(&self) -> Result<Vec<FlatpakRemoteInfo>, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Flatpak is not installed on this host".to_string(),
            ));
        }

        let mut remotes = Vec::new();
        let cancel = CancelToken::new();
        let args = vec![
            OsString::from("remotes"),
            OsString::from("--columns=name,title,url,options"),
        ];
        if let Ok(out) = self
            .runner
            .run_streaming(&self.flatpak_bin(), &args, &cancel, &mut |_| {})
        {
            if out.exit_code == Some(0) {
                for line in out.stdout.lines() {
                    let trimmed = line.trim();
                    if trimmed.is_empty() {
                        continue;
                    }
                    let cols: Vec<&str> = trimmed.split('\t').collect();
                    let name = cols.first().copied().unwrap_or("").trim();
                    if name.eq_ignore_ascii_case("name") || validate_flatpak_remote(name).is_err() {
                        continue;
                    }
                    let title = cols.get(1).copied().unwrap_or(name).trim();
                    let url = cols.get(2).copied().unwrap_or("").trim();
                    let opts = cols.get(3).copied().unwrap_or("").trim();
                    remotes.push(FlatpakRemoteInfo {
                        name: name.to_string(),
                        title: if title.is_empty() {
                            name.to_string()
                        } else {
                            title.to_string()
                        },
                        url: url.to_string(),
                        user_scope: opts.contains("user"),
                    });
                }
            }
        }
        Ok(remotes)
    }

    fn discover_appstream_files(&self) -> Vec<(String, PathBuf, Option<PathBuf>)> {
        let mut roots = vec![self.sysroot.join("var/lib/flatpak/appstream")];
        if let Some(u) = &self.user_flatpak_dir {
            roots.push(u.join("appstream"));
        }

        let mut found = Vec::new();
        let mut seen_remotes = HashSet::new();
        for root in roots {
            let Ok(rem_rd) = fs::read_dir(&root) else {
                continue;
            };
            for rem_ent in rem_rd.flatten() {
                let remote_name = rem_ent.file_name().to_string_lossy().into_owned();
                if validate_flatpak_remote(&remote_name).is_err() {
                    continue;
                }
                let Ok(arch_rd) = fs::read_dir(rem_ent.path()) else {
                    continue;
                };
                for arch_ent in arch_rd.flatten() {
                    let active = arch_ent.path().join("active");
                    let gz = active.join("appstream.xml.gz");
                    let plain = active.join("appstream.xml");
                    let icons = active.join("icons");
                    let icons_opt = if icons.is_dir() { Some(icons) } else { None };
                    if gz.is_file() && seen_remotes.insert(remote_name.clone()) {
                        found.push((remote_name.clone(), gz, icons_opt));
                    } else if plain.is_file() && seen_remotes.insert(remote_name.clone()) {
                        found.push((remote_name.clone(), plain, icons_opt));
                    }
                }
            }
        }
        found.sort_by(|a, b| a.0.cmp(&b.0));
        found
    }

    fn full_state_fingerprint(&self) -> String {
        let mut parts = Vec::new();
        for (label, p) in [
            ("sys_cfg", self.sysroot.join("var/lib/flatpak/repo/config")),
            ("sys_app", self.sysroot.join("var/lib/flatpak/app")),
        ] {
            if let Some(fp) = file_mtime_size_fingerprint(&p) {
                parts.push(format!("{label}:{fp}"));
            }
        }
        if let Some(u) = &self.user_flatpak_dir {
            for (label, p) in [
                ("usr_cfg", u.join("repo/config")),
                ("usr_app", u.join("app")),
            ] {
                if let Some(fp) = file_mtime_size_fingerprint(&p) {
                    parts.push(format!("{label}:{fp}"));
                }
            }
        }
        for (rem, p, _) in self.discover_appstream_files() {
            if let Some(fp) = file_mtime_size_fingerprint(&p) {
                parts.push(format!("as_{rem}:{fp}"));
            }
        }
        parts.join("|")
    }

    fn load_appstream_catalog(&self) -> Result<Vec<PackageRecord>, AppCenterError> {
        let files = self.discover_appstream_files();
        if files.is_empty() {
            return Ok(Vec::new());
        }

        let mut fp_parts = Vec::new();
        for (rem, p, _) in &files {
            if let Some(fp) = file_mtime_size_fingerprint(p) {
                fp_parts.push(format!("{rem}:{fp}"));
            }
        }
        let fp = fp_parts.join("|");

        if !fp.is_empty() {
            if let Some(cached) = self.cache_store.read_entry_if_fresh::<Vec<PackageRecord>>(
                FLATPAK_APPSTREAM_CACHE_FILE,
                &fp,
                86_400,
            ) {
                return Ok(cached);
            }
        }

        let mut all_records = Vec::new();
        for (rem, path, icons) in files {
            let file = File::open(&path).map_err(|e| AppCenterError::Io(e.to_string()))?;
            let is_gz = path.extension().and_then(|e| e.to_str()) == Some("gz");
            let parsed = if is_gz {
                parse_appstream_xml_gzip(BufReader::new(file), &rem, icons.as_deref())?
            } else {
                parse_appstream_xml_reader(BufReader::new(file), &rem, icons.as_deref())?
            };
            all_records.extend(parsed);
        }

        if !fp.is_empty() {
            let _ = self
                .cache_store
                .write_entry(FLATPAK_APPSTREAM_CACHE_FILE, &fp, &all_records);
        }
        Ok(all_records)
    }

    fn query_live_installed(&self) -> Vec<PackageRecord> {
        let cancel = CancelToken::new();
        let args = vec![
            OsString::from("list"),
            OsString::from("--columns=application,name,version,origin,installation,options"),
        ];
        let Ok(out) = self
            .runner
            .run_streaming(&self.flatpak_bin(), &args, &cancel, &mut |_| {})
        else {
            return Vec::new();
        };
        if out.exit_code != Some(0) {
            return Vec::new();
        }

        let mut list = Vec::new();
        for line in out.stdout.lines() {
            let trimmed = line.trim();
            if trimmed.is_empty() {
                continue;
            }
            let cols: Vec<&str> = trimmed.split('\t').collect();
            let app_id = cols.first().copied().unwrap_or("").trim();
            if validate_package_id(IdDomain::FlatpakApp, app_id).is_err() {
                continue;
            }
            let name = cols.get(1).copied().unwrap_or(app_id).trim();
            let ver_raw = cols.get(2).copied().unwrap_or("").trim();
            let origin = cols.get(3).copied().unwrap_or("flatpak").trim();
            let installation = cols.get(4).copied().unwrap_or("system").trim();
            let options = cols.get(5).copied().unwrap_or("").trim();

            let is_runtime = options.contains("runtime");
            let version = if ver_raw.is_empty() {
                "installed".to_string()
            } else {
                ver_raw.to_string()
            };
            list.push(PackageRecord {
                backend: BackendKind::Flatpak,
                package_id: app_id.to_string(),
                app_id: Some(app_id.to_string()),
                display_name: if name.is_empty() {
                    app_id.to_string()
                } else {
                    name.to_string()
                },
                summary: "Installed Flatpak application".to_string(),
                description: "Installed Flatpak application".to_string(),
                version: version.clone(),
                repository: origin.to_string(),
                license: None,
                homepage: None,
                developer: None,
                categories: Vec::new(),
                icon_name: Some(app_id.to_string()),
                icon_path: None,
                screenshots: Vec::new(),
                download_size_bytes: None,
                installed_size_bytes: None,
                dependencies: Vec::new(),
                kind: if is_runtime {
                    PackageKind::Runtime
                } else {
                    PackageKind::DesktopApp
                },
                origin_note: OriginNote::None,
                install_state: InstallState::Installed { version },
                user_scope: installation.contains("user"),
            });
        }
        list
    }
}

impl PackageBackend for FlatpakBackend {
    fn kind(&self) -> BackendKind {
        BackendKind::Flatpak
    }

    fn is_available(&self) -> bool {
        self.sysroot.join("usr/bin/flatpak").is_file()
    }

    fn status_summary(&self) -> BackendStatus {
        let avail = self.is_available();
        if !avail {
            return BackendStatus {
                backend: BackendKind::Flatpak,
                available: false,
                configured_sources: Vec::new(),
                requires_setup_note: Some("Flatpak is not installed on this system.".to_string()),
            };
        }
        let remotes = self.list_remotes().unwrap_or_default();
        let mut names: Vec<String> = remotes.iter().map(|r| r.name.clone()).collect();
        names.sort();
        names.dedup();
        let has_flathub = names.iter().any(|n| n == "flathub");
        BackendStatus {
            backend: BackendKind::Flatpak,
            available: true,
            configured_sources: names,
            requires_setup_note: if has_flathub {
                None
            } else {
                Some(
                    "Flathub remote is not configured. Enable it in Settings if needed."
                        .to_string(),
                )
            },
        }
    }

    fn load_index(&self) -> Result<BackendIndex, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Flatpak is not installed on this host".to_string(),
            ));
        }

        let state_fp = self.full_state_fingerprint();
        if !state_fp.is_empty() {
            let disk_cache_present = self
                .cache_store
                .cache_dir()
                .join(FLATPAK_FULL_INDEX_CACHE_FILE)
                .is_file();
            if disk_cache_present {
                let guard = self.mem_cache.lock().unwrap_or_else(|e| e.into_inner());
                if let Some((cached_fp, cached_idx)) = guard.as_ref() {
                    if cached_fp == &state_fp {
                        return Ok(cached_idx.clone());
                    }
                }
            }
            if let Some(cached) = self.cache_store.read_entry_if_fresh::<BackendIndex>(
                FLATPAK_FULL_INDEX_CACHE_FILE,
                &state_fp,
                3600,
            ) {
                *self.mem_cache.lock().unwrap_or_else(|e| e.into_inner()) =
                    Some((state_fp, cached.clone()));
                return Ok(cached);
            }
        }

        let remotes = self.list_remotes()?;
        let mut remote_names: Vec<String> = remotes.iter().map(|r| r.name.clone()).collect();
        remote_names.sort();
        remote_names.dedup();

        let catalog_records = self.load_appstream_catalog()?;
        let live_installed = self.query_live_installed();

        let mut by_id: HashMap<String, PackageRecord> =
            HashMap::with_capacity(catalog_records.len());
        for rec in catalog_records {
            by_id.insert(rec.package_id.clone(), rec);
        }
        for inst in live_installed {
            if let Some(existing) = by_id.get_mut(&inst.package_id) {
                existing.install_state = inst.install_state;
                existing.user_scope = inst.user_scope;
            } else {
                by_id.insert(inst.package_id.clone(), inst);
            }
        }

        let mut packages: Vec<PackageRecord> = by_id.into_values().collect();
        packages.sort_by(|a, b| a.package_id.cmp(&b.package_id));

        let idx = BackendIndex {
            backend: Some(BackendKind::Flatpak),
            packages,
            configured_sources: remote_names,
        };
        if !state_fp.is_empty() {
            let _ = self
                .cache_store
                .write_entry(FLATPAK_FULL_INDEX_CACHE_FILE, &state_fp, &idx);
            *self.mem_cache.lock().unwrap_or_else(|e| e.into_inner()) =
                Some((state_fp, idx.clone()));
        }
        Ok(idx)
    }

    fn list_installed(&self) -> Result<Vec<PackageRecord>, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Flatpak is not installed on this host".to_string(),
            ));
        }
        let idx = self.load_index()?;
        Ok(idx
            .packages
            .into_iter()
            .filter(|p| p.install_state.is_installed())
            .collect())
    }

    fn list_updates(&self) -> Result<Vec<PackageUpdate>, AppCenterError> {
        if !self.is_available() {
            return Err(AppCenterError::BackendUnavailable(
                "Flatpak is not installed on this host".to_string(),
            ));
        }
        let installed_map: HashMap<String, PackageRecord> = self
            .query_live_installed()
            .into_iter()
            .map(|p| (p.package_id.clone(), p))
            .collect();

        let cancel = CancelToken::new();
        let mut updates = Vec::new();
        for (scope_flag, is_user) in [("--system", false), ("--user", true)] {
            let args = vec![
                OsString::from("remote-ls"),
                OsString::from(scope_flag),
                OsString::from("--updates"),
                OsString::from("--app"),
                OsString::from("--columns=application,name,version,origin"),
            ];
            let Ok(out) =
                self.runner
                    .run_streaming(&self.flatpak_bin(), &args, &cancel, &mut |_| {})
            else {
                continue;
            };
            if out.exit_code != Some(0) {
                continue;
            }
            for line in out.stdout.lines() {
                let cols: Vec<&str> = line.trim().split('\t').collect();
                let app_id = cols.first().copied().unwrap_or("").trim();
                if validate_package_id(IdDomain::FlatpakApp, app_id).is_err() {
                    continue;
                }
                let name = cols.get(1).copied().unwrap_or(app_id).trim();
                let avail_ver = cols.get(2).copied().unwrap_or("latest").trim();
                let origin = cols.get(3).copied().unwrap_or("flathub").trim();
                let inst_ver = installed_map
                    .get(app_id)
                    .and_then(|p| p.install_state.installed_version())
                    .unwrap_or("installed")
                    .to_string();

                if !updates
                    .iter()
                    .any(|u: &PackageUpdate| u.package_id == app_id)
                {
                    updates.push(PackageUpdate {
                        backend: BackendKind::Flatpak,
                        package_id: app_id.to_string(),
                        display_name: name.to_string(),
                        installed_version: inst_ver,
                        available_version: if avail_ver.is_empty() {
                            "update".to_string()
                        } else {
                            avail_ver.to_string()
                        },
                        repository: origin.to_string(),
                        user_scope: is_user,
                    });
                }
            }
        }
        Ok(updates)
    }

    fn get_details(&self, package_id: &str) -> Result<Option<PackageDetails>, AppCenterError> {
        validate_package_id(IdDomain::FlatpakApp, package_id)?;
        let idx = self.load_index()?;
        let Some(rec) = idx
            .packages
            .into_iter()
            .find(|p| p.package_id == package_id)
        else {
            return Ok(None);
        };
        Ok(Some(PackageDetails {
            record: rec,
            reverse_dependencies: Vec::new(),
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
                "Flatpak is not installed on this host".to_string(),
            ));
        }

        let (args, phase_active): (Vec<OsString>, ProgressPhase) = match op {
            BackendMutation::ConfigureFlathub { user_scope } => {
                let scope_flag = if user_scope { "--user" } else { "--system" };
                (
                    vec![
                        OsString::from("remote-add"),
                        OsString::from(scope_flag),
                        OsString::from("--if-not-exists"),
                        OsString::from("flathub"),
                        OsString::from(FLATHUB_REPO_URL),
                    ],
                    ProgressPhase::Preparing,
                )
            }
            BackendMutation::RefreshMetadata => (
                vec![
                    OsString::from("update"),
                    OsString::from("--appstream"),
                    OsString::from("-y"),
                ],
                ProgressPhase::Updating,
            ),
            BackendMutation::Install {
                package_id,
                remote,
                user_scope,
            } => {
                validate_package_id(IdDomain::FlatpakApp, &package_id)?;
                let target_remote = remote.unwrap_or_else(|| "flathub".to_string());
                validate_flatpak_remote(&target_remote)?;

                let remotes = self.list_remotes()?;
                let matching_remote = remotes.iter().find(|r| r.name == target_remote);
                if matching_remote.is_none() {
                    if target_remote == "flathub" {
                        return Err(AppCenterError::RequiresFlathubRemote);
                    }
                    return Err(AppCenterError::BackendUnavailable(format!(
                        "Flatpak remote '{target_remote}' is not configured"
                    )));
                }
                let effective_user = if remotes
                    .iter()
                    .any(|r| r.name == target_remote && r.user_scope == user_scope)
                {
                    user_scope
                } else {
                    matching_remote.map(|r| r.user_scope).unwrap_or(user_scope)
                };
                let scope_flag = if effective_user { "--user" } else { "--system" };
                (
                    vec![
                        OsString::from("install"),
                        OsString::from(scope_flag),
                        OsString::from("--noninteractive"),
                        OsString::from("--assumeyes"),
                        OsString::from(target_remote),
                        OsString::from(package_id),
                    ],
                    ProgressPhase::Installing,
                )
            }
            BackendMutation::Remove {
                package_id,
                user_scope,
            } => {
                validate_package_id(IdDomain::FlatpakApp, &package_id)?;
                let scope_flag = if user_scope { "--user" } else { "--system" };
                (
                    vec![
                        OsString::from("uninstall"),
                        OsString::from(scope_flag),
                        OsString::from("--noninteractive"),
                        OsString::from("--assumeyes"),
                        OsString::from(package_id),
                    ],
                    ProgressPhase::Removing,
                )
            }
            BackendMutation::UpdateOne {
                package_id,
                user_scope,
            } => {
                validate_package_id(IdDomain::FlatpakApp, &package_id)?;
                let scope_flag = if user_scope { "--user" } else { "--system" };
                (
                    vec![
                        OsString::from("update"),
                        OsString::from(scope_flag),
                        OsString::from("--noninteractive"),
                        OsString::from("--assumeyes"),
                        OsString::from(package_id),
                    ],
                    ProgressPhase::Updating,
                )
            }
            BackendMutation::UpdateAll { user_scope } => {
                let scope_flag = if user_scope { "--user" } else { "--system" };
                (
                    vec![
                        OsString::from("update"),
                        OsString::from(scope_flag),
                        OsString::from("--noninteractive"),
                        OsString::from("--assumeyes"),
                    ],
                    ProgressPhase::Updating,
                )
            }
            BackendMutation::InstallLocalDeb { .. } | BackendMutation::ConfigureMutaraAptRepo => {
                return Err(AppCenterError::BackendUnavailable(
                    "APT repository configuration does not apply to Flatpak".to_string(),
                ));
            }
        };

        progress(ProgressUpdate {
            phase: ProgressPhase::Preparing,
            percent: None,
            message: "Starting Flatpak operation...".to_string(),
            can_cancel: true,
        });

        let mut logs = Vec::new();
        let out = self
            .runner
            .run_streaming(&self.flatpak_bin(), &args, cancel, &mut |line| {
                let pct = parse_flatpak_progress_line(line);
                logs.push(line.to_string());
                progress(ProgressUpdate {
                    phase: if pct.is_some() && phase_active == ProgressPhase::Installing {
                        ProgressPhase::Downloading
                    } else {
                        phase_active
                    },
                    percent: pct,
                    message: line.trim().to_string(),
                    can_cancel: true,
                });
            })?;

        *self.mem_cache.lock().unwrap_or_else(|e| e.into_inner()) = None;
        let _ = self.cache_store.remove_entry(FLATPAK_APPSTREAM_CACHE_FILE);
        let _ = self.cache_store.remove_entry(FLATPAK_FULL_INDEX_CACHE_FILE);
        classify_helper_exit("Flatpak", out, logs)
    }
}
