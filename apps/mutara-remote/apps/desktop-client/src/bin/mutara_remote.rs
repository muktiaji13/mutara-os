// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use mutara_remote_client::client_conn::RemoteClientSession;
use remote_core::config::ConfigStore;
use remote_core::fs_safe::{ensure_current_process_not_root, write_regular_file_atomic};
use remote_core::identity::IdentityStore;
use remote_core::network::discover_network_interfaces;
use remote_core::transfer::OverwritePolicy;
use std::io::{Read, Write};
use std::net::SocketAddr;
use std::path::Path;

struct RawTermiosGuard {
    fd: libc::c_int,
    orig: Option<libc::termios>,
}

impl RawTermiosGuard {
    fn enter_stdin() -> Self {
        let fd = libc::STDIN_FILENO;
        if unsafe { libc::isatty(fd) } != 1 {
            return Self { fd, orig: None };
        }
        let mut orig: libc::termios = unsafe { std::mem::zeroed() };
        if unsafe { libc::tcgetattr(fd, &mut orig) } != 0 {
            return Self { fd, orig: None };
        }
        let mut raw = orig;
        unsafe {
            libc::cfmakeraw(&mut raw);
            let _ = libc::tcsetattr(fd, libc::TCSANOW, &raw);
        }
        Self {
            fd,
            orig: Some(orig),
        }
    }
}

impl Drop for RawTermiosGuard {
    fn drop(&mut self) {
        if let Some(orig) = &self.orig {
            unsafe {
                let _ = libc::tcsetattr(self.fd, libc::TCSANOW, orig);
            }
        }
    }
}

fn query_local_tty_size() -> (u16, u16) {
    let mut ws: libc::winsize = unsafe { std::mem::zeroed() };
    if unsafe { libc::ioctl(libc::STDOUT_FILENO, libc::TIOCGWINSZ, &mut ws) } == 0
        && ws.ws_col > 0
        && ws.ws_row > 0
    {
        (ws.ws_col, ws.ws_row)
    } else {
        (80, 24)
    }
}

#[tokio::main]
async fn main() {
    if let Err(err) = ensure_current_process_not_root() {
        eprintln!("Error: {err}");
        std::process::exit(1);
    }

    let args: Vec<String> = std::env::args().skip(1).collect();
    match args.first().map(String::as_str) {
        None | Some("-h") | Some("--help") => {
            println!(
                "Mutara Remote CLI (mutara-remote v{})\n\
                 Usage:\n  \
                   mutara-remote --version\n  \
                   mutara-remote doctor\n  \
                   mutara-remote identity\n  \
                   mutara-remote pair <HOST_IP:PORT> <PAIRING_CODE> [CLIENT_NAME]\n  \
                   mutara-remote ping <HOST_IP:PORT> <HOST_SPKI_SHA256>\n  \
                   mutara-remote shell <HOST_IP:PORT> <HOST_SPKI_SHA256>\n  \
                   mutara-remote upload <HOST_IP:PORT> <HOST_SPKI_SHA256> <LOCAL_FILE> [--rename]\n  \
                   mutara-remote download <HOST_IP:PORT> <HOST_SPKI_SHA256> <REMOTE_REL_PATH> <LOCAL_OUT>",
                env!("CARGO_PKG_VERSION")
            );
        }
        Some("doctor") | Some("interfaces") => {
            println!("Mutara Remote - Network & Environment Diagnostics");
            match discover_network_interfaces() {
                Ok(ifaces) => {
                    for iface in ifaces {
                        let ips: Vec<String> =
                            iface.addrs.iter().map(ToString::to_string).collect();
                        println!(
                            "  [{:<11}] {:<12} -> {}",
                            iface.kind.label(),
                            iface.name,
                            ips.join(", ")
                        );
                    }
                }
                Err(e) => {
                    eprintln!("Error discovering interfaces: {e}");
                    std::process::exit(1);
                }
            }
        }
        Some("-V") | Some("--version") => {
            println!("mutara-remote {}", env!("CARGO_PKG_VERSION"));
        }
        Some("identity") | Some("keygen") => {
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            match IdentityStore::load_or_create_prefer_keyring(&dir, "client") {
                Ok(id) => {
                    println!("device_id={}", id.device_id());
                    println!("spki_sha256={}", id.spki_sha256_hex());
                }
                Err(e) => {
                    eprintln!("Error: {e}");
                    std::process::exit(1);
                }
            }
        }
        Some("pair") => {
            let Some(addr_s) = args.get(1) else {
                eprintln!("Error: 'pair' requires <HOST_IP:PORT> <PAIRING_CODE>");
                std::process::exit(2);
            };
            let Some(code) = args.get(2) else {
                eprintln!("Error: 'pair' requires <HOST_IP:PORT> <PAIRING_CODE>");
                std::process::exit(2);
            };
            let name = args
                .get(3)
                .cloned()
                .unwrap_or_else(|| "Mutara-Client".to_string());
            let Ok(addr) = addr_s.parse::<SocketAddr>() else {
                eprintln!("Invalid address '{addr_s}'");
                std::process::exit(2);
            };
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(client_id) = IdentityStore::load_or_create_prefer_keyring(&dir, "client") else {
                std::process::exit(1);
            };
            match RemoteClientSession::pair_with_code(addr, &client_id, &name, code).await {
                Ok(out) => {
                    println!("Paired successfully!");
                    println!("  Host ID      : {}", out.host_device_id);
                    println!("  Host Name    : {}", out.host_name);
                    println!("  Host SPKI    : {}", out.host_spki_sha256);
                    println!("  SAS (6-char) : {}", out.sas_6char);
                    println!("  Permissions  : {:?}", out.granted_permissions);
                }
                Err(e) => {
                    eprintln!("Pairing failed: {e}");
                    std::process::exit(1);
                }
            }
        }
        Some("ping") => {
            let (Some(addr_s), Some(spki)) = (args.get(1), args.get(2)) else {
                eprintln!("Usage: mutara-remote ping <HOST_IP:PORT> <HOST_SPKI_SHA256>");
                std::process::exit(2);
            };
            let Ok(addr) = addr_s.parse::<SocketAddr>() else {
                eprintln!("Invalid address '{addr_s}'");
                std::process::exit(2);
            };
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(client_id) = IdentityStore::load_or_create_prefer_keyring(&dir, "client") else {
                std::process::exit(1);
            };
            let sess = match RemoteClientSession::connect_pinned(addr, &client_id, spki).await {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Connect failed: {e}");
                    std::process::exit(1);
                }
            };
            match sess.ping_rtt().await {
                Ok(rtt) => {
                    println!("Pong from {} in {:.2} ms", addr, rtt.as_secs_f64() * 1000.0);
                    sess.close().await;
                }
                Err(e) => {
                    eprintln!("Ping failed: {e}");
                    sess.close().await;
                    std::process::exit(1);
                }
            }
        }
        Some("shell") => {
            let (Some(addr_s), Some(spki)) = (args.get(1), args.get(2)) else {
                eprintln!("Usage: mutara-remote shell <HOST_IP:PORT> <HOST_SPKI_SHA256>");
                std::process::exit(2);
            };
            let Ok(addr) = addr_s.parse::<SocketAddr>() else {
                eprintln!("Invalid address '{addr_s}'");
                std::process::exit(2);
            };
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(client_id) = IdentityStore::load_or_create_prefer_keyring(&dir, "client") else {
                std::process::exit(1);
            };
            let sess = match RemoteClientSession::connect_pinned(addr, &client_id, spki).await {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Connect failed: {e}");
                    std::process::exit(1);
                }
            };
            let (cols, rows) = query_local_tty_size();
            let mut shell = match sess.open_shell(cols, rows, "xterm-256color").await {
                Ok(sh) => sh,
                Err(e) => {
                    eprintln!("Shell open failed: {e}");
                    sess.close().await;
                    std::process::exit(1);
                }
            };

            let _termios = RawTermiosGuard::enter_stdin();
            let (in_tx, mut in_rx) = tokio::sync::mpsc::unbounded_channel::<Vec<u8>>();
            std::thread::spawn(move || {
                let mut stdin = std::io::stdin().lock();
                let mut buf = [0u8; 4096];
                while let Ok(n) = stdin.read(&mut buf) {
                    if n == 0 {
                        break;
                    }
                    if in_tx.send(buf[..n].to_vec()).is_err() {
                        break;
                    }
                }
            });

            loop {
                tokio::select! {
                    maybe_in = in_rx.recv() => {
                        match maybe_in {
                            Some(data) => {
                                if shell.write_input(&data).await.is_err() {
                                    break;
                                }
                            }
                            None => break,
                        }
                    }
                    maybe_out = shell.next_output() => {
                        match maybe_out {
                            Some(bytes) => {
                                let mut out = std::io::stdout().lock();
                                let _ = out.write_all(&bytes);
                                let _ = out.flush();
                            }
                            None => break,
                        }
                    }
                }
            }
            drop(shell);
            sess.close().await;
        }
        Some("upload") => {
            let (Some(addr_s), Some(spki), Some(local_p)) = (args.get(1), args.get(2), args.get(3))
            else {
                eprintln!(
                    "Usage: mutara-remote upload <HOST_IP:PORT> <HOST_SPKI_SHA256> <LOCAL_FILE> [--rename]"
                );
                std::process::exit(2);
            };
            let Ok(addr) = addr_s.parse::<SocketAddr>() else {
                eprintln!("Invalid address '{addr_s}'");
                std::process::exit(2);
            };
            let policy = if args.iter().any(|a| a == "--rename") {
                OverwritePolicy::RenameUnique
            } else {
                OverwritePolicy::RejectIfExists
            };
            let p = Path::new(local_p);
            let Some(fname) = p.file_name().and_then(|s| s.to_str()) else {
                eprintln!("Invalid local file path '{local_p}'");
                std::process::exit(2);
            };
            let bytes = match std::fs::read(p) {
                Ok(b) => b,
                Err(e) => {
                    eprintln!("Read failed: {e}");
                    std::process::exit(1);
                }
            };
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(client_id) = IdentityStore::load_or_create_prefer_keyring(&dir, "client") else {
                std::process::exit(1);
            };
            let sess = match RemoteClientSession::connect_pinned(addr, &client_id, spki).await {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Connect failed: {e}");
                    std::process::exit(1);
                }
            };
            match sess.upload_bytes(fname, &bytes, policy).await {
                Ok(saved) => {
                    println!("Uploaded {} bytes as '{}'", bytes.len(), saved);
                    sess.close().await;
                }
                Err(e) => {
                    eprintln!("Upload failed: {e}");
                    sess.close().await;
                    std::process::exit(1);
                }
            }
        }
        Some("download") => {
            let (Some(addr_s), Some(spki), Some(rel_p), Some(out_p)) =
                (args.get(1), args.get(2), args.get(3), args.get(4))
            else {
                eprintln!(
                    "Usage: mutara-remote download <HOST_IP:PORT> <HOST_SPKI_SHA256> <REMOTE_REL_PATH> <LOCAL_OUT>"
                );
                std::process::exit(2);
            };
            let Ok(addr) = addr_s.parse::<SocketAddr>() else {
                eprintln!("Invalid address '{addr_s}'");
                std::process::exit(2);
            };
            let Ok(dir) = ConfigStore::default_user_dir() else {
                std::process::exit(1);
            };
            let Ok(client_id) = IdentityStore::load_or_create_prefer_keyring(&dir, "client") else {
                std::process::exit(1);
            };
            let sess = match RemoteClientSession::connect_pinned(addr, &client_id, spki).await {
                Ok(s) => s,
                Err(e) => {
                    eprintln!("Connect failed: {e}");
                    std::process::exit(1);
                }
            };
            match sess.download_bytes(rel_p).await {
                Ok(data) => {
                    let dst = Path::new(out_p);
                    let parent = dst
                        .parent()
                        .filter(|p| !p.as_os_str().is_empty())
                        .unwrap_or_else(|| Path::new("."));
                    let Some(fname) = dst.file_name().and_then(|s| s.to_str()) else {
                        eprintln!("Invalid destination '{out_p}'");
                        sess.close().await;
                        std::process::exit(2);
                    };
                    if let Err(e) = write_regular_file_atomic(parent, fname, &data, 0o600, 0o700) {
                        eprintln!("Write failed: {e}");
                        sess.close().await;
                        std::process::exit(1);
                    }
                    println!("Downloaded {} bytes -> {}", data.len(), out_p);
                    sess.close().await;
                }
                Err(e) => {
                    eprintln!("Download failed: {e}");
                    sess.close().await;
                    std::process::exit(1);
                }
            }
        }
        Some(other) => {
            eprintln!("Unknown subcommand '{other}'. Run 'mutara-remote --help'.");
            std::process::exit(2);
        }
    }
}
