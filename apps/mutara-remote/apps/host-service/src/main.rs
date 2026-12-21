// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use mutara_remote_host::ipc::{
    default_ipc_socket_path, send_ipc_command, HostIpcServer, IpcCommand, IpcResponse,
};
use mutara_remote_host::server::HostServer;
use mutara_remote_host::service_ctl::{probe_host_service, start_host_service, stop_host_service};
use remote_core::audit::SecurityAuditLog;
use remote_core::config::ConfigStore;
use remote_core::fs_safe::ensure_current_process_not_root;
use remote_core::identity::IdentityStore;
use remote_core::network::validate_bind_addrs;
use remote_core::permissions::PermissionsMask;
use std::io::{self, Write};
use std::net::SocketAddr;
use std::sync::Arc;
use std::time::Duration;

#[tokio::main]
async fn main() {
    if let Err(err) = ensure_current_process_not_root() {
        eprintln!("Error: {err}");
        std::process::exit(1);
    }

    let args: Vec<String> = std::env::args().skip(1).collect();
    match args.first().map(String::as_str) {
        Some("-h") | Some("--help") => {
            println!(
                "Mutara Remote Host (mutara-remote-host v{})\n\
                 Usage:\n  \
                   mutara-remote-host --version\n  \
                   mutara-remote-host status\n  \
                   mutara-remote-host start\n  \
                   mutara-remote-host stop\n  \
                   mutara-remote-host enable [--bind <IP:PORT>] [--all]\n  \
                   mutara-remote-host disable\n  \
                   mutara-remote-host serve [--pair-shell]\n  \
                   mutara-remote-host devices\n  \
                   mutara-remote-host revoke <DEVICE_ID>",
                env!("CARGO_PKG_VERSION")
            );
        }
        Some("-V") | Some("--version") => {
            println!("mutara-remote-host {}", env!("CARGO_PKG_VERSION"));
        }
        Some("start") => match start_host_service() {
            Ok(msg) => println!("{msg}"),
            Err(e) => {
                eprintln!("Failed to start host service: {e}");
                std::process::exit(1);
            }
        },
        Some("stop") => match stop_host_service() {
            Ok(msg) => println!("{msg}"),
            Err(e) => {
                eprintln!("Failed to stop host service: {e}");
                std::process::exit(1);
            }
        },
        Some("enable") => {
            let Ok(dir) = ConfigStore::default_user_dir() else {
                eprintln!("Error resolving user config directory");
                std::process::exit(1);
            };
            let store = match ConfigStore::open(dir) {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Error opening config: {e}");
                    std::process::exit(1);
                }
            };
            let mut cfg = store.host_config();
            cfg.remote_access_enabled = true;
            let mut idx = 1usize;
            while idx < args.len() {
                match args[idx].as_str() {
                    "--bind" => {
                        if let Some(addr_raw) = args.get(idx + 1) {
                            match addr_raw.parse::<SocketAddr>() {
                                Ok(parsed) => {
                                    if parsed.ip().is_unspecified() {
                                        cfg.allow_all_interfaces = true;
                                    }
                                    cfg.bind_addresses = vec![parsed.to_string()];
                                }
                                Err(e) => {
                                    eprintln!("Invalid --bind address '{addr_raw}': {e}");
                                    std::process::exit(2);
                                }
                            }
                            idx += 2;
                        } else {
                            eprintln!("Missing <IP:PORT> after --bind");
                            std::process::exit(2);
                        }
                    }
                    "--all" => {
                        cfg.allow_all_interfaces = true;
                        cfg.bind_addresses = vec![format!("0.0.0.0:{}", cfg.default_port)];
                        idx += 1;
                    }
                    unknown => {
                        eprintln!("Unknown enable flag '{unknown}'");
                        std::process::exit(2);
                    }
                }
            }
            if let Err(e) = store.save_host_config(cfg.clone()) {
                eprintln!("Error saving config: {e}");
                std::process::exit(1);
            }
            println!("Remote access enabled on {:?}", cfg.bind_addresses);
        }
        Some("disable") => {
            if let Ok(dir) = ConfigStore::default_user_dir() {
                if let Ok(store) = ConfigStore::open(dir) {
                    let mut cfg = store.host_config();
                    cfg.remote_access_enabled = false;
                    let _ = store.save_host_config(cfg);
                    println!("Remote access disabled.");
                    return;
                }
            }
            std::process::exit(1);
        }
        Some("status") => {
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(store) = ConfigStore::open(dir.clone()) else {
                std::process::exit(1);
            };
            let Ok(id) = IdentityStore::load_or_create_prefer_keyring(&dir, "host") else {
                std::process::exit(1);
            };
            let cfg = store.host_config();
            let svc = probe_host_service();
            println!("Mutara Remote Host");
            println!("  Device ID     : {}", id.device_id());
            println!("  SPKI SHA-256  : {}", id.spki_sha256_hex());
            println!("  Enabled       : {}", cfg.remote_access_enabled);
            println!("  Service State : {}", svc.status_note);
            println!("  Autostart     : {}", svc.unit_enabled);
            println!("  Bind Addrs    : {:?}", cfg.bind_addresses);
            println!("  Paired Count  : {}", store.active_paired_count());
        }
        Some("devices") => {
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(store) = ConfigStore::open(dir) else {
                std::process::exit(1);
            };
            for (rec, mask) in store.list_devices() {
                println!(
                    "{} | name='{}' | revoked={} | perms=0x{:02x}",
                    rec.device_id,
                    rec.name,
                    rec.revoked,
                    mask.bits()
                );
            }
        }
        Some("revoke") => {
            let Some(dev_id) = args.get(1) else {
                eprintln!("Usage: mutara-remote-host revoke <DEVICE_ID>");
                std::process::exit(2);
            };
            let sock = default_ipc_socket_path();
            if let Ok(resp) = send_ipc_command(
                &sock,
                &IpcCommand::RevokeDevice {
                    device_id: dev_id.clone(),
                },
            )
            .await
            {
                match resp {
                    IpcResponse::Ok => {
                        println!("Revoked device '{dev_id}' via live host daemon.");
                        return;
                    }
                    IpcResponse::Error { message } => {
                        eprintln!("Daemon revoke error: {message}");
                        std::process::exit(1);
                    }
                    _ => {}
                }
            }
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(store) = ConfigStore::open(dir) else {
                std::process::exit(1);
            };
            match store.revoke_device(dev_id) {
                Ok(Some(_)) => println!("Revoked device '{dev_id}'."),
                Ok(None) => eprintln!("Device '{dev_id}' not found."),
                Err(e) => {
                    eprintln!("Error: {e}");
                    std::process::exit(1);
                }
            }
        }
        Some("serve") => {
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let store = match ConfigStore::open(dir.clone()) {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Config error: {e}");
                    std::process::exit(1);
                }
            };
            let cfg = store.host_config();
            if !cfg.remote_access_enabled {
                eprintln!("Remote access is disabled. Run 'mutara-remote-host enable' first.");
                std::process::exit(1);
            }
            let bind_s = cfg
                .bind_addresses
                .first()
                .cloned()
                .unwrap_or_else(|| "127.0.0.1:49420".to_string());
            let addr: SocketAddr = match bind_s.parse() {
                Ok(a) => a,
                Err(e) => {
                    eprintln!("Invalid bind address '{bind_s}': {e}");
                    std::process::exit(1);
                }
            };
            if let Err(e) = validate_bind_addrs(&[addr], cfg.allow_all_interfaces) {
                eprintln!("Bind policy error: {e}");
                std::process::exit(1);
            }
            let host_id = match IdentityStore::load_or_create_prefer_keyring(&dir, "host") {
                Ok(id) => id,
                Err(e) => {
                    eprintln!("Identity error: {e}");
                    std::process::exit(1);
                }
            };
            let audit = match SecurityAuditLog::open(dir.join("logs/security.log")) {
                Ok(a) => a,
                Err(e) => {
                    eprintln!("Audit log error: {e}");
                    std::process::exit(1);
                }
            };
            let srv = match HostServer::bind_with_store(addr, host_id.clone(), store, audit).await {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Bind error: {e}");
                    std::process::exit(1);
                }
            };
            let ctrl = srv.controller();
            ctrl.enable_desktop_dialog_fallback(true);
            if args.iter().any(|a| a == "--pair-shell") {
                let ticket = ctrl.issue_pairing_code(Duration::from_secs(180));
                println!("One-time Pairing Code (180s): {}", ticket.code);
                ctrl.set_pairing_approver(Arc::new(|req| {
                    print!(
                        "Approve pairing from '{}' ({}, SAS={}) for Shell? [y/N]: ",
                        req.client_name, req.client_device_id, req.sas_6char
                    );
                    let _ = io::stdout().flush();
                    let mut ans = String::new();
                    if io::stdin().read_line(&mut ans).is_ok()
                        && ans.trim().eq_ignore_ascii_case("y")
                    {
                        Some(
                            PermissionsMask::SHELL
                                | PermissionsMask::FILE_READ
                                | PermissionsMask::FILE_WRITE,
                        )
                    } else {
                        None
                    }
                }));
            }
            let sock_path = default_ipc_socket_path();
            if let Ok(ipc) = HostIpcServer::bind(&sock_path, ctrl) {
                tokio::spawn(async move {
                    let _ = ipc.serve().await;
                });
            }
            println!(
                "Listening on {} | device_id={}",
                srv.local_addr(),
                host_id.device_id()
            );

            let mut sigterm =
                tokio::signal::unix::signal(tokio::signal::unix::SignalKind::terminate()).ok();
            let serve_res = tokio::select! {
                res = srv.serve() => res.map_err(|e| e.to_string()),
                _ = tokio::signal::ctrl_c() => Ok(()),
                _ = async {
                    if let Some(ref mut sig) = sigterm {
                        sig.recv().await;
                    } else {
                        std::future::pending::<()>().await;
                    }
                } => Ok(()),
            };
            let _ = std::fs::remove_file(&sock_path);
            if let Err(e) = serve_res {
                eprintln!("Host server stopped: {e}");
                std::process::exit(1);
            }
        }
        None => {
            eprintln!("Remote access is disabled by default. Run 'mutara-remote-host --help'.");
        }
        Some(other) => {
            eprintln!("Unknown command '{other}'. Run 'mutara-remote-host --help'.");
            std::process::exit(2);
        }
    }
}
