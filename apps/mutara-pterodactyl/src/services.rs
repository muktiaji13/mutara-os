use std::fs;
use std::path::Path;
use std::process::Command;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum GroupKind {
    Panel,
    Wings,
}

#[derive(Debug, Clone, Copy)]
pub struct UnitSpec {
    pub unit: &'static str,
    pub label: &'static str,
    pub group: GroupKind,
}

pub const PANEL_UNITS: &[UnitSpec] = &[
    UnitSpec {
        unit: "mariadb.service",
        label: "MariaDB Database",
        group: GroupKind::Panel,
    },
    UnitSpec {
        unit: "redis-server.service",
        label: "Redis Cache",
        group: GroupKind::Panel,
    },
    UnitSpec {
        unit: "php8.3-fpm.service",
        label: "PHP 8.3 FPM",
        group: GroupKind::Panel,
    },
    UnitSpec {
        unit: "pteroq.service",
        label: "Queue Worker (pteroq)",
        group: GroupKind::Panel,
    },
    UnitSpec {
        unit: "nginx.service",
        label: "Nginx Web (:8000)",
        group: GroupKind::Panel,
    },
];

pub const WINGS_UNITS: &[UnitSpec] = &[
    UnitSpec {
        unit: "containerd.service",
        label: "Containerd Runtime",
        group: GroupKind::Wings,
    },
    UnitSpec {
        unit: "docker.socket",
        label: "Docker Socket",
        group: GroupKind::Wings,
    },
    UnitSpec {
        unit: "docker.service",
        label: "Docker Engine",
        group: GroupKind::Wings,
    },
    UnitSpec {
        unit: "wings.service",
        label: "Pterodactyl Wings (:8080)",
        group: GroupKind::Wings,
    },
];

pub const HELPER_PATH: &str = "/usr/libexec/mutara-ptero-helper";
pub const CGROUP_SYSTEM_SLICE: &str = "/sys/fs/cgroup/system.slice";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UnitReading {
    pub unit: &'static str,
    pub label: &'static str,
    pub active: bool,
    pub state_text: String,
    pub memory_bytes: u64,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct StackSnapshot {
    pub panel_units: Vec<UnitReading>,
    pub wings_units: Vec<UnitReading>,
    pub panel_ram_bytes: u64,
    pub wings_ram_bytes: u64,
    pub panel_online: bool,
    pub wings_online: bool,
}

impl StackSnapshot {
    pub fn total_ram_bytes(&self) -> u64 {
        self.panel_ram_bytes.saturating_add(self.wings_ram_bytes)
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum HelperAction {
    StartPanel,
    StopPanel,
    RestartPanel,
    StartWings,
    StopWings,
    RestartWings,
    StartAll,
    StopAll,
}

impl HelperAction {
    pub fn as_subcommand(self) -> &'static str {
        match self {
            Self::StartPanel => "start-panel",
            Self::StopPanel => "stop-panel",
            Self::RestartPanel => "restart-panel",
            Self::StartWings => "start-wings",
            Self::StopWings => "stop-wings",
            Self::RestartWings => "restart-wings",
            Self::StartAll => "start-all",
            Self::StopAll => "stop-all",
        }
    }

    pub fn display_title(self) -> &'static str {
        match self {
            Self::StartPanel => "Starting Pterodactyl Panel",
            Self::StopPanel => "Stopping Pterodactyl Panel",
            Self::RestartPanel => "Restarting Pterodactyl Panel",
            Self::StartWings => "Starting Wings & Docker Node",
            Self::StopWings => "Stopping Wings & Docker Node",
            Self::RestartWings => "Restarting Wings & Docker Node",
            Self::StartAll => "Starting Full Pterodactyl Stack",
            Self::StopAll => "Stopping All Pterodactyl Services",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ActionOutcome {
    Succeeded(String),
    Cancelled,
    Failed { code: i32, output: String },
}

pub fn read_cgroup_memory_bytes(cgroup_slice_dir: &Path, unit: &str) -> u64 {
    let mem_file = cgroup_slice_dir.join(unit).join("memory.current");
    match fs::read_to_string(mem_file) {
        Ok(raw) => raw.trim().parse::<u64>().unwrap_or(0),
        Err(_) => 0,
    }
}

pub fn parse_stack_snapshot(active_lines: &str, cgroup_slice_dir: &Path) -> StackSnapshot {
    let mut lines = active_lines.lines();

    let mut build_reading = |spec: &UnitSpec| -> UnitReading {
        let raw = lines
            .next()
            .map(str::trim)
            .filter(|s| !s.is_empty())
            .unwrap_or("inactive");
        let active = raw == "active";
        let mem = if active {
            read_cgroup_memory_bytes(cgroup_slice_dir, spec.unit)
        } else {
            0
        };
        let state_text = if active {
            "Active".to_string()
        } else if raw == "failed" {
            "Failed".to_string()
        } else if raw == "activating" {
            "Starting".to_string()
        } else {
            "Stopped".to_string()
        };
        UnitReading {
            unit: spec.unit,
            label: spec.label,
            active,
            state_text,
            memory_bytes: mem,
        }
    };

    let panel_units: Vec<UnitReading> = PANEL_UNITS.iter().map(&mut build_reading).collect();
    let wings_units: Vec<UnitReading> = WINGS_UNITS.iter().map(&mut build_reading).collect();

    let panel_ram_bytes = panel_units.iter().map(|u| u.memory_bytes).sum();
    let wings_ram_bytes = wings_units.iter().map(|u| u.memory_bytes).sum();

    let is_unit_active = |list: &[UnitReading], name: &str| -> bool {
        list.iter().any(|u| u.unit == name && u.active)
    };

    let panel_online = is_unit_active(&panel_units, "mariadb.service")
        && is_unit_active(&panel_units, "redis-server.service")
        && is_unit_active(&panel_units, "php8.3-fpm.service")
        && is_unit_active(&panel_units, "pteroq.service")
        && is_unit_active(&panel_units, "nginx.service");

    let wings_online = is_unit_active(&wings_units, "docker.service")
        && is_unit_active(&wings_units, "wings.service");

    StackSnapshot {
        panel_units,
        wings_units,
        panel_ram_bytes,
        wings_ram_bytes,
        panel_online,
        wings_online,
    }
}

pub fn collect_live_snapshot() -> StackSnapshot {
    let mut cmd = Command::new("systemctl");
    cmd.arg("is-active");
    for spec in PANEL_UNITS.iter().chain(WINGS_UNITS.iter()) {
        cmd.arg(spec.unit);
    }

    let stdout = match cmd.output() {
        Ok(out) => String::from_utf8_lossy(&out.stdout).into_owned(),
        Err(_) => String::new(),
    };
    parse_stack_snapshot(&stdout, Path::new(CGROUP_SYSTEM_SLICE))
}

pub fn classify_exit_status(code: Option<i32>, combined_output: String) -> ActionOutcome {
    match code {
        Some(0) => ActionOutcome::Succeeded(combined_output),
        Some(126) => ActionOutcome::Cancelled,
        Some(127)
            if combined_output.contains("Not authorized")
                || combined_output.contains("Request dismissed") =>
        {
            ActionOutcome::Cancelled
        }
        Some(c) => ActionOutcome::Failed {
            code: c,
            output: combined_output,
        },
        None => ActionOutcome::Failed {
            code: -1,
            output: combined_output,
        },
    }
}

pub fn run_helper_action(action: HelperAction) -> ActionOutcome {
    let sub = action.as_subcommand();
    let is_root = Command::new("id")
        .arg("-u")
        .output()
        .ok()
        .and_then(|o| String::from_utf8(o.stdout).ok())
        .map(|s| s.trim() == "0")
        .unwrap_or(false);

    let result = if is_root {
        Command::new(HELPER_PATH).arg(sub).output()
    } else {
        Command::new("pkexec").arg(HELPER_PATH).arg(sub).output()
    };

    match result {
        Ok(out) => {
            let mut combined = String::from_utf8_lossy(&out.stdout).into_owned();
            let err_txt = String::from_utf8_lossy(&out.stderr);
            if !err_txt.trim().is_empty() {
                if !combined.ends_with('\n') && !combined.is_empty() {
                    combined.push('\n');
                }
                combined.push_str(err_txt.trim_end());
                combined.push('\n');
            }
            classify_exit_status(out.status.code(), combined)
        }
        Err(err) => ActionOutcome::Failed {
            code: -1,
            output: format!("Failed to invoke Polkit helper ({}): {}", HELPER_PATH, err),
        },
    }
}

pub fn format_megabytes(bytes: u64) -> String {
    format!("{:.1} MB", (bytes as f64) / (1024.0 * 1024.0))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::time::{SystemTime, UNIX_EPOCH};

    fn make_temp_dir(name: &str) -> std::path::PathBuf {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let dir = std::env::temp_dir().join(format!("mutara_ptero_test_{}_{}", name, nanos));
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn cgroup_memory_reader_parses_bytes_and_handles_missing_units() {
        let dir = make_temp_dir("cgroup");
        let m_dir = dir.join("mariadb.service");
        fs::create_dir_all(&m_dir).unwrap();
        fs::write(m_dir.join("memory.current"), "104857600\n").unwrap();

        let bad_dir = dir.join("broken.service");
        fs::create_dir_all(&bad_dir).unwrap();
        fs::write(bad_dir.join("memory.current"), "not-a-number\n").unwrap();

        assert_eq!(
            read_cgroup_memory_bytes(&dir, "mariadb.service"),
            104_857_600
        );
        assert_eq!(read_cgroup_memory_bytes(&dir, "docker.socket"), 0);
        assert_eq!(read_cgroup_memory_bytes(&dir, "broken.service"), 0);

        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn parse_stack_snapshot_separates_panel_and_wings_state_and_ram() {
        let dir = make_temp_dir("snap");
        for (unit, bytes) in [
            ("mariadb.service", 80_000_000u64),
            ("redis-server.service", 10_000_000),
            ("php8.3-fpm.service", 40_000_000),
            ("pteroq.service", 35_000_000),
            ("nginx.service", 12_000_000),
        ] {
            let udir = dir.join(unit);
            fs::create_dir_all(&udir).unwrap();
            fs::write(udir.join("memory.current"), format!("{}\n", bytes)).unwrap();
        }

        let lines =
            "active\nactive\nactive\nactive\nactive\ninactive\ninactive\ninactive\ninactive\n";
        let snap = parse_stack_snapshot(lines, &dir);

        assert!(snap.panel_online);
        assert!(!snap.wings_online);
        assert_eq!(snap.panel_ram_bytes, 177_000_000);
        assert_eq!(snap.wings_ram_bytes, 0);
        assert_eq!(snap.panel_units.len(), 5);
        assert_eq!(snap.wings_units.len(), 4);
        assert!(snap.panel_units[4].active);
        assert!(!snap.wings_units[3].active);

        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn classify_exit_status_handles_polkit_cancellation_and_failures() {
        assert_eq!(
            classify_exit_status(
                Some(126),
                "Error executing command as another user: Request dismissed".into()
            ),
            ActionOutcome::Cancelled
        );
        assert_eq!(
            classify_exit_status(Some(127), "Not authorized".into()),
            ActionOutcome::Cancelled
        );
        assert_eq!(
            classify_exit_status(
                Some(127),
                "pkexec: /usr/libexec/mutara-ptero-helper: No such file or directory".into()
            ),
            ActionOutcome::Failed {
                code: 127,
                output: "pkexec: /usr/libexec/mutara-ptero-helper: No such file or directory"
                    .into()
            }
        );
        assert_eq!(
            classify_exit_status(Some(0), "ok".into()),
            ActionOutcome::Succeeded("ok".into())
        );
        assert_eq!(
            classify_exit_status(Some(1), "boom".into()),
            ActionOutcome::Failed {
                code: 1,
                output: "boom".into()
            }
        );
    }

    #[test]
    fn helper_action_subcommands_match_helper_cli() {
        assert_eq!(HelperAction::StartPanel.as_subcommand(), "start-panel");
        assert_eq!(HelperAction::StopPanel.as_subcommand(), "stop-panel");
        assert_eq!(HelperAction::RestartPanel.as_subcommand(), "restart-panel");
        assert_eq!(HelperAction::StartWings.as_subcommand(), "start-wings");
        assert_eq!(HelperAction::StopWings.as_subcommand(), "stop-wings");
        assert_eq!(HelperAction::RestartWings.as_subcommand(), "restart-wings");
        assert_eq!(HelperAction::StartAll.as_subcommand(), "start-all");
        assert_eq!(HelperAction::StopAll.as_subcommand(), "stop-all");
    }

    #[test]
    fn panel_online_requires_pteroq_active() {
        let dir = make_temp_dir("pteroq_check");
        // pteroq (4th line) is inactive while mariadb, redis, php-fpm, nginx are active
        let lines =
            "active\nactive\nactive\ninactive\nactive\ninactive\ninactive\ninactive\ninactive\n";
        let snap = parse_stack_snapshot(lines, &dir);
        assert!(
            !snap.panel_online,
            "panel_online must be false when pteroq.service is inactive"
        );
        let _ = fs::remove_dir_all(&dir);
    }
}
