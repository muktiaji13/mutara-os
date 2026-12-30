// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use mutara_app_center::app::{parse_cli_args, parse_window_size_str, AppPage, CliAction};
use mutara_app_center::catalog::loader::bundled_catalog;
use mutara_app_center::package::apt::{deb_vercmp, AptBackend, MUTARA_APT_SOURCE_NAME};
use mutara_app_center::package::backend::{CommandOutput, CommandRunner, PackageBackend};
use mutara_app_center::package::model::{BackendMutation, CancelToken, ProgressUpdate};
use mutara_app_center::search::engine::{SearchEngine, SearchFilter};
use mutara_app_center::search::merger::merge_catalog_and_backends;
use mutara_app_center::security::authorization::{parse_helper_argv, HelperSubcommand};
use mutara_app_center::security::validation::{
    ensure_not_root, validate_https_url, validate_local_deb_path, validate_package_id, IdDomain,
};
use std::cmp::Ordering;
use std::ffi::OsString;
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::{SystemTime, UNIX_EPOCH};

struct TempGuard(PathBuf);
impl TempGuard {
    fn new(prefix: &str) -> Self {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_nanos();
        let p = std::env::temp_dir().join(format!("{prefix}-{}-{nanos}", std::process::id()));
        let _ = fs::remove_dir_all(&p);
        fs::create_dir_all(&p).unwrap();
        Self(p)
    }
}
impl Drop for TempGuard {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

struct MockRunner {
    calls: Mutex<Vec<(String, Vec<OsString>)>>,
}
impl MockRunner {
    fn new() -> Self {
        Self {
            calls: Mutex::new(Vec::new()),
        }
    }
}
impl CommandRunner for MockRunner {
    fn run_streaming(
        &self,
        program: &str,
        args: &[OsString],
        _cancel: &CancelToken,
        _on_line: &mut dyn FnMut(&str),
    ) -> Result<CommandOutput, mutara_app_center::error::AppCenterError> {
        self.calls
            .lock()
            .unwrap()
            .push((program.to_string(), args.to_vec()));
        Ok(CommandOutput {
            exit_code: Some(0),
            stdout: String::new(),
            stderr: String::new(),
        })
    }
}

#[test]
fn bundled_catalog_excludes_aland_and_passes_validation() {
    let doc = bundled_catalog().expect("bundled catalog must validate cleanly");
    assert!(doc.apps.len() >= 15);
    assert!(doc.apps.iter().any(|a| a.id == "org.kde.dolphin"));
    assert!(doc.apps.iter().any(|a| a.id == "org.mutara.AppCenter"));
    assert!(doc.apps.iter().any(|a| a.id == "org.mutara.ControlCenter"));

    let serialized = serde_json::to_string(&doc).unwrap().to_ascii_lowercase();
    assert!(!serialized.contains("aland"));
    assert!(!serialized.contains("banyux"));
    assert!(!serialized.contains("mukutist"));
}

#[test]
fn security_validation_blocks_root_shell_metachars_and_bad_deb_paths() {
    assert!(ensure_not_root(0).is_err());
    assert!(ensure_not_root(1000).is_ok());

    assert!(validate_package_id(IdDomain::Apt, "dolphin").is_ok());
    assert!(validate_package_id(IdDomain::Apt, "-o=BadOption").is_err());
    assert!(validate_package_id(IdDomain::Apt, "pkg;rm -rf /").is_err());
    assert!(validate_package_id(IdDomain::FlatpakApp, "org.kde.dolphin").is_ok());
    assert!(validate_package_id(IdDomain::FlatpakApp, "bad").is_err());
    assert!(validate_https_url("http://insecure.example.com/apps.json").is_err());
    assert!(validate_https_url("https://muktiaji13.github.io/mutara-apt-repo").is_ok());

    let td = TempGuard::new("mutara-ac-deb-val");
    let bad_ext = td.0.join("notdeb.txt");
    fs::write(&bad_ext, b"!<arch>\npayload_padding_12345678901234567890").unwrap();
    assert!(validate_local_deb_path(bad_ext.to_str().unwrap()).is_err());

    let bad_magic = td.0.join("fake.deb");
    fs::write(&bad_magic, b"NOT_AR_HEADER_012345678901234567890123").unwrap();
    assert!(validate_local_deb_path(bad_magic.to_str().unwrap()).is_err());

    let good_deb = td.0.join("valid.deb");
    fs::write(&good_deb, b"!<arch>\nvalid_deb_archive_padding_0123456789").unwrap();
    assert!(validate_local_deb_path(good_deb.to_str().unwrap()).is_ok());

    assert_eq!(
        parse_helper_argv(&[
            "apt-install-deb".to_string(),
            good_deb.to_string_lossy().into_owned()
        ])
        .unwrap(),
        HelperSubcommand::AptInstallLocalDeb(good_deb.to_string_lossy().into_owned())
    );
}

#[test]
fn cli_args_and_window_size_parse_accurately() {
    assert_eq!(parse_window_size_str("800x600").unwrap(), (800, 600));
    assert!(parse_window_size_str("400x300").is_err());

    let action = parse_cli_args(&[
        "--page".to_string(),
        "search".to_string(),
        "--window-size".to_string(),
        "1024x680".to_string(),
    ])
    .unwrap();
    match action {
        CliAction::LaunchGui(o) => {
            assert_eq!(o.page, Some(AppPage::Search));
            assert_eq!(o.window_size, Some((1024, 680)));
        }
        other => panic!("unexpected cli action: {other:?}"),
    }
}

#[test]
fn apt_backend_reads_sysroot_indices_and_routes_local_deb_through_pkexec() {
    let td = TempGuard::new("mutara-ac-apt");
    let sys = td.0.join("sys");
    let cache = td.0.join("cache");
    fs::create_dir_all(sys.join("etc/apt/sources.list.d")).unwrap();
    fs::create_dir_all(sys.join("usr/bin")).unwrap();
    fs::create_dir_all(sys.join("usr/share/applications")).unwrap();
    fs::create_dir_all(sys.join("var/lib/dpkg")).unwrap();
    fs::create_dir_all(sys.join("var/lib/apt/lists")).unwrap();
    fs::create_dir_all(&cache).unwrap();

    fs::write(sys.join("etc/debian_version"), "bookworm/sid\n").unwrap();
    fs::write(sys.join("usr/bin/apt-get"), "").unwrap();
    fs::write(sys.join("usr/bin/dpkg-query"), "").unwrap();
    fs::write(
        sys.join("etc/apt/sources.list.d/mutara.list"),
        "deb [arch=amd64] https://muktiaji13.github.io/mutara-apt-repo stable main\n",
    )
    .unwrap();
    fs::write(
        sys.join("var/lib/dpkg/status"),
        "Package: dolphin\nStatus: install ok installed\nVersion: 4:21.12.3-0ubuntu1\nSection: kde\nInstalled-Size: 8000\nDescription: KDE file manager\n",
    )
    .unwrap();
    fs::write(
        sys.join("var/lib/apt/lists/muktiaji13.github.io_mutara-apt-repo_dists_stable_main_binary-amd64_Packages"),
        "Package: mutara-remote\nVersion: 0.3.0\nArchitecture: amd64\nInstalled-Size: 9000\nDescription: Encrypted desktop remote control\n",
    )
    .unwrap();

    let runner = Arc::new(MockRunner::new());
    let apt = AptBackend::with_sysroot(sys, cache, runner.clone());
    assert!(apt.is_available());
    let st = apt.status_summary();
    assert!(st
        .configured_sources
        .iter()
        .any(|s| s == MUTARA_APT_SOURCE_NAME));

    let idx = apt.load_index().unwrap();
    assert!(idx.packages.iter().any(|p| p.package_id == "dolphin"));
    assert!(idx
        .packages
        .iter()
        .any(|p| p.package_id == "mutara-remote" && p.repository == MUTARA_APT_SOURCE_NAME));

    assert_eq!(deb_vercmp("4:21.12.3", "4:21.12.2"), Ordering::Greater);

    let deb_file = td.0.join("sample.deb");
    fs::write(&deb_file, b"!<arch>\nfake_deb_header_12345678901234567890").unwrap();
    let cancel = CancelToken::new();
    let mut updates: Vec<ProgressUpdate> = Vec::new();
    apt.execute_mutation(
        BackendMutation::InstallLocalDeb {
            deb_path: deb_file.to_string_lossy().into_owned(),
        },
        &cancel,
        &mut |u| updates.push(u),
    )
    .unwrap();

    let calls = runner.calls.lock().unwrap();
    assert_eq!(calls.len(), 1);
    assert_eq!(calls[0].0, "pkexec");
    let joined: Vec<String> = calls[0]
        .1
        .iter()
        .map(|s| s.to_string_lossy().into_owned())
        .collect();
    assert!(joined.contains(&"apt-install-deb".to_string()));
    assert!(joined.contains(&deb_file.to_string_lossy().into_owned()));

    let cat = bundled_catalog().unwrap();
    let merged = merge_catalog_and_backends(&cat, &[idx], Default::default());
    let engine = SearchEngine::new(merged);
    let hits = engine.search(&SearchFilter {
        query: "dolphin".to_string(),
        ..Default::default()
    });
    assert!(!hits.is_empty());
    assert_eq!(hits[0].id, "org.kde.dolphin");
}

#[test]
fn apt_mutaras_my_id_domain_is_canonical_and_detected_in_lists() {
    use mutara_app_center::package::mutara::MUTARA_APT_REPO_URL;
    assert_eq!(MUTARA_APT_REPO_URL, "https://apt.mutaras.my.id");

    let td = TempGuard::new("mutara-ac-apt-custom-domain");
    let sys = td.0.join("sys");
    let cache = td.0.join("cache");
    fs::create_dir_all(sys.join("etc/apt/sources.list.d")).unwrap();
    fs::create_dir_all(sys.join("usr/bin")).unwrap();
    fs::create_dir_all(sys.join("usr/share/applications")).unwrap();
    fs::create_dir_all(sys.join("var/lib/dpkg")).unwrap();
    fs::create_dir_all(sys.join("var/lib/apt/lists")).unwrap();
    fs::create_dir_all(&cache).unwrap();

    fs::write(sys.join("etc/debian_version"), "jammy\n").unwrap();
    fs::write(sys.join("usr/bin/apt-get"), "").unwrap();
    fs::write(sys.join("usr/bin/dpkg-query"), "").unwrap();
    fs::write(
        sys.join("etc/apt/sources.list.d/mutara.list"),
        "deb [arch=amd64] https://apt.mutaras.my.id stable main\n",
    )
    .unwrap();
    fs::write(sys.join("var/lib/dpkg/status"), "").unwrap();
    fs::write(
        sys.join("var/lib/apt/lists/apt.mutaras.my.id_dists_stable_main_binary-amd64_Packages"),
        "Package: mutara-desktop\nVersion: 0.5.0\nArchitecture: amd64\nInstalled-Size: 4000\nDescription: MutaraOS desktop integration\n",
    )
    .unwrap();

    let runner = Arc::new(MockRunner::new());
    let apt = AptBackend::with_sysroot(sys, cache, runner);
    let idx = apt.load_index().unwrap();
    let rec = idx
        .packages
        .iter()
        .find(|p| p.package_id == "mutara-desktop")
        .expect("mutara-desktop must load from apt.mutaras.my.id list");
    assert_eq!(rec.repository, MUTARA_APT_SOURCE_NAME);
}

#[test]
fn prepare_local_deb_resolves_relative_symlinks_and_stages_fuse_paths() {
    use mutara_app_center::security::validation::{
        is_user_fuse_deb_path, prepare_local_deb_for_helper,
    };
    use std::os::unix::fs::symlink;
    use std::path::Path;

    assert!(is_user_fuse_deb_path(Path::new(
        "/run/user/1000/doc/9f2a1b/mutara-app-center_0.5.0_amd64.deb"
    )));
    assert!(!is_user_fuse_deb_path(Path::new(
        "/home/mukti/Downloads/mutara-app-center_0.5.0_amd64.deb"
    )));

    let td = TempGuard::new("mutara-ac-deb-stage");
    let real_dir = td.0.join("real");
    let stage_dir = td.0.join("stage");
    fs::create_dir_all(&real_dir).unwrap();

    let real_deb = real_dir.join("pkg_0.5.0_amd64.deb");
    fs::write(&real_deb, b"!<arch>\nvalid_deb_archive_padding_0123456789").unwrap();

    let sym_deb = td.0.join("shortcut.deb");
    symlink(&real_deb, &sym_deb).unwrap();

    // Symlink + dot-segment path resolves cleanly on user side to canonical regular .deb
    let dot_path = td.0.join("real/../shortcut.deb");
    let resolved = prepare_local_deb_for_helper(&dot_path, &stage_dir, false)
        .expect("symlink and dot segments must canonicalize cleanly");
    assert_eq!(resolved, fs::canonicalize(&real_deb).unwrap());
    assert!(validate_local_deb_path(resolved.to_str().unwrap()).is_ok());

    // Forced FUSE staging copies into stage_dir as a regular non-symlink .deb accepted by helper
    let staged = prepare_local_deb_for_helper(&sym_deb, &stage_dir, true)
        .expect("FUSE staging must create verified regular copy");
    assert!(staged.starts_with(&stage_dir));
    assert_ne!(staged, real_deb);
    assert!(validate_local_deb_path(staged.to_str().unwrap()).is_ok());
}

#[test]
fn mutara_user_local_bundle_writes_version_and_never_claims_system_apt_packages() {
    use mutara_app_center::package::mutara::{
        detect_installed_mutara_binary_in_home, install_extracted_bundle_to_prefix_versioned,
        OFFICIAL_MUTARA_APPS,
    };

    assert!(
        OFFICIAL_MUTARA_APPS
            .iter()
            .any(|s| s.package_id == "mutara-pterodactyl"),
        "OFFICIAL_MUTARA_APPS must include mutara-pterodactyl"
    );

    let td = TempGuard::new("mutara-ac-user-bundle");
    let empty_home = td.0.join("empty-home");
    fs::create_dir_all(&empty_home).unwrap();

    let app_center_spec = OFFICIAL_MUTARA_APPS
        .iter()
        .find(|s| s.package_id == "mutara-app-center")
        .unwrap();
    // Even if /usr/bin/mutara-app-center or dpkg is installed on the host, empty ~/.local must return None!
    assert_eq!(
        detect_installed_mutara_binary_in_home(app_center_spec, &empty_home),
        None
    );

    let extract_dir = td.0.join("extracted");
    let bin_dir = extract_dir.join("usr/bin");
    fs::create_dir_all(&bin_dir).unwrap();
    let mut fake_elf = b"\x7fELF".to_vec();
    fake_elf.extend_from_slice(&[0u8; 64]);
    fs::write(bin_dir.join("mutara-files"), &fake_elf).unwrap();

    let files_spec = OFFICIAL_MUTARA_APPS
        .iter()
        .find(|s| s.package_id == "mutara-files")
        .unwrap();
    let prefix = empty_home.join(".local");
    install_extracted_bundle_to_prefix_versioned(&extract_dir, &prefix, files_spec, "0.5.0")
        .expect("bundle install must succeed");

    let ver_file = prefix.join("share/mutara-files/VERSION");
    assert_eq!(fs::read_to_string(&ver_file).unwrap().trim(), "0.5.0");
    assert_eq!(
        detect_installed_mutara_binary_in_home(files_spec, &empty_home),
        Some(("0.5.0".to_string(), true))
    );
}
