// SPDX-License-Identifier: GPL-3.0-or-later
// Mutara File Manager (`mutara-files`) — Centralized Mutara Design System GTK4 Integration.
// Loads canonical color tokens from `/usr/share/mutara/design-system/tokens.css` (zero per-app ad-hoc hexes).

use files_core::config::ThemePreference;
use gtk4::gdk::Display;
use gtk4::CssProvider;
use std::cell::RefCell;
use std::fs;
use std::path::Path;

const SYSTEM_TOKENS_CSS_PATH: &str = "/usr/share/mutara/design-system/tokens.css";
const BUILD_TOKENS_CSS_PATH: &str =
    "/mnt/hdd/home/mukti/.cache/mutara-build/design-out/usr/share/mutara/design-system/tokens.css";

// Compile-time fallback synchronized with `design-system/tokens.json` (used only before OS install).
const FALLBACK_MUTARA_TOKENS_CSS: &str = r#"
@define-color bg_primary #0B0F19;
@define-color bg_surface #111827;
@define-color bg_elevated #182235;
@define-color bg_hover #1E293B;
@define-color bg_active #243247;
@define-color glass_panel alpha(@bg_primary, 0.90);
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
"#;

const SEMANTIC_ALIASES_CSS: &str = r#"
@define-color bg_canvas      @bg_primary;
@define-color bg_chrome      @bg_primary;
@define-color bg_toolbar     @bg_surface;
@define-color border_strong  @border_control;
@define-color fg_muted       @fg_secondary;
@define-color accent_hover   @accent_primary_hover;
@define-color accent_border  @accent_primary_hover;
@define-color accent_text    @fg_primary;
@define-color accent_soft    @accent_subtle;
@define-color star_active    @accent_secondary;
"#;

const COMPONENT_RULES_CSS: &str = r#"
window.bx-files-window,
window.mutara-files-window {
  background-color: @bg_primary;
  color: @fg_primary;
}

.bx-toolbar {
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  min-height: 40px;
  padding: 4px 8px;
}

.bx-toolbar > button {
  background-image: none;
  background-color: @bg_elevated;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: 6px;
  min-height: 30px;
  min-width: 30px;
  padding: 0 8px;
  box-shadow: none;
}

.bx-toolbar > button:hover {
  background-color: @bg_hover;
  border-color: @fg_secondary;
}

.bx-toolbar > button.bx-primary-btn {
  background-color: @accent_primary;
  color: @fg_on_accent;
  border-color: @accent_primary_hover;
}

.bx-location-capsule {
  background-color: @bg_primary;
  border: 1px solid @border_control;
  border-radius: 6px;
  min-height: 30px;
  padding: 0 4px;
}

.bx-location-capsule:focus-within {
  border-color: @border_focus;
}

button.bx-crumb {
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: 6px;
  padding: 2px 8px;
  min-height: 24px;
  color: @fg_secondary;
  font-size: 13px;
  font-weight: 500;
}

button.bx-crumb:hover {
  background-color: @bg_hover;
  color: @fg_primary;
}

button.bx-crumb.current-crumb {
  background-color: @accent_subtle;
  border-color: @accent_primary_hover;
  color: @fg_primary;
  font-weight: 600;
}

entry,
entry.mutara-toolbar-search {
  background-image: none;
  background-color: @bg_primary;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: 6px;
  min-height: 30px;
  padding: 0 8px;
  box-shadow: none;
}

entry:focus-within {
  border-color: @border_focus;
}

entry > image.left {
  margin-right: 6px;
  color: @fg_secondary;
}

entry > image.right {
  margin-left: 6px;
  border-radius: 4px;
  padding: 2px;
  color: @fg_secondary;
}

entry > image.right:hover {
  background-color: @bg_hover;
  color: @fg_primary;
}

button.mutara-flat-close {
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  box-shadow: none;
  outline: none;
  border-radius: 6px;
  padding: 2px;
  min-height: 22px;
  min-width: 22px;
  color: @fg_secondary;
}

button.mutara-flat-close:hover {
  background-color: @bg_hover;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}

button.mutara-flat-close:active {
  background-color: @bg_active;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}

button.mutara-flat-close:focus,
button.mutara-flat-close:focus-visible {
  border-color: transparent;
  box-shadow: none;
  outline: none;
}

.bx-tab-strip {
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  min-height: 36px;
  padding: 4px 8px;
}

.bx-tab-strip > button,
dropdown > button {
  background-image: none;
  background-color: @bg_elevated;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: 6px;
  min-height: 26px;
  min-width: 24px;
  padding: 0 6px;
  font-size: 12px;
  font-weight: 500;
}

.bx-tab-strip > button:hover,
dropdown > button:hover {
  background-color: @bg_hover;
  border-color: @fg_secondary;
}

.bx-tab-item {
  background-color: transparent;
  color: @fg_secondary;
  border: 1px solid transparent;
  border-radius: 6px;
  padding: 0 4px;
}

.bx-tab-item:hover {
  background-color: @bg_hover;
  color: @fg_primary;
}

.bx-tab-item.active-tab {
  background-color: @bg_elevated;
  color: @fg_primary;
  border-color: @border_control;
  border-bottom: 2px solid @accent_primary_hover;
}

button.bx-tab-btn,
.bx-tab-btn {
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  box-shadow: none;
  outline: none;
  border-radius: 6px;
  padding: 2px 6px;
  min-height: 24px;
  min-width: 24px;
  color: inherit;
  font-weight: 500;
  font-size: 12px;
}

button.bx-tab-btn:hover,
button.bx-tab-btn:active,
button.bx-tab-btn:focus,
button.bx-tab-btn:focus-visible {
  border-color: transparent;
  box-shadow: none;
  outline: none;
}

.bx-segmented {
  background-color: @bg_primary;
  border: 1px solid @border_control;
  border-radius: 6px;
  padding: 2px;
}

button.bx-seg-btn {
  background-image: none;
  background-color: transparent;
  color: @fg_secondary;
  border: none;
  border-radius: 4px;
  padding: 2px 7px;
  min-height: 22px;
  min-width: 0;
  font-size: 12px;
  font-weight: 500;
}

button.bx-seg-btn:hover {
  color: @fg_primary;
  background-color: @bg_hover;
}

button.bx-seg-btn.active-seg {
  background-color: @accent_primary;
  color: @fg_on_accent;
}

button.bx-primary-btn {
  background-image: none;
  background-color: @accent_primary;
  color: @fg_on_accent;
  border: 1px solid @accent_primary_hover;
  border-radius: 6px;
  padding: 4px 12px;
  min-height: 30px;
  font-weight: 500;
}

button.bx-primary-btn:hover {
  background-color: @accent_primary_hover;
}

button.bx-danger-btn {
  background-image: none;
  background-color: @danger_color;
  color: @fg_on_accent;
  border: 1px solid @danger_hover;
  border-radius: 6px;
  padding: 4px 12px;
  min-height: 30px;
  font-weight: 500;
}

button.bx-danger-btn:hover {
  background-color: @danger_hover;
}

.bx-sidebar {
  background-color: @bg_surface;
  border-right: 1px solid @border_subtle;
  padding: 8px;
}

.bx-section-title {
  color: @fg_secondary;
  font-size: 11px;
  font-weight: 600;
  padding: 8px 8px 4px 8px;
}

button.bx-place-row {
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  box-shadow: none;
  border-radius: 6px;
  padding: 4px 8px;
  min-height: 28px;
  color: @fg_primary;
  font-size: 13px;
  font-weight: 400;
}

button.bx-place-row:hover {
  background-color: @bg_hover;
}

button.bx-place-row.active-place {
  background-color: @accent_subtle;
  border-color: @accent_primary_hover;
  color: @fg_primary;
  font-weight: 500;
}

.bx-device-card {
  padding: 4px;
  border-radius: 6px;
}

progressbar.bx-device-meter,
progressbar.bx-device-meter trough {
  min-width: 80px;
  min-height: 4px;
  border-radius: 4px;
  background-color: @bg_elevated;
}

progressbar.bx-device-meter progress {
  min-height: 4px;
  border-radius: 4px;
  background-color: @accent_primary_hover;
}

.bx-pane-frame {
  background-color: @bg_primary;
  border: 1px solid transparent;
}

.bx-pane-frame.split-mode {
  border-color: @border_subtle;
  border-radius: 6px;
  margin: 4px;
}

.bx-pane-frame.active-pane {
  border-color: @accent_primary_hover;
  border-radius: 6px;
  margin: 4px;
}

.bx-pane-header,
.bx-search-bar,
.bx-quick-filter-bar {
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  padding: 8px;
}

.bx-trash-banner {
  background-color: @accent_subtle;
  border-bottom: 1px solid @accent_primary_hover;
  padding: 8px 12px;
}

.bx-info-panel {
  background-color: @bg_surface;
  border-left: 1px solid @border_subtle;
  padding: 0;
  font-size: 12px;
}

.bx-preview-box {
  background-color: @bg_primary;
  border: 1px solid @border_subtle;
  border-radius: 10px;
  padding: 8px;
}

.bx-statusbar {
  background-color: @bg_surface;
  border-top: 1px solid @border_subtle;
  min-height: 28px;
  padding: 2px 8px;
  font-size: 12px;
  color: @fg_secondary;
}

button.mutara-zoom-btn {
  background-image: none;
  background-color: @bg_elevated;
  color: @fg_secondary;
  border: 1px solid @border_control;
  border-radius: 4px;
  min-width: 20px;
  min-height: 20px;
  padding: 0;
  margin: 0;
  box-shadow: none;
}

button.mutara-zoom-btn:hover {
  background-color: @bg_hover;
  color: @fg_primary;
  border-color: @fg_secondary;
}

.bx-icon-card {
  padding: 8px;
  border-radius: 10px;
}

.mutara-icon-frame {
  min-width: 64px;
  min-height: 64px;
}

.bx-card-title {
  font-size: 13px;
  font-weight: 500;
  color: @fg_primary;
}

.bx-card-sub {
  font-size: 11px;
  color: @fg_secondary;
}

.bx-compact-card {
  padding: 4px 8px;
  border-radius: 6px;
}

.bx-muted {
  color: @fg_secondary;
}

button.bx-star-btn {
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: 4px;
  box-shadow: none;
  padding: 2px;
  min-height: 24px;
  min-width: 24px;
  color: @fg_secondary;
}

button.bx-star-btn.star-on {
  color: @accent_secondary;
  background-color: alpha(@accent_secondary, 0.14);
  border-color: alpha(@accent_secondary, 0.35);
}

.bx-transfer-card {
  background-color: @bg_elevated;
  border: 1px solid @border_subtle;
  border-radius: 10px;
  padding: 8px 12px;
}

columnview,
columnview > listview,
gridview,
listview,
textview,
textview > text {
  background-color: @bg_primary;
  color: @fg_primary;
}

gridview {
  padding: 16px;
}

columnview > header > button {
  background-image: none;
  background-color: @bg_surface;
  color: @fg_secondary;
  border: none;
  border-bottom: 1px solid @border_subtle;
  border-right: 1px solid @border_subtle;
  border-radius: 0;
  padding: 4px 8px;
  min-height: 28px;
  font-size: 12px;
  font-weight: 600;
}

.is-hidden-entry {
  opacity: 0.58;
}

.is-cut-pending {
  opacity: 0.42;
}

gridview > child {
  margin: 4px;
  padding: 0;
  border-radius: 10px;
  border: 1px solid transparent;
}

columnview > listview > row:hover,
gridview > child:hover {
  background-color: @bg_hover;
  border-radius: 10px;
}

gridview > child:hover {
  border-color: @border_subtle;
}

columnview > listview > row:focus,
gridview > child:focus {
  outline: none;
}

columnview > listview > row:selected,
gridview > child:selected {
  background-color: @accent_subtle;
  color: @fg_primary;
  border-radius: 10px;
  outline: none;
}

gridview > child:selected {
  border: 1px solid @accent_primary_hover;
}

columnview > listview > row:selected {
  outline: 1px solid @accent_primary_hover;
  outline-offset: -1px;
}

scrollbar {
  background-image: none;
  background-color: transparent;
  border: none;
}

scrollbar trough,
scrollbar > range > trough {
  background-image: none;
  background-color: transparent;
  border-radius: 4px;
  border: none;
  margin: 2px;
}

scrollbar slider,
scrollbar > range > trough > slider {
  background-image: none;
  background-color: @border_control;
  border-radius: 4px;
  border: none;
  min-width: 6px;
  min-height: 28px;
  margin: 2px;
}

scrollbar slider:hover,
scrollbar > range > trough > slider:hover {
  background-color: @fg_secondary;
}

scrollbar slider:active,
scrollbar > range > trough > slider:active {
  background-color: @accent_primary_hover;
}

popover,
popover.background {
  background-color: transparent;
  background-image: none;
  border: none;
  box-shadow: none;
}

popover > contents,
popover.background > contents {
  background-image: none;
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: 10px;
  padding: 6px;
  box-shadow: none;
}

popover > arrow,
popover.background > arrow {
  background-image: none;
  background-color: @glass_floating;
  border: 1px solid @border_glass;
}

popover separator {
  background-color: @border_subtle;
  min-height: 1px;
  margin: 4px 2px;
}

popover button {
  background-image: none;
  background-color: transparent;
  color: @fg_primary;
  border: 1px solid transparent;
  border-radius: 6px;
  padding: 4px 10px;
  min-height: 28px;
}

popover button:hover {
  background-color: @accent_primary;
  color: @fg_on_accent;
}

popover button.bx-menu-active {
  background-color: @accent_subtle;
  border-color: @accent_primary_hover;
  color: @fg_primary;
  font-weight: 600;
}

.bx-drop-hover {
  background-color: @accent_subtle;
  outline: 2px solid @accent_primary_hover;
  outline-offset: -2px;
  border-radius: 10px;
}

.bx-hash-match {
  background-color: alpha(@success_color, 0.18);
  border: 1px solid @success_color;
  color: @success_color;
  border-radius: 6px;
  padding: 4px 12px;
  font-weight: 600;
}

.bx-hash-mismatch {
  background-color: alpha(@danger_color, 0.18);
  border: 1px solid @danger_hover;
  color: @danger_hover;
  border-radius: 6px;
  padding: 4px 12px;
  font-weight: 600;
}
"#;

thread_local! {
    static ACTIVE_PROVIDER: RefCell<Option<CssProvider>> = const { RefCell::new(None) };
}

fn load_centralized_tokens_css() -> String {
    if let Ok(override_path) = std::env::var("MUTARA_TOKENS_CSS") {
        if let Ok(txt) = fs::read_to_string(override_path) {
            return txt;
        }
    }
    for candidate in [SYSTEM_TOKENS_CSS_PATH, BUILD_TOKENS_CSS_PATH] {
        if Path::new(candidate).is_file() {
            if let Ok(txt) = fs::read_to_string(candidate) {
                return txt;
            }
        }
    }
    FALLBACK_MUTARA_TOKENS_CSS.to_string()
}

pub fn build_stylesheet(_pref: ThemePreference) -> String {
    let tokens = load_centralized_tokens_css();
    format!("{tokens}\n{SEMANTIC_ALIASES_CSS}\n{COMPONENT_RULES_CSS}")
}

pub fn apply_theme(pref: ThemePreference) {
    let Some(display) = Display::default() else {
        return;
    };
    let css = build_stylesheet(pref);
    let provider = CssProvider::new();
    provider.load_from_data(&css);

    ACTIVE_PROVIDER.with(|slot| {
        if let Some(prev) = slot.borrow_mut().take() {
            gtk4::style_context_remove_provider_for_display(&display, &prev);
        }
        gtk4::style_context_add_provider_for_display(
            &display,
            &provider,
            gtk4::STYLE_PROVIDER_PRIORITY_USER + 1,
        );
        *slot.borrow_mut() = Some(provider);
    });
}
