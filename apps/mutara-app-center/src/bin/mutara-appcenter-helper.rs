// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors
//
// Stateless PolicyKit helper for Mutara App Center (org.mutara.AppCenter).
// Zero GTK4 linkage, zero shell execution, strict package ID and local .deb path validation.

use mutara_app_center::package::backend::{
    run_helper_managed_subprocess, HelperJsonEvent, HelperStreamKind,
};
use mutara_app_center::package::pacman::build_pacman_direct_argv;
use mutara_app_center::security::authorization::{parse_helper_argv, HelperSubcommand};
use mutara_app_center::security::validation::validate_local_deb_path;
use std::io::BufReader;
use std::path::Path;
use std::process::ExitCode;

fn sanitize_environment() {
    let allowed = ["PATH", "TERM"];
    let current_vars: Vec<(String, String)> = std::env::vars().collect();
    for (k, _) in current_vars {
        if !allowed.contains(&k.as_str()) {
            std::env::remove_var(&k);
        }
    }
    std::env::set_var("PATH", "/usr/sbin:/usr/bin:/sbin:/bin");
    std::env::set_var("LC_ALL", "C.UTF-8");
    std::env::set_var("LANG", "C.UTF-8");
    std::env::set_var("DEBIAN_FRONTEND", "noninteractive");
}

fn emit_json(evt: &HelperJsonEvent) {
    if let Ok(line) = serde_json::to_string(evt) {
        println!("{line}");
    }
}

fn run_subprocess(program: &str, args: &[String], mode: HelperStreamKind) -> Result<i32, String> {
    let cancel_reader = Some(BufReader::new(std::io::stdin()));
    run_helper_managed_subprocess(program, args, mode, cancel_reader, &mut |evt| {
        emit_json(&evt);
    })
}

fn ensure_debian_host() -> Result<(), String> {
    if Path::new("/etc/debian_version").is_file() && Path::new("/usr/bin/apt-get").is_file() {
        Ok(())
    } else {
        Err("APT operations are rejected on non-Debian/Ubuntu hosts.".to_string())
    }
}

fn ensure_arch_host() -> Result<(), String> {
    if Path::new("/etc/arch-release").is_file() && Path::new("/usr/bin/pacman").is_file() {
        Ok(())
    } else {
        Err("Pacman operations are rejected on non-Arch hosts.".to_string())
    }
}

fn main() -> ExitCode {
    sanitize_environment();
    let args: Vec<String> = std::env::args().skip(1).collect();
    let cmd = match parse_helper_argv(&args) {
        Ok(c) => c,
        Err(e) => {
            emit_json(&HelperJsonEvent::Error {
                message: e.to_string(),
            });
            return ExitCode::from(2);
        }
    };

    let exec_res = match cmd {
        HelperSubcommand::DryRunValidate { .. } => return ExitCode::SUCCESS,
        HelperSubcommand::AptRefresh => ensure_debian_host().and_then(|()| {
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "update".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptInstall(pkg) => ensure_debian_host().and_then(|()| {
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "install".to_string(),
                    "-y".to_string(),
                    "-o".to_string(),
                    "Dpkg::Use-Pty=0".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                    "--".to_string(),
                    pkg,
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptInstallLocalDeb(deb_path) => ensure_debian_host().and_then(|()| {
            let verified = validate_local_deb_path(&deb_path).map_err(|e| e.to_string())?;
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "install".to_string(),
                    "-y".to_string(),
                    "-o".to_string(),
                    "Dpkg::Use-Pty=0".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                    "--".to_string(),
                    verified.to_string_lossy().into_owned(),
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptRemove(pkg) => ensure_debian_host().and_then(|()| {
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "remove".to_string(),
                    "-y".to_string(),
                    "-o".to_string(),
                    "Dpkg::Use-Pty=0".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                    "--".to_string(),
                    pkg,
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptUpgradeOne(pkg) => ensure_debian_host().and_then(|()| {
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "install".to_string(),
                    "--only-upgrade".to_string(),
                    "-y".to_string(),
                    "-o".to_string(),
                    "Dpkg::Use-Pty=0".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                    "--".to_string(),
                    pkg,
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptUpgradeAll => ensure_debian_host().and_then(|()| {
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "upgrade".to_string(),
                    "-y".to_string(),
                    "-o".to_string(),
                    "Dpkg::Use-Pty=0".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::AptConfigureMutaraRepo => ensure_debian_host().and_then(|()| {
            let repo_url = mutara_app_center::package::mutara::MUTARA_APT_REPO_URL;
            let keyring_path = "/usr/share/keyrings/mutara-archive-keyring.gpg";
            let list_path = "/etc/apt/sources.list.d/mutara.list";
            let _ = std::fs::create_dir_all("/usr/share/keyrings");
            let _ = std::fs::create_dir_all("/etc/apt/sources.list.d");
            if let Ok(meta) = std::fs::symlink_metadata(keyring_path) {
                if meta.file_type().is_symlink() {
                    return Err(format!("Refusing symlinked keyring path: {keyring_path}"));
                }
            }
            if let Ok(meta) = std::fs::symlink_metadata(list_path) {
                if meta.file_type().is_symlink() {
                    return Err(format!("Refusing symlinked APT list path: {list_path}"));
                }
            }
            let tmp_keyring = format!("{keyring_path}.tmp.{}", std::process::id());
            let _ = std::fs::remove_file(&tmp_keyring);
            let key_ok = std::process::Command::new("/usr/bin/curl")
                .args([
                    "-4",
                    "--proto",
                    "=https",
                    "--proto-redir",
                    "=https",
                    "-fsSL",
                    "--max-time",
                    "20",
                    "-o",
                    &tmp_keyring,
                    &format!("{repo_url}/mutara-archive-keyring.gpg"),
                ])
                .status()
                .is_ok_and(|s| s.success());
            let key_non_empty = key_ok
                && std::fs::symlink_metadata(&tmp_keyring)
                    .is_ok_and(|m| !m.file_type().is_symlink() && m.is_file() && m.len() >= 32);
            if !key_non_empty {
                let _ = std::fs::remove_file(&tmp_keyring);
                return Err(
                    "Failed to download official Mutara archive GPG keyring; refusing insecure trusted=yes APT configuration."
                        .to_string(),
                );
            }
            std::fs::rename(&tmp_keyring, keyring_path)
                .map_err(|e| format!("Failed installing {keyring_path}: {e}"))?;
            let entry =
                format!("deb [arch=amd64 signed-by={keyring_path}] {repo_url} stable main\n");
            std::fs::write(list_path, entry.as_bytes())
                .map_err(|e| format!("Failed to write {list_path}: {e}"))?;
            run_subprocess(
                "/usr/bin/apt-get",
                &[
                    "update".to_string(),
                    "-o".to_string(),
                    "APT::Status-Fd=3".to_string(),
                ],
                HelperStreamKind::AptStatusFd3,
            )
        }),
        HelperSubcommand::PacmanInstall(pkg) => ensure_arch_host().and_then(|()| {
            let mut a = build_pacman_direct_argv("pacman-install", Some(&pkg));
            a.insert(1, "--noprogressbar".to_string());
            run_subprocess(
                "/usr/bin/pacman",
                &a,
                HelperStreamKind::Pacman { is_remove: false },
            )
        }),
        HelperSubcommand::PacmanRemove(pkg) => ensure_arch_host().and_then(|()| {
            let mut a = build_pacman_direct_argv("pacman-remove", Some(&pkg));
            a.insert(1, "--noprogressbar".to_string());
            run_subprocess(
                "/usr/bin/pacman",
                &a,
                HelperStreamKind::Pacman { is_remove: true },
            )
        }),
        HelperSubcommand::PacmanSyncUpgrade => ensure_arch_host().and_then(|()| {
            let mut a = build_pacman_direct_argv("pacman-sync-upgrade", None);
            a.push("--noprogressbar".to_string());
            run_subprocess(
                "/usr/bin/pacman",
                &a,
                HelperStreamKind::Pacman { is_remove: false },
            )
        }),
    };

    match exec_res {
        Ok(0) => ExitCode::SUCCESS,
        Ok(code) => ExitCode::from(u8::try_from(code).unwrap_or(1)),
        Err(msg) => {
            emit_json(&HelperJsonEvent::Error { message: msg });
            ExitCode::from(1)
        }
    }
}
