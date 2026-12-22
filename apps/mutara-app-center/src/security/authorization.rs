// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use crate::security::validation::{validate_local_deb_path, validate_package_id, IdDomain};
use std::ffi::OsString;
use std::path::Path;

pub const DEFAULT_HELPER_PATH: &str = "/usr/libexec/mutara-appcenter-helper";

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum HelperSubcommand {
    DryRunValidate {
        domain: IdDomain,
        package_id: String,
    },
    AptRefresh,
    AptInstall(String),
    AptInstallLocalDeb(String),
    AptRemove(String),
    AptUpgradeOne(String),
    AptUpgradeAll,
    AptConfigureMutaraRepo,
    PacmanInstall(String),
    PacmanRemove(String),
    PacmanSyncUpgrade,
}

pub fn parse_helper_argv(args: &[String]) -> Result<HelperSubcommand, AppCenterError> {
    let Some(sub) = args.first().map(String::as_str) else {
        return Err(AppCenterError::InvalidPackageId(
            "missing helper subcommand".to_string(),
        ));
    };

    match sub {
        "--dry-run-validate" => {
            if args.len() != 3 {
                return Err(AppCenterError::InvalidPackageId(
                    "usage: --dry-run-validate <apt|pacman|flatpak> <id>".to_string(),
                ));
            }
            let domain = match args[1].as_str() {
                "apt" => IdDomain::Apt,
                "pacman" => IdDomain::Pacman,
                "flatpak" => IdDomain::FlatpakApp,
                other => {
                    return Err(AppCenterError::InvalidPackageId(format!(
                        "unknown backend domain '{other}'"
                    )));
                }
            };
            validate_package_id(domain, &args[2])?;
            Ok(HelperSubcommand::DryRunValidate {
                domain,
                package_id: args[2].clone(),
            })
        }
        "apt-refresh" if args.len() == 1 => Ok(HelperSubcommand::AptRefresh),
        "apt-upgrade-all" if args.len() == 1 => Ok(HelperSubcommand::AptUpgradeAll),
        "apt-enable-mutara-repo" if args.len() == 1 => Ok(HelperSubcommand::AptConfigureMutaraRepo),
        "apt-install" if args.len() == 2 => {
            validate_package_id(IdDomain::Apt, &args[1])?;
            Ok(HelperSubcommand::AptInstall(args[1].clone()))
        }
        "apt-install-deb" if args.len() == 2 => {
            let valid = validate_local_deb_path(&args[1])?;
            Ok(HelperSubcommand::AptInstallLocalDeb(
                valid.to_string_lossy().into_owned(),
            ))
        }
        "apt-remove" if args.len() == 2 => {
            validate_package_id(IdDomain::Apt, &args[1])?;
            Ok(HelperSubcommand::AptRemove(args[1].clone()))
        }
        "apt-upgrade-one" if args.len() == 2 => {
            validate_package_id(IdDomain::Apt, &args[1])?;
            Ok(HelperSubcommand::AptUpgradeOne(args[1].clone()))
        }
        "pacman-install" if args.len() == 2 => {
            validate_package_id(IdDomain::Pacman, &args[1])?;
            Ok(HelperSubcommand::PacmanInstall(args[1].clone()))
        }
        "pacman-remove" if args.len() == 2 => {
            validate_package_id(IdDomain::Pacman, &args[1])?;
            Ok(HelperSubcommand::PacmanRemove(args[1].clone()))
        }
        "pacman-sync-upgrade" if args.len() == 1 => Ok(HelperSubcommand::PacmanSyncUpgrade),
        other => Err(AppCenterError::InvalidPackageId(format!(
            "unsupported helper subcommand or arity: '{other}'"
        ))),
    }
}

pub fn build_pkexec_helper_argv(helper_path: &Path, cmd: &HelperSubcommand) -> Vec<OsString> {
    let mut argv = vec![OsString::from("pkexec"), helper_path.as_os_str().to_owned()];
    match cmd {
        HelperSubcommand::DryRunValidate { domain, package_id } => {
            let dom_str = match domain {
                IdDomain::Apt => "apt",
                IdDomain::Pacman => "pacman",
                IdDomain::FlatpakApp => "flatpak",
            };
            argv.push(OsString::from("--dry-run-validate"));
            argv.push(OsString::from(dom_str));
            argv.push(OsString::from(package_id));
        }
        HelperSubcommand::AptRefresh => argv.push(OsString::from("apt-refresh")),
        HelperSubcommand::AptInstall(pkg) => {
            argv.push(OsString::from("apt-install"));
            argv.push(OsString::from(pkg));
        }
        HelperSubcommand::AptInstallLocalDeb(path) => {
            argv.push(OsString::from("apt-install-deb"));
            argv.push(OsString::from(path));
        }
        HelperSubcommand::AptRemove(pkg) => {
            argv.push(OsString::from("apt-remove"));
            argv.push(OsString::from(pkg));
        }
        HelperSubcommand::AptUpgradeOne(pkg) => {
            argv.push(OsString::from("apt-upgrade-one"));
            argv.push(OsString::from(pkg));
        }
        HelperSubcommand::AptUpgradeAll => argv.push(OsString::from("apt-upgrade-all")),
        HelperSubcommand::AptConfigureMutaraRepo => {
            argv.push(OsString::from("apt-enable-mutara-repo"))
        }
        HelperSubcommand::PacmanInstall(pkg) => {
            argv.push(OsString::from("pacman-install"));
            argv.push(OsString::from(pkg));
        }
        HelperSubcommand::PacmanRemove(pkg) => {
            argv.push(OsString::from("pacman-remove"));
            argv.push(OsString::from(pkg));
        }
        HelperSubcommand::PacmanSyncUpgrade => argv.push(OsString::from("pacman-sync-upgrade")),
    }
    argv
}
