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


def build_folder_svg(bg_elevated: str, bg_hover: str, border_ctrl: str, accent: str, glyph_d: str = "") -> str:
    glyph = ""
    if glyph_d:
        glyph = (
            f'<path d="{glyph_d}" fill="none" stroke="#E2E8F0" stroke-width="2" '
            'stroke-linecap="round" stroke-linejoin="round"/>'
        )
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
  <path d="M8 15C8 12.79 9.79 11 12 11H25.5L30.5 16H52C54.21 16 56 17.79 56 20V49C56 51.21 54.21 53 52 53H12C9.79 53 8 51.21 8 49V15Z" fill="{bg_hover}" stroke="#475569" stroke-width="1.5"/>
  <path d="M10 19.5H54" stroke="{accent}" stroke-width="3" stroke-linecap="round"/>
  <rect x="8" y="21" width="48" height="32" rx="5" fill="#243247" stroke="#475569" stroke-width="1.5"/>
  {glyph}
</svg>
"""


# Pure stroke-free filled outlines (fill-rule="evenodd", achromatic #E6E6E6 so GTK3/GTK4
# GtkSymbolicPaintable recolors 100% as foreground and GdkPixbuf direct loaders render crisp light glyphs).
SYMBOLIC_PATHS: dict[str, str] = {
    "go-previous-symbolic": '<path d="M9.9 2.9L4.8 8L9.9 13.1L11.1 11.9L7.2 8L11.1 4.1Z"/>',
    "go-next-symbolic": '<path d="M6.1 2.9L4.9 4.1L8.8 8L4.9 11.9L6.1 13.1L11.2 8Z"/>',
    "go-up-symbolic": '<path d="M8 4.8L2.9 9.9L4.1 11.1L8 7.2L11.9 11.1L13.1 9.9Z"/>',
    "view-refresh-symbolic": '<path d="M8 2.5A5.5 5.5 0 1 0 13.3 9.5H11.6A3.9 3.9 0 1 1 10.7 5.2L8.9 7H13.5V2.4L11.8 4.1A5.5 5.5 0 0 0 8 2.5Z"/>',
    "system-search-symbolic": '<path fill-rule="evenodd" d="M6.8 2A4.8 4.8 0 1 0 9.6 10.7L12.9 14L14.1 12.8L10.8 9.5A4.8 4.8 0 0 0 6.8 2ZM6.8 3.6A3.2 3.2 0 1 1 6.8 10A3.2 3.2 0 1 1 6.8 3.6Z"/>',
    "sidebar-show-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V13H6V3H3.5ZM7.5 3V13H12.5V3H7.5Z"/>',
    "view-grid-symbolic": '<path d="M2.5 2.5H7V7H2.5ZM9 2.5H13.5V7H9ZM2.5 9H7V13.5H2.5ZM9 9H13.5V13.5H9Z"/>',
    "view-list-symbolic": '<path d="M2.5 3.6H13.5V5.2H2.5ZM2.5 7.2H13.5V8.8H2.5ZM2.5 10.8H13.5V12.4H2.5Z"/>',
    "view-dual-symbolic": '<path fill-rule="evenodd" d="M2 2.5C2 1.95 2.45 1.5 3 1.5H13C13.55 1.5 14 1.95 14 2.5V13.5C14 14.05 13.55 14.5 13 14.5H3C2.45 14.5 2 14.05 2 13.5V2.5ZM3.5 3V13H7.25V3H3.5ZM8.75 3V13H12.5V3H8.75Z"/>',
    "open-menu-symbolic": '<path d="M2.5 3.6H13.5V5.2H2.5ZM2.5 7.2H13.5V8.8H2.5ZM2.5 10.8H13.5V12.4H2.5Z"/>',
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
    "user-trash-symbolic": '<path fill-rule="evenodd" d="M6 2.2H10V3.5H13V5H11.8L11.1 13.8H4.9L4.2 5H3V3.5H6V2.2ZM5.8 5L6.3 12.2H9.7L10.2 5H5.8Z"/>',
    "folder-symbolic": '<path fill-rule="evenodd" d="M2 3.8C2 3.1 2.6 2.5 3.3 2.5H6.5L7.9 4H12.7C13.4 4 14 4.6 14 5.3V12.2C14 12.9 13.4 13.5 12.7 13.5H3.3C2.6 13.5 2 12.9 2 12.2V3.8ZM3.5 5.5V12H12.5V5.5H3.5Z"/>',
    "mutara-dashboard-symbolic": '<path d="M2 2H7.2V7.2H2ZM8.8 2H14V5.6H8.8ZM8.8 7.2H14V14H8.8ZM2 8.8H7.2V14H2Z"/>',
    "mutara-health-symbolic": '<path d="M2 7.2H4.8L6.2 3.4L8.9 11.4L10.6 7.2H14V8.8H11.6L9.1 14.4L6.1 6.2L5.2 8.8H2Z"/>',
    "mutara-tasks-symbolic": '<path fill-rule="evenodd" d="M2 2.5H14V13.5H2V2.5ZM3.6 4.2V5.8H12.4V4.2H3.6ZM3.6 7.2V8.8H10.2V7.2H3.6ZM3.6 10.2V11.8H8.4V10.2H3.6Z"/>',
    "mutara-storage-symbolic": '<path fill-rule="evenodd" d="M2.5 2.5H13.5V13.5H2.5V2.5ZM4 4V8.8H12V4H4ZM4 10.2V12H12V10.2H4ZM9.8 10.6H11.2V11.6H9.8V10.6Z"/>',
    "mutara-network-symbolic": '<path d="M5.2 2.2L2 5.4L3.1 6.5L4.4 5.2V12.5H6V5.2L7.3 6.5L8.4 5.4ZM10.8 13.8L14 10.6L12.9 9.5L11.6 10.8V3.5H10V10.8L8.7 9.5L7.6 10.6Z"/>',
    "mutara-tuner-symbolic": '<path d="M2 3.4H8.2V5H2ZM10.8 3.4H14V5H10.8ZM8.6 2.3H10.4V6.1H8.6ZM2 7.2H4.8V8.8H2ZM7.4 7.2H14V8.8H7.4ZM5.2 6.1H7V9.9H5.2ZM2 11H9.8V12.6H2ZM12.4 11H14V12.6H12.4ZM10.2 9.9H12V13.7H10.2Z"/>',
    "mutara-shield-symbolic": '<path fill-rule="evenodd" d="M8 1.8L2.5 4V8.1C2.5 11.4 4.8 13.8 8 14.5C11.2 13.8 13.5 11.4 13.5 8.1V4L8 1.8ZM8 3.5L11.9 5.1V8.1C11.9 10.5 10.3 12.3 8 12.9C5.7 12.3 4.1 10.5 4.1 8.1V5.1L8 3.5Z"/>',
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
    (ICONS_SRC / "symbolic").mkdir(parents=True, exist_ok=True)
    (ICONS_SRC / "wallpaper").mkdir(parents=True, exist_ok=True)

    (ICONS_SRC / "mutara-logo.svg").write_text(
        build_logo_svg(
            c["accent"]["primary"],
            c["accent"]["primary_hover"],
            c["accent"]["secondary"],
            c["bg"]["elevated"],
        ),
        encoding="utf-8",
    )

    (ICONS_SRC / "mutara-control-center.svg").write_text(
        build_control_center_svg(
            c["accent"]["primary"],
            c["accent"]["primary_hover"],
            c["accent"]["secondary"],
            c["bg"]["elevated"],
        ),
        encoding="utf-8",
    )

    folder_variants = {
        "folder.svg": (c["accent"]["primary_hover"], ""),
        "folder-code.svg": (c["accent"]["secondary"], "M26 33L21 37L26 41M38 33L43 37L38 41M34 31L30 43"),
        "folder-documents.svg": (c["accent"]["primary_hover"], "M25 32H39M25 37H39M25 42H33"),
        "folder-download.svg": (c["accent"]["secondary"], "M32 30V41M27 37L32 42L37 37M25 45H39"),
        "user-home.svg": (c["accent"]["primary_hover"], "M24 38L32 31L40 38M27 36V44H37V36"),
    }
    for fname, (accent, glyph) in folder_variants.items():
        (ICONS_SRC / fname).write_text(
            build_folder_svg(
                c["bg"]["elevated"],
                c["bg"]["hover"],
                c["border"]["control"],
                accent,
                glyph,
            ),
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
            c["accent"]["primary_hover"],
            c["accent"]["secondary"],
        ),
        encoding="utf-8",
    )


if __name__ == "__main__":
    materialize_source_svgs()
