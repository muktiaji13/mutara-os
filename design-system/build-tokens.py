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
import subprocess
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
radiobutton radio {{
  background-image: none;
  background-color: @bg_primary;
  border: 1px solid @border_control;
  min-width: 16px;
  min-height: 16px;
}}

checkbutton check {{
  border-radius: {r['sm']}px;
}}

radiobutton radio {{
  border-radius: 99px;
}}

checkbutton check:checked,
radiobutton radio:checked {{
  background-color: @accent_primary;
  border-color: @accent_primary_hover;
  color: @fg_on_accent;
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

/* Sidebars, Lists & TreeViews */
placessidebar,
.sidebar,
treeview.view {{
  background-color: @bg_surface;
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
list row:hover,
treeview.view:hover {{
  background-color: @bg_hover;
}}

placessidebar row:selected,
list row:selected,
treeview.view:selected {{
  background-color: @accent_subtle;
  color: @fg_primary;
  border: 1px solid @accent_primary_hover;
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


def compile_icons(icons_dir: Path) -> None:
    for sub in ("apps", "places", "actions", "status"):
        (icons_dir / "scalable" / sub).mkdir(parents=True, exist_ok=True)

    (icons_dir / "index.theme").write_text(
        """[Icon Theme]
Name=Mutara-Icons
Comment=MutaraOS Unified Pure-Vector SVG Icon Theme
Inherits=Papirus-Dark,Adwaita,hicolor
Directories=scalable/apps,scalable/places,scalable/actions,scalable/status

[scalable/apps]
Size=48
Type=Scalable
MinSize=16
MaxSize=256

[scalable/places]
Size=64
Type=Scalable
MinSize=16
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
    shutil.copyfile(ICONS_SRC / "folder.svg", icons_dir / "scalable/apps/system-file-manager.svg")
    shutil.copyfile(ICONS_SRC / "folder.svg", icons_dir / "scalable/apps/org.mutara.FileManager.svg")

    for place_svg in ("folder.svg", "folder-code.svg", "folder-documents.svg", "folder-download.svg", "user-home.svg"):
        shutil.copyfile(ICONS_SRC / place_svg, icons_dir / "scalable/places" / place_svg)
    shutil.copyfile(ICONS_SRC / "folder.svg", icons_dir / "scalable/places/inode-directory.svg")

    for sym_file in (ICONS_SRC / "symbolic").glob("*.svg"):
        shutil.copyfile(sym_file, icons_dir / "scalable/actions" / sym_file.name)
        shutil.copyfile(sym_file, icons_dir / "scalable/status" / sym_file.name)


def render_svg_png(svg_path: Path, png_path: Path, w: int, h: int) -> None:
    rasterize_svg_file(svg_path, png_path, w, h)


def compile_calamares(cal_dir: Path, t: dict) -> None:
    cal_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    r = t["radius"]
    render_svg_png(ICONS_SRC / "mutara-logo.svg", cal_dir / "logo.png", 128, 128)
    render_svg_png(ICONS_SRC / "wallpaper" / "mutara-slate.svg", cal_dir / "welcome.png", 800, 320)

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
    version:             0.3.0 LTS
    shortVersion:        0.3.0
    versionedName:       MutaraOS 0.3.0 LTS (Slate)
    shortVersionedName:  MutaraOS 0.3.0
    bootloaderEntryName: MutaraOS
    productUrl:          https://github.com/muktiaji13
    supportUrl:          https://github.com/muktiaji13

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
        """import QtQuick 2.0;
import calamares.slideshow 1.0;
Presentation {
    id: presentation
    Slide {
        Rectangle {
            anchors.fill: parent
            color: "#0B0F19"
            Text {
                anchors.centerIn: parent
                text: "MutaraOS 0.3.0 — Lightweight. Cohesive. Ready."
                color: "#F1F5F9"
                font.pixelSize: 20
            }
        }
    }
}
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


def build_glass_gtk3_css(t: dict) -> str:
    r = t["radius"]
    return f"""/* MutaraOS Optional Frosted Glass Overlay (GTK3 / XFCE Shells) */
.xfce4-panel,
.xfce4-panel.background {{
  background-color: rgba(11, 15, 25, 0.80);
  border-bottom: 1px solid rgba(148, 163, 184, 0.22);
}}

.xfce4-panel menu,
window.popup menu,
menu,
.csd menu,
popover,
popover.background {{
  background-color: rgba(17, 24, 39, 0.88);
  border: 1px solid rgba(148, 163, 184, 0.20);
  border-radius: {r['lg']}px;
}}

#whiskermenu-window {{
  background-color: rgba(11, 15, 25, 0.84);
  border: 1px solid rgba(148, 163, 184, 0.22);
  border-radius: {r['lg']}px;
}}

#whiskermenu-window scrolledwindow,
#whiskermenu-window treeview,
#whiskermenu-window iconview {{
  background-color: rgba(17, 24, 39, 0.72);
}}

#XfceNotifyWindow {{
  background-color: rgba(11, 15, 25, 0.86);
  border: 1px solid rgba(148, 163, 184, 0.22);
  border-radius: {r['lg']}px;
}}
"""


def build_glass_gtk4_css(t: dict) -> str:
    r = t["radius"]
    return f"""/* MutaraOS Optional Frosted Glass Overlay (GTK4 Native Shells) */
window.mutara-window,
window.mutara-appcenter-window {{
  background-color: transparent;
}}

.mutara-sidebar {{
  background-color: rgba(17, 24, 39, 0.80);
  border-right: 1px solid rgba(148, 163, 184, 0.20);
}}

.mc-sidebar {{
  background-color: rgba(11, 15, 25, 0.80);
  border-right: 1px solid rgba(148, 163, 184, 0.20);
}}

.mc-topbar {{
  background-color: rgba(17, 24, 39, 0.84);
  border-bottom: 1px solid rgba(148, 163, 184, 0.18);
}}

.mutara-canvas {{
  background-color: rgba(11, 15, 25, 0.94);
}}

.mc-workspace {{
  background-color: rgba(17, 24, 39, 0.94);
}}

.surface-card,
.surface-panel,
.st-card,
.st-action-bar {{
  background-color: rgba(17, 24, 39, 0.86);
  border-color: rgba(148, 163, 184, 0.18);
}}

.mc-card,
.mc-modal-card {{
  background-color: rgba(24, 34, 53, 0.86);
  border-color: rgba(148, 163, 184, 0.18);
}}

popover.background > contents,
window.dialog,
dialog > box {{
  background-color: rgba(17, 24, 39, 0.90);
  border: 1px solid rgba(148, 163, 184, 0.22);
  border-radius: {r['lg']}px;
}}
"""


def compile_all(out_dir: Path) -> None:
    materialize_source_svgs()
    tokens = json.loads(TOKENS_FILE.read_text(encoding="utf-8"))

    tokens_css = build_tokens_css(tokens)
    gtk3_css = build_gtk3_css(tokens, tokens_css)
    gtk4_css = build_gtk4_css(tokens, tokens_css)
    glass_gtk3_css = build_glass_gtk3_css(tokens)
    glass_gtk4_css = build_glass_gtk4_css(tokens)

    ds_share = out_dir / "usr/share/mutara/design-system"
    ds_share.mkdir(parents=True, exist_ok=True)
    (ds_share / "tokens.css").write_text(tokens_css, encoding="utf-8")
    (ds_share / "mutara-gtk4.css").write_text(gtk4_css, encoding="utf-8")
    (ds_share / "mutara-glass-gtk3.css").write_text(glass_gtk3_css, encoding="utf-8")
    (ds_share / "mutara-glass-gtk4.css").write_text(glass_gtk4_css, encoding="utf-8")

    theme_root = out_dir / "usr/share/themes/Mutara-Dark"
    (theme_root / "gtk-3.0").mkdir(parents=True, exist_ok=True)
    (theme_root / "gtk-4.0").mkdir(parents=True, exist_ok=True)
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

    compile_xfwm4(theme_root / "xfwm4", tokens)
    compile_icons(out_dir / "usr/share/icons/Mutara-Icons")

    bg_dir = out_dir / "usr/share/backgrounds/mutara"
    render_svg_png(ICONS_SRC / "wallpaper/mutara-slate.svg", bg_dir / "mutara-slate-1080p.png", 1920, 1080)
    render_svg_png(ICONS_SRC / "wallpaper/mutara-slate.svg", bg_dir / "mutara-slate-768p.png", 1366, 768)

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
