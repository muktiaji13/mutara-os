// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors
//
// Centralized Mutara OS Design System token loader (Slate Dark) with safe fallback.

use gtk4::gio::prelude::{FileExt as _, FileMonitorExt as _};
use gtk4::{gdk, gio, glib};
use std::cell::{Cell, RefCell};
use std::fs;
use std::path::{Path, PathBuf};

pub const DEFAULT_TOKENS_CSS_PATH: &str = "/usr/share/mutara/design-system/tokens.css";
pub const DEFAULT_GLASS_GTK4_CSS_PATH: &str =
    "/usr/share/mutara/design-system/mutara-glass-gtk4.css";

const FALLBACK_MUTARA_GLASS_GTK4_CSS: &str = r#"/* MutaraOS Optional Frosted Glass Overlay (GTK4 Native Shells) */
window.mutara-window,
window.mutara-appcenter-window {
  background-color: transparent;
}

.mutara-sidebar {
  background-color: rgba(17, 24, 39, 0.80);
  border-right: 1px solid rgba(148, 163, 184, 0.20);
}

.mc-sidebar {
  background-color: rgba(11, 15, 25, 0.80);
  border-right: 1px solid rgba(148, 163, 184, 0.20);
}

.mc-topbar {
  background-color: rgba(17, 24, 39, 0.84);
  border-bottom: 1px solid rgba(148, 163, 184, 0.18);
}

.mutara-canvas {
  background-color: rgba(11, 15, 25, 0.94);
}

.mc-workspace {
  background-color: rgba(17, 24, 39, 0.94);
}

.surface-card,
.surface-panel,
.st-card,
.st-action-bar {
  background-color: rgba(17, 24, 39, 0.86);
  border-color: rgba(148, 163, 184, 0.18);
}

.mc-card,
.mc-modal-card {
  background-color: rgba(24, 34, 53, 0.86);
  border-color: rgba(148, 163, 184, 0.18);
}

popover.background > contents,
window.dialog,
dialog > box {
  background-color: rgba(17, 24, 39, 0.90);
  border: 1px solid rgba(148, 163, 184, 0.22);
  border-radius: 10px;
}
"#;

const FALLBACK_MUTARA_TOKENS_CSS: &str = r#"
@define-color bg_primary #0B0F19;
@define-color bg_surface #111827;
@define-color bg_elevated #182235;
@define-color bg_hover #1E293B;
@define-color bg_active #243247;
@define-color glass_panel alpha(@bg_primary, 0.9);
@define-color glass_floating alpha(@bg_surface, 0.94);
@define-color accent_primary #2563EB;
@define-color accent_primary_hover #3B82F6;
@define-color accent_primary_active #1D4ED8;
@define-color accent_subtle alpha(@accent_primary, 0.18);
@define-color accent_secondary #06B6D4;
@define-color fg_primary #F1F5F9;
@define-color fg_secondary #94A3B8;
@define-color fg_disabled #64748B;
@define-color fg_on_accent #F8FAFC;
@define-color border_subtle #1E293B;
@define-color border_control #334155;
@define-color border_focus #3B82F6;
@define-color border_glass alpha(@fg_secondary, 0.16);
@define-color danger_color #DC2626;
@define-color danger_hover #EF4444;
@define-color success_color #10B981;
@define-color warning_color #D97706;
@define-color theme_bg_color @bg_primary;
@define-color theme_fg_color @fg_primary;
@define-color theme_base_color @bg_surface;
@define-color theme_text_color @fg_primary;
@define-color theme_selected_bg_color @accent_primary;
@define-color theme_selected_fg_color @fg_on_accent;
@define-color insensitive_bg_color @bg_surface;
@define-color insensitive_fg_color @fg_disabled;
@define-color borders @border_subtle;
"#;

const APP_STYLE_CSS: &str = include_str!("../../resources/style.css");

pub fn resolve_tokens_css() -> (String, bool) {
    if let Ok(env_path) = std::env::var("MUTARA_TOKENS_CSS") {
        let trimmed = env_path.trim();
        if !trimmed.is_empty() {
            if let Ok(data) = fs::read_to_string(trimmed) {
                if !data.trim().is_empty() {
                    return (data, true);
                }
            }
        }
    }
    let system_path = Path::new(DEFAULT_TOKENS_CSS_PATH);
    if system_path.is_file() {
        if let Ok(data) = fs::read_to_string(system_path) {
            if !data.trim().is_empty() {
                return (data, true);
            }
        }
    }
    (FALLBACK_MUTARA_TOKENS_CSS.to_string(), false)
}

thread_local! {
    static APP_GLASS_PROVIDER: RefCell<Option<gtk4::CssProvider>> = const { RefCell::new(None) };
    static APP_GLASS_ACTIVE: Cell<bool> = const { Cell::new(false) };
    static APP_GLASS_MONITORS: RefCell<Vec<gio::FileMonitor>> = const { RefCell::new(Vec::new()) };
}

fn resolve_mutara_config_dir() -> PathBuf {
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

fn read_desktop_glass_requested() -> bool {
    let conf_path = if let Ok(ov) = std::env::var("MUTARA_DESKTOP_UI_CONF") {
        let t = ov.trim();
        if !t.is_empty() {
            PathBuf::from(t)
        } else {
            resolve_mutara_config_dir().join("desktop-ui.conf")
        }
    } else {
        resolve_mutara_config_dir().join("desktop-ui.conf")
    };
    let Ok(meta) = fs::symlink_metadata(&conf_path) else {
        return false;
    };
    if meta.file_type().is_symlink() || !meta.file_type().is_file() || meta.len() > 64 * 1024 {
        return false;
    }
    let Ok(txt) = fs::read_to_string(&conf_path) else {
        return false;
    };
    let mut requested = false;
    for raw in txt.lines() {
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        if let Some((k, v)) = line.split_once('=') {
            if k.trim() == "visual_style" {
                requested = v.trim().eq_ignore_ascii_case("glass");
            }
        }
    }
    requested
}

fn read_ram_saver_active() -> bool {
    let prof_path = if let Ok(ov) = std::env::var("MUTARA_ACTIVE_PROFILE_FILE") {
        let t = ov.trim();
        if !t.is_empty() {
            PathBuf::from(t)
        } else {
            resolve_mutara_config_dir().join("active-profile")
        }
    } else {
        resolve_mutara_config_dir().join("active-profile")
    };
    let Ok(meta) = fs::symlink_metadata(&prof_path) else {
        return false;
    };
    if meta.file_type().is_symlink() || !meta.file_type().is_file() || meta.len() > 4096 {
        return false;
    }
    fs::read_to_string(&prof_path)
        .map(|s| {
            s.lines()
                .next()
                .unwrap_or("")
                .trim()
                .eq_ignore_ascii_case("ram-saver")
        })
        .unwrap_or(false)
}

fn resolve_glass_gtk4_css_source() -> String {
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

pub fn resolve_effective_glass_css() -> Option<String> {
    if read_desktop_glass_requested() && !read_ram_saver_active() {
        Some(resolve_glass_gtk4_css_source())
    } else {
        None
    }
}

pub fn reload_mutara_app_center_glass_css() -> bool {
    let glass_opt = resolve_effective_glass_css();
    let active = glass_opt.is_some();
    APP_GLASS_ACTIVE.set(active);
    let Some(display) = gdk::Display::default() else {
        return active;
    };
    APP_GLASS_PROVIDER.with(|slot| {
        let mut guard = slot.borrow_mut();
        let provider = guard.get_or_insert_with(|| {
            let p = gtk4::CssProvider::new();
            gtk4::style_context_add_provider_for_display(
                &display,
                &p,
                gtk4::STYLE_PROVIDER_PRIORITY_USER + 2,
            );
            p
        });
        #[allow(deprecated)]
        provider.load_from_data(glass_opt.as_deref().unwrap_or(""));
    });
    active
}

pub fn load_mutara_app_center_css() {
    if let Some(settings) = gtk4::Settings::default() {
        settings.set_gtk_application_prefer_dark_theme(true);
    }

    let Some(display) = gdk::Display::default() else {
        return;
    };

    let (tokens_css, _) = resolve_tokens_css();
    let tokens_provider = gtk4::CssProvider::new();
    #[allow(deprecated)]
    tokens_provider.load_from_data(&tokens_css);
    gtk4::style_context_add_provider_for_display(
        &display,
        &tokens_provider,
        gtk4::STYLE_PROVIDER_PRIORITY_USER,
    );

    let app_provider = gtk4::CssProvider::new();
    #[allow(deprecated)]
    app_provider.load_from_data(APP_STYLE_CSS);
    gtk4::style_context_add_provider_for_display(
        &display,
        &app_provider,
        gtk4::STYLE_PROVIDER_PRIORITY_USER + 1,
    );

    let _ = reload_mutara_app_center_glass_css();
    ensure_desktop_ui_monitors();
}

fn desktop_conf_path() -> PathBuf {
    if let Ok(ov) = std::env::var("MUTARA_DESKTOP_UI_CONF") {
        let t = ov.trim();
        if !t.is_empty() {
            return PathBuf::from(t);
        }
    }
    resolve_mutara_config_dir().join("desktop-ui.conf")
}

fn active_profile_file_path() -> PathBuf {
    if let Ok(ov) = std::env::var("MUTARA_ACTIVE_PROFILE_FILE") {
        let t = ov.trim();
        if !t.is_empty() {
            return PathBuf::from(t);
        }
    }
    resolve_mutara_config_dir().join("active-profile")
}

fn ensure_desktop_ui_monitors() {
    APP_GLASS_MONITORS.with(|slot| {
        let mut mons = slot.borrow_mut();
        mons.clear();
        let conf_p = desktop_conf_path();
        let prof_p = active_profile_file_path();
        let mut watch_dirs = Vec::new();
        for p in [&conf_p, &prof_p] {
            if let Some(dir) = p.parent() {
                if !dir.as_os_str().is_empty() && !watch_dirs.iter().any(|d| d == dir) {
                    watch_dirs.push(dir.to_path_buf());
                }
            }
        }
        let conf_name = conf_p
            .file_name()
            .map(|n| n.to_os_string())
            .unwrap_or_default();
        let prof_name = prof_p
            .file_name()
            .map(|n| n.to_os_string())
            .unwrap_or_default();
        for dir in watch_dirs {
            let gdir = gio::File::for_path(&dir);
            if let Ok(mon) =
                gdir.monitor_directory(gio::FileMonitorFlags::NONE, gio::Cancellable::NONE)
            {
                let c_name = conf_name.clone();
                let p_name = prof_name.clone();
                mon.connect_changed(move |_m, file, other_file, _ev| {
                    let matches_target = |f: &gio::File| {
                        f.basename()
                            .and_then(|b| b.file_name().map(|n| n.to_os_string()))
                            .is_some_and(|n| n == c_name || n == p_name)
                    };
                    if matches_target(file) || other_file.is_some_and(matches_target) {
                        glib::idle_add_local_once(|| {
                            let _ = reload_mutara_app_center_glass_css();
                        });
                    }
                });
                mons.push(mon);
            }
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::time::{SystemTime, UNIX_EPOCH};

    #[test]
    fn glass_overlay_tracks_desktop_ui_and_ram_saver() {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let sb = std::env::temp_dir().join(format!("mutara-app-glass-test-{nanos}"));
        fs::create_dir_all(&sb).unwrap();

        let conf = sb.join("desktop-ui.conf");
        let prof = sb.join("active-profile");
        let glass_css_file = sb.join("mutara-glass-gtk4.css");
        fs::write(
            &glass_css_file,
            ".mc-sidebar { background-color: rgba(11, 15, 25, 0.80); }\n",
        )
        .unwrap();

        std::env::set_var("MUTARA_DESKTOP_UI_CONF", &conf);
        std::env::set_var("MUTARA_ACTIVE_PROFILE_FILE", &prof);
        std::env::set_var("MUTARA_GLASS_GTK4_CSS", &glass_css_file);

        // 1. Missing config defaults to Solid (no glass overlay)
        assert!(resolve_effective_glass_css().is_none());

        // 2. Enabling visual_style=glass under daily profile returns compiled glass CSS
        fs::write(
            &conf,
            "visual_style=glass\nswitcher_mode=live_preview\ntouchpad_gestures=true\n",
        )
        .unwrap();
        fs::write(&prof, "daily\n").unwrap();
        let css = resolve_effective_glass_css().expect("glass mode must return CSS overlay");
        assert!(css.contains("rgba(11, 15, 25, 0.80)"));

        // 3. RAM Saver temporarily forces Solid (disables glass CSS without erasing desktop-ui.conf)
        fs::write(&prof, "ram-saver\n").unwrap();
        assert!(resolve_effective_glass_css().is_none());
        assert!(fs::read_to_string(&conf)
            .unwrap()
            .contains("visual_style=glass"));

        // 4. Duplicate visual_style entries use last-wins semantics cleanly
        fs::write(&prof, "daily\n").unwrap();
        fs::write(&conf, "visual_style=glass\nvisual_style=solid\n").unwrap();
        assert!(resolve_effective_glass_css().is_none());

        std::env::remove_var("MUTARA_GLASS_GTK4_CSS");
        std::env::remove_var("MUTARA_ACTIVE_PROFILE_FILE");
        std::env::remove_var("MUTARA_DESKTOP_UI_CONF");
        let _ = fs::remove_dir_all(&sb);
    }
}
