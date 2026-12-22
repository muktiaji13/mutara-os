// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors
//
// Centralized Mutara OS Design System token loader (Slate Dark) with safe fallback.

use gtk4::gdk;
use std::fs;
use std::path::Path;

pub const DEFAULT_TOKENS_CSS_PATH: &str = "/usr/share/mutara/design-system/tokens.css";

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
}
