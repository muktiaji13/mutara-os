// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
//
// Desktop Appearance & Multitasking configuration (~/.config/mutara/desktop-ui.conf),
// symlink-safe atomic persistence, RAM Saver mode resolution, and async style reload.

use std::fs;
use std::io::{Read, Write};
use std::os::unix::fs::{OpenOptionsExt, PermissionsExt};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Condvar, Mutex, OnceLock};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum VisualStyle {
    Solid,
    Glass,
}

impl VisualStyle {
    pub fn as_conf_str(self) -> &'static str {
        match self {
            Self::Solid => "solid",
            Self::Glass => "glass",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SwitcherMode {
    Compact,
    LivePreview,
}

impl SwitcherMode {
    pub fn as_conf_str(self) -> &'static str {
        match self {
            Self::Compact => "compact",
            Self::LivePreview => "live_preview",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DesktopLayout {
    MutaraTop,
    MacosDock,
}

impl DesktopLayout {
    pub fn as_conf_str(self) -> &'static str {
        match self {
            Self::MutaraTop => "mutara_top",
            Self::MacosDock => "macos_dock",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DesktopUiConfig {
    pub visual_style: VisualStyle,
    pub switcher_mode: SwitcherMode,
    pub touchpad_gestures: bool,
    pub desktop_layout: DesktopLayout,
}

impl Default for DesktopUiConfig {
    fn default() -> Self {
        Self {
            visual_style: VisualStyle::Solid,
            switcher_mode: SwitcherMode::Compact,
            touchpad_gestures: true,
            desktop_layout: DesktopLayout::MutaraTop,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EffectiveDesktopUi {
    pub style: VisualStyle,
    pub switcher_mode: SwitcherMode,
    pub desktop_layout: DesktopLayout,
    pub needs_compositing: bool,
    pub ram_saver_active: bool,
}

pub const DEFAULT_GLASS_GTK4_CSS_PATH: &str =
    "/usr/share/mutara/design-system/mutara-glass-gtk4.css";

pub const FALLBACK_MUTARA_GLASS_GTK4_CSS: &str = r#"/* MutaraOS Optional Frosted Glass Overlay (GTK4 Native Shells) */
window.mutara-window,
window.mutara-appcenter-window {
  background-color: transparent;
}

.mutara-sidebar {
  background-color: rgba(17, 24, 39, 0.64);
  border-right: 1px solid rgba(148, 163, 184, 0.22);
}

.mc-sidebar {
  background-color: rgba(11, 15, 25, 0.64);
  border-right: 1px solid rgba(148, 163, 184, 0.22);
}

.mc-topbar {
  background-color: rgba(17, 24, 39, 0.68);
  border-bottom: 1px solid rgba(148, 163, 184, 0.22);
}

.mutara-canvas {
  background-color: rgba(11, 15, 25, 0.78);
}

.mc-workspace {
  background-color: rgba(17, 24, 39, 0.78);
}

.surface-card,
.surface-panel,
.st-card,
.st-action-bar {
  background-color: rgba(17, 24, 39, 0.72);
  border-color: rgba(148, 163, 184, 0.22);
}

.mc-card,
.mc-modal-card {
  background-color: rgba(24, 34, 53, 0.72);
  border-color: rgba(148, 163, 184, 0.22);
}

popover.background > contents,
window.dialog,
dialog > box {
  background-color: rgba(17, 24, 39, 0.78);
  border: 1px solid rgba(148, 163, 184, 0.24);
  border-radius: 10px;
}
"#;

fn resolve_xdg_config_mutara_dir() -> PathBuf {
    if let Some(xdg) = std::env::var_os("XDG_CONFIG_HOME") {
        let s = xdg.to_string_lossy().trim().to_string();
        if !s.is_empty() {
            return PathBuf::from(s).join("mutara");
        }
    }
    if let Some(home) = std::env::var_os("HOME") {
        let s = home.to_string_lossy().trim().to_string();
        if !s.is_empty() {
            return PathBuf::from(s).join(".config").join("mutara");
        }
    }
    PathBuf::from("/tmp/mutara-config")
}

pub fn desktop_ui_config_path() -> PathBuf {
    if let Ok(ov) = std::env::var("MUTARA_DESKTOP_UI_CONF") {
        let t = ov.trim();
        if !t.is_empty() {
            return PathBuf::from(t);
        }
    }
    resolve_xdg_config_mutara_dir().join("desktop-ui.conf")
}

pub fn active_profile_path() -> PathBuf {
    if let Ok(ov) = std::env::var("MUTARA_ACTIVE_PROFILE_FILE") {
        let t = ov.trim();
        if !t.is_empty() {
            return PathBuf::from(t);
        }
    }
    resolve_xdg_config_mutara_dir().join("active-profile")
}

pub fn parse_desktop_ui_text(text: &str) -> DesktopUiConfig {
    let mut cfg = DesktopUiConfig::default();
    for raw in text.lines() {
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let Some((k, v)) = line.split_once('=') else {
            continue;
        };
        let key = k.trim();
        let val = v.trim();
        match key {
            "visual_style" => {
                cfg.visual_style = if val.eq_ignore_ascii_case("glass") {
                    VisualStyle::Glass
                } else {
                    VisualStyle::Solid
                };
            }
            "switcher_mode" => {
                cfg.switcher_mode = if val.eq_ignore_ascii_case("live_preview") {
                    SwitcherMode::LivePreview
                } else {
                    SwitcherMode::Compact
                };
            }
            "touchpad_gestures" => {
                cfg.touchpad_gestures = !(val.eq_ignore_ascii_case("false")
                    || val == "0"
                    || val.eq_ignore_ascii_case("no"));
            }
            "desktop_layout" => {
                cfg.desktop_layout = if val.eq_ignore_ascii_case("macos_dock") {
                    DesktopLayout::MacosDock
                } else {
                    DesktopLayout::MutaraTop
                };
            }
            _ => {}
        }
    }
    cfg
}

fn open_regular_nofollow_limited(path: &Path, max_bytes: u64) -> Option<String> {
    let mut opts = fs::OpenOptions::new();
    opts.read(true).custom_flags(libc::O_NOFOLLOW);
    let file = opts.open(path).ok()?;
    let meta = file.metadata().ok()?;
    if !meta.file_type().is_file() || meta.len() > max_bytes {
        return None;
    }
    let mut buf = String::new();
    file.take(max_bytes.saturating_add(1))
        .read_to_string(&mut buf)
        .ok()?;
    if buf.len() as u64 > max_bytes {
        return None;
    }
    Some(buf)
}

pub fn load_desktop_ui_config_from(path: &Path) -> DesktopUiConfig {
    match open_regular_nofollow_limited(path, 64 * 1024) {
        Some(txt) => parse_desktop_ui_text(&txt),
        None => DesktopUiConfig::default(),
    }
}

pub fn load_desktop_ui_config() -> DesktopUiConfig {
    load_desktop_ui_config_from(&desktop_ui_config_path())
}

pub fn save_desktop_ui_config_atomic(path: &Path, cfg: &DesktopUiConfig) -> Result<(), String> {
    static TMP_SEQ: AtomicU64 = AtomicU64::new(0);

    if let Ok(meta) = fs::symlink_metadata(path) {
        if meta.file_type().is_symlink() {
            return Err(format!(
                "Refusing to overwrite symlinked config '{}'",
                path.display()
            ));
        }
    }
    let Some(parent) = path.parent() else {
        return Err("Invalid desktop-ui.conf path without parent directory".to_string());
    };
    fs::create_dir_all(parent)
        .map_err(|e| format!("Failed creating config dir '{}': {e}", parent.display()))?;
    if let Ok(pmeta) = fs::symlink_metadata(parent) {
        if pmeta.file_type().is_symlink() {
            return Err(format!(
                "Refusing to write into symlinked config directory '{}'",
                parent.display()
            ));
        }
    }

    let pid = std::process::id();
    let body = format!(
        "visual_style={}\nswitcher_mode={}\ntouchpad_gestures={}\ndesktop_layout={}\n",
        cfg.visual_style.as_conf_str(),
        cfg.switcher_mode.as_conf_str(),
        if cfg.touchpad_gestures {
            "true"
        } else {
            "false"
        },
        cfg.desktop_layout.as_conf_str()
    );

    let mut tmp_path = None;
    let mut file = None;
    for _ in 0..8 {
        let seq = TMP_SEQ.fetch_add(1, Ordering::Relaxed);
        let candidate = parent.join(format!(".desktop-ui.conf.tmp.{pid}.{seq}"));
        match fs::OpenOptions::new()
            .create_new(true)
            .write(true)
            .custom_flags(libc::O_NOFOLLOW)
            .open(&candidate)
        {
            Ok(f) => {
                tmp_path = Some(candidate);
                file = Some(f);
                break;
            }
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => continue,
            Err(e) => {
                return Err(format!("Failed opening temp desktop-ui.conf: {e}"));
            }
        }
    }
    let (Some(tmp_path), Some(mut file)) = (tmp_path, file) else {
        return Err("Exhausted temporary file names saving desktop-ui.conf".to_string());
    };

    if let Err(e) = (|| -> Result<(), String> {
        file.write_all(body.as_bytes())
            .map_err(|e| format!("Failed writing temp desktop-ui.conf: {e}"))?;
        let _ = file.set_permissions(fs::Permissions::from_mode(0o644));
        file.sync_all()
            .map_err(|e| format!("Failed syncing temp desktop-ui.conf: {e}"))?;
        Ok(())
    })() {
        drop(file);
        let _ = fs::remove_file(&tmp_path);
        return Err(e);
    }
    drop(file);

    if let Err(e) = fs::rename(&tmp_path, path) {
        let _ = fs::remove_file(&tmp_path);
        return Err(format!("Failed persisting desktop-ui.conf atomically: {e}"));
    }
    Ok(())
}

pub fn read_active_profile_name(path: &Path) -> String {
    let Some(txt) = open_regular_nofollow_limited(path, 4096) else {
        return "daily".to_string();
    };
    let trimmed = txt.lines().next().unwrap_or("").trim();
    if trimmed.is_empty() {
        "daily".to_string()
    } else {
        trimmed.to_string()
    }
}

pub fn is_macos_pack_installed() -> bool {
    if let Ok(ov) = std::env::var("MUTARA_MACOS_PACK_INSTALLED") {
        let t = ov.trim();
        if t == "1" || t.eq_ignore_ascii_case("true") || t.eq_ignore_ascii_case("yes") {
            return true;
        }
        if t == "0" || t.eq_ignore_ascii_case("false") || t.eq_ignore_ascii_case("no") {
            return false;
        }
    }
    if let Ok(plank_ov) = std::env::var("MUTARA_PLANK_BIN") {
        let t = plank_ov.trim();
        if !t.is_empty() {
            return Path::new(t).is_file();
        }
    }
    Path::new("/usr/bin/plank").is_file()
}

pub fn resolve_effective_desktop_ui_with_pack(
    cfg: &DesktopUiConfig,
    active_profile: &str,
    macos_pack_installed: bool,
) -> EffectiveDesktopUi {
    let ram_saver = active_profile.trim().eq_ignore_ascii_case("ram-saver");
    let desktop_layout = if cfg.desktop_layout == DesktopLayout::MacosDock && macos_pack_installed {
        DesktopLayout::MacosDock
    } else {
        DesktopLayout::MutaraTop
    };
    if ram_saver {
        EffectiveDesktopUi {
            style: VisualStyle::Solid,
            switcher_mode: SwitcherMode::Compact,
            desktop_layout,
            needs_compositing: false,
            ram_saver_active: true,
        }
    } else {
        EffectiveDesktopUi {
            style: cfg.visual_style,
            switcher_mode: cfg.switcher_mode,
            desktop_layout,
            needs_compositing: cfg.visual_style == VisualStyle::Glass
                || cfg.switcher_mode == SwitcherMode::LivePreview,
            ram_saver_active: false,
        }
    }
}

pub fn resolve_effective_desktop_ui(
    cfg: &DesktopUiConfig,
    active_profile: &str,
) -> EffectiveDesktopUi {
    resolve_effective_desktop_ui_with_pack(cfg, active_profile, is_macos_pack_installed())
}

pub fn load_effective_desktop_ui() -> (DesktopUiConfig, EffectiveDesktopUi) {
    let cfg = load_desktop_ui_config();
    let prof = read_active_profile_name(&active_profile_path());
    let eff = resolve_effective_desktop_ui(&cfg, &prof);
    (cfg, eff)
}

pub fn resolve_glass_gtk4_css_source() -> String {
    if let Ok(ov) = std::env::var("MUTARA_GLASS_GTK4_CSS") {
        let p = Path::new(ov.trim());
        if p.is_file() {
            if let Ok(txt) = fs::read_to_string(p) {
                if !txt.trim().is_empty() {
                    return txt;
                }
            }
        }
    }
    if let Some(data_dir) = std::env::var_os("XDG_DATA_HOME") {
        let p = PathBuf::from(data_dir)
            .join("mutara")
            .join("design-system")
            .join("mutara-glass-gtk4.css");
        if p.is_file() {
            if let Ok(txt) = fs::read_to_string(&p) {
                if !txt.trim().is_empty() {
                    return txt;
                }
            }
        }
    }
    if let Some(home) = std::env::var_os("HOME") {
        let p = PathBuf::from(home)
            .join(".local")
            .join("share")
            .join("mutara")
            .join("design-system")
            .join("mutara-glass-gtk4.css");
        if p.is_file() {
            if let Ok(txt) = fs::read_to_string(&p) {
                if !txt.trim().is_empty() {
                    return txt;
                }
            }
        }
    }
    let sys = Path::new(DEFAULT_GLASS_GTK4_CSS_PATH);
    if sys.is_file() {
        if let Ok(txt) = fs::read_to_string(sys) {
            if !txt.trim().is_empty() {
                return txt;
            }
        }
    }
    FALLBACK_MUTARA_GLASS_GTK4_CSS.to_string()
}

fn resolve_mutara_osd_binary(override_bin: Option<&Path>) -> PathBuf {
    if let Some(p) = override_bin {
        return p.to_path_buf();
    }
    if let Ok(ov) = std::env::var("MUTARA_OSD_BIN") {
        let t = ov.trim();
        if !t.is_empty() {
            return PathBuf::from(t);
        }
    }
    if let Some(home) = std::env::var_os("HOME") {
        let local = PathBuf::from(home)
            .join(".local")
            .join("bin")
            .join("mutara-osd");
        if local.is_file() {
            return local;
        }
    }
    let usr = PathBuf::from("/usr/bin/mutara-osd");
    if usr.is_file() {
        return usr;
    }
    PathBuf::from("mutara-osd")
}

struct ApplyWorkerState {
    pending_bin: Option<PathBuf>,
    worker_running: bool,
}

fn apply_worker_hub() -> &'static (Mutex<ApplyWorkerState>, Condvar) {
    static HUB: OnceLock<(Mutex<ApplyWorkerState>, Condvar)> = OnceLock::new();
    HUB.get_or_init(|| {
        (
            Mutex::new(ApplyWorkerState {
                pending_bin: None,
                worker_running: false,
            }),
            Condvar::new(),
        )
    })
}

pub fn trigger_apply_desktop_style_async(override_bin: Option<&Path>) {
    let bin = resolve_mutara_osd_binary(override_bin);
    let (lock, cvar) = apply_worker_hub();
    let Ok(mut st) = lock.lock() else {
        return;
    };
    st.pending_bin = Some(bin);
    if st.worker_running {
        cvar.notify_one();
        return;
    }
    st.worker_running = true;
    let spawn_res = std::thread::Builder::new()
        .name("mutara-apply-ui".to_string())
        .spawn(move || {
            let (lock, cvar) = apply_worker_hub();
            loop {
                let next_bin = {
                    let Ok(mut st) = lock.lock() else {
                        return;
                    };
                    if let Some(b) = st.pending_bin.take() {
                        b
                    } else {
                        st.worker_running = false;
                        cvar.notify_all();
                        return;
                    }
                };
                let _ = Command::new(&next_bin)
                    .arg("--apply-desktop-style")
                    .status();
            }
        });
    if spawn_res.is_err() {
        st.worker_running = false;
        st.pending_bin = None;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::os::unix::fs::symlink;
    use std::time::{SystemTime, UNIX_EPOCH};

    #[test]
    fn config_roundtrip_symlink_guard_and_ram_saver_resolution() {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let sb = std::env::temp_dir().join(format!("mutara-cfg-desktop-{nanos}"));
        fs::create_dir_all(&sb).unwrap();

        let p = sb.join("desktop-ui.conf");
        assert_eq!(load_desktop_ui_config_from(&p), DesktopUiConfig::default());

        let cfg = DesktopUiConfig {
            visual_style: VisualStyle::Glass,
            switcher_mode: SwitcherMode::LivePreview,
            touchpad_gestures: false,
            desktop_layout: DesktopLayout::MacosDock,
        };
        save_desktop_ui_config_atomic(&p, &cfg).unwrap();
        assert_eq!(load_desktop_ui_config_from(&p), cfg);

        let sym = sb.join("sym-ui.conf");
        symlink(&p, &sym).unwrap();
        assert!(save_desktop_ui_config_atomic(&sym, &cfg).is_err());
        assert_eq!(
            load_desktop_ui_config_from(&sym),
            DesktopUiConfig::default()
        );

        let eff_no_plank = resolve_effective_desktop_ui_with_pack(&cfg, "daily", false);
        assert_eq!(eff_no_plank.desktop_layout, DesktopLayout::MutaraTop);

        let eff_daily = resolve_effective_desktop_ui_with_pack(&cfg, "daily", true);
        assert_eq!(eff_daily.style, VisualStyle::Glass);
        assert_eq!(eff_daily.switcher_mode, SwitcherMode::LivePreview);
        assert_eq!(eff_daily.desktop_layout, DesktopLayout::MacosDock);
        assert!(eff_daily.needs_compositing);
        assert!(!eff_daily.ram_saver_active);

        let solid_live = DesktopUiConfig {
            visual_style: VisualStyle::Solid,
            switcher_mode: SwitcherMode::LivePreview,
            touchpad_gestures: true,
            desktop_layout: DesktopLayout::MutaraTop,
        };
        let eff_solid_live = resolve_effective_desktop_ui(&solid_live, "daily");
        assert_eq!(eff_solid_live.style, VisualStyle::Solid);
        assert_eq!(eff_solid_live.switcher_mode, SwitcherMode::LivePreview);
        assert!(eff_solid_live.needs_compositing);

        let eff_default = resolve_effective_desktop_ui(&DesktopUiConfig::default(), "daily");
        assert!(!eff_default.needs_compositing);

        let eff_rs = resolve_effective_desktop_ui(&cfg, "ram-saver");
        assert_eq!(eff_rs.style, VisualStyle::Solid);
        assert_eq!(eff_rs.switcher_mode, SwitcherMode::Compact);
        assert!(!eff_rs.needs_compositing);
        assert!(eff_rs.ram_saver_active);

        let _ = fs::remove_dir_all(&sb);
    }
}
