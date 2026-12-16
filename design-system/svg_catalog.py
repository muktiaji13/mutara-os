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


SYMBOLIC_PATHS: dict[str, str] = {
    "go-previous-symbolic": '<path d="M10.5 3.5L6 8L10.5 12.5"/>',
    "go-next-symbolic": '<path d="M5.5 3.5L10 8L5.5 12.5"/>',
    "go-up-symbolic": '<path d="M3.5 10.5L8 6L12.5 10.5"/>',
    "view-refresh-symbolic": '<path d="M12.5 8A4.5 4.5 0 1 1 11.2 4.8"/><path d="M12.5 2.8V5.4H9.9"/>',
    "system-search-symbolic": '<circle cx="7" cy="7" r="4.2"/><path d="M10.2 10.2L13.5 13.5"/>',
    "sidebar-show-symbolic": '<rect x="2.2" y="2.8" width="11.6" height="10.4" rx="2"/><path d="M6.2 2.8V13.2"/>',
    "view-grid-symbolic": '<rect x="2.5" y="2.5" width="4.5" height="4.5" rx="1"/><rect x="9" y="2.5" width="4.5" height="4.5" rx="1"/><rect x="2.5" y="9" width="4.5" height="4.5" rx="1"/><rect x="9" y="9" width="4.5" height="4.5" rx="1"/>',
    "view-list-symbolic": '<path d="M3 4.5H13M3 8H13M3 11.5H13"/>',
    "view-dual-symbolic": '<rect x="2" y="2.8" width="12" height="10.4" rx="1.8"/><path d="M8 2.8V13.2"/>',
    "open-menu-symbolic": '<path d="M3 4.5H13M3 8H13M3 11.5H13"/>',
    "zoom-in-symbolic": '<path d="M8 4V12M4 8H12"/>',
    "zoom-out-symbolic": '<path d="M4 8H12"/>',
    "window-close-symbolic": '<path d="M4.5 4.5L11.5 11.5M11.5 4.5L4.5 11.5"/>',
    "window-maximize-symbolic": '<rect x="3.8" y="3.8" width="8.4" height="8.4" rx="1.2"/>',
    "window-minimize-symbolic": '<path d="M4 11.2H12"/>',
    "view-reveal-symbolic": '<path d="M2 8C3.5 5 5.6 3.8 8 3.8C10.4 3.8 12.5 5 14 8C12.5 11 10.4 12.2 8 12.2C5.6 12.2 3.5 11 2 8Z"/><circle cx="8" cy="8" r="2"/>',
    "view-conceal-symbolic": '<path d="M2.5 2.5L13.5 13.5"/><path d="M4.2 5.2C3.2 6 2.5 6.9 2 8C3.5 11 5.6 12.2 8 12.2C9.2 12.2 10.3 11.9 11.3 11.3"/>',
    "system-shutdown-symbolic": '<path d="M8 2.5V8"/><path d="M4.8 4.4A5 5 0 1 0 11.2 4.4"/>',
    "system-reboot-symbolic": '<path d="M12.5 8A4.5 4.5 0 1 1 11 4.6"/><path d="M12.6 2.6V5.3H9.9"/>',
    "system-suspend-symbolic": '<path d="M11.8 10.4A4.6 4.6 0 0 1 5.6 4.2A4.8 4.8 0 1 0 11.8 10.4Z"/>',
    "system-lock-screen-symbolic": '<rect x="3.5" y="7.2" width="9" height="6.2" rx="1.5"/><path d="M5.4 7.2V5.2A2.6 2.6 0 0 1 10.6 5.2V7.2"/>',
    "avatar-default-symbolic": '<circle cx="8" cy="5.4" r="2.6"/><path d="M3.2 13.2C3.6 10.6 5.5 9.4 8 9.4C10.5 9.4 12.4 10.6 12.8 13.2"/>',
    "utilities-terminal-symbolic": '<rect x="2" y="2.8" width="12" height="10.4" rx="1.8"/><path d="M4.6 6.2L6.8 8L4.6 9.8M8.2 10H11"/>',
    "user-home-symbolic": '<path d="M2.5 7.6L8 3L13.5 7.6"/><path d="M4.3 6.6V13H11.7V6.6"/>',
    "user-trash-symbolic": '<path d="M3.5 4.8H12.5M6.2 4.8V3.2H9.8V4.8"/><path d="M4.6 4.8L5.2 13H10.8L11.4 4.8"/>',
    "folder-symbolic": '<path d="M2.2 4.5C2.2 3.8 2.8 3.2 3.5 3.2H6.4L7.8 4.7H12.5C13.2 4.7 13.8 5.3 13.8 6V11.8C13.8 12.5 13.2 13.1 12.5 13.1H3.5C2.8 13.1 2.2 12.5 2.2 11.8V4.5Z"/>',
}


def build_symbolic_svg(inner: str, stroke_hex: str = "#F1F5F9") -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" width="16" height="16">
  <g fill="none" stroke="{stroke_hex}" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">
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
            build_symbolic_svg(inner, c["text"]["primary"]),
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
