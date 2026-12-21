// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

fn repo_root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR"))
}

fn target_root(root: &Path) -> PathBuf {
    std::env::var_os("CARGO_TARGET_DIR")
        .filter(|s| !s.is_empty())
        .map(PathBuf::from)
        .unwrap_or_else(|| root.join("target"))
}

fn contains_bytes(haystack: &[u8], needle: &[u8]) -> bool {
    if needle.is_empty() || haystack.len() < needle.len() {
        return false;
    }
    haystack.windows(needle.len()).any(|w| w == needle)
}

#[test]
fn systemd_unit_pkgbuild_and_desktop_entry_enforce_security_and_non_root_policies() {
    let root = repo_root();

    let unit_path = root.join("packaging/systemd/mutara-remote-host.service");
    let unit = fs::read_to_string(&unit_path).expect("read mutara-remote-host.service");
    assert!(
        unit.contains("NoNewPrivileges=yes"),
        "systemd user unit must enforce NoNewPrivileges=yes"
    );
    assert!(
        !unit.contains("User=root"),
        "systemd unit must never run as root"
    );
    assert!(
        unit.contains("ExecStart=/usr/bin/mutara-remote-host serve"),
        "systemd unit must launch mutara-remote-host serve"
    );

    let pkgbuild_path = root.join("packaging/arch/PKGBUILD");
    let pkgbuild = fs::read_to_string(&pkgbuild_path).expect("read Arch PKGBUILD");
    assert!(pkgbuild.contains("pkgname=mutara-remote"));
    assert!(pkgbuild.contains("GPL-3.0-or-later"));
    for forbidden in [
        "systemctl enable",
        "systemctl start",
        "ufw ",
        "iptables",
        "nft ",
    ] {
        assert!(
            !pkgbuild.contains(forbidden),
            "PKGBUILD must never auto-enable daemon or mutate firewall ({forbidden})"
        );
    }

    let desktop_path = root.join("apps/desktop-client/resources/org.mutara.Remote.desktop");
    let desktop = fs::read_to_string(&desktop_path).expect("read .desktop file");
    assert!(desktop.contains("Exec=mutara-remote-gtk"));
    assert!(desktop.contains("Icon=org.mutara.Remote"));

    if Command::new("desktop-file-validate")
        .arg("--help")
        .output()
        .is_ok()
    {
        let out = Command::new("desktop-file-validate")
            .arg(&desktop_path)
            .output()
            .expect("run desktop-file-validate");
        assert!(
            out.status.success(),
            "desktop-file-validate failed: {}",
            String::from_utf8_lossy(&out.stderr)
        );
    }
}

#[test]
fn install_and_uninstall_scripts_stage_all_assets_without_auto_enabling_services() {
    let root = repo_root();
    let install_sh = root.join("scripts/install.sh");
    let uninstall_sh = root.join("scripts/uninstall.sh");
    let build_deb_sh = root.join("scripts/build-deb.sh");

    for script in [&install_sh, &uninstall_sh, &build_deb_sh] {
        let content = fs::read_to_string(script).expect("read packaging script");
        for forbidden in [
            "systemctl enable",
            "systemctl --user enable",
            "systemctl start",
            "ufw ",
            "iptables",
            "nft ",
        ] {
            for line in content.lines() {
                let trimmed = line.trim();
                if trimmed.starts_with('#') || trimmed.starts_with("echo ") {
                    continue;
                }
                assert!(
                    !trimmed.contains(forbidden),
                    "Script {:?} contains forbidden active command '{forbidden}' on line: {trimmed}",
                    script.file_name()
                );
            }
        }
    }

    let tmp = tempfile::tempdir().unwrap();
    let prefix = tmp.path().join("usr");

    let st_in = Command::new("bash")
        .arg(&install_sh)
        .arg("--prefix")
        .arg(&prefix)
        .status()
        .expect("execute install.sh");
    assert!(st_in.success(), "install.sh --prefix must succeed");

    for expected in [
        "bin/mutara-remote-host",
        "bin/mutara-remote",
        "bin/mutara-remote-gtk",
        "lib/systemd/user/mutara-remote-host.service",
        "share/applications/org.mutara.Remote.desktop",
        "share/icons/hicolor/scalable/apps/org.mutara.Remote.svg",
        "share/icons/hicolor/16x16/apps/org.mutara.Remote.png",
        "share/icons/hicolor/24x24/apps/org.mutara.Remote.png",
        "share/icons/hicolor/32x32/apps/org.mutara.Remote.png",
        "share/icons/hicolor/48x48/apps/org.mutara.Remote.png",
        "share/icons/hicolor/64x64/apps/org.mutara.Remote.png",
        "share/icons/hicolor/128x128/apps/org.mutara.Remote.png",
        "share/icons/hicolor/256x256/apps/org.mutara.Remote.png",
        "share/icons/hicolor/512x512/apps/org.mutara.Remote.png",
    ] {
        assert!(
            prefix.join(expected).exists(),
            "Expected installed asset missing: {expected}"
        );
    }

    let st_un = Command::new("bash")
        .arg(&uninstall_sh)
        .arg("--prefix")
        .arg(&prefix)
        .status()
        .expect("execute uninstall.sh");
    assert!(st_un.success(), "uninstall.sh --prefix must succeed");
    assert!(!prefix.join("bin/mutara-remote-host").exists());
    assert!(!prefix.join("bin/mutara-remote").exists());
    assert!(!prefix.join("bin/mutara-remote-gtk").exists());
}

#[test]
fn release_binaries_and_deb_package_exist_with_zero_home_path_leakage() {
    let root = repo_root();
    let t_root = target_root(&root);
    let ver = env!("CARGO_PKG_VERSION");
    let deb_path = t_root.join(format!(
        "release-assets/v{ver}/mutara-remote_{ver}_amd64.deb"
    ));
    assert!(
        deb_path.exists(),
        ".deb package must be generated at {}",
        deb_path.display()
    );
    let deb_meta = fs::metadata(&deb_path).expect("stat .deb");
    assert!(deb_meta.len() > 100_000, ".deb archive must be non-trivial");

    let deb_head = fs::read(&deb_path).expect("read .deb");
    assert!(
        deb_head.starts_with(b"!<arch>\n"),
        ".deb must be a valid Debian ar archive"
    );

    for bin_name in ["mutara-remote-host", "mutara-remote", "mutara-remote-gtk"] {
        let bin_path: &Path = &t_root.join("release").join(bin_name);
        let bytes =
            fs::read(bin_path).unwrap_or_else(|_| panic!("missing release binary {bin_name}"));
        assert!(
            !contains_bytes(&bytes, b"/home/"),
            "Stripped release binary '{bin_name}' leaked a /home/ developer path!"
        );
    }
}
