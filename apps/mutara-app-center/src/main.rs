// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use mutara_app_center::app::{
    default_host_backends, parse_cli_args, render_doctor_report, render_status_json, run_gui,
    CliAction, APP_ID, APP_NAME, APP_VERSION,
};
use mutara_app_center::catalog::cache::VersionedCacheStore;
use mutara_app_center::config::settings::SettingsStore;
use mutara_app_center::security::validation::ensure_not_root;
use std::process::ExitCode;

fn main() -> ExitCode {
    // SAFETY: `geteuid` is an async-signal-safe POSIX syscall taking no arguments.
    let euid = unsafe { libc::geteuid() };
    if let Err(err) = ensure_not_root(euid) {
        eprintln!("Error: {err}");
        return ExitCode::FAILURE;
    }

    let args: Vec<String> = std::env::args().skip(1).collect();
    let action = match parse_cli_args(&args) {
        Ok(a) => a,
        Err(msg) => {
            eprintln!("Error: {msg}");
            return ExitCode::from(2);
        }
    };

    match action {
        CliAction::PrintVersion => {
            println!("mutara-app-center {APP_VERSION}");
            ExitCode::SUCCESS
        }
        CliAction::PrintHelp => {
            println!(
                "{APP_NAME} ({APP_ID}) v{APP_VERSION}\n\
                 Usage:\n  \
                   mutara-app-center                         Launch GTK4 Application Store\n  \
                   mutara-app-center <file.deb>              Open confirmation dialog for local .deb install\n  \
                   mutara-app-center --page <PAGE>           Open discover|search|categories|installed|updates|queue|settings\n  \
                   mutara-app-center --app-id <ID>           Open specific application details page\n  \
                   mutara-app-center --window-size <WxH>     Override initial window dimensions\n  \
                   mutara-app-center --screenshot-out <PNG>  Render window PNG screenshot and exit\n  \
                   mutara-app-center --status-json           Print machine-readable backend status JSON\n  \
                   mutara-app-center --doctor                Inspect detected backends and XDG paths\n  \
                   mutara-app-center --version               Print version"
            );
            ExitCode::SUCCESS
        }
        CliAction::StatusJson => {
            let settings_store = SettingsStore::default_user_store();
            let cache_store = VersionedCacheStore::default_user_store();
            let backends = default_host_backends(cache_store.cache_dir());
            println!("{}", render_status_json(&backends, &settings_store));
            ExitCode::SUCCESS
        }
        CliAction::Doctor => {
            let settings_store = SettingsStore::default_user_store();
            let cache_store = VersionedCacheStore::default_user_store();
            let backends = default_host_backends(cache_store.cache_dir());
            println!(
                "{}",
                render_doctor_report(&backends, &settings_store, cache_store.cache_dir())
            );
            ExitCode::SUCCESS
        }
        CliAction::LaunchGui(opts) => {
            if run_gui(opts) == 0 {
                ExitCode::SUCCESS
            } else {
                ExitCode::FAILURE
            }
        }
    }
}
