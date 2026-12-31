#!/usr/bin/env python3
"""Generates and maintains pure-vector SVG source assets in design-system/icons-src/."""
from __future__ import annotations

import json
from pathlib import Path

DESIGN_DIR = Path(__file__).resolve().parent
TOKENS_FILE = DESIGN_DIR / "tokens.json"
ICONS_SRC = DESIGN_DIR / "icons-src"


def build_logo_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.35"/>
  <path d="M16 46V18L32 34L48 18V46" fill="none" stroke="{accent_primary}" stroke-width="5.5" stroke-linecap="round" stroke-linejoin="round"/>
  <path d="M24 18L32 26L40 18" fill="none" stroke="{accent_cyan}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
  <circle cx="32" cy="44" r="3" fill="{accent_cyan}"/>
</svg>
"""


def build_control_center_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.35"/>
  <rect x="14" y="19" width="36" height="4" rx="2" fill="#334155"/>
  <rect x="14" y="19" width="22" height="4" rx="2" fill="{accent_primary}"/>
  <circle cx="36" cy="21" r="5" fill="#F8FAFC" stroke="{accent_hover}" stroke-width="2"/>
  <rect x="14" y="30" width="36" height="4" rx="2" fill="#334155"/>
  <rect x="14" y="30" width="12" height="4" rx="2" fill="{accent_cyan}"/>
  <circle cx="26" cy="32" r="5" fill="#F8FAFC" stroke="{accent_cyan}" stroke-width="2"/>
  <rect x="14" y="41" width="36" height="4" rx="2" fill="#334155"/>
  <rect x="14" y="41" width="28" height="4" rx="2" fill="{accent_hover}"/>
  <circle cx="42" cy="43" r="5" fill="#F8FAFC" stroke="{accent_primary}" stroke-width="2"/>
</svg>
"""


def build_app_center_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.35"/>
  <path d="M16 24H48L45 48C44.8 50.2 43 52 40.8 52H23.2C21 52 19.2 50.2 19 48L16 24Z" fill="#243247" stroke="#475569" stroke-width="1.5"/>
  <path d="M24 24V19C24 14.6 27.6 11 32 11C36.4 11 40 14.6 40 19V24" fill="none" stroke="{accent_cyan}" stroke-width="3" stroke-linecap="round"/>
  <path d="M32 31V43M27 38L32 43.5L37 38" fill="none" stroke="{accent_hover}" stroke-width="2.8" stroke-linecap="round" stroke-linejoin="round"/>
</svg>
"""


def build_remote_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.35"/>
  <rect x="13" y="17" width="38" height="25" rx="4" fill="#243247" stroke="{accent_primary}" stroke-width="2"/>
  <path d="M24 48H40M32 42V48" stroke="#94A3B8" stroke-width="2.5" stroke-linecap="round"/>
  <path d="M25 32L32 25L39 32M32 25V36" fill="none" stroke="{accent_cyan}" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"/>
</svg>
"""


def build_launchpad_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.45"/>
  <rect x="14" y="14" width="9" height="9" rx="2.5" fill="{accent_primary}"/>
  <rect x="27.5" y="14" width="9" height="9" rx="2.5" fill="{accent_cyan}"/>
  <rect x="41" y="14" width="9" height="9" rx="2.5" fill="#F1F5F9" fill-opacity="0.88"/>
  <rect x="14" y="27.5" width="9" height="9" rx="2.5" fill="{accent_hover}"/>
  <rect x="27.5" y="27.5" width="9" height="9" rx="2.5" fill="#F1F5F9" fill-opacity="0.92"/>
  <rect x="41" y="27.5" width="9" height="9" rx="2.5" fill="{accent_primary}"/>
  <rect x="14" y="41" width="9" height="9" rx="2.5" fill="#94A3B8"/>
  <rect x="27.5" y="41" width="9" height="9" rx="2.5" fill="{accent_hover}"/>
  <rect x="41" y="41" width="9" height="9" rx="2.5" fill="{accent_cyan}"/>
</svg>
"""


def build_dolphin_app_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.42"/>
  <path d="M14 21C14 18.79 15.79 17 18 17H27.5L31.5 21H46C48.21 21 50 22.79 50 25V44C50 46.21 48.21 48 46 48H18C15.79 48 14 46.21 14 44V21Z" fill="{accent_primary}"/>
  <rect x="17" y="23" width="30" height="6" rx="2" fill="#F8FAFC" fill-opacity="0.92"/>
  <rect x="14" y="26" width="36" height="22" rx="4.5" fill="{accent_hover}"/>
  <rect x="26" y="34" width="12" height="3" rx="1.5" fill="#F8FAFC"/>
  <path d="M18 44H46" stroke="{accent_cyan}" stroke-width="2" stroke-linecap="round" stroke-opacity="0.85"/>
</svg>
"""


def build_terminal_app_svg(accent_primary: str, accent_hover: str, accent_cyan: str, bg_elevated: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <rect x="4" y="4" width="56" height="56" rx="14" fill="{bg_elevated}" stroke="{accent_hover}" stroke-width="1.5" stroke-opacity="0.48"/>
  <rect x="10" y="12" width="44" height="40" rx="9" fill="#0B0F19" stroke="#334155" stroke-width="1.2"/>
  <circle cx="17" cy="18" r="2" fill="{accent_hover}"/>
  <circle cx="23.5" cy="18" r="2" fill="{accent_cyan}"/>
  <path d="M18 28L26 34L18 40" fill="none" stroke="{accent_cyan}" stroke-width="3.2" stroke-linecap="round" stroke-linejoin="round"/>
  <path d="M30 40H42" stroke="#F8FAFC" stroke-width="3.2" stroke-linecap="round"/>
</svg>
"""


def build_folder_svg(bg_elevated: str, bg_hover: str, border_ctrl: str, accent: str, glyph_d: str = "") -> str:
    _ = (bg_elevated, bg_hover, border_ctrl)
    is_cyan = accent.upper() == "#06B6D4"
    back_fill = "#0369A1" if is_cyan else "#1D4ED8"
    back_stroke = "#0284C7" if is_cyan else "#2563EB"
    front_fill = "#0284C7" if is_cyan else "#2563EB"
    front_lip = "#38BDF8" if is_cyan else "#60A5FA"
    front_stroke = "#38BDF8" if is_cyan else "#3B82F6"
    glyph = ""
    if glyph_d:
        glyph = (
            f'<path d="{glyph_d}" fill="none" stroke="#F8FAFC" stroke-width="2.1" '
            'stroke-linecap="round" stroke-linejoin="round" stroke-opacity="0.95"/>'
        )
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <path d="M8 15C8 12.79 9.79 11 12 11H25.5L30.5 16H52C54.21 16 56 17.79 56 20V49C56 51.21 54.21 53 52 53H12C9.79 53 8 51.21 8 49V15Z" fill="{back_fill}" stroke="{back_stroke}" stroke-width="1.2"/>
  <rect x="12" y="18" width="40" height="8" rx="2.5" fill="#E2E8F0" fill-opacity="0.90"/>
  <rect x="8" y="22" width="48" height="31" rx="5.5" fill="{front_fill}" stroke="{front_stroke}" stroke-width="1.2"/>
  <path d="M11 23.5H53" stroke="{front_lip}" stroke-width="1.8" stroke-linecap="round" stroke-opacity="0.82"/>
  {glyph}
</svg>
"""


def build_trash_svg(full: bool, accent_blue: str, accent_cyan: str) -> str:
    papers = ""
    if full:
        papers = (
            f'<path d="M21 18L26 11L33 16L39 10L44 18Z" fill="{accent_blue}" fill-opacity="0.85" '
            f'stroke="{accent_cyan}" stroke-width="1.3" stroke-linejoin="round"/>'
        )
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  {papers}
  <path d="M25 14C25 12.3 26.3 11 28 11H36C37.7 11 39 12.3 39 14V17H25V14Z" fill="#1E293B" stroke="#475569" stroke-width="1.5"/>
  <rect x="14" y="17" width="36" height="5" rx="2.5" fill="#243247" stroke="#475569" stroke-width="1.5"/>
  <path d="M18 22H46L43.5 51C43.3 52.7 41.9 54 40.2 54H23.8C22.1 54 20.7 52.7 20.5 51L18 22Z" fill="#182235" stroke="#475569" stroke-width="1.5"/>
  <path d="M26 28V47M32 28V47M38 28V47" stroke="#94A3B8" stroke-width="2" stroke-linecap="round"/>
</svg>
"""


def build_device_svg(kind: str, accent_blue: str, accent_cyan: str, accent_green: str) -> str:
    if kind == "usb":
        inner = f"""
  <rect x="20" y="10" width="24" height="14" rx="2" fill="#243247" stroke="#64748B" stroke-width="1.5"/>
  <rect x="25" y="14" width="4" height="5" rx="1" fill="{accent_cyan}"/>
  <rect x="35" y="14" width="4" height="5" rx="1" fill="{accent_cyan}"/>
  <rect x="16" y="23" width="32" height="31" rx="6" fill="#182235" stroke="#475569" stroke-width="1.5"/>
  <path d="M32 31V44M32 31L27 36M32 31L37 36" fill="none" stroke="{accent_blue}" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
"""
    elif kind == "optical":
        inner = f"""
  <rect x="10" y="10" width="44" height="44" rx="10" fill="#182235" stroke="#475569" stroke-width="1.5"/>
  <circle cx="32" cy="32" r="15" fill="#243247" stroke="{accent_cyan}" stroke-width="1.8"/>
  <circle cx="32" cy="32" r="5" fill="#0B0F19" stroke="#94A3B8" stroke-width="1.5"/>
"""
    else:
        inner = f"""
  <rect x="12" y="10" width="40" height="44" rx="7" fill="#182235" stroke="#475569" stroke-width="1.5"/>
  <rect x="17" y="16" width="30" height="22" rx="4" fill="#243247" stroke="#334155" stroke-width="1.2"/>
  <circle cx="32" cy="27" r="6" fill="none" stroke="{accent_blue}" stroke-width="2"/>
  <circle cx="32" cy="27" r="2" fill="{accent_cyan}"/>
  <rect x="17" y="43" width="30" height="6" rx="3" fill="#0B0F19" stroke="#334155" stroke-width="1"/>
  <circle cx="42" cy="46" r="1.8" fill="{accent_green}"/>
"""
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">{inner}</svg>
"""


def build_mimetype_svg(accent: str, glyph_svg: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <path d="M14 8H40L50 18V53C50 54.66 48.66 56 47 56H14C12.34 56 11 54.66 11 53V11C11 9.34 12.34 8 14 8Z" fill="#182235" stroke="#475569" stroke-width="1.5" stroke-linejoin="round"/>
  <path d="M40 8V16C40 17.1 40.9 18 42 18H50L40 8Z" fill="#243247" stroke="#475569" stroke-width="1.5" stroke-linejoin="round"/>
  <path d="M17 51H44" stroke="{accent}" stroke-width="3" stroke-linecap="round"/>
  {glyph_svg}
</svg>
"""


# Pure stroke-free filled outlines (fill-rule="evenodd", achromatic #E6E6E6 so GTK3/GTK4
# GtkSymbolicPaintable recolors 100% as foreground and GdkPixbuf/KIconLoader direct loaders render crisp light glyphs).
SYMBOLIC_PATHS: dict[str, str] = {
    "go-previous-symbolic": '<path d="M9.9 2.9L4.8 8L9.9 13.1L11.1 11.9L7.2 8L11.1 4.1Z"/>',
    "go-next-symbolic": '<path d="M6.1 2.9L4.9 4.1L8.8 8L4.9 11.9L6.1 13.1L11.2 8Z"/>',
    "go-up-symbolic": '<path d="M8 4.8L2.9 9.9L4.1 11.1L8 7.2L11.9 11.1L13.1 9.9Z"/>',
    "go-home-symbolic": '<path d="M8 2.3L2 7.4L3.1 8.6L4.2 7.7V13.5H7.1V10H8.9V13.5H11.8V7.7L12.9 8.6L14 7.4Z"/>',
    "view-refresh-symbolic": '<path d="M8 2.5A5.5 5.5 0 1 0 13.3 9.5H11.6A3.9 3.9 0 1 1 10.7 5.2L8.9 7H13.5V2.4L11.8 4.1A5.5 5.5 0 0 0 8 2.5Z"/>',
    "system-search-symbolic": '<path fill-rule="evenodd" d="M6.8 2A4.8 4.8 0 1 0 9.6 10.7L12.9 14L14.1 12.8L10.8 9.5A4.8 4.8 0 0 0 6.8 2ZM6.8 3.6A3.2 3.2 0 1 1 6.8 10A3.2 3.2 0 1 1 6.8 3.6Z"/>',
    "edit-find-symbolic": '<path fill-rule="evenodd" d="M6.8 2A4.8 4.8 0 1 0 9.6 10.7L12.9 14L14.1 12.8L10.8 9.5A4.8 4.8 0 0 0 6.8 2ZM6.8 3.6A3.2 3.2 0 1 1 6.8 10A3.2 3.2 0 1 1 6.8 3.6Z"/>',
    "sidebar-show-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V13H6V3H3.5ZM7.5 3V13H12.5V3H7.5Z"/>',
    "view-grid-symbolic": '<path d="M2.5 2.5H7V7H2.5ZM9 2.5H13.5V7H9ZM2.5 9H7V13.5H2.5ZM9 9H13.5V13.5H9Z"/>',
    "view-list-icons-symbolic": '<path d="M2.5 2.5H7V7H2.5ZM9 2.5H13.5V7H9ZM2.5 9H7V13.5H2.5ZM9 9H13.5V13.5H9Z"/>',
    "view-list-symbolic": '<path d="M2.5 3.6H13.5V5.2H2.5ZM2.5 7.2H13.5V8.8H2.5ZM2.5 10.8H13.5V12.4H2.5Z"/>',
    "view-list-details-symbolic": '<path d="M2.2 3.4H4.0V5.2H2.2ZM5.4 3.6H13.8V5.0H5.4ZM2.2 7.1H4.0V8.9H2.2ZM5.4 7.3H13.8V8.7H5.4ZM2.2 10.8H4.0V12.6H2.2ZM5.4 11.0H13.8V12.4H5.4Z"/>',
    "view-list-tree-symbolic": '<path d="M2 2.5H6V4.5H2ZM4 5.2H5.4V11.8H4ZM5.4 7.2H8V8.6H5.4ZM8.6 6.8H14V8.8H8.6ZM5.4 11.0H8V12.4H5.4ZM8.6 10.6H14V12.6H8.6Z"/>',
    "view-dual-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V13H7.25V3H3.5ZM8.75 3V13H12.5V3H8.75Z"/>',
    "view-split-left-right-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V13H7.25V3H3.5ZM8.75 3V13H12.5V3H8.75Z"/>',
    "open-menu-symbolic": '<path d="M2.5 3.6H13.5V5.2H2.5ZM2.5 7.2H13.5V8.8H2.5ZM2.5 10.8H13.5V12.4H2.5Z"/>',
    "application-menu-symbolic": '<path d="M2.5 3.6H13.5V5.2H2.5ZM2.5 7.2H13.5V8.8H2.5ZM2.5 10.8H13.5V12.4H2.5Z"/>',
    "folder-new-symbolic": '<path fill-rule="evenodd" d="M2 3.8C2 3.1 2.6 2.5 3.3 2.5H6.5L7.9 4H12.7C13.4 4 14 4.6 14 5.3V12.2C14 12.9 13.4 13.5 12.7 13.5H3.3C2.6 13.5 2 12.9 2 12.2V3.8ZM7.3 6.2V8.2H5.3V9.6H7.3V11.6H8.7V9.6H10.7V8.2H8.7V6.2H7.3Z"/>',
    "view-hidden-symbolic": '<path fill-rule="evenodd" d="M8 3.2C4.8 3.2 2.4 5.3 1.3 8C2.4 10.7 4.8 12.8 8 12.8C11.2 12.8 13.6 10.7 14.7 8C13.6 5.3 11.2 3.2 8 3.2ZM8 4.8A3.2 3.2 0 1 1 8 11.2A3.2 3.2 0 1 1 8 4.8ZM8 6.3A1.7 1.7 0 1 0 8 9.7A1.7 1.7 0 1 0 8 6.3Z"/>',
    "view-sort-symbolic": '<path d="M4.2 2.5V10.8L2.5 9.1L1.4 10.2L5 13.8L8.6 10.2L7.5 9.1L5.8 10.8V2.5ZM9.5 3.5H14.2V5.0H9.5ZM9.5 6.8H13.0V8.3H9.5ZM9.5 10.1H11.8V11.6H9.5Z"/>',
    "configure-symbolic": '<path d="M2 3.4H8.2V5H2ZM10.8 3.4H14V5H10.8ZM8.6 2.3H10.4V6.1H8.6ZM2 7.2H4.8V8.8H2ZM7.4 7.2H14V8.8H7.4ZM5.2 6.1H7V9.9H5.2ZM2 11H9.8V12.6H2ZM12.4 11H14V12.6H12.4ZM10.2 9.9H12V13.7H10.2Z"/>',
    "document-properties-symbolic": '<path fill-rule="evenodd" d="M8 1.8A6.2 6.2 0 1 0 8 14.2A6.2 6.2 0 1 0 8 1.8ZM8 3.3A4.7 4.7 0 1 1 8 12.7A4.7 4.7 0 1 1 8 3.3ZM7.2 4.8H8.8V6.3H7.2V4.8ZM7.2 7.3H8.8V11.3H7.2V7.3Z"/>',
    "object-select-symbolic": '<path d="M6.4 11.8L2.7 8.1L3.9 6.9L6.4 9.4L12.1 3.7L13.3 4.9Z"/>',
    "radio-checked-symbolic": '<circle cx="8" cy="8" r="3.8"/>',
    "pan-end-symbolic": '<path d="M6.0 3.5L10.8 8.0L6.0 12.5V3.5Z"/>',
    "pan-start-symbolic": '<path d="M10.0 3.5L5.2 8.0L10.0 12.5V3.5Z"/>',
    "pan-down-symbolic": '<path d="M3.5 6.0L8.0 10.8L12.5 6.0H3.5Z"/>',
    "pan-up-symbolic": '<path d="M3.5 10.0L8.0 5.2L12.5 10.0H3.5Z"/>',
    "changes-prevent-symbolic": '<path fill-rule="evenodd" d="M8 2A3.2 3.2 0 0 0 4.8 5.2V6.8H3.5V13.8H12.5V6.8H11.2V5.2A3.2 3.2 0 0 0 8 2ZM6.4 5.2A1.6 1.6 0 0 1 9.6 5.2V6.8H6.4V5.2Z"/>',
    "network-wireless-signal-excellent-symbolic": '<path d="M8 3.0C4.9 3.0 2.2 4.2 0.4 6.1L1.6 7.3C3.1 5.7 5.4 4.6 8 4.6C10.6 4.6 12.9 5.7 14.4 7.3L15.6 6.1C13.8 4.2 11.1 3.0 8 3.0ZM8 6.2C5.8 6.2 3.9 7.0 2.6 8.4L3.8 9.6C4.8 8.5 6.3 7.8 8 7.8C9.7 7.8 11.2 8.5 12.2 9.6L13.4 8.4C12.1 7.0 10.2 6.2 8 6.2ZM8 9.4C6.8 9.4 5.7 9.9 4.9 10.7L8 13.8L11.1 10.7C10.3 9.9 9.2 9.4 8 9.4Z"/>',
    "network-wireless-signal-good-symbolic": '<path d="M8 6.2C5.8 6.2 3.9 7.0 2.6 8.4L3.8 9.6C4.8 8.5 6.3 7.8 8 7.8C9.7 7.8 11.2 8.5 12.2 9.6L13.4 8.4C12.1 7.0 10.2 6.2 8 6.2ZM8 9.4C6.8 9.4 5.7 9.9 4.9 10.7L8 13.8L11.1 10.7C10.3 9.9 9.2 9.4 8 9.4Z"/>',
    "network-wireless-signal-ok-symbolic": '<path d="M8 8.0C6.4 8.0 5.0 8.6 4.0 9.6L8 13.8L12.0 9.6C11.0 8.6 9.6 8.0 8 8.0Z"/>',
    "network-wireless-signal-weak-symbolic": '<path d="M8 10.2C7.1 10.2 6.3 10.6 5.7 11.2L8 13.8L10.3 11.2C9.7 10.6 8.9 10.2 8 10.2Z"/>',
    "network-wireless-signal-none-symbolic": '<path fill-rule="evenodd" d="M8 3.2C4.9 3.2 2.2 4.4 0.5 6.3L8 13.8L15.5 6.3C13.8 4.4 11.1 3.2 8 3.2ZM8 4.8C10.4 4.8 12.5 5.6 13.9 7.0L8 12.1L2.1 7.0C3.5 5.6 5.6 4.8 8 4.8Z"/>',
    "network-wireless-offline-symbolic": '<path d="M2.3 1.5L1.2 2.6L3.3 4.7C2.1 5.3 1.2 6.1 0.4 7.0L1.6 8.2C2.3 7.4 3.3 6.6 4.5 6.0L6.3 7.8C5.3 8.1 4.4 8.7 3.7 9.5L4.9 10.7C5.6 10.0 6.5 9.5 7.5 9.4L12.9 14.8L14.0 13.7L2.3 1.5ZM8 3.0C6.9 3.0 5.9 3.2 4.9 3.5L6.2 4.8C6.8 4.7 7.4 4.6 8 4.6C10.6 4.6 12.9 5.7 14.4 7.3L15.6 6.1C13.8 4.2 11.1 3.0 8 3.0ZM8 10.8L6.3 12.1L8 13.8L9.6 12.2L8 10.8Z"/>',
    "zoom-in-symbolic": '<path d="M7.2 3.5H8.8V7.2H12.5V8.8H8.8V12.5H7.2V8.8H3.5V7.2H7.2Z"/>',
    "zoom-out-symbolic": '<path d="M3.5 7.2H12.5V8.8H3.5Z"/>',
    "window-close-symbolic": '<path d="M4.3 3.2L3.2 4.3L6.9 8L3.2 11.7L4.3 12.8L8 9.1L11.7 12.8L12.8 11.7L9.1 8L12.8 4.3L11.7 3.2L8 6.9Z"/>',
    "window-maximize-symbolic": '<path fill-rule="evenodd" d="M3 3H13V13H3V3ZM4.6 4.6V11.4H11.4V4.6H4.6Z"/>',
    "window-minimize-symbolic": '<path d="M3.5 10.6H12.5V12.2H3.5Z"/>',
    "view-reveal-symbolic": '<path fill-rule="evenodd" d="M8 3.2C4.8 3.2 2.4 5.3 1.3 8C2.4 10.7 4.8 12.8 8 12.8C11.2 12.8 13.6 10.7 14.7 8C13.6 5.3 11.2 3.2 8 3.2ZM8 4.8A3.2 3.2 0 1 1 8 11.2A3.2 3.2 0 1 1 8 4.8ZM8 6.3A1.7 1.7 0 1 0 8 9.7A1.7 1.7 0 1 0 8 6.3Z"/>',
    "view-conceal-symbolic": '<path fill-rule="evenodd" d="M2.9 1.8L1.8 2.9L3.8 4.9C2.7 5.7 1.9 6.8 1.3 8C2.4 10.7 4.8 12.8 8 12.8C9.5 12.8 10.8 12.3 11.9 11.6L13.1 12.8L14.2 11.7L2.9 1.8ZM8 4.8C9.8 4.8 11.2 6.2 11.2 8C11.2 8.4 11.1 8.8 10.9 9.2L9.6 7.9C9.6 7.0 8.9 6.3 8 6.3L6.8 5.1C7.2 4.9 7.6 4.8 8 4.8ZM5.1 6.8L9.2 10.9C8.8 11.1 8.4 11.2 8 11.2C6.2 11.2 4.8 9.8 4.8 8C4.8 7.6 4.9 7.2 5.1 6.8Z"/>',
    "system-shutdown-symbolic": '<path d="M7.2 2H8.8V8.2H7.2ZM4.7 3.7L5.8 4.9A3.9 3.9 0 1 0 10.2 4.9L11.3 3.7A5.5 5.5 0 1 1 4.7 3.7Z"/>',
    "system-reboot-symbolic": '<path d="M8 2.5A5.5 5.5 0 1 0 13.3 9.5H11.6A3.9 3.9 0 1 1 10.7 5.2L8.9 7H13.5V2.4L11.8 4.1A5.5 5.5 0 0 0 8 2.5Z"/>',
    "system-suspend-symbolic": '<path d="M9.6 2.2A5.8 5.8 0 1 0 13.8 10.8A4.8 4.8 0 0 1 9.6 2.2Z"/>',
    "system-lock-screen-symbolic": '<path fill-rule="evenodd" d="M8 2A3.2 3.2 0 0 0 4.8 5.2V6.8H3.5V13.8H12.5V6.8H11.2V5.2A3.2 3.2 0 0 0 8 2ZM6.4 5.2A1.6 1.6 0 0 1 9.6 5.2V6.8H6.4V5.2Z"/>',
    "avatar-default-symbolic": '<path d="M8 2.5A2.8 2.8 0 1 0 8 8.1A2.8 2.8 0 1 0 8 2.5ZM8 9.4C4.9 9.4 2.8 11.0 2.6 13.5H13.4C13.2 11.0 11.1 9.4 8 9.4Z"/>',
    "utilities-terminal-symbolic": '<path fill-rule="evenodd" d="M2 2.5H14V13.5H2V2.5ZM3.5 4V12H12.5V4H3.5ZM4.9 5.5L7.8 8L4.9 10.5L4.0 9.4L5.7 8L4.0 6.6L4.9 5.5ZM8.2 9.4H11.4V10.8H8.2V9.4Z"/>',
    "user-home-symbolic": '<path d="M8 2.3L2 7.4L3.1 8.6L4.2 7.7V13.5H7.1V10H8.9V13.5H11.8V7.7L12.9 8.6L14 7.4Z"/>',
    "user-desktop-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V10.5C14 11.05 13.55 11.5 13 11.5H9V13H11.2V14.4H4.8V13H7V11.5H3C2.45 11.5 2 11.05 2 10.5V2.5ZM3.5 3V10H12.5V3H3.5Z"/>',
    "folder-desktop-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V10.5C14 11.05 13.55 11.5 13 11.5H9V13H11.2V14.4H4.8V13H7V11.5H3C2.45 11.5 2 11.05 2 10.5V2.5ZM3.5 3V10H12.5V3H3.5Z"/>',
    "folder-documents-symbolic": '<path fill-rule="evenodd" d="M3.5 1.5H9.8L13 4.7V13.5C13 14.05 12.55 14.5 12 14.5H3.5C2.95 14.5 2.5 14.05 2.5 13.5V2.5C2.5 1.95 2.95 1.5 3.5 1.5ZM4 3V13H11.5V5.5H9V3H4ZM5.2 7.2H10.3V8.5H5.2V7.2ZM5.2 9.8H9.2V11.1H5.2V9.8Z"/>',
    "folder-download-symbolic": '<path d="M7.2 2H8.8V8.4L11.2 6L12.3 7.1L8 11.4L3.7 7.1L4.8 6L7.2 8.4V2ZM2.5 12.6H13.5V14.2H2.5V12.6Z"/>',
    "folder-downloads-symbolic": '<path d="M7.2 2H8.8V8.4L11.2 6L12.3 7.1L8 11.4L3.7 7.1L4.8 6L7.2 8.4V2ZM2.5 12.6H13.5V14.2H2.5V12.6Z"/>',
    "folder-music-symbolic": '<path d="M6 3.2L13 2V10.8A2.4 2.4 0 1 1 11.5 8.6V4.6L7.5 5.3V11.8A2.4 2.4 0 1 1 6 9.6V3.2Z"/>',
    "folder-pictures-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V11.2L6.2 8.5L8.6 10.9L10.4 9.1L12.5 11.2V3H3.5ZM10.2 4.6A1.3 1.3 0 1 0 10.2 7.2A1.3 1.3 0 1 0 10.2 4.6Z"/>',
    "folder-videos-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM6.2 5.2V10.8L10.8 8L6.2 5.2Z"/>',
    "folder-code-symbolic": '<path d="M5.6 4.4L2 8L5.6 11.6L6.7 10.5L4.2 8L6.7 5.5L5.6 4.4ZM10.4 4.4L9.3 5.5L11.8 8L9.3 10.5L10.4 11.6L14 8L10.4 4.4ZM8.6 3.2L6.2 12.8L7.5 13.1L9.9 3.5L8.6 3.2Z"/>',
    "folder-templates-symbolic": '<path fill-rule="evenodd" d="M2.5 2.2L13.8 13.5H2.5V2.2ZM4.2 6.1V11.8H9.9L4.2 6.1Z"/>',
    "folder-publicshare-symbolic": '<path d="M11.5 2.2A2.2 2.2 0 1 0 11.5 6.6A2.2 2.2 0 0 0 9.6 5.5L6.4 7.2A2.2 2.2 0 0 1 6.4 8.8L9.6 10.5A2.2 2.2 0 1 0 10.3 9.3L7.1 7.6A2.2 2.2 0 1 0 4.5 10.2A2.2 2.2 0 0 0 6.1 9.5L9.3 11.2A2.2 2.2 0 1 0 11.5 9.4A2.2 2.2 0 0 0 9.9 10.1L6.7 8.4A2.2 2.2 0 0 0 6.7 7.6L9.9 5.9A2.2 2.2 0 0 0 11.5 6.6Z"/>',
    "network-workgroup-symbolic": '<path fill-rule="evenodd" d="M8 1.5A6.5 6.5 0 1 0 8 14.5A6.5 6.5 0 1 0 8 1.5ZM7.2 3.1C5.2 3.5 3.6 5.1 3.2 7.2H7.2V3.1ZM8.8 3.1V7.2H12.8C12.4 5.1 10.8 3.5 8.8 3.1ZM12.8 8.8H8.8V12.9C10.8 12.5 12.4 10.9 12.8 8.8ZM7.2 12.9V8.8H3.2C3.6 10.9 5.2 12.5 7.2 12.9Z"/>',
    "folder-remote-symbolic": '<path fill-rule="evenodd" d="M2 3.5C2 2.95 2.45 2.5 3 2.5H6.3L7.7 4H13C13.55 4 14 4.45 14 5V11C14 11.55 13.55 12 13 12H8.8V13.2H11.5V14.5H4.5V13.2H7.2V12H3C2.45 12 2 11.55 2 11V3.5ZM3.5 5.2V10.5H12.5V5.2H3.5Z"/>',
    "drive-harddisk-symbolic": '<path fill-rule="evenodd" d="M3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5C2 1.95 2.45 1.5 3 1.5ZM3.6 3V9.6H12.4V3H3.6ZM3.6 11V13H12.4V11H3.6ZM10.2 11.4H11.6V12.6H10.2V11.4Z"/>',
    "drive-harddisk-root-symbolic": '<path fill-rule="evenodd" d="M3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5C2 1.95 2.45 1.5 3 1.5ZM3.6 3V9.6H12.4V3H3.6ZM8.8 4.1L6.2 8.7H7.5L10.1 4.1H8.8ZM3.6 11V13H12.4V11H3.6ZM10.2 11.4H11.6V12.6H10.2V11.4Z"/>',
    "drive-harddisk-solidstate-symbolic": '<path fill-rule="evenodd" d="M3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5C2 1.95 2.45 1.5 3 1.5ZM3.6 3V9.6H12.4V3H3.6ZM5.5 4.5H10.5V8.1H5.5V4.5ZM3.6 11V13H12.4V11H3.6ZM10.2 11.4H11.6V12.6H10.2V11.4Z"/>',
    "drive-removable-media-symbolic": '<path fill-rule="evenodd" d="M5 1.5H11V5H12.5C13.05 5 13.5 5.45 13.5 6V12.5C13.5 13.6 12.6 14.5 11.5 14.5H4.5C3.4 14.5 2.5 13.6 2.5 12.5V6C2.5 5.45 2.95 5 3.5 5H5V1.5ZM6.4 2.8V5H9.6V2.8H6.4ZM4 6.5V12.5H12V6.5H4Z"/>',
    "drive-removable-media-usb-symbolic": '<path fill-rule="evenodd" d="M5 1.5H11V5H12.5C13.05 5 13.5 5.45 13.5 6V12.5C13.5 13.6 12.6 14.5 11.5 14.5H4.5C3.4 14.5 2.5 13.6 2.5 12.5V6C2.5 5.45 2.95 5 3.5 5H5V1.5ZM6.4 2.8V5H9.6V2.8H6.4ZM4 6.5V12.5H12V6.5H4Z"/>',
    "media-eject-symbolic": '<path d="M8 3.2L3.2 9.2H12.8L8 3.2ZM3.2 11.2H12.8V12.8H3.2V11.2Z"/>',
    "user-trash-symbolic": '<path fill-rule="evenodd" d="M6 2.2H10V3.5H13V5H11.8L11.1 13.8H4.9L4.2 5H3V3.5H6V2.2ZM5.8 5L6.3 12.2H9.7L10.2 5H5.8Z"/>',
    "folder-symbolic": '<path fill-rule="evenodd" d="M2 3.8C2 3.1 2.6 2.5 3.3 2.5H6.5L7.9 4H12.7C13.4 4 14 4.6 14 5.3V12.2C14 12.9 13.4 13.5 12.7 13.5H3.3C2.6 13.5 2 12.9 2 12.2V3.8ZM3.5 5.5V12H12.5V5.5H3.5Z"/>',
    "mutara-dashboard-symbolic": '<path d="M2 2H7.2V7.2H2ZM8.8 2H14V5.6H8.8ZM8.8 7.2H14V14H8.8ZM2 8.8H7.2V14H2Z"/>',
    "mutara-health-symbolic": '<path d="M2 7.2H4.8L6.2 3.4L8.9 11.4L10.6 7.2H14V8.8H11.6L9.1 14.4L6.1 6.2L5.2 8.8H2Z"/>',
    "mutara-tasks-symbolic": '<path fill-rule="evenodd" d="M2 2.5H14V13.5H2V2.5ZM3.6 4.2V5.8H12.4V4.2H3.6ZM3.6 7.2V8.8H10.2V7.2H3.6ZM3.6 10.2V11.8H8.4V10.2H3.6Z"/>',
    "mutara-storage-symbolic": '<path fill-rule="evenodd" d="M2.5 2.5H13.5V13.5H2.5V2.5ZM4 4V8.8H12V4H4ZM4 10.2V12H12V10.2H4ZM9.8 10.6H11.2V11.6H9.8V10.6Z"/>',
    "mutara-network-symbolic": '<path d="M5.2 2.2L2 5.4L3.1 6.5L4.4 5.2V12.5H6V5.2L7.3 6.5L8.4 5.4ZM10.8 13.8L14 10.6L12.9 9.5L11.6 10.8V3.5H10V10.8L8.7 9.5L7.6 10.6Z"/>',
    "mutara-tuner-symbolic": '<path d="M2 3.4H8.2V5H2ZM10.8 3.4H14V5H10.8ZM8.6 2.3H10.4V6.1H8.6ZM2 7.2H4.8V8.8H2ZM7.4 7.2H14V8.8H7.4ZM5.2 6.1H7V9.9H5.2ZM2 11H9.8V12.6H2ZM12.4 11H14V12.6H12.4ZM10.2 9.9H12V13.7H10.2Z"/>',
    "mutara-shield-symbolic": '<path fill-rule="evenodd" d="M8 1.8L2.5 4V8.1C2.5 11.4 4.8 13.8 8 14.5C11.2 13.8 13.5 11.4 13.5 8.1V4L8 1.8ZM8 3.5L11.9 5.1V8.1C11.9 10.5 10.3 12.3 8 12.9C5.7 12.3 4.1 10.5 4.1 8.1V5.1L8 3.5Z"/>',
    "mutara-software-symbolic": '<path d="M8 1L2 3.8V8.5C2 12.2 4.5 14.3 8 15C11.5 14.3 14 12.2 14 8.5V3.8L8 1ZM8 2.6L12.5 4.7V8.5C12.5 11.3 10.6 12.9 8 13.5C5.4 12.9 3.5 11.3 3.5 8.5V4.7L8 2.6ZM7.25 5V8.2L5.8 6.75L4.75 7.8L8 11.05L11.25 7.8L10.2 6.75L8.75 8.2V5H7.25Z"/>',
    "edit-clear-symbolic": '<path d="M4.3 3.2L3.2 4.3L6.9 8L3.2 11.7L4.3 12.8L8 9.1L11.7 12.8L12.8 11.7L9.1 8L12.8 4.3L11.7 3.2L8 6.9Z"/>',
}


def build_symbolic_svg(inner: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" width="16" height="16">
  <g fill="#E6E6E6">
    {inner}
  </g>
</svg>
"""


def build_wallpaper_svg(bg_primary: str, bg_surface: str, bg_elevated: str, accent_blue: str, accent_cyan: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1920 1080" width="1920" height="1080">
  <rect width="1920" height="1080" fill="{bg_primary}"/>
  <polygon points="0,1080 0,700 840,1080" fill="{bg_surface}" fill-opacity="0.72"/>
  <polygon points="1920,0 1240,0 1920,520" fill="{bg_surface}" fill-opacity="0.58"/>
  <polygon points="1920,1080 960,1080 1920,610" fill="{bg_elevated}" fill-opacity="0.50"/>
  <line x1="220" y1="920" x2="1700" y2="210" stroke="{accent_blue}" stroke-opacity="0.14" stroke-width="2"/>
  <line x1="420" y1="980" x2="1780" y2="330" stroke="{accent_cyan}" stroke-opacity="0.10" stroke-width="1.5"/>
  <g transform="translate(928,508)" opacity="0.20">
    <path d="M16 46V18L32 34L48 18V46" fill="none" stroke="{accent_blue}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
    <path d="M24 18L32 26L40 18" fill="none" stroke="{accent_cyan}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>
  </g>
</svg>
"""


def materialize_source_svgs() -> None:
    tokens = json.loads(TOKENS_FILE.read_text(encoding="utf-8"))
    c = tokens["color"]
    blue = c["accent"]["primary_hover"]
    blue_deep = c["accent"]["primary"]
    cyan = c["accent"]["secondary"]
    green = c["semantic"]["success"]
    amber = "#F59E0B"
    red = "#EF4444"
    violet = "#8B5CF6"
    slate_muted = c["text"]["secondary"]

    for sub in ("places", "devices", "mimetypes", "symbolic", "wallpaper"):
        (ICONS_SRC / sub).mkdir(parents=True, exist_ok=True)

    (ICONS_SRC / "mutara-logo.svg").write_text(
        build_logo_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "mutara-control-center.svg").write_text(
        build_control_center_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "mutara-app-center.svg").write_text(
        build_app_center_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "mutara-remote.svg").write_text(
        build_remote_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "mutara-launchpad.svg").write_text(
        build_launchpad_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "org.kde.dolphin.svg").write_text(
        build_dolphin_app_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )
    (ICONS_SRC / "kitty.svg").write_text(
        build_terminal_app_svg(blue_deep, blue, cyan, c["bg"]["elevated"]),
        encoding="utf-8",
    )

    folder_variants: dict[str, tuple[str, str]] = {
        "folder.svg": (blue, ""),
        "folder-blue.svg": (blue, ""),
        "inode-directory.svg": (blue, ""),
        "user-home.svg": (blue, "M24 38L32 31L40 38M27 36V44H37V36"),
        "folder-home.svg": (blue, "M24 38L32 31L40 38M27 36V44H37V36"),
        "user-desktop.svg": (cyan, "M23 30H41V41H23ZM28 45H36M32 41V45"),
        "folder-desktop.svg": (cyan, "M23 30H41V41H23ZM28 45H36M32 41V45"),
        "folder-documents.svg": (blue, "M25 32H39M25 37H39M25 42H33"),
        "folder-download.svg": (cyan, "M32 30V41M27 37L32 42L37 37M25 45H39"),
        "folder-downloads.svg": (cyan, "M32 30V41M27 37L32 42L37 37M25 45H39"),
        "folder-music.svg": (cyan, "M28 42V32L38 30V40M26 42A2 2 0 1 0 28 42M36 40A2 2 0 1 0 38 40"),
        "folder-sound.svg": (cyan, "M28 42V32L38 30V40M26 42A2 2 0 1 0 28 42M36 40A2 2 0 1 0 38 40"),
        "folder-pictures.svg": (blue, "M23 31H41V43H23ZM24 41L29 36L33 40L36 37L40 41M35 34.5A1 1 0 1 0 35.1 34.5"),
        "folder-images.svg": (blue, "M23 31H41V43H23ZM24 41L29 36L33 40L36 37L40 41M35 34.5A1 1 0 1 0 35.1 34.5"),
        "folder-videos.svg": (blue, "M23 31H41V43H23ZM30 34L36 37L30 40Z"),
        "folder-video.svg": (blue, "M23 31H41V43H23ZM30 34L36 37L30 40Z"),
        "folder-code.svg": (cyan, "M26 33L21 37L26 41M38 33L43 37L38 41M34 31L30 43"),
        "folder-development.svg": (cyan, "M26 33L21 37L26 41M38 33L43 37L38 41M34 31L30 43"),
        "folder-projects.svg": (cyan, "M26 33L21 37L26 41M38 33L43 37L38 41M34 31L30 43"),
        "folder-script.svg": (cyan, "M25 33L30 37L25 41M32 41H39"),
        "folder-templates.svg": (blue, "M24 43L40 31V43H24Z"),
        "folder-publicshare.svg": (cyan, "M35 32A2 2 0 1 0 39 32A2 2 0 1 0 35 32M25 37A2 2 0 1 0 29 37A2 2 0 1 0 25 37M35 42A2 2 0 1 0 39 42A2 2 0 1 0 35 42M29 36L35 33M29 38L35 41"),
        "folder-public.svg": (cyan, "M35 32A2 2 0 1 0 39 32A2 2 0 1 0 35 32M25 37A2 2 0 1 0 29 37A2 2 0 1 0 25 37M35 42A2 2 0 1 0 39 42A2 2 0 1 0 35 42M29 36L35 33M29 38L35 41"),
        "folder-share.svg": (cyan, "M35 32A2 2 0 1 0 39 32A2 2 0 1 0 35 32M25 37A2 2 0 1 0 29 37A2 2 0 1 0 25 37M35 42A2 2 0 1 0 39 42A2 2 0 1 0 35 42M29 36L35 33M29 38L35 41"),
        "folder-shared.svg": (cyan, "M35 32A2 2 0 1 0 39 32A2 2 0 1 0 35 32M25 37A2 2 0 1 0 29 37A2 2 0 1 0 25 37M35 42A2 2 0 1 0 39 42A2 2 0 1 0 35 42M29 36L35 33M29 38L35 41"),
        "folder-open.svg": (cyan, ""),
        "folder-drag-accept.svg": (cyan, ""),
        "folder-visiting.svg": (blue, ""),
        "folder-locked.svg": (blue, "M28 37V34A4 4 0 0 1 36 34V37M26 37H38V44H26Z"),
        "folder-git.svg": (cyan, "M27 32V42M27 35L36 38V42M27 32A1.5 1.5 0 1 0 27.1 32M27 42A1.5 1.5 0 1 0 27.1 42M36 42A1.5 1.5 0 1 0 36.1 42"),
        "folder-games.svg": (cyan, "M24 35H40L41 42H37L35 39H29L27 42H23Z"),
        "folder-favorites.svg": (blue, "M32 30L34 35H39L35 38L36.5 43L32 40L27.5 43L29 38L25 35H30Z"),
        "folder-root.svg": (blue, "M28 43L36 31"),
        "network-workgroup.svg": (cyan, "M24 37H40M32 29V45M25 33C28 35 36 35 39 33M25 41C28 39 36 39 39 41"),
        "folder-remote.svg": (cyan, "M24 37H40M32 29V45M25 33C28 35 36 35 39 33M25 41C28 39 36 39 39 41"),
        "folder-network.svg": (cyan, "M24 37H40M32 29V45M25 33C28 35 36 35 39 33M25 41C28 39 36 39 39 41"),
        "folder-cloud.svg": (cyan, "M25 41H38A4 4 0 0 0 38 33A5 5 0 0 0 28 32A3.5 3.5 0 0 0 25 41Z"),
    }
    for fname, (accent, glyph) in folder_variants.items():
        svg_txt = build_folder_svg(
            c["bg"]["elevated"],
            c["bg"]["hover"],
            c["border"]["control"],
            accent,
            glyph,
        )
        (ICONS_SRC / "places" / fname).write_text(svg_txt, encoding="utf-8")
        if fname in ("folder.svg", "folder-code.svg", "folder-documents.svg", "folder-download.svg", "user-home.svg"):
            (ICONS_SRC / fname).write_text(svg_txt, encoding="utf-8")

    (ICONS_SRC / "places" / "user-trash.svg").write_text(build_trash_svg(False, blue, cyan), encoding="utf-8")
    (ICONS_SRC / "places" / "user-trash-full.svg").write_text(build_trash_svg(True, blue, cyan), encoding="utf-8")

    devices_map = {
        "drive-harddisk.svg": "hdd",
        "drive-harddisk-solidstate.svg": "hdd",
        "drive-harddisk-root.svg": "hdd",
        "drive-removable-media.svg": "usb",
        "drive-removable-media-usb.svg": "usb",
        "media-flash.svg": "usb",
        "media-optical.svg": "optical",
    }
    for dname, dkind in devices_map.items():
        (ICONS_SRC / "devices" / dname).write_text(
            build_device_svg(dkind, blue, cyan, green),
            encoding="utf-8",
        )

    g_lines = '<path d="M21 25H40M21 31H40M21 37H35M21 43H31" stroke="#CBD5E1" stroke-width="2.2" stroke-linecap="round"/>'
    g_md = f'<path d="M19 40V27L25 34L31 27V40M39 27V40M35 36L39 40L43 36" fill="none" stroke="{blue}" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/>'
    g_sh = f'<path d="M21 28L28 34L21 40M31 40H40" fill="none" stroke="{green}" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"/>'
    g_code = f'<path d="M24 29L18 34L24 39M37 29L43 34L37 39M33 26L28 42" fill="none" stroke="{cyan}" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"/>'
    g_json = f'<path d="M25 26C22 26 22 29 22 31C22 33 20 34 20 34C20 34 22 35 22 37C22 39 22 42 25 42M36 26C39 26 39 29 39 31C39 33 41 34 41 34C41 34 39 35 39 37C39 39 39 42 36 42" fill="none" stroke="{amber}" stroke-width="2.2" stroke-linecap="round"/>'
    g_pdf = f'<path d="M22 41C26 34 30 24 31 24C32 24 30 37 39 38C42 38 41 34 36 34C29 34 20 39 22 41Z" fill="none" stroke="{red}" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>'
    g_zip = f'<path d="M29 18H33M29 23H33M29 28H33M29 33H33" stroke="{amber}" stroke-width="2.4" stroke-linecap="round"/><rect x="27" y="36" width="8" height="9" rx="2" fill="none" stroke="#E2E8F0" stroke-width="2"/>'
    g_img = f'<rect x="19" y="25" width="23" height="18" rx="3" fill="none" stroke="#CBD5E1" stroke-width="2"/><circle cx="36" cy="30" r="2" fill="{cyan}"/><path d="M20 41L27 34L32 39L36 35L41 41" fill="none" stroke="{cyan}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>'
    g_aud = f'<path d="M27 39V26L39 24V37" fill="none" stroke="{violet}" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"/><circle cx="24.5" cy="39.5" r="3" fill="{violet}"/><circle cx="36.5" cy="37.5" r="3" fill="{violet}"/>'
    g_vid = f'<rect x="19" y="25" width="23" height="18" rx="3" fill="none" stroke="#CBD5E1" stroke-width="2"/><path d="M28 30L36 34L28 38Z" fill="{blue}"/>'
    g_apk = f'<path d="M21 38C21 32 25.5 28 30.5 28C35.5 28 40 32 40 38Z" fill="none" stroke="{green}" stroke-width="2.2"/><path d="M25 28L22.5 24M36 28L38.5 24" stroke="{green}" stroke-width="2" stroke-linecap="round"/><circle cx="27" cy="34" r="1.3" fill="#F8FAFC"/><circle cx="34" cy="34" r="1.3" fill="#F8FAFC"/>'
    g_exe = f'<rect x="20" y="25" width="9" height="8" rx="1.5" fill="{blue}"/><rect x="32" y="25" width="9" height="8" rx="1.5" fill="{cyan}"/><rect x="20" y="36" width="9" height="8" rx="1.5" fill="#60A5FA"/><rect x="32" y="36" width="9" height="8" rx="1.5" fill="{blue}"/>'
    g_deb = f'<path d="M30.5 24L41 30V40L30.5 46L20 40V30Z" fill="none" stroke="{blue}" stroke-width="2.1" stroke-linejoin="round"/><path d="M20 30L30.5 36L41 30M30.5 36V46" fill="none" stroke="{cyan}" stroke-width="1.8"/>'
    g_iso = f'<circle cx="30.5" cy="34" r="10" fill="none" stroke="{cyan}" stroke-width="2.2"/><circle cx="30.5" cy="34" r="3.2" fill="none" stroke="#E2E8F0" stroke-width="1.8"/>'
    g_bin = '<rect x="21" y="26" width="6" height="6" rx="1" fill="#94A3B8"/><rect x="33" y="26" width="6" height="6" rx="1" fill="#64748B"/><rect x="21" y="36" width="6" height="6" rx="1" fill="#64748B"/><rect x="33" y="36" width="6" height="6" rx="1" fill="#94A3B8"/>'

    mimetypes_map: dict[str, tuple[str, str]] = {
        "text-plain.svg": (slate_muted, g_lines),
        "text-x-generic.svg": (slate_muted, g_lines),
        "text-markdown.svg": (blue, g_md),
        "text-x-markdown.svg": (blue, g_md),
        "application-x-shellscript.svg": (green, g_sh),
        "text-x-script.svg": (green, g_sh),
        "application-x-executable-script.svg": (green, g_sh),
        "text-x-python.svg": (cyan, g_code),
        "text-x-csrc.svg": (cyan, g_code),
        "text-x-chdr.svg": (cyan, g_code),
        "text-rust.svg": (cyan, g_code),
        "text-html.svg": (cyan, g_code),
        "text-css.svg": (cyan, g_code),
        "application-json.svg": (amber, g_json),
        "application-xml.svg": (amber, g_json),
        "application-x-yaml.svg": (amber, g_json),
        "application-pdf.svg": (red, g_pdf),
        "application-zip.svg": (amber, g_zip),
        "application-x-tar.svg": (amber, g_zip),
        "application-x-compressed-tar.svg": (amber, g_zip),
        "application-gzip.svg": (amber, g_zip),
        "application-x-7z-compressed.svg": (amber, g_zip),
        "application-x-rar.svg": (amber, g_zip),
        "image-x-generic.svg": (cyan, g_img),
        "image-png.svg": (cyan, g_img),
        "image-jpeg.svg": (cyan, g_img),
        "image-svg+xml.svg": (cyan, g_img),
        "audio-x-generic.svg": (violet, g_aud),
        "audio-mpeg.svg": (violet, g_aud),
        "audio-ogg.svg": (violet, g_aud),
        "audio-x-vorbis+ogg.svg": (violet, g_aud),
        "audio-flac.svg": (violet, g_aud),
        "video-x-generic.svg": (blue, g_vid),
        "video-mp4.svg": (blue, g_vid),
        "video-x-matroska.svg": (blue, g_vid),
        "video-webm.svg": (blue, g_vid),
        "application-vnd.android.package-archive.svg": (green, g_apk),
        "application-x-ms-dos-executable.svg": (blue, g_exe),
        "application-x-msdownload.svg": (blue, g_exe),
        "application-x-msi.svg": (blue, g_exe),
        "application-x-deb.svg": (blue_deep, g_deb),
        "application-vnd.debian.binary-package.svg": (blue_deep, g_deb),
        "application-x-cd-image.svg": (cyan, g_iso),
        "application-x-raw-disk-image.svg": (cyan, g_iso),
        "application-octet-stream.svg": (slate_muted, g_bin),
    }
    for mname, (maccent, mglyph) in mimetypes_map.items():
        (ICONS_SRC / "mimetypes" / mname).write_text(
            build_mimetype_svg(maccent, mglyph),
            encoding="utf-8",
        )

    for sym_name, inner in SYMBOLIC_PATHS.items():
        (ICONS_SRC / "symbolic" / f"{sym_name}.svg").write_text(
            build_symbolic_svg(inner),
            encoding="utf-8",
        )

    (ICONS_SRC / "wallpaper" / "mutara-slate.svg").write_text(
        build_wallpaper_svg(
            c["bg"]["primary"],
            c["bg"]["surface"],
            c["bg"]["elevated"],
            blue,
            cyan,
        ),
        encoding="utf-8",
    )


if __name__ == "__main__":
    materialize_source_svgs()
