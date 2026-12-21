// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::ipc::default_ipc_socket_path;
use remote_core::config::ConfigStore;
use std::fs;
use std::os::unix::net::UnixStream;
use std::os::unix::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::thread;
use std::time::{Duration, Instant};

pub const HOST_SYSTEMD_UNIT: &str = "mutara-remote-host.service";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HostServiceState {
    pub unit_active: bool,
    pub unit_enabled: bool,
    pub ipc_reachable: bool,
    pub fallback_pid: Option<u32>,
    pub autostart_supported: bool,
    pub status_note: String,
}

fn runtime_pid_file_path() -> PathBuf {
    default_ipc_socket_path()
        .parent()
        .map(|p| p.join("host.pid"))
        .unwrap_or_else(|| std::env::temp_dir().join("mutara-remote-host.pid"))
}

fn socket_reachable(sock: &Path) -> bool {
    sock.exists() && UnixStream::connect(sock).is_ok()
}

fn pid_is_alive(pid: u32) -> bool {
    if pid == 0 {
        return false;
    }
    let rc = unsafe { libc::kill(pid as libc::pid_t, 0) };
    if rc == 0 {
        return true;
    }
    std::io::Error::last_os_error().raw_os_error() == Some(libc::EPERM)
}

fn read_live_fallback_pid() -> Option<u32> {
    let raw = fs::read_to_string(runtime_pid_file_path()).ok()?;
    let pid = raw.trim().parse::<u32>().ok()?;
    if pid_is_alive(pid) {
        Some(pid)
    } else {
        let _ = fs::remove_file(runtime_pid_file_path());
        None
    }
}

fn run_systemctl_user(args: &[&str]) -> Result<String, String> {
    let out = Command::new("systemctl")
        .arg("--user")
        .args(args)
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("Failed to invoke systemctl: {e}"))?;
    let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
    let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
    if out.status.success() {
        Ok(stdout)
    } else if !stderr.is_empty() {
        Err(stderr)
    } else if !stdout.is_empty() {
        Err(stdout)
    } else {
        Err(format!(
            "systemctl --user exited with status {}",
            out.status
        ))
    }
}

fn unit_file_installed() -> bool {
    let mut dirs = Vec::new();
    if let Ok(xdg) = std::env::var("XDG_CONFIG_HOME") {
        let p = PathBuf::from(xdg);
        if p.is_absolute() {
            dirs.push(p.join("systemd/user"));
        }
    } else if let Ok(home) = std::env::var("HOME") {
        dirs.push(PathBuf::from(home).join(".config/systemd/user"));
    }
    dirs.push(PathBuf::from("/usr/lib/systemd/user"));
    dirs.push(PathBuf::from("/usr/local/lib/systemd/user"));
    dirs.push(PathBuf::from("/etc/systemd/user"));
    dirs.into_iter()
        .any(|d| d.join(HOST_SYSTEMD_UNIT).is_file())
}

fn resolve_host_binary() -> PathBuf {
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            let sibling = dir.join("mutara-remote-host");
            if sibling.is_file() {
                return sibling;
            }
        }
    }
    for candidate in [
        "/usr/bin/mutara-remote-host",
        "/usr/local/bin/mutara-remote-host",
    ] {
        let p = Path::new(candidate);
        if p.is_file() {
            return p.to_path_buf();
        }
    }
    PathBuf::from("mutara-remote-host")
}

/// Imports X11/Wayland session variables into `systemd --user` so screen capture
/// and simulated input continue working when launched as a user service.
pub fn import_graphical_environment() {
    let _ = run_systemctl_user(&[
        "import-environment",
        "DISPLAY",
        "XAUTHORITY",
        "WAYLAND_DISPLAY",
        "XDG_SESSION_TYPE",
        "DBUS_SESSION_BUS_ADDRESS",
    ]);
}

pub fn probe_host_service() -> HostServiceState {
    let sock = default_ipc_socket_path();
    let ipc_reachable = socket_reachable(&sock);
    let fallback_pid = read_live_fallback_pid();

    let unit_active = run_systemctl_user(&["is-active", HOST_SYSTEMD_UNIT])
        .map(|s| s == "active")
        .unwrap_or(false);
    let unit_enabled_res = run_systemctl_user(&["is-enabled", HOST_SYSTEMD_UNIT]);
    let unit_enabled = unit_enabled_res
        .as_deref()
        .map(|s| s == "enabled")
        .unwrap_or(false);
    let bus_usable = run_systemctl_user(&["show-environment"]).is_ok();
    let autostart_supported = bus_usable && unit_file_installed();

    let status_note = if ipc_reachable && unit_active {
        "Running via systemd user service".to_string()
    } else if ipc_reachable && fallback_pid.is_some() {
        "Running via background host process".to_string()
    } else if ipc_reachable {
        "Running (IPC socket ready)".to_string()
    } else if unit_active {
        "Service starting (waiting for IPC socket)".to_string()
    } else {
        "Host daemon stopped".to_string()
    };

    HostServiceState {
        unit_active,
        unit_enabled,
        ipc_reachable,
        fallback_pid,
        autostart_supported,
        status_note,
    }
}

fn ensure_remote_access_enabled() -> Result<(), String> {
    let dir = ConfigStore::default_user_dir().map_err(|e| e.to_string())?;
    let store = ConfigStore::open(dir).map_err(|e| e.to_string())?;
    let mut cfg = store.host_config();
    if !cfg.remote_access_enabled {
        cfg.remote_access_enabled = true;
        store.save_host_config(cfg).map_err(|e| e.to_string())?;
    }
    Ok(())
}

fn wait_for_ipc_ready(sock: &Path, timeout: Duration) -> bool {
    let deadline = Instant::now() + timeout;
    while Instant::now() < deadline {
        if socket_reachable(sock) {
            return true;
        }
        thread::sleep(Duration::from_millis(100));
    }
    socket_reachable(sock)
}

/// Enables remote access in configuration and starts `mutara-remote-host`,
/// preferring `systemd --user` and falling back to a detached `setsid` daemon.
pub fn start_host_service() -> Result<String, String> {
    ensure_remote_access_enabled()?;
    let sock = default_ipc_socket_path();
    if socket_reachable(&sock) {
        return Ok("Host service is already running.".to_string());
    }
    if sock.exists() {
        let _ = fs::remove_file(&sock);
    }

    import_graphical_environment();

    if unit_file_installed()
        && run_systemctl_user(&["daemon-reload"]).is_ok()
        && run_systemctl_user(&["restart", HOST_SYSTEMD_UNIT]).is_ok()
        && wait_for_ipc_ready(&sock, Duration::from_millis(2500))
    {
        return Ok("Started mutara-remote-host systemd user service.".to_string());
    }

    let bin = resolve_host_binary();
    let mut cmd = Command::new(&bin);
    cmd.arg("serve")
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null());
    unsafe {
        cmd.pre_exec(|| {
            libc::setsid();
            Ok(())
        });
    }
    let mut child = cmd
        .spawn()
        .map_err(|e| format!("Failed to spawn '{} serve': {e}", bin.display()))?;
    let pid = child.id();
    let pid_path = runtime_pid_file_path();
    if let Some(parent) = pid_path.parent() {
        let _ = fs::create_dir_all(parent);
    }
    let _ = fs::write(&pid_path, format!("{pid}\n"));

    if wait_for_ipc_ready(&sock, Duration::from_millis(2500)) {
        return Ok(format!("Started host daemon (PID {pid})."));
    }

    match child.try_wait() {
        Ok(Some(status)) => Err(format!(
            "Host daemon exited immediately with status {status}."
        )),
        _ => Err("Host daemon started but IPC socket did not become ready in time.".to_string()),
    }
}

pub fn stop_host_service() -> Result<String, String> {
    let mut stopped_any = false;
    if run_systemctl_user(&["stop", HOST_SYSTEMD_UNIT]).is_ok() {
        stopped_any = true;
    }

    if let Some(pid) = read_live_fallback_pid() {
        unsafe {
            libc::kill(pid as libc::pid_t, libc::SIGTERM);
        }
        let deadline = Instant::now() + Duration::from_millis(1200);
        while Instant::now() < deadline && pid_is_alive(pid) {
            thread::sleep(Duration::from_millis(80));
        }
        if pid_is_alive(pid) {
            unsafe {
                libc::kill(pid as libc::pid_t, libc::SIGKILL);
            }
        }
        stopped_any = true;
    }

    let _ = fs::remove_file(runtime_pid_file_path());
    let sock = default_ipc_socket_path();
    if sock.exists() && !socket_reachable(&sock) {
        let _ = fs::remove_file(&sock);
    }

    if stopped_any || !socket_reachable(&sock) {
        Ok("Host service stopped.".to_string())
    } else {
        Err("Unable to stop running host daemon owned by another process.".to_string())
    }
}

pub fn restart_host_service() -> Result<String, String> {
    let _ = stop_host_service();
    start_host_service()
}

pub fn set_host_autostart(enabled: bool) -> Result<String, String> {
    if !unit_file_installed() {
        return Err("systemd user unit mutara-remote-host.service is not installed.".to_string());
    }
    import_graphical_environment();
    let _ = run_systemctl_user(&["daemon-reload"]);
    let action = if enabled { "enable" } else { "disable" };
    run_systemctl_user(&[action, HOST_SYSTEMD_UNIT])?;
    Ok(if enabled {
        "Enabled auto-start on login (systemd --user).".to_string()
    } else {
        "Disabled auto-start on login.".to_string()
    })
}
