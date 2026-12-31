#!/usr/bin/env python3
"""Centralized Mutara Design System compiler.

Compiles design-system/tokens.json + design-system/icons-src/ into:
- GTK3 theme (Mutara-Dark/gtk-3.0/gtk.css)
- GTK4 stylesheets (Mutara-Dark/gtk-4.0/gtk.css & mutara-gtk4.css)
- XFWM4 window border theme (Mutara-Dark/xfwm4/*)
- Unified SVG icon theme overlay (Mutara-Icons/*)
- Desktop wallpapers (1920x1080 & 1366x768 PNG)
- XFCE Terminal palette (terminalrc)
- Calamares installer branding & QSS stylesheet
"""
from __future__ import annotations

import argparse
import json
import shutil
import struct
import subprocess
import zlib
from pathlib import Path

from boot_assets import compile_grub, compile_plymouth, rasterize_svg_file
from svg_catalog import DESIGN_DIR, ICONS_SRC, TOKENS_FILE, materialize_source_svgs


def build_tokens_css(t: dict) -> str:
    c = t["color"]
    return f"""/* Auto-generated from Mutara Design System tokens.json v{t['meta']['version']} */
@define-color bg_primary {c['bg']['primary']};
@define-color bg_surface {c['bg']['surface']};
@define-color bg_elevated {c['bg']['elevated']};
@define-color bg_hover {c['bg']['hover']};
@define-color bg_active {c['bg']['active']};

@define-color glass_panel alpha(@bg_primary, {c['glass']['panel_alpha']});
@define-color glass_floating alpha(@bg_surface, {c['glass']['floating_alpha']});

@define-color accent_primary {c['accent']['primary']};
@define-color accent_primary_hover {c['accent']['primary_hover']};
@define-color accent_primary_active {c['accent']['primary_active']};
@define-color accent_subtle alpha(@accent_primary, {c['accent']['primary_subtle_alpha']});
@define-color accent_secondary {c['accent']['secondary']};

@define-color fg_primary {c['text']['primary']};
@define-color fg_secondary {c['text']['secondary']};
@define-color fg_disabled {c['text']['disabled']};
@define-color fg_on_accent {c['text']['on_accent']};

@define-color border_subtle {c['border']['subtle']};
@define-color border_control {c['border']['control']};
@define-color border_focus {c['border']['focus']};
@define-color border_glass alpha(@fg_secondary, {c['border']['glass_alpha']});

@define-color danger_color {c['semantic']['danger']};
@define-color danger_hover {c['semantic']['danger_hover']};
@define-color success_color {c['semantic']['success']};
@define-color warning_color {c['semantic']['warning']};

/* Standard GTK named color exports for 3rd-party GTK apps */
@define-color theme_bg_color @bg_primary;
@define-color theme_fg_color @fg_primary;
@define-color theme_base_color @bg_surface;
@define-color theme_text_color @fg_primary;
@define-color theme_selected_bg_color @accent_primary;
@define-color theme_selected_fg_color @fg_on_accent;
@define-color insensitive_bg_color @bg_surface;
@define-color insensitive_fg_color @fg_disabled;
@define-color borders @border_subtle;
"""


def build_gtk3_css(t: dict, tokens_css: str) -> str:
    r = t["radius"]
    ty = t["typography"]
    return tokens_css + f"""
* {{
  -GtkWidget-window-dragging: false;
  text-shadow: none;
  -gtk-icon-shadow: none;
  outline-color: alpha(@border_focus, 0.55);
  outline-style: dashed;
  outline-offset: -2px;
}}

window,
dialog,
.background {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

/* Typography Hierarchy (6 strict tiers) */
.mutara-page-title {{
  font-size: {ty['page_title_px']}px;
  font-weight: 600;
  color: @fg_primary;
}}

.mutara-section-title {{
  font-size: {ty['section_title_px']}px;
  font-weight: 600;
  color: @fg_primary;
}}

.mutara-subsection-title {{
  font-size: {ty['subsection_title_px']}px;
  font-weight: 600;
  color: @fg_primary;
}}

.mutara-secondary,
.dim-label {{
  font-size: {ty['secondary_px']}px;
  color: @fg_secondary;
}}

.mutara-metadata {{
  font-size: {ty['metadata_px']}px;
  color: @fg_secondary;
}}

/* Headerbars & Toolbars (strict 4px/8px grid, 32px controls) */
headerbar,
.titlebar {{
  background-image: none;
  background-color: @bg_surface;
  color: @fg_primary;
  border-bottom: 1px solid @border_subtle;
  min-height: 40px;
  padding: 4px 8px;
  box-shadow: none;
}}

toolbar,
.toolbar {{
  background-image: none;
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  padding: 4px 8px;
}}

/* Buttons: 36px Standard (34px + 2px border), 32px Compact/Toolbar (30px + 2px border) */
button {{
  background-image: none;
  background-color: @bg_elevated;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: {r['md']}px;
  min-height: 34px;
  min-width: 34px;
  padding: 0 16px;
  font-weight: 500;
  box-shadow: none;
  transition: background-color 120ms ease-out, border-color 120ms ease-out;
}}

button:hover {{
  background-color: @bg_hover;
  border-color: @fg_secondary;
}}

button:active,
button:checked {{
  background-color: @bg_active;
  border-color: @accent_primary_hover;
}}

button:focus {{
  border-color: @border_focus;
  box-shadow: 0 0 0 2px alpha(@border_focus, 0.24);
}}

button:disabled {{
  opacity: 0.45;
  color: @fg_disabled;
}}

/* Primary Variant */
button.suggested-action,
button.mutara-primary {{
  background-color: @accent_primary;
  color: @fg_on_accent;
  border-color: @accent_primary_hover;
}}

button.suggested-action:hover,
button.mutara-primary:hover {{
  background-color: @accent_primary_hover;
  border-color: @accent_primary_hover;
}}

button.suggested-action:active,
button.mutara-primary:active {{
  background-color: @accent_primary_active;
}}

/* Tertiary / Ghost Variant */
button.flat,
button.mutara-tertiary {{
  background-color: transparent;
  border-color: transparent;
  color: @fg_secondary;
}}

button.flat:hover,
button.mutara-tertiary:hover {{
  background-color: @bg_hover;
  border-color: @border_subtle;
  color: @fg_primary;
}}

/* Destructive Variant */
button.destructive-action,
button.mutara-destructive {{
  background-color: @danger_color;
  color: @fg_on_accent;
  border-color: @danger_hover;
}}

button.destructive-action:hover,
button.mutara-destructive:hover {{
  background-color: @danger_hover;
}}

/* Compact / Toolbar 32px Variant */
headerbar button,
toolbar button,
.toolbar button,
button.compact {{
  min-height: 30px;
  min-width: 30px;
  padding: 0 12px;
}}

headerbar button.image-button,
toolbar button.image-button,
.toolbar button.image-button,
button.icon-only {{
  min-height: 30px;
  min-width: 30px;
  padding: 0;
}}

/* Flat Hover-Only Close / Clear Buttons (zero resting or focus border box) */
button.mutara-flat-close {{
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  box-shadow: none;
  outline: none;
  min-width: 22px;
  min-height: 22px;
  padding: 2px;
  border-radius: {r['md']}px;
  color: @fg_secondary;
}}

button.mutara-flat-close:hover {{
  background-color: @bg_hover;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}}

button.mutara-flat-close:active {{
  background-color: @bg_active;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}}

button.mutara-flat-close:focus {{
  border-color: transparent;
  box-shadow: none;
  outline: none;
}}

/* Input Fields: 36px Standard, 32px Toolbar Search */
entry {{
  background-image: none;
  background-color: @bg_primary;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: {r['md']}px;
  min-height: 34px;
  padding: 0 12px;
  caret-color: @accent_secondary;
  box-shadow: none;
}}

entry selection {{
  background-color: @accent_primary;
  color: @fg_on_accent;
}}

entry:focus {{
  border-color: @border_focus;
  box-shadow: 0 0 0 2px alpha(@border_focus, 0.24);
}}

entry.error,
entry.invalid {{
  border-color: @danger_hover;
  box-shadow: 0 0 0 2px alpha(@danger_hover, 0.22);
}}

entry:disabled {{
  opacity: 0.45;
  color: @fg_disabled;
}}

headerbar entry,
toolbar entry,
.toolbar entry,
entry.compact,
entry.search {{
  min-height: 30px;
  padding: 0 12px;
}}

/* Cards & Panels */
.mutara-card,
frame > border {{
  background-color: @bg_surface;
  border: 1px solid @border_subtle;
  border-radius: {r['lg']}px;
}}

.mutara-greeter-card {{
  background-color: @glass_floating;
  border: 1px solid @border_glass;
  border-radius: {r['xl']}px;
  padding: 32px;
}}

.mutara-error-label {{
  color: @danger_hover;
  font-size: {ty['secondary_px']}px;
}}

/* Notebooks & Tabs */
notebook {{
  background-color: @bg_primary;
  border: 1px solid @border_subtle;
  border-radius: {r['md']}px;
}}

notebook > stack {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

notebook > header {{
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  padding: 4px 8px 0 8px;
}}

notebook > header tab {{
  background-color: transparent;
  color: @fg_secondary;
  border: 1px solid transparent;
  border-radius: {r['md']}px {r['md']}px 0 0;
  min-height: 28px;
  padding: 2px 12px;
}}

notebook > header tab:hover {{
  background-color: @bg_hover;
  color: @fg_primary;
}}

notebook > header tab:checked {{
  background-color: @bg_primary;
  color: @fg_primary;
  border-color: @border_subtle;
  border-bottom-color: @accent_primary_hover;
}}

/* Containers, TextViews, Viewports, Controls & Dialog Surfaces (prevent Adwaita white bleed) */
scrolledwindow,
viewport,
stack,
box,
grid,
paned {{
  color: @fg_primary;
}}

viewport,
textview,
textview text {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

textview selection,
textview text selection,
label selection {{
  background-color: @accent_primary;
  color: @fg_on_accent;
}}

paned > separator {{
  background-color: @border_subtle;
  min-width: 1px;
  min-height: 1px;
}}

combobox button.combo {{
  min-height: 34px;
  padding: 0 12px;
  background-color: @bg_elevated;
  border: 1px solid @border_control;
  color: @fg_primary;
}}

checkbutton check,
menuitem check,
radiobutton radio,
menuitem radio {{
  background-image: none;
  background-color: @bg_primary;
  border: 1px solid @border_control;
  min-width: 16px;
  min-height: 16px;
  -gtk-icon-source: none;
}}

menuitem check,
menuitem radio {{
  margin-right: 6px;
}}

checkbutton check,
menuitem check {{
  border-radius: {r['sm']}px;
}}

radiobutton radio,
menuitem radio {{
  border-radius: 99px;
}}

checkbutton check:checked,
menuitem check:checked {{
  background-color: @accent_primary;
  border-color: @accent_primary_hover;
  color: @fg_on_accent;
  -gtk-icon-source: -gtk-icontheme("object-select-symbolic");
}}

radiobutton radio:checked,
menuitem radio:checked {{
  background-color: @accent_primary;
  border-color: @accent_primary_hover;
  color: @fg_on_accent;
  -gtk-icon-source: -gtk-icontheme("radio-checked-symbolic");
}}

menuitem:hover check:checked,
menuitem:hover radio:checked {{
  background-color: @fg_on_accent;
  border-color: @fg_on_accent;
  color: @accent_primary;
}}

switch {{
  background-color: @bg_elevated;
  border: 1px solid @border_control;
  border-radius: 99px;
  color: @fg_secondary;
}}

switch:checked {{
  background-color: @accent_primary;
  border-color: @accent_primary_hover;
  color: @fg_on_accent;
}}

switch slider {{
  background-image: none;
  background-color: @fg_primary;
  border-radius: 99px;
  min-width: 18px;
  min-height: 18px;
  margin: 2px;
}}

progressbar trough,
scale trough {{
  background-color: @bg_elevated;
  border: 1px solid @border_subtle;
  border-radius: {r['sm']}px;
  min-height: 6px;
}}

progressbar progress,
scale highlight {{
  background-color: @accent_primary_hover;
  border-radius: {r['sm']}px;
}}

scale slider {{
  background-image: none;
  background-color: @fg_primary;
  border: 2px solid @accent_primary_hover;
  border-radius: 99px;
  min-width: 14px;
  min-height: 14px;
  margin: -5px 0;
}}

tooltip,
tooltip.background {{
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: {r['md']}px;
}}

treeview header button {{
  background-color: @bg_surface;
  color: @fg_secondary;
  border: none;
  border-bottom: 1px solid @border_subtle;
  border-right: 1px solid @border_subtle;
  border-radius: 0;
  min-height: 28px;
  padding: 0 10px;
}}

/* Sidebars, Lists, TreeViews & FileChooser */
placessidebar,
.sidebar {{
  background-color: @bg_surface;
  color: @fg_primary;
}}

placessidebar {{
  border-right: 1px solid @border_subtle;
}}

treeview.view {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

placessidebar row,
list row {{
  border-radius: {r['md']}px;
  min-height: 32px;
  padding: 2px 8px;
  margin: 2px 6px;
}}

placessidebar row:hover,
list row:hover {{
  background-color: @bg_hover;
}}

placessidebar row:selected,
list row:selected {{
  background-color: @accent_subtle;
  color: @fg_primary;
  border: 1px solid @accent_primary_hover;
}}

treeview.view:selected,
treeview.view:selected:focus {{
  background-color: @accent_primary;
  color: @fg_on_accent;
  border: none;
}}

placessidebar button.sidebar-button {{
  min-width: 22px;
  min-height: 22px;
  padding: 0;
  margin: 0 2px;
  background-color: transparent;
  border-color: transparent;
  color: @fg_secondary;
  box-shadow: none;
}}

placessidebar button.sidebar-button:hover {{
  background-color: @bg_hover;
  border-color: transparent;
  color: @fg_primary;
}}

filechooser #pathbarbox {{
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  padding: 4px 8px;
}}

filechooser .path-bar button {{
  min-height: 28px;
  min-width: 28px;
  padding: 0 10px;
}}

filechooser actionbar > revealer > box,
actionbar > revealer > box {{
  background-color: @bg_surface;
  border-top: 1px solid @border_subtle;
  padding: 6px 10px;
}}

.solid-csd decoration {{
  background-color: @bg_surface;
  border: 1px solid @border_control;
}}

/* Subtle Glassmorphism: Floating Menus, Popovers & Notifications ONLY */
menu,
.menu,
.context-menu,
popover,
popover.background {{
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: {r['lg']}px;
  padding: 6px;
  box-shadow: none;
}}

menuitem {{
  border-radius: {r['md']}px;
  min-height: 28px;
  padding: 2px 10px;
}}

menuitem:hover {{
  background-color: @accent_primary;
  color: @fg_on_accent;
}}

menuitem:disabled,
menuitem:disabled:hover {{
  background-color: transparent;
  color: @fg_disabled;
}}

menuitem arrow {{
  min-width: 14px;
  min-height: 14px;
  margin-left: 6px;
  color: @fg_secondary;
  -gtk-icon-source: -gtk-icontheme("pan-end-symbolic");
}}

menuitem arrow:dir(rtl) {{
  -gtk-icon-source: -gtk-icontheme("pan-start-symbolic");
}}

menuitem:hover arrow {{
  color: @fg_on_accent;
}}

menuitem:disabled arrow {{
  color: @fg_disabled;
}}

separator {{
  background-color: @border_subtle;
  min-height: 1px;
  min-width: 1px;
}}

/* Scrollbars */
scrollbar {{
  background-color: transparent;
}}

scrollbar slider {{
  background-color: @border_control;
  border-radius: {r['sm']}px;
  min-width: 6px;
  min-height: 24px;
  margin: 2px;
}}

scrollbar slider:hover {{
  background-color: @fg_secondary;
}}

/* XFCE 32px Top Panel (Kali-inspired layout, Mutara glass-accent tokens) */
.xfce4-panel,
.xfce4-panel.background {{
  background-color: @glass_panel;
  color: @fg_primary;
  border-bottom: 1px solid @border_subtle;
  font-weight: 500;
}}

.xfce4-panel button {{
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: {r['md']}px;
  min-height: 26px;
  min-width: 26px;
  padding: 0 8px;
  margin: 2px 2px;
  color: @fg_primary;
}}

.xfce4-panel button:hover {{
  background-color: @bg_hover;
  border-color: @border_subtle;
}}

.xfce4-panel button:checked,
.xfce4-panel button:active {{
  background-color: @bg_elevated;
  border-bottom: 2px solid @accent_primary_hover;
  color: @fg_primary;
}}

#whiskermenu-window {{
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: {r['lg']}px;
}}

#XfceNotifyWindow {{
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: {r['lg']}px;
}}
"""


def build_gtk4_css(t: dict, tokens_css: str) -> str:
    r = t["radius"]
    return tokens_css + f"""
window,
.background,
window.bx-files-window,
window.mutara-files-window {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

headerbar,
.bx-headerbar,
.mutara-toolbar {{
  background-image: none;
  background-color: @bg_surface;
  color: @fg_primary;
  border-bottom: 1px solid @border_subtle;
  min-height: 40px;
  padding: 4px 8px;
  box-shadow: none;
}}

button {{
  background-image: none;
  background-color: @bg_elevated;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: {r['md']}px;
  min-height: 30px;
  min-width: 30px;
  padding: 0 12px;
  font-weight: 500;
  box-shadow: none;
}}

button:hover {{
  background-color: @bg_hover;
  border-color: @fg_secondary;
}}

button:active,
button:checked {{
  background-color: @bg_active;
  border-color: @accent_primary_hover;
}}

button:focus-visible {{
  outline: 2px solid @border_focus;
  outline-offset: 1px;
}}

button:disabled {{
  opacity: 0.45;
}}

button.suggested-action {{
  background-color: @accent_primary;
  color: @fg_on_accent;
  border-color: @accent_primary_hover;
}}

button.suggested-action:hover {{
  background-color: @accent_primary_hover;
}}

button.destructive-action {{
  background-color: @danger_color;
  color: @fg_on_accent;
  border-color: @danger_hover;
}}

button.flat {{
  background-color: transparent;
  border-color: transparent;
  color: @fg_secondary;
}}

button.flat:hover {{
  background-color: @bg_hover;
  color: @fg_primary;
}}

button.mutara-flat-close {{
  background-image: none;
  background-color: transparent;
  border: 1px solid transparent;
  box-shadow: none;
  outline: none;
  min-width: 22px;
  min-height: 22px;
  padding: 2px;
  border-radius: {r['md']}px;
  color: @fg_secondary;
}}

button.mutara-flat-close:hover {{
  background-color: @bg_hover;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}}

button.mutara-flat-close:active {{
  background-color: @bg_active;
  border-color: transparent;
  box-shadow: none;
  color: @fg_primary;
}}

button.mutara-flat-close:focus,
button.mutara-flat-close:focus-visible {{
  border-color: transparent;
  box-shadow: none;
  outline: none;
}}

entry,
searchentry,
.bx-path-entry,
.mutara-search-entry {{
  background-image: none;
  background-color: @bg_primary;
  color: @fg_primary;
  border: 1px solid @border_control;
  border-radius: {r['md']}px;
  min-height: 30px;
  padding: 0 10px;
  box-shadow: none;
}}

entry > image.right,
searchentry > image.right {{
  border-radius: {r['sm']}px;
  padding: 2px;
  color: @fg_secondary;
}}

entry > image.right:hover,
searchentry > image.right:hover {{
  background-color: @bg_hover;
  color: @fg_primary;
}}

entry:focus-within,
searchentry:focus-within {{
  border-color: @border_focus;
}}

.bx-sidebar,
.mutara-sidebar {{
  background-color: @bg_surface;
  border-right: 1px solid @border_subtle;
  padding: 8px 6px;
}}

.bx-sidebar-row {{
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: {r['md']}px;
  min-height: 30px;
  padding: 0 10px;
  color: @fg_primary;
}}

.bx-sidebar-row:hover {{
  background-color: @bg_hover;
}}

.bx-sidebar-row-active {{
  background-color: @accent_subtle;
  border-color: @accent_primary_hover;
  color: @fg_primary;
}}

.bx-tabbar,
.mutara-subbar {{
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
  min-height: 36px;
  padding: 4px 8px;
}}

.bx-tab {{
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: {r['md']}px;
  min-height: 26px;
  padding: 0 10px;
  color: @fg_secondary;
}}

.bx-tab-active {{
  background-color: @bg_elevated;
  border-color: @border_control;
  color: @fg_primary;
}}

.bx-icon-card,
.mutara-grid-tile {{
  background-color: transparent;
  border: 1px solid transparent;
  border-radius: {r['lg']}px;
  padding: 8px 6px;
}}

gridview > child {{
  margin: 4px;
  padding: 0;
  border-radius: {r['lg']}px;
  border: 1px solid transparent;
}}

gridview > child:hover {{
  background-color: @bg_hover;
  border-color: @border_subtle;
}}

gridview > child:selected,
listview > row:selected,
columnview > listview > row:selected {{
  background-color: @accent_subtle;
  border-radius: {r['lg']}px;
  border-color: @accent_primary_hover;
  outline: none;
}}

.mutara-icon-frame {{
  min-width: 64px;
  min-height: 64px;
}}

.bx-inspector,
.mutara-inspector {{
  background-color: @bg_surface;
  border-left: 1px solid @border_subtle;
  padding: 12px 16px;
}}

.bx-statusbar,
.mutara-statusbar {{
  background-color: @bg_surface;
  border-top: 1px solid @border_subtle;
  min-height: 28px;
  padding: 2px 10px;
  color: @fg_secondary;
  font-size: 12px;
}}

button.mutara-zoom-btn {{
  min-height: 20px;
  min-width: 20px;
  padding: 0;
  border-radius: {r['sm']}px;
}}

popover > contents {{
  background-color: @glass_floating;
  color: @fg_primary;
  border: 1px solid @border_glass;
  border-radius: {r['lg']}px;
  padding: 6px;
  box-shadow: none;
}}

/* GTK4 FileChooser, PlacesSidebar & ColumnView */
filechooser,
window.filechooser {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

placessidebar {{
  background-color: @bg_surface;
  border-right: 1px solid @border_subtle;
}}

placessidebar list {{
  background-color: transparent;
}}

placessidebar row {{
  border-radius: {r['md']}px;
  min-height: 30px;
  margin: 2px 6px;
  padding: 2px 8px;
}}

placessidebar row:hover {{
  background-color: @bg_hover;
}}

placessidebar row:selected {{
  background-color: @accent_subtle;
  color: @fg_primary;
}}

placessidebar button.sidebar-button {{
  min-width: 22px;
  min-height: 22px;
  padding: 0;
  background-color: transparent;
  border-color: transparent;
  color: @fg_secondary;
}}

placessidebar button.sidebar-button:hover {{
  background-color: @bg_hover;
  color: @fg_primary;
}}

columnview,
columnview > listview,
listview {{
  background-color: @bg_primary;
  color: @fg_primary;
}}

columnview > header {{
  background-color: @bg_surface;
  border-bottom: 1px solid @border_subtle;
}}

columnview > header > button {{
  background-color: @bg_surface;
  color: @fg_secondary;
  border: none;
  border-right: 1px solid @border_subtle;
  border-radius: 0;
  min-height: 28px;
  padding: 0 10px;
}}

.path-bar button {{
  min-height: 28px;
  min-width: 28px;
  padding: 0 10px;
}}

actionbar > revealer > box {{
  background-color: @bg_surface;
  border-top: 1px solid @border_subtle;
  padding: 6px 10px;
}}

.solid-csd {{
  border: 1px solid @border_control;
}}
"""


def write_xpm_rect(path: Path, w: int, h: int, bg_hex: str, top_border_hex: str | None = None) -> None:
    lines = [
        "/* XPM */",
        f'static char * xpm_data[] = {{',
        f'"{w} {h} 2 1",',
        f'". c {bg_hex}",',
        f'"# c {top_border_hex or bg_hex}",',
    ]
    for y in range(h):
        ch = "#" if (top_border_hex and y == 0) else "."
        row = ch * w
        sep = "," if y < h - 1 else "};"
        lines.append(f'"{row}"{sep}')
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_xpm_button(path: Path, kind: str, bg_hex: str, fg_hex: str, circle_hex: str | None = None) -> None:
    w, h = 28, 30
    grid = [["." for _ in range(w)] for _ in range(h)]
    if circle_hex:
        cx, cy = 13.5, 14.5
        for y in range(h):
            for x in range(w):
                if (x - cx) ** 2 + (y - cy) ** 2 <= 9.2 ** 2:
                    grid[y][x] = "o"
    if kind == "close":
        for i in range(-4, 5):
            grid[15 + i][14 + i] = "@"
            grid[15 + i][14 - i] = "@"
    elif kind == "maximize":
        for x in range(10, 19):
            grid[11][x] = "@"
            grid[19][x] = "@"
        for y in range(11, 20):
            grid[y][10] = "@"
            grid[y][18] = "@"
    elif kind == "hide":
        for x in range(10, 19):
            grid[18][x] = "@"
    elif kind == "menu":
        for r_y in (12, 15, 18):
            for x in range(10, 19):
                grid[r_y][x] = "@"

    lines = [
        "/* XPM */",
        "static char * btn_xpm[] = {",
        f'"{w} {h} 3 1",',
        f'". c {bg_hex}",',
        f'"o c {circle_hex or bg_hex}",',
        f'"@ c {fg_hex}",',
    ]
    for y in range(h):
        sep = "," if y < h - 1 else "};"
        lines.append(f'"{"".join(grid[y])}"{sep}')
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def compile_xfwm4(xfwm_dir: Path, t: dict) -> None:
    xfwm_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    act_bg = c["bg"]["primary"]
    inact_bg = c["bg"]["surface"]
    border = c["border"]["subtle"]
    fg_act = c["text"]["primary"]
    fg_inact = c["text"]["disabled"]

    (xfwm_dir / "themerc").write_text(
        f"""active_text_color={fg_act}
inactive_text_color={c['text']['secondary']}
title_vertical_offset_active=0
title_vertical_offset_inactive=0
button_offset=4
button_spacing=2
full_width_title=true
title_horizontal_offset=8
show_app_icon=true
""",
        encoding="utf-8",
    )

    for idx in range(1, 6):
        write_xpm_rect(xfwm_dir / f"title-{idx}-active.xpm", 8, 30, act_bg, border)
        write_xpm_rect(xfwm_dir / f"title-{idx}-inactive.xpm", 8, 30, inact_bg, border)

    for corner in ("top-left", "top-right"):
        write_xpm_rect(xfwm_dir / f"{corner}-active.xpm", 4, 30, act_bg, border)
        write_xpm_rect(xfwm_dir / f"{corner}-inactive.xpm", 4, 30, inact_bg, border)

    for side in ("left", "right"):
        write_xpm_rect(xfwm_dir / f"{side}-active.xpm", 1, 16, border)
        write_xpm_rect(xfwm_dir / f"{side}-inactive.xpm", 1, 16, border)

    for bot in ("bottom", "bottom-left", "bottom-right"):
        write_xpm_rect(xfwm_dir / f"{bot}-active.xpm", 4, 1, border)
        write_xpm_rect(xfwm_dir / f"{bot}-inactive.xpm", 4, 1, border)

    for kind in ("close", "maximize", "hide", "menu"):
        hover_circle = c["semantic"]["danger"] if kind == "close" else c["bg"]["hover"]
        press_circle = c["semantic"]["danger_hover"] if kind == "close" else c["bg"]["active"]
        write_xpm_button(xfwm_dir / f"{kind}-active.xpm", kind, act_bg, fg_act)
        write_xpm_button(xfwm_dir / f"{kind}-inactive.xpm", kind, inact_bg, fg_inact)
        write_xpm_button(xfwm_dir / f"{kind}-prelight.xpm", kind, act_bg, "#F8FAFC", hover_circle)
        write_xpm_button(xfwm_dir / f"{kind}-pressed.xpm", kind, act_bg, "#F8FAFC", press_circle)


def hex_to_rgb_bytes(hex_color: str) -> tuple[int, int, int]:
    h = hex_color.lstrip("#")
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def write_rgba_png(path: Path, w: int, h: int, rows: list[list[tuple[int, int, int, int]]]) -> None:
    raw = bytearray()
    for y in range(h):
        raw.append(0)  # filter type 0 (None)
        for r, g, b, a in rows[y]:
            raw.extend((r, g, b, a))

    def png_chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=9)
    data = b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", ihdr) + png_chunk(b"IDAT", idat) + png_chunk(b"IEND", b"")
    path.write_bytes(data)


def write_glass_png_rect(
    path: Path,
    w: int,
    h: int,
    fill_rgba: tuple[int, int, int, int],
    top_highlight: tuple[int, int, int, int] | None = None,
    left_rim: tuple[int, int, int, int] | None = None,
    right_rim: tuple[int, int, int, int] | None = None,
    bottom_rim: tuple[int, int, int, int] | None = None,
) -> None:
    rows: list[list[tuple[int, int, int, int]]] = []
    for y in range(h):
        row: list[tuple[int, int, int, int]] = []
        for x in range(w):
            px = fill_rgba
            if top_highlight and y == 0:
                px = top_highlight
            elif bottom_rim and y == h - 1:
                px = bottom_rim
            if left_rim and x == 0:
                px = left_rim
            elif right_rim and x == w - 1:
                px = right_rim
            row.append(px)
        rows.append(row)
    write_rgba_png(path, w, h, rows)


def write_glass_png_button(
    path: Path,
    kind: str,
    bg_rgba: tuple[int, int, int, int],
    fg_rgba: tuple[int, int, int, int],
    top_highlight: tuple[int, int, int, int],
    circle_rgba: tuple[int, int, int, int] | None = None,
) -> None:
    w, h = 28, 30
    rows = [[bg_rgba for _ in range(w)] for _ in range(h)]
    for x in range(w):
        rows[0][x] = top_highlight
    if circle_rgba:
        cx, cy = 13.5, 14.5
        for y in range(1, h):
            for x in range(w):
                if (x - cx) ** 2 + (y - cy) ** 2 <= 9.2 ** 2:
                    rows[y][x] = circle_rgba
    if kind == "close":
        for i in range(-4, 5):
            rows[15 + i][14 + i] = fg_rgba
            rows[15 + i][14 - i] = fg_rgba
    elif kind == "maximize":
        for x in range(10, 19):
            rows[11][x] = fg_rgba
            rows[19][x] = fg_rgba
        for y in range(11, 20):
            rows[y][10] = fg_rgba
            rows[y][18] = fg_rgba
    elif kind == "hide":
        for x in range(10, 19):
            rows[18][x] = fg_rgba
    elif kind == "menu":
        for r_y in (12, 15, 18):
            for x in range(10, 19):
                rows[r_y][x] = fg_rgba
    write_rgba_png(path, w, h, rows)


def compile_xfwm4_glass(xfwm_dir: Path, t: dict) -> None:
    xfwm_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    act_hex = c["bg"]["surface"]
    inact_hex = c["bg"]["primary"]
    rim_act_hex = c["border"]["control"]
    rim_inact_hex = c["border"]["subtle"]
    fg_act_hex = c["text"]["primary"]
    fg_inact_hex = c["text"]["secondary"]

    (xfwm_dir / "themerc").write_text(
        f"""active_text_color={fg_act_hex}
inactive_text_color={fg_inact_hex}
title_vertical_offset_active=0
title_vertical_offset_inactive=0
button_offset=4
button_spacing=2
full_width_title=true
title_horizontal_offset=8
show_app_icon=true
""",
        encoding="utf-8",
    )

    act_rgba = (*hex_to_rgb_bytes(act_hex), 184)
    inact_rgba = (*hex_to_rgb_bytes(inact_hex), 168)
    spec_act = (148, 163, 184, 96)
    spec_inact = (148, 163, 184, 54)
    rim_act_outer = (148, 163, 184, 108)
    rim_act_inner = (*hex_to_rgb_bytes(rim_act_hex), 196)
    rim_inact_outer = (100, 116, 139, 76)
    rim_inact_inner = (*hex_to_rgb_bytes(rim_inact_hex), 168)

    for idx in range(1, 6):
        write_xpm_rect(xfwm_dir / f"title-{idx}-active.xpm", 8, 30, act_hex, rim_act_hex)
        write_xpm_rect(xfwm_dir / f"title-{idx}-inactive.xpm", 8, 30, inact_hex, rim_inact_hex)
        write_glass_png_rect(xfwm_dir / f"title-{idx}-active.png", 8, 30, act_rgba, top_highlight=spec_act)
        write_glass_png_rect(xfwm_dir / f"title-{idx}-inactive.png", 8, 30, inact_rgba, top_highlight=spec_inact)

    write_xpm_rect(xfwm_dir / "top-left-active.xpm", 6, 30, act_hex, rim_act_hex)
    write_xpm_rect(xfwm_dir / "top-left-inactive.xpm", 6, 30, inact_hex, rim_inact_hex)
    write_glass_png_rect(xfwm_dir / "top-left-active.png", 6, 30, act_rgba, top_highlight=spec_act, left_rim=rim_act_outer)
    write_glass_png_rect(xfwm_dir / "top-left-inactive.png", 6, 30, inact_rgba, top_highlight=spec_inact, left_rim=rim_inact_outer)

    write_xpm_rect(xfwm_dir / "top-right-active.xpm", 6, 30, act_hex, rim_act_hex)
    write_xpm_rect(xfwm_dir / "top-right-inactive.xpm", 6, 30, inact_hex, rim_inact_hex)
    write_glass_png_rect(xfwm_dir / "top-right-active.png", 6, 30, act_rgba, top_highlight=spec_act, right_rim=rim_act_outer)
    write_glass_png_rect(xfwm_dir / "top-right-inactive.png", 6, 30, inact_rgba, top_highlight=spec_inact, right_rim=rim_inact_outer)

    for side in ("left", "right"):
        write_xpm_rect(xfwm_dir / f"{side}-active.xpm", 2, 16, rim_act_hex)
        write_xpm_rect(xfwm_dir / f"{side}-inactive.xpm", 2, 16, rim_inact_hex)
        if side == "left":
            write_glass_png_rect(xfwm_dir / "left-active.png", 2, 16, rim_act_inner, left_rim=rim_act_outer)
            write_glass_png_rect(xfwm_dir / "left-inactive.png", 2, 16, rim_inact_inner, left_rim=rim_inact_outer)
        else:
            write_glass_png_rect(xfwm_dir / "right-active.png", 2, 16, rim_act_inner, right_rim=rim_act_outer)
            write_glass_png_rect(xfwm_dir / "right-inactive.png", 2, 16, rim_inact_inner, right_rim=rim_inact_outer)

    for bot in ("bottom", "bottom-left", "bottom-right"):
        write_xpm_rect(xfwm_dir / f"{bot}-active.xpm", 6, 2, rim_act_hex)
        write_xpm_rect(xfwm_dir / f"{bot}-inactive.xpm", 6, 2, rim_inact_hex)
        write_glass_png_rect(xfwm_dir / f"{bot}-active.png", 6, 2, rim_act_inner, bottom_rim=rim_act_outer)
        write_glass_png_rect(xfwm_dir / f"{bot}-inactive.png", 6, 2, rim_inact_inner, bottom_rim=rim_inact_outer)

    fg_act_rgba = (*hex_to_rgb_bytes(fg_act_hex), 255)
    fg_inact_rgba = (*hex_to_rgb_bytes(fg_inact_hex), 210)
    fg_hi_rgba = (248, 250, 252, 255)
    for kind in ("close", "maximize", "hide", "menu"):
        hover_hex = c["semantic"]["danger"] if kind == "close" else c["bg"]["hover"]
        press_hex = c["semantic"]["danger_hover"] if kind == "close" else c["bg"]["active"]
        write_xpm_button(xfwm_dir / f"{kind}-active.xpm", kind, act_hex, fg_act_hex)
        write_xpm_button(xfwm_dir / f"{kind}-inactive.xpm", kind, inact_hex, fg_inact_hex)
        write_xpm_button(xfwm_dir / f"{kind}-prelight.xpm", kind, act_hex, "#F8FAFC", hover_hex)
        write_xpm_button(xfwm_dir / f"{kind}-pressed.xpm", kind, act_hex, "#F8FAFC", press_hex)

        hover_rgba = (*hex_to_rgb_bytes(hover_hex), 228)
        press_rgba = (*hex_to_rgb_bytes(press_hex), 240)
        write_glass_png_button(xfwm_dir / f"{kind}-active.png", kind, act_rgba, fg_act_rgba, spec_act)
        write_glass_png_button(xfwm_dir / f"{kind}-inactive.png", kind, inact_rgba, fg_inact_rgba, spec_inact)
        write_glass_png_button(xfwm_dir / f"{kind}-prelight.png", kind, act_rgba, fg_hi_rgba, spec_act, hover_rgba)
        write_glass_png_button(xfwm_dir / f"{kind}-pressed.png", kind, act_rgba, fg_hi_rgba, spec_act, press_rgba)


def compile_icons(icons_dir: Path) -> None:
    for sub in ("apps", "places", "mimetypes", "devices", "actions", "status"):
        (icons_dir / "scalable" / sub).mkdir(parents=True, exist_ok=True)
    for sz in ("16x16", "22x22"):
        for sub in ("places", "devices"):
            (icons_dir / sz / sub).mkdir(parents=True, exist_ok=True)

    (icons_dir / "index.theme").write_text(
        """[Icon Theme]
Name=Mutara-Icons
Comment=MutaraOS Unified Pure-Vector SVG Icon Theme
Inherits=Papirus-Dark,Adwaita,hicolor
Directories=16x16/places,22x22/places,16x16/devices,22x22/devices,scalable/apps,scalable/places,scalable/mimetypes,scalable/devices,scalable/actions,scalable/status

[16x16/places]
Size=16
Context=Places
Type=Fixed

[22x22/places]
Size=22
Context=Places
Type=Fixed

[16x16/devices]
Size=16
Context=Devices
Type=Fixed

[22x22/devices]
Size=22
Context=Devices
Type=Fixed

[scalable/apps]
Size=48
Type=Scalable
MinSize=16
MaxSize=256

[scalable/places]
Size=64
Type=Scalable
MinSize=25
MaxSize=256

[scalable/mimetypes]
Size=64
Type=Scalable
MinSize=16
MaxSize=256

[scalable/devices]
Size=64
Type=Scalable
MinSize=25
MaxSize=256

[scalable/actions]
Size=16
Type=Scalable
MinSize=16
MaxSize=64

[scalable/status]
Size=16
Type=Scalable
MinSize=16
MaxSize=64
""",
        encoding="utf-8",
    )

    shutil.copyfile(ICONS_SRC / "mutara-logo.svg", icons_dir / "scalable/apps/mutara-logo.svg")
    shutil.copyfile(ICONS_SRC / "mutara-logo.svg", icons_dir / "scalable/apps/distributor-logo.svg")
    shutil.copyfile(ICONS_SRC / "mutara-control-center.svg", icons_dir / "scalable/apps/mutara-control-center.svg")
    shutil.copyfile(ICONS_SRC / "mutara-control-center.svg", icons_dir / "scalable/apps/org.mutara.ControlCenter.svg")
    shutil.copyfile(ICONS_SRC / "mutara-app-center.svg", icons_dir / "scalable/apps/mutara-app-center.svg")
    shutil.copyfile(ICONS_SRC / "mutara-app-center.svg", icons_dir / "scalable/apps/org.mutara.AppCenter.svg")
    shutil.copyfile(ICONS_SRC / "mutara-remote.svg", icons_dir / "scalable/apps/mutara-remote.svg")
    shutil.copyfile(ICONS_SRC / "mutara-remote.svg", icons_dir / "scalable/apps/org.mutara.Remote.svg")
    shutil.copyfile(ICONS_SRC / "mutara-launchpad.svg", icons_dir / "scalable/apps/mutara-launchpad.svg")
    shutil.copyfile(ICONS_SRC / "org.kde.dolphin.svg", icons_dir / "scalable/apps/system-file-manager.svg")
    shutil.copyfile(ICONS_SRC / "org.kde.dolphin.svg", icons_dir / "scalable/apps/org.kde.dolphin.svg")
    shutil.copyfile(ICONS_SRC / "places/folder.svg", icons_dir / "scalable/apps/org.mutara.FileManager.svg")
    for term_alias in ("kitty.svg", "utilities-terminal.svg", "org.xfce.terminal.svg", "terminal.svg"):
        shutil.copyfile(ICONS_SRC / "kitty.svg", icons_dir / "scalable/apps" / term_alias)

    for place_file in (ICONS_SRC / "places").glob("*.svg"):
        shutil.copyfile(place_file, icons_dir / "scalable/places" / place_file.name)

    for mime_file in (ICONS_SRC / "mimetypes").glob("*.svg"):
        shutil.copyfile(mime_file, icons_dir / "scalable/mimetypes" / mime_file.name)

    for dev_file in (ICONS_SRC / "devices").glob("*.svg"):
        shutil.copyfile(dev_file, icons_dir / "scalable/devices" / dev_file.name)

    places_symbolics = {
        "user-home-symbolic.svg",
        "user-desktop-symbolic.svg",
        "folder-desktop-symbolic.svg",
        "folder-documents-symbolic.svg",
        "folder-download-symbolic.svg",
        "folder-downloads-symbolic.svg",
        "folder-music-symbolic.svg",
        "folder-pictures-symbolic.svg",
        "folder-videos-symbolic.svg",
        "folder-code-symbolic.svg",
        "folder-templates-symbolic.svg",
        "folder-publicshare-symbolic.svg",
        "user-trash-symbolic.svg",
        "network-workgroup-symbolic.svg",
        "folder-remote-symbolic.svg",
        "folder-symbolic.svg",
    }
    devices_symbolics = {
        "drive-harddisk-symbolic.svg",
        "drive-harddisk-root-symbolic.svg",
        "drive-harddisk-solidstate-symbolic.svg",
        "drive-removable-media-symbolic.svg",
        "drive-removable-media-usb-symbolic.svg",
    }

    for sym_file in (ICONS_SRC / "symbolic").glob("*.svg"):
        shutil.copyfile(sym_file, icons_dir / "scalable/actions" / sym_file.name)
        shutil.copyfile(sym_file, icons_dir / "scalable/status" / sym_file.name)
        if sym_file.name in places_symbolics:
            shutil.copyfile(sym_file, icons_dir / "scalable/places" / sym_file.name)
            non_sym = sym_file.name[: -len("-symbolic.svg")] + ".svg"
            for sz in ("16x16", "22x22"):
                shutil.copyfile(sym_file, icons_dir / sz / "places" / sym_file.name)
                shutil.copyfile(sym_file, icons_dir / sz / "places" / non_sym)
                if non_sym == "folder-code.svg":
                    for extra in ("folder-projects.svg", "folder-development.svg", "folder-git.svg"):
                        shutil.copyfile(sym_file, icons_dir / sz / "places" / extra)
                elif non_sym == "folder.svg":
                    shutil.copyfile(sym_file, icons_dir / sz / "places/inode-directory.svg")
                elif non_sym == "folder-remote.svg":
                    shutil.copyfile(sym_file, icons_dir / sz / "places/folder-network.svg")
                elif non_sym == "user-trash.svg":
                    shutil.copyfile(sym_file, icons_dir / sz / "places/user-trash-full.svg")
        if sym_file.name in devices_symbolics:
            shutil.copyfile(sym_file, icons_dir / "scalable/devices" / sym_file.name)
            non_sym_dev = sym_file.name[: -len("-symbolic.svg")] + ".svg"
            for sz in ("16x16", "22x22"):
                shutil.copyfile(sym_file, icons_dir / sz / "devices" / sym_file.name)
                shutil.copyfile(sym_file, icons_dir / sz / "devices" / non_sym_dev)
        # Also expose non-symbolic action/status aliases for KDE KIconLoader toolbar lookups
        if sym_file.name.endswith("-symbolic.svg"):
            base_name = sym_file.name[: -len("-symbolic.svg")] + ".svg"
            if not base_name.startswith("mutara-"):
                shutil.copyfile(sym_file, icons_dir / "scalable/actions" / base_name)
                shutil.copyfile(sym_file, icons_dir / "scalable/status" / base_name)


def build_qt5_qss(t: dict, glass: bool = False) -> str:
    c = t["color"]
    r = t["radius"]
    ver = t["meta"]["version"]
    win_bg = "rgba(17, 24, 39, 0.78)" if glass else "#0F1624"
    sidebar_bg = "rgba(11, 15, 25, 0.72)" if glass else c["bg"]["primary"]
    surface_bg = "rgba(17, 24, 39, 0.72)" if glass else "#0F1624"
    view_bg = "rgba(19, 28, 46, 0.84)" if glass else "#131C2E"
    menu_bg = "rgba(17, 24, 39, 0.82)" if glass else c["bg"]["surface"]
    surface_border = "rgba(148, 163, 184, 0.24)" if glass else c["border"]["subtle"]
    mode_name = "Frosted Glass" if glass else "Solid Slate"
    return f"""/* MutaraOS Qt5 / KDE Dolphin Stylesheet ({mode_name}) - tokens.json v{ver} */
QMainWindow,
QDialog {{
    background-color: {win_bg};
    color: {c['text']['primary']};
}}

QWidget {{
    color: {c['text']['primary']};
    selection-background-color: {c['accent']['primary']};
    selection-color: {c['text']['on_accent']};
}}

QToolBar {{
    background-color: {surface_bg};
    border: none;
    border-bottom: 1px solid {surface_border};
    spacing: 4px;
    padding: 6px 10px;
}}

QToolBar::handle,
QToolBar::separator {{
    background-color: {c['border']['subtle']};
    width: 1px;
    height: 18px;
    margin: 4px 6px;
}}

QToolBar QToolButton {{
    background-color: transparent;
    color: {c['text']['primary']};
    border: 1px solid transparent;
    border-radius: 8px;
    min-height: 28px;
    min-width: 28px;
    padding: 3px 9px;
}}

QToolBar QToolButton:hover {{
    background-color: {c['bg']['hover']};
    border-color: {c['border']['control']};
}}

QToolBar QToolButton:pressed,
QToolBar QToolButton:checked {{
    background-color: rgba(59, 130, 246, 0.22);
    border-color: {c['accent']['primary_hover']};
    color: {c['text']['on_accent']};
}}

QToolBar QToolButton:disabled {{
    background-color: transparent;
    border-color: transparent;
    color: {c['text']['disabled']};
}}

KUrlNavigator {{
    background-color: {c['bg']['elevated']};
    border: 1px solid {c['border']['control']};
    border-radius: 8px;
    min-height: 30px;
    padding: 1px 6px;
}}

KUrlNavigator QToolButton,
KUrlNavigator QPushButton {{
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: {r['md']}px;
    color: {c['text']['primary']};
    min-height: 24px;
    min-width: 18px;
    padding: 1px 7px;
}}

KUrlNavigator QToolButton:hover,
KUrlNavigator QPushButton:hover {{
    background-color: rgba(59, 130, 246, 0.20);
    border-color: transparent;
    color: {c['text']['on_accent']};
}}

QPushButton {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['md']}px;
    min-height: 28px;
    padding: 2px 14px;
}}

QPushButton:hover {{
    background-color: {c['bg']['hover']};
    border-color: {c['accent']['primary_hover']};
}}

QPushButton:pressed,
QPushButton:checked {{
    background-color: {c['bg']['active']};
    border-color: {c['accent']['primary_hover']};
}}

QPushButton:disabled {{
    background-color: {c['bg']['surface']};
    border-color: {c['border']['subtle']};
    color: {c['text']['disabled']};
}}

QLineEdit,
QComboBox,
QAbstractSpinBox {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['md']}px;
    min-height: 28px;
    padding: 2px 10px;
    selection-background-color: {c['accent']['primary']};
    selection-color: {c['text']['on_accent']};
}}

QLineEdit:focus,
QComboBox:focus,
QAbstractSpinBox:focus {{
    border: 1px solid {c['accent']['primary_hover']};
}}

QTabWidget::pane {{
    border: none;
    background-color: {view_bg};
}}

QTabBar {{
    background-color: {surface_bg};
    qproperty-drawBase: 0;
}}

QTabBar::tab {{
    background-color: transparent;
    color: {c['text']['secondary']};
    border: 1px solid transparent;
    border-radius: 7px;
    padding: 5px 14px;
    margin: 3px 2px;
}}

QTabBar::tab:hover {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
}}

QTabBar::tab:selected {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['on_accent']};
    border: 1px solid {c['border']['control']};
    border-bottom: 2px solid {c['accent']['primary_hover']};
}}

QDockWidget {{
    background-color: {sidebar_bg};
    color: {c['text']['secondary']};
}}

QDockWidget::title {{
    background-color: {sidebar_bg};
    color: {c['text']['secondary']};
    padding: 6px 10px;
    border-bottom: 1px solid {surface_border};
}}

QDockWidget > QWidget,
PlacesPanel,
QDockWidget KItemListContainer,
QDockWidget QAbstractScrollArea,
QDockWidget QListView,
QDockWidget QTreeView {{
    background-color: {sidebar_bg};
    color: {c['text']['primary']};
    border: none;
}}

DolphinViewContainer,
DolphinView,
DolphinView KItemListContainer,
DolphinView QAbstractScrollArea,
QAbstractItemView,
QListView,
QTreeView,
QTableView {{
    background-color: {view_bg};
    alternate-background-color: #162033;
    color: {c['text']['primary']};
    border: none;
    outline: none;
}}

QAbstractItemView::item,
QListView::item,
QTreeView::item {{
    border: 1px solid transparent;
    border-radius: {r['md']}px;
    padding: 4px 6px;
    margin: 1px 2px;
}}

QAbstractItemView::item:hover,
QListView::item:hover,
QTreeView::item:hover {{
    background-color: rgba(30, 41, 59, 0.85);
    border: 1px solid {c['border']['subtle']};
    border-radius: {r['md']}px;
}}

QAbstractItemView::item:selected,
QListView::item:selected,
QTreeView::item:selected {{
    background-color: rgba(37, 99, 235, 0.22);
    border: 1px solid {c['accent']['primary_hover']};
    border-radius: {r['md']}px;
    color: {c['text']['on_accent']};
}}

QHeaderView::section {{
    background-color: {c['bg']['surface']};
    color: {c['text']['secondary']};
    border: none;
    border-bottom: 1px solid {c['border']['subtle']};
    border-right: 1px solid {c['border']['subtle']};
    min-height: 26px;
    padding: 2px 10px;
}}

QMainWindow::separator,
QSplitter::handle {{
    background-color: {c['border']['subtle']};
    border: none;
    image: none;
}}

QMainWindow::separator:horizontal,
QSplitter::handle:horizontal {{
    width: 1px;
}}

QMainWindow::separator:vertical,
QSplitter::handle:vertical {{
    height: 1px;
}}

QStatusBar,
DolphinStatusBar {{
    background-color: {surface_bg};
    color: {c['text']['secondary']};
    border-top: 1px solid {surface_border};
    min-height: 26px;
}}

QStatusBar::item {{
    border: none;
}}

QProgressBar {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['sm']}px;
    text-align: center;
    max-height: 16px;
}}

QProgressBar::chunk {{
    background-color: {c['accent']['primary']};
    border-radius: 3px;
}}

QScrollBar:vertical {{
    background: transparent;
    width: 8px;
    margin: 2px 1px;
}}

QScrollBar::handle:vertical {{
    background-color: {c['border']['control']};
    border-radius: 3px;
    min-height: 24px;
}}

QScrollBar::handle:vertical:hover {{
    background-color: {c['text']['disabled']};
}}

QScrollBar::add-line:vertical,
QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical,
QScrollBar::sub-page:vertical {{
    background: none;
    height: 0px;
    border: none;
}}

QScrollBar:horizontal {{
    background: transparent;
    height: 8px;
    margin: 1px 2px;
}}

QScrollBar::handle:horizontal {{
    background-color: {c['border']['control']};
    border-radius: 3px;
    min-width: 24px;
}}

QScrollBar::handle:horizontal:hover {{
    background-color: {c['text']['disabled']};
}}

QScrollBar::add-line:horizontal,
QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal,
QScrollBar::sub-page:horizontal {{
    background: none;
    width: 0px;
    border: none;
}}

QMenuBar {{
    background-color: {c['bg']['surface']};
    color: {c['text']['primary']};
    border-bottom: 1px solid {c['border']['subtle']};
}}

QMenuBar::item {{
    background-color: transparent;
    padding: 4px 10px;
    border-radius: {r['sm']}px;
}}

QMenuBar::item:selected {{
    background-color: {c['bg']['hover']};
    color: {c['text']['on_accent']};
}}

QMenu {{
    background-color: {menu_bg};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: 8px;
    padding: 5px;
}}

QMenu::item {{
    background-color: transparent;
    color: {c['text']['primary']};
    border-radius: {r['md']}px;
    padding: 5px 24px 5px 12px;
    margin: 1px 2px;
}}

QMenu::item:selected {{
    background-color: {c['accent']['primary']};
    color: {c['text']['on_accent']};
}}

QMenu::item:disabled {{
    background-color: transparent;
    color: {c['text']['disabled']};
}}

QMenu::separator {{
    height: 1px;
    background-color: {c['border']['subtle']};
    margin: 4px 8px;
}}

QToolTip {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['md']}px;
    padding: 4px 8px;
}}
"""


def compile_qt5ct_assets(qt5ct_dir: Path, t: dict) -> None:
    colors_dir = qt5ct_dir / "colors"
    qss_dir = qt5ct_dir / "qss"
    colors_dir.mkdir(parents=True, exist_ok=True)
    qss_dir.mkdir(parents=True, exist_ok=True)

    (colors_dir / "Mutara-Slate-Dark.conf").write_text(
        """[ColorScheme]
active_colors=#fff1f5f9, #ff182235, #ff1e293b, #ff182235, #ff0b0f19, #ff1e293b, #fff1f5f9, #fff8fafc, #fff1f5f9, #ff131c2e, #ff0f1624, #ff080c14, #ff2563eb, #fff8fafc, #ff3b82f6, #ff94a3b8, #ff162033, #ff0b0f19, #ff182235, #fff1f5f9, #8094a3b8
disabled_colors=#ff64748b, #ff141c2c, #ff1e293b, #ff111827, #ff0b0f19, #ff151e30, #ff64748b, #ff94a3b8, #ff64748b, #ff131c2e, #ff0f1624, #ff080c14, #ff1e3a8a, #ff94a3b8, #ff3b82f6, #ff64748b, #ff162033, #ff0b0f19, #ff141c2c, #ff64748b, #8064748b
inactive_colors=#ffcbd5e1, #ff182235, #ff1e293b, #ff182235, #ff0b0f19, #ff1e293b, #ffcbd5e1, #fff8fafc, #ffcbd5e1, #ff131c2e, #ff0f1624, #ff080c14, #ff2563eb, #fff1f5f9, #ff3b82f6, #ff94a3b8, #ff162033, #ff0b0f19, #ff182235, #fff1f5f9, #8094a3b8
""",
        encoding="utf-8",
    )
    (qss_dir / "mutara-slate-dark.qss").write_text(build_qt5_qss(t, glass=False), encoding="utf-8")
    (qss_dir / "mutara-glass-dark.qss").write_text(build_qt5_qss(t, glass=True), encoding="utf-8")


def render_svg_png(svg_path: Path, png_path: Path, w: int, h: int) -> None:
    rasterize_svg_file(svg_path, png_path, w, h)


def compile_calamares(cal_dir: Path, t: dict) -> None:
    cal_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    r = t["radius"]
    render_svg_png(ICONS_SRC / "mutara-logo.svg", cal_dir / "logo.png", 128, 128)
    render_svg_png(ICONS_SRC / "wallpaper" / "mutara-slate.svg", cal_dir / "welcome.png", 800, 320)

    ver = t["meta"]["version"]
    (cal_dir / "branding.desc").write_text(
        f"""---
componentName: mutara
welcomeStyleCalamares: true
welcomeExpandingLogo: true
windowExpanding: normal
windowSize: 920px,600px
windowPlacement: center
sidebar: widget
navigation: widget

strings:
    productName:         MutaraOS
    shortProductName:    MutaraOS
    version:             {ver} LTS
    shortVersion:        {ver}
    versionedName:       MutaraOS {ver} LTS (Slate)
    shortVersionedName:  MutaraOS {ver}
    bootloaderEntryName: MutaraOS
    productUrl:          https://github.com/muktiaji13/mutara-os
    supportUrl:          https://github.com/muktiaji13/mutara-os

images:
    productLogo:         "logo.png"
    productIcon:         "logo.png"
    productWelcome:      "welcome.png"

slideshow:               "show.qml"
slideshowAPI: 2

style:
   sidebarBackground:        "{c['bg']['surface']}"
   sidebarText:              "{c['text']['secondary']}"
   sidebarTextSelect:        "{c['text']['primary']}"
   sidebarTextHighlight:     "{c['accent']['primary']}"
   SidebarBackground:        "{c['bg']['surface']}"
   SidebarText:              "{c['text']['secondary']}"
   SidebarTextCurrent:       "{c['text']['primary']}"
   SidebarBackgroundCurrent: "{c['accent']['primary']}"
""",
        encoding="utf-8",
    )

    (cal_dir / "show.qml").write_text(
        f"""import QtQuick 2.0;
import calamares.slideshow 1.0;
Presentation {{
    id: presentation
    Slide {{
        Rectangle {{
            anchors.fill: parent
            color: "#0B0F19"
            Text {{
                anchors.centerIn: parent
                text: "MutaraOS {ver} - Lightweight. Cohesive. Ready."
                color: "#F1F5F9"
                font.pixelSize: 20
            }}
        }}
    }}
}}
""",
        encoding="utf-8",
    )

    (cal_dir / "stylesheet.qss").write_text(
        f"""QWidget {{
    background-color: {c['bg']['primary']};
    color: {c['text']['primary']};
    font-family: "Inter";
    font-size: 13px;
}}
#sidebarApp, #sidebarMenuApp, #logoApp {{
    background-color: {c['bg']['surface']};
    color: {c['text']['secondary']};
    border-right: 1px solid {c['border']['subtle']};
}}
QLabel {{
    background-color: transparent;
    color: {c['text']['primary']};
}}
QListView, QTreeView, QScrollArea {{
    background-color: {c['bg']['surface']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['subtle']};
    border-radius: {r['md']}px;
}}
QPushButton {{
    background-color: {c['bg']['elevated']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['md']}px;
    min-height: 34px;
    padding: 0 16px;
}}
QPushButton:hover {{
    background-color: {c['bg']['hover']};
    border-color: {c['accent']['primary_hover']};
}}
QPushButton:disabled {{
    background-color: {c['bg']['surface']};
    color: {c['text']['disabled']};
    border-color: {c['border']['subtle']};
}}
QLineEdit, QComboBox {{
    background-color: {c['bg']['surface']};
    color: {c['text']['primary']};
    border: 1px solid {c['border']['control']};
    border-radius: {r['md']}px;
    min-height: 34px;
    padding: 0 12px;
}}
QLineEdit:focus, QComboBox:focus {{
    border-color: {c['accent']['primary_hover']};
}}
""",
        encoding="utf-8",
    )


def compile_terminalrc(term_path: Path, t: dict) -> None:
    term_path.parent.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    palette = ";".join(c["terminal_ansi"])
    term_path.write_text(
        f"""[Configuration]
FontName={t['typography']['font_mono']} 10
ColorBackground={c['bg']['primary']}
ColorForeground={c['text']['primary']}
ColorCursor={c['accent']['primary_hover']}
ColorCursorUseDefault=FALSE
ColorSelection={c['accent']['primary']}
ColorSelectionUseDefault=FALSE
ColorPalette={palette}
MiscMenubarDefault=FALSE
MiscBordersDefault=TRUE
MiscToolbarsDefault=FALSE
ScrollingBar=TERMINAL_SCROLLBAR_NONE
MiscDefaultGeometry=104x28
""",
        encoding="utf-8",
    )


def build_notify_css(t: dict, glass: bool = False) -> str:
    r = t["radius"]
    if glass:
        return f"""/* MutaraOS OS Notification Theme (Frosted Glass) */
window#XfceNotifyWindow,
window#XfceNotifyWindow.background,
window#XfceNotifyWindow.xfce4-notifyd,
#XfceNotifyWindow,
#XfceNotifyWindow.xfce4-notifyd {{
  background-color: rgba(24, 36, 58, 0.34);
  background-image: linear-gradient(160deg, rgba(76, 106, 150, 0.46), rgba(24, 36, 58, 0.34) 52%, rgba(15, 23, 42, 0.44));
  color: #F8FAFC;
  border: 1px solid rgba(226, 232, 240, 0.34);
  border-radius: {r['xl']}px;
  padding: 16px 18px;
  box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.18);
}}

#XfceNotifyWindow:hover {{
  background-color: rgba(30, 44, 70, 0.42);
  border-color: rgba(241, 245, 249, 0.48);
}}

#XfceNotifyWindow label,
#XfceNotifyWindow image {{
  color: #F1F5F9;
}}

#XfceNotifyWindow label#summary {{
  color: #F8FAFC;
  font-weight: 700;
  font-size: 13px;
}}

#XfceNotifyWindow label#body {{
  color: #CBD5E1;
  font-size: 12px;
}}

#XfceNotifyWindow button {{
  background-image: none;
  background-color: rgba(241, 245, 249, 0.12);
  color: #F8FAFC;
  border: 1px solid rgba(226, 232, 240, 0.28);
  border-radius: 8px;
  min-height: 28px;
  padding: 2px 12px;
  box-shadow: none;
}}

#XfceNotifyWindow button:hover {{
  background-color: rgba(59, 130, 246, 0.38);
  border-color: rgba(147, 197, 253, 0.56);
  color: #FFFFFF;
}}

#XfceNotifyWindow progressbar {{
  min-height: 6px;
  border-radius: {r['sm']}px;
}}

#XfceNotifyWindow progressbar trough {{
  background-image: none;
  background-color: rgba(15, 23, 42, 0.46);
  border: 1px solid rgba(226, 232, 240, 0.22);
  border-radius: {r['sm']}px;
  min-height: 6px;
}}

#XfceNotifyWindow progressbar progress {{
  background-image: none;
  background-color: #3B82F6;
  border: none;
  border-radius: {r['sm']}px;
  min-height: 6px;
}}
"""
    return f"""/* MutaraOS OS Notification Theme (Solid Slate) */
window#XfceNotifyWindow,
window#XfceNotifyWindow.background,
window#XfceNotifyWindow.xfce4-notifyd,
#XfceNotifyWindow,
#XfceNotifyWindow.xfce4-notifyd {{
  background-image: none;
  background-color: #111827;
  color: #F1F5F9;
  border: 1px solid #334155;
  border-radius: {r['xl']}px;
  padding: 16px 18px;
  box-shadow: none;
}}

#XfceNotifyWindow:hover {{
  background-color: #182235;
  border-color: #3B82F6;
}}

#XfceNotifyWindow label,
#XfceNotifyWindow image {{
  color: #F1F5F9;
}}

#XfceNotifyWindow label#summary {{
  color: #F8FAFC;
  font-weight: 700;
  font-size: 13px;
}}

#XfceNotifyWindow label#body {{
  color: #94A3B8;
  font-size: 12px;
}}

#XfceNotifyWindow button {{
  background-image: none;
  background-color: #182235;
  color: #F1F5F9;
  border: 1px solid #334155;
  border-radius: {r['md']}px;
  min-height: 28px;
  padding: 2px 12px;
  box-shadow: none;
}}

#XfceNotifyWindow button:hover {{
  background-color: #2563EB;
  border-color: #3B82F6;
  color: #F8FAFC;
}}

#XfceNotifyWindow progressbar {{
  min-height: 6px;
  border-radius: {r['sm']}px;
}}

#XfceNotifyWindow progressbar trough {{
  background-image: none;
  background-color: #0B0F19;
  border: 1px solid #1E293B;
  border-radius: {r['sm']}px;
  min-height: 6px;
}}

#XfceNotifyWindow progressbar progress {{
  background-image: none;
  background-color: #3B82F6;
  border: none;
  border-radius: {r['sm']}px;
  min-height: 6px;
}}
"""


def build_glass_gtk3_css(t: dict) -> str:
    r = t["radius"]
    notify_glass = build_notify_css(t, glass=True)
    return f"""/* MutaraOS Optional Frosted Glass Overlay (GTK3 / XFCE Shells) */
.xfce4-panel,
.xfce4-panel.background {{
  background-color: rgba(24, 36, 58, 0.34);
  background-image: linear-gradient(180deg, rgba(71, 98, 138, 0.44), rgba(15, 23, 42, 0.30));
  border-bottom: 1px solid rgba(226, 232, 240, 0.28);
  box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.14);
}}

.xfce4-panel button:hover {{
  background-color: rgba(241, 245, 249, 0.12);
  border-color: rgba(226, 232, 240, 0.22);
}}

.xfce4-panel menu,
window.popup menu,
menu,
.menu,
.context-menu,
.csd menu,
popover,
popover.background {{
  background-color: rgba(17, 24, 39, 0.66);
  border: 1px solid rgba(226, 232, 240, 0.26);
  border-radius: {r['lg']}px;
}}

#whiskermenu-window,
#whiskermenu-window.background {{
  background-color: rgba(15, 23, 42, 0.58);
  border: 1px solid rgba(226, 232, 240, 0.28);
  border-radius: {r['xl']}px;
}}

#whiskermenu-window scrolledwindow,
#whiskermenu-window treeview,
#whiskermenu-window iconview,
#whiskermenu-window entry {{
  background-color: rgba(24, 34, 53, 0.46);
}}

{notify_glass}"""


def build_glass_gtk4_css(t: dict) -> str:
    r = t["radius"]
    return f"""/* MutaraOS Optional Frosted Glass Overlay (GTK4 Native Shells) */
window.mutara-window,
window.mutara-appcenter-window {{
  background-color: transparent;
}}

.mutara-sidebar {{
  background-color: rgba(17, 24, 39, 0.64);
  border-right: 1px solid rgba(148, 163, 184, 0.22);
}}

.mc-sidebar {{
  background-color: rgba(11, 15, 25, 0.64);
  border-right: 1px solid rgba(148, 163, 184, 0.22);
}}

.mc-topbar {{
  background-color: rgba(17, 24, 39, 0.68);
  border-bottom: 1px solid rgba(148, 163, 184, 0.22);
}}

.mutara-canvas {{
  background-color: rgba(11, 15, 25, 0.78);
}}

.mc-workspace {{
  background-color: rgba(17, 24, 39, 0.78);
}}

.surface-card,
.surface-panel,
.st-card,
.st-action-bar {{
  background-color: rgba(17, 24, 39, 0.72);
  border-color: rgba(148, 163, 184, 0.22);
}}

.mc-card,
.mc-modal-card {{
  background-color: rgba(24, 34, 53, 0.72);
  border-color: rgba(148, 163, 184, 0.22);
}}

popover.background > contents,
window.dialog,
dialog > box {{
  background-color: rgba(17, 24, 39, 0.78);
  border: 1px solid rgba(148, 163, 184, 0.24);
  border-radius: {r['lg']}px;
}}
"""


def compile_picom_configs(xdg_mutara_dir: Path) -> None:
    xdg_mutara_dir.mkdir(parents=True, exist_ok=True)
    (xdg_mutara_dir / "picom-glass-glx.conf").write_text(
        """# MutaraOS Frosted Glass Compositor Profile (GLX + Dual-Kawase Blur + 12px Rounded Borders)
backend = "glx";
vsync = true;
glx-no-stencil = true;
glx-no-rebind-pixmap = true;
use-damage = true;

corner-radius = 12;
round-borders = 1;
frame-opacity = 0.74;

rounded-corners-exclude = [
  "window_type = 'dock' && class_g != 'Mutara-dock'",
  "window_type = 'desktop'",
  "class_g = 'Plank'",
  "class_g = 'Mutara-osd'",
  "_NET_WM_STATE@:32a *= '_NET_WM_STATE_FULLSCREEN'"
];

blur: {
  method = "dual_kawase";
  strength = 8;
  background = true;
  background-frame = true;
  background-fixed = true;
};

blur-background-exclude = [
  "window_type = 'desktop'",
  "class_g = 'Plank'",
  "class_g = 'Xfce4-screenshooter'",
  "class_g = 'Mutara-osd'"
];

shadow = true;
shadow-radius = 16;
shadow-opacity = 0.28;
shadow-offset-x = -14;
shadow-offset-y = -10;
shadow-exclude = [
  "window_type = 'dock'",
  "window_type = 'desktop'",
  "window_type = 'notification'",
  "class_g = 'Xfce4-notifyd'",
  "class_g = 'Plank'",
  "class_g = 'Mutara-osd'",
  "_GTK_FRAME_EXTENTS@:c"
];

fading = false;
detect-rounded-corners = true;
detect-client-opacity = true;
detect-transient = true;
wintypes: {
  tooltip = { fade = false; shadow = false; opacity = 0.94; focus = true; full-shadow = false; };
  notification = { fade = false; shadow = false; opacity = 1.0; };
  dock = { shadow = false; clip-shadow-above = true; };
  dnd = { shadow = false; };
  popup_menu = { opacity = 1.0; shadow = true; };
  dropdown_menu = { opacity = 1.0; shadow = true; };
};
""",
        encoding="utf-8",
    )

    (xdg_mutara_dir / "picom-glass-xrender.conf").write_text(
        """# MutaraOS Frosted Glass Compositor Profile (Safe XRender Software Fallback)
backend = "xrender";
vsync = false;
use-damage = true;

corner-radius = 12;
frame-opacity = 0.82;

rounded-corners-exclude = [
  "window_type = 'dock' && class_g != 'Mutara-dock'",
  "window_type = 'desktop'",
  "class_g = 'Plank'",
  "class_g = 'Mutara-osd'",
  "_NET_WM_STATE@:32a *= '_NET_WM_STATE_FULLSCREEN'"
];

shadow = false;
fading = false;
detect-rounded-corners = true;
detect-client-opacity = true;
detect-transient = true;
""",
        encoding="utf-8",
    )


def compile_kitty_config(kitty_dir: Path, t: dict) -> None:
    kitty_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    ansi = c["terminal_ansi"]
    ansi_lines = "\n".join(f"color{i} {ansi[i]}" for i in range(16))
    (kitty_dir / "kitty.conf").write_text(
        f"""# MutaraOS Primary Terminal Configuration (compiled from design-system/tokens.json v{t['meta']['version']})
font_family {t['typography']['font_mono']}
bold_font auto
italic_font auto
bold_italic_font auto
font_size 10.5

cursor {c['accent']['primary_hover']}
cursor_text_color {c['bg']['primary']}
cursor_shape beam
cursor_beam_thickness 1.8
cursor_blink_interval 0.5
cursor_stop_blinking_after 15.0

scrollback_lines 8000
wheel_scroll_multiplier 4.0

enable_audio_bell no
visual_bell_duration 0.0
confirm_os_window_close 0
remember_window_size no
initial_window_width 108c
initial_window_height 30c
window_padding_width 10 16
placement_strategy center

detect_urls yes
url_color {c['accent']['secondary']}
url_style curly
open_url_with default

tab_bar_edge top
tab_bar_min_tabs 1
tab_bar_style powerline
tab_powerline_style slanted
tab_title_template " {{index}}: {{title}} "
active_tab_title_template " {{index}}: {{title}} "
tab_bar_background {c['bg']['primary']}
active_tab_foreground {c['text']['on_accent']}
active_tab_background {c['accent']['primary']}
active_tab_font_style bold
inactive_tab_foreground {c['text']['secondary']}
inactive_tab_background {c['bg']['elevated']}
inactive_tab_font_style normal

foreground {c['text']['primary']}
background {c['bg']['primary']}
selection_foreground {c['text']['on_accent']}
selection_background {c['accent']['primary']}

{ansi_lines}

dynamic_background_opacity yes
background_opacity 1.0
include mutara-glass-active.conf
""",
        encoding="utf-8",
    )
    (kitty_dir / "mutara-glass-active.conf").write_text(
        "# Managed live by mutara-profile sync-ui (0.74 in Frosted Glass, 1.0 in Solid Slate / RAM Saver)\n"
        "background_opacity 1.0\n",
        encoding="utf-8",
    )


def compile_fastfetch_config(ff_dir: Path) -> None:
    ff_dir.mkdir(parents=True, exist_ok=True)
    ff_cfg = {
        "$schema": "https://github.com/fastfetch-cli/fastfetch/raw/dev/doc/json_schema.json",
        "logo": {
            "source": "/etc/fastfetch/mutara-logo.txt",
            "color": {
                "1": "blue",
                "2": "cyan",
            },
            "padding": {
                "top": 1,
                "left": 1,
                "right": 3,
            },
        },
        "display": {
            "separator": "  ",
            "color": {
                "keys": "cyan",
                "title": "blue",
            },
        },
        "modules": [
            {"type": "title", "color": {"user": "cyan", "at": "white", "host": "blue"}},
            {"type": "custom", "format": "\u001b[38;2;59;130;246m╭─ System ─────────────────────────────╮\u001b[0m"},
            {"type": "os", "key": "│ OS      ", "keyColor": "cyan"},
            {"type": "kernel", "key": "│ Kernel  ", "keyColor": "cyan"},
            {"type": "uptime", "key": "│ Uptime  ", "keyColor": "cyan"},
            {"type": "packages", "key": "│ Pkgs    ", "keyColor": "cyan"},
            {"type": "shell", "key": "│ Shell   ", "keyColor": "cyan"},
            {"type": "wm", "key": "│ Desktop ", "keyColor": "cyan"},
            {"type": "theme", "key": "│ Theme   ", "keyColor": "cyan"},
            {"type": "custom", "format": "\u001b[38;2;59;130;246m├─ Hardware ───────────────────────────┤\u001b[0m"},
            {"type": "cpu", "key": "│ CPU     ", "keyColor": "blue"},
            {"type": "gpu", "key": "│ GPU     ", "keyColor": "blue"},
            {"type": "memory", "key": "│ Memory  ", "keyColor": "blue"},
            {"type": "disk", "key": "│ Storage ", "folders": "/", "keyColor": "blue"},
            {"type": "custom", "format": "\u001b[38;2;59;130;246m╰──────────────────────────────────────╯\u001b[0m"},
            {"type": "colors", "paddingLeft": 2, "symbol": "circle"},
        ],
    }
    (ff_dir / "config.jsonc").write_text(
        json.dumps(ff_cfg, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )


def compile_plank_themes(plank_themes_dir: Path) -> None:
    glass_dir = plank_themes_dir / "Mutara-MacGlass"
    solid_dir = plank_themes_dir / "Mutara-MacSolid"
    glass_dir.mkdir(parents=True, exist_ok=True)
    solid_dir.mkdir(parents=True, exist_ok=True)

    common_body = """[PlankTheme]
TopRoundness=16
BottomRoundness=16
LineWidth=1
OuterStrokeColor={outer}
FillStartColor={fill_start}
FillEndColor={fill_end}
InnerStrokeColor={inner}

[PlankDockTheme]
HorizPadding=6
TopPadding=4
BottomPadding=4
ItemPadding=4
IndicatorSize=5
IconShadowSize=0
UrgentBounceHeight=1.4
LaunchBounceHeight=0.55
FadeOpacity=1
ClickTime=250
UrgentBounceTime=500
LaunchBounceTime=500
ActiveTime=250
SlideTime=250
FadeTime=200
HideTime=200
ItemMoveTime=300
AutoPinning=true
UrgentHueShift=0
"""
    (glass_dir / "dock.theme").write_text(
        common_body.format(
            outer="226;;232;;240;;78",
            fill_start="24;;36;;58;;112",
            fill_end="15;;23;;42;;128",
            inner="255;;255;;255;;42",
        ),
        encoding="utf-8",
    )
    (solid_dir / "dock.theme").write_text(
        common_body.format(
            outer="51;;65;;85;;255",
            fill_start="17;;24;;39;;245",
            fill_end="17;;24;;39;;245",
            inner="148;;163;;184;;32",
        ),
        encoding="utf-8",
    )


def compile_all(out_dir: Path) -> None:
    materialize_source_svgs()
    tokens = json.loads(TOKENS_FILE.read_text(encoding="utf-8"))

    tokens_css = build_tokens_css(tokens)
    gtk3_css = build_gtk3_css(tokens, tokens_css)
    gtk4_css = build_gtk4_css(tokens, tokens_css)
    glass_gtk3_css = build_glass_gtk3_css(tokens)
    glass_gtk4_css = build_glass_gtk4_css(tokens)
    notify_dark_css = build_notify_css(tokens, glass=False)
    notify_glass_css = build_notify_css(tokens, glass=True)

    ds_share = out_dir / "usr/share/mutara/design-system"
    ds_share.mkdir(parents=True, exist_ok=True)
    (ds_share / "tokens.css").write_text(tokens_css, encoding="utf-8")
    (ds_share / "mutara-gtk4.css").write_text(gtk4_css, encoding="utf-8")
    (ds_share / "mutara-glass-gtk3.css").write_text(glass_gtk3_css, encoding="utf-8")
    (ds_share / "mutara-glass-gtk4.css").write_text(glass_gtk4_css, encoding="utf-8")
    (ds_share / "mutara-notify-dark.css").write_text(notify_dark_css, encoding="utf-8")
    (ds_share / "mutara-notify-glass.css").write_text(notify_glass_css, encoding="utf-8")

    theme_root = out_dir / "usr/share/themes/Mutara-Dark"
    (theme_root / "gtk-3.0").mkdir(parents=True, exist_ok=True)
    (theme_root / "gtk-4.0").mkdir(parents=True, exist_ok=True)
    (theme_root / "xfce-notify-4.0").mkdir(parents=True, exist_ok=True)
    (theme_root / "index.theme").write_text(
        """[Desktop Entry]
Type=X-GNOME-Metatheme
Name=Mutara-Dark
Comment=MutaraOS Centralized Dark Design System Theme
Encoding=UTF-8

[X-GNOME-Metatheme]
GtkTheme=Mutara-Dark
MetacityTheme=Mutara-Dark
IconTheme=Mutara-Icons
CursorTheme=Adwaita
ButtonLayout=:minimize,maximize,close
""",
        encoding="utf-8",
    )
    (theme_root / "gtk-3.0/gtk.css").write_text(gtk3_css, encoding="utf-8")
    (theme_root / "gtk-4.0/gtk.css").write_text(gtk4_css, encoding="utf-8")
    (theme_root / "xfce-notify-4.0/gtk.css").write_text(notify_dark_css, encoding="utf-8")

    compile_xfwm4(theme_root / "xfwm4", tokens)

    glass_theme_root = out_dir / "usr/share/themes/Mutara-Glass"
    (glass_theme_root / "gtk-3.0").mkdir(parents=True, exist_ok=True)
    (glass_theme_root / "gtk-4.0").mkdir(parents=True, exist_ok=True)
    (glass_theme_root / "xfce-notify-4.0").mkdir(parents=True, exist_ok=True)
    (glass_theme_root / "index.theme").write_text(
        """[Desktop Entry]
Type=X-GNOME-Metatheme
Name=Mutara-Glass
Comment=MutaraOS Frosted Glass & Rounded Window Border Theme
Encoding=UTF-8

[X-GNOME-Metatheme]
GtkTheme=Mutara-Glass
MetacityTheme=Mutara-Glass
IconTheme=Mutara-Icons
CursorTheme=Adwaita
ButtonLayout=:minimize,maximize,close
""",
        encoding="utf-8",
    )
    (glass_theme_root / "gtk-3.0/gtk.css").write_text(gtk3_css + "\n" + glass_gtk3_css, encoding="utf-8")
    (glass_theme_root / "gtk-4.0/gtk.css").write_text(gtk4_css + "\n" + glass_gtk4_css, encoding="utf-8")
    (glass_theme_root / "xfce-notify-4.0/gtk.css").write_text(notify_glass_css, encoding="utf-8")
    compile_xfwm4_glass(glass_theme_root / "xfwm4", tokens)

    compile_icons(out_dir / "usr/share/icons/Mutara-Icons")
    compile_qt5ct_assets(out_dir / "usr/share/qt5ct", tokens)
    compile_picom_configs(out_dir / "etc/xdg/mutara")
    compile_kitty_config(out_dir / "etc/skel/.config/kitty", tokens)
    compile_fastfetch_config(out_dir / "etc/skel/.config/fastfetch")
    compile_plank_themes(out_dir / "usr/share/plank/themes")

    bg_dir = out_dir / "usr/share/backgrounds/mutara"
    render_svg_png(ICONS_SRC / "wallpaper/mutara-slate.svg", bg_dir / "mutara-slate-1080p.png", 1920, 1080)
    render_svg_png(ICONS_SRC / "wallpaper/mutara-slate.svg", bg_dir / "mutara-slate-768p.png", 1366, 768)

    branding_dir = out_dir / "usr/share/mutara/branding"
    render_svg_png(ICONS_SRC / "mutara-logo.svg", branding_dir / "mutara-fastfetch.png", 256, 256)
    from PIL import Image
    _ff_im = Image.open(branding_dir / "mutara-fastfetch.png").convert("RGBA")
    _r, _g, _b, _a = _ff_im.split()
    Image.merge("RGBA", (_b, _g, _r, _a)).save(branding_dir / "mutara-fastfetch-kitty021.png")

    compile_terminalrc(out_dir / "etc/skel/.config/xfce4/terminal/terminalrc", tokens)
    compile_calamares(out_dir / "etc/calamares/branding/mutara", tokens)
    compile_grub(out_dir / "boot/grub", tokens)
    compile_plymouth(out_dir / "usr/share/plymouth/themes/mutara-os", tokens)

    gtk_settings_ini = f"""[Settings]
gtk-theme-name=Mutara-Dark
gtk-icon-theme-name=Mutara-Icons
gtk-cursor-theme-name=Adwaita
gtk-font-name={tokens['typography']['font_ui']} 10
gtk-application-prefer-dark-theme=1
gtk-enable-animations=1
"""
    for ini_rel in (
        "etc/gtk-3.0/settings.ini",
        "etc/gtk-4.0/settings.ini",
        "etc/skel/.config/gtk-3.0/settings.ini",
        "etc/skel/.config/gtk-4.0/settings.ini",
    ):
        ini_path = out_dir / ini_rel
        ini_path.parent.mkdir(parents=True, exist_ok=True)
        ini_path.write_text(gtk_settings_ini, encoding="utf-8")

    inactive_glass_css = (
        "/* MutaraOS Optional Frosted Glass Overlay */\n"
        "/* Inactive in Solid Slate default mode */\n"
    )
    skel_gtk3_dir = out_dir / "etc/skel/.config/gtk-3.0"
    skel_gtk3_dir.mkdir(parents=True, exist_ok=True)
    (skel_gtk3_dir / "gtk.css").write_text(
        '/* MutaraOS GTK3 Optional Glass Overlay Loader */\n@import url("mutara-glass-active.css");\n',
        encoding="utf-8",
    )
    (skel_gtk3_dir / "mutara-glass-active.css").write_text(inactive_glass_css, encoding="utf-8")

    skel_gtk4_dir = out_dir / "etc/skel/.config/gtk-4.0"
    skel_gtk4_dir.mkdir(parents=True, exist_ok=True)
    (skel_gtk4_dir / "gtk.css").write_text(
        gtk4_css
        + '\n/* MutaraOS GTK4 Optional Glass Overlay Loader */\n@import url("mutara-glass-active.css");\n',
        encoding="utf-8",
    )
    (skel_gtk4_dir / "mutara-glass-active.css").write_text(inactive_glass_css, encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Compile MutaraOS Design System tokens.")
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path("/mnt/hdd/home/mukti/.cache/mutara-build/design-out"),
    )
    args = parser.parse_args()
    compile_all(args.out_dir.resolve())


if __name__ == "__main__":
    main()
