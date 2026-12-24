#!/usr/bin/env python3
"""Representative GTK3 Widget Gallery & Pixel Geometry QA Harness for Mutara-Dark."""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

os.environ.setdefault("NO_AT_BRIDGE", "1")
os.environ.setdefault("GTK_A11Y", "none")

import gi

gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
gi.require_version("Gtk", "3.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gtk

REPO_ROOT = Path("/mnt/hdd/home/mukti/Projects/MutaraOS")
BUILD_ROOT = Path("/mnt/hdd/home/mukti/.cache/mutara-build")
DESIGN_OUT = BUILD_ROOT / "design-out"
SCREENSHOT_OUT = BUILD_ROOT / "qa-screenshots" / "phase1-gtk3-gallery.png"


def load_svg_image(svg_path: Path, px: int) -> Gtk.Image:
    pixbuf = GdkPixbuf.Pixbuf.new_from_file_at_scale(str(svg_path), px, px, True)
    return Gtk.Image.new_from_pixbuf(pixbuf)


def make_card(title: str) -> tuple[Gtk.Box, Gtk.Box]:
    outer = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    outer.get_style_context().add_class("mutara-card")
    outer.set_margin_top(0)
    hdr = Gtk.Label(label=title, xalign=0.0)
    hdr.get_style_context().add_class("mutara-subsection-title")
    hdr.set_margin_top(16)
    hdr.set_margin_start(16)
    hdr.set_margin_end(16)
    body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    body.set_margin_bottom(16)
    body.set_margin_start(16)
    body.set_margin_end(16)
    outer.pack_start(hdr, False, False, 0)
    outer.pack_start(body, True, True, 0)
    return outer, body


def main() -> int:
    subprocess.run(
        [sys.executable, str(REPO_ROOT / "design-system/build-tokens.py"), "--out-dir", str(DESIGN_OUT)],
        check=True,
    )

    css_path = DESIGN_OUT / "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css"
    icons_root = DESIGN_OUT / "usr/share/icons/Mutara-Icons/scalable"

    provider = Gtk.CssProvider()
    provider.load_from_path(str(css_path))
    screen = Gdk.Screen.get_default()
    Gtk.StyleContext.add_provider_for_screen(
        screen, provider, Gtk.STYLE_PROVIDER_PRIORITY_USER
    )

    win = Gtk.Window(title="MutaraOS Design System - GTK3 Validation Gallery")
    win.set_default_size(1240, 720)
    win.set_decorated(False)

    root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
    win.add(root)

    # 1. Mock 32px XFCE Top Panel Showcase
    panel = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    panel.get_style_context().add_class("xfce4-panel")
    panel.set_size_request(-1, 32)
    launcher_btn = Gtk.Button()
    launcher_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
    launcher_box.pack_start(load_svg_image(icons_root / "apps/mutara-logo.svg", 16), False, False, 0)
    launcher_box.pack_start(Gtk.Label(label="Applications"), False, False, 0)
    launcher_btn.add(launcher_box)
    panel.pack_start(launcher_btn, False, False, 4)

    active_task = Gtk.ToggleButton(label="Mutara Files")
    active_task.set_active(True)
    inactive_task = Gtk.Button(label="Terminal - zsh")
    panel.pack_start(active_task, False, False, 0)
    panel.pack_start(inactive_task, False, False, 0)

    clock_lbl = Gtk.Label(label="Wed, 16 Dec  22:55")
    clock_lbl.set_margin_end(12)
    panel.pack_end(clock_lbl, False, False, 0)
    for ws in ("4", "3", "2", "1"):
        ws_btn = Gtk.ToggleButton(label=ws)
        ws_btn.set_active(ws == "1")
        panel.pack_end(ws_btn, False, False, 0)
    root.pack_start(panel, False, False, 0)

    # 2. Representative 40px Navigation Toolbar (32px controls + 240px Search)
    toolbar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    toolbar.get_style_context().add_class("toolbar")
    nav_btns: list[Gtk.Button] = []
    for sym in ("go-previous-symbolic", "go-next-symbolic", "go-up-symbolic", "view-refresh-symbolic"):
        b = Gtk.Button()
        b.get_style_context().add_class("icon-only")
        b.add(load_svg_image(icons_root / f"actions/{sym}.svg", 16))
        toolbar.pack_start(b, False, False, 0)
        nav_btns.append(b)

    crumb_entry = Gtk.Entry()
    crumb_entry.set_text("/home/mukti/Projects/MutaraOS")
    toolbar.pack_start(crumb_entry, True, True, 0)

    search_entry = Gtk.Entry()
    search_entry.get_style_context().add_class("search")
    search_entry.set_placeholder_text("Search files...")
    search_entry.set_size_request(240, -1)
    toolbar.pack_end(search_entry, False, False, 0)
    root.pack_start(toolbar, False, False, 0)

    # 3. Content Grid (16px margins & spacing - strict 8px grid)
    content = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=16)
    content.set_margin_top(16)
    content.set_margin_bottom(16)
    content.set_margin_start(16)
    content.set_margin_end(16)
    root.pack_start(content, True, True, 0)

    left_col = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
    right_col = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
    content.pack_start(left_col, True, True, 0)
    content.pack_start(right_col, True, True, 0)

    # Typography Card
    typo_card, typo_body = make_card("Typography Hierarchy (Inter)")
    for cls, sample in [
        ("mutara-page-title", "Page Title - 20px SemiBold (#F1F5F9)"),
        ("mutara-section-title", "Section Title - 16px SemiBold (#F1F5F9)"),
        ("mutara-subsection-title", "Subsection Title - 14px SemiBold (#F1F5F9)"),
        ("", "Body Text - 13px Regular (#F1F5F9) for clean daily readability"),
        ("mutara-secondary", "Secondary Text - 12px Regular (#94A3B8) for descriptions"),
        ("mutara-metadata", "Metadata - 11px Regular (#94A3B8) · Modified 2m ago · 4.2 KiB"),
    ]:
        lbl = Gtk.Label(label=sample, xalign=0.0)
        if cls:
            lbl.get_style_context().add_class(cls)
        typo_body.pack_start(lbl, False, False, 0)
    left_col.pack_start(typo_card, False, False, 0)

    # Button Variants Card (Standard 36px & Compact 32px)
    btn_card, btn_body = make_card("Buttons - 36px Standard & 32px Compact Variants")
    std_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    btn_primary = Gtk.Button(label="Primary Action")
    btn_primary.get_style_context().add_class("suggested-action")
    btn_secondary = Gtk.Button(label="Secondary")
    btn_tertiary = Gtk.Button(label="Tertiary")
    btn_tertiary.get_style_context().add_class("flat")
    btn_danger = Gtk.Button(label="Delete")
    btn_danger.get_style_context().add_class("destructive-action")
    btn_disabled = Gtk.Button(label="Disabled")
    btn_disabled.set_sensitive(False)
    std_buttons = [btn_primary, btn_secondary, btn_tertiary, btn_danger, btn_disabled]
    for b in std_buttons:
        std_row.pack_start(b, False, False, 0)
    btn_body.pack_start(std_row, False, False, 0)

    cmp_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    btn_compact = Gtk.Button(label="Compact 32px")
    btn_compact.get_style_context().add_class("compact")
    cmp_row.pack_start(btn_compact, False, False, 0)
    btn_body.pack_start(cmp_row, False, False, 0)
    left_col.pack_start(btn_card, False, False, 0)

    # Input Fields Card (36px Standard + Error Validation)
    inp_card, inp_body = make_card("Input Fields - 36px Standard & Validation States")
    inp_normal = Gtk.Entry()
    inp_normal.set_text("mutara-workstation")
    inp_err = Gtk.Entry()
    inp_err.set_text("invalid hostname!")
    inp_err.get_style_context().add_class("error")
    err_caption = Gtk.Label(
        label="Hostname may only contain lowercase letters, digits, and hyphens.",
        xalign=0.0,
    )
    err_caption.get_style_context().add_class("mutara-error-label")
    inp_body.pack_start(inp_normal, False, False, 0)
    inp_body.pack_start(inp_err, False, False, 0)
    inp_body.pack_start(err_caption, False, False, 0)
    right_col.pack_start(inp_card, False, False, 0)

    # Unified SVG Folder & Tabs Showcase Card
    ico_card, ico_body = make_card("Unified Vector SVG Icons (64x64 Uniform Bounding Grid)")
    nb = Gtk.Notebook()
    grid_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=16)
    grid_row.set_margin_top(12)
    grid_row.set_margin_bottom(12)
    grid_row.set_margin_start(12)
    for svg_name, title in [
        ("folder.svg", "Projects"),
        ("folder-code.svg", "MutaraOS"),
        ("folder-documents.svg", "Specs"),
        ("folder-download.svg", "ISO Builds"),
    ]:
        cell = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
        cell.pack_start(load_svg_image(icons_root / f"places/{svg_name}", 64), False, False, 0)
        cell.pack_start(Gtk.Label(label=title), False, False, 0)
        grid_row.pack_start(cell, False, False, 0)
    nb.append_page(grid_row, Gtk.Label(label="Places Icons"))
    nb.append_page(Gtk.Label(label="Details"), Gtk.Label(label="Compact List"))
    ico_body.pack_start(nb, True, True, 0)
    right_col.pack_start(ico_card, True, True, 0)

    win.show_all()

    exit_code = 0

    def capture_and_quit() -> bool:
        nonlocal exit_code
        try:
            for b in std_buttons:
                h = b.get_allocated_height()
                assert h == 36, f"Expected standard button height 36px, got {h}px"
            ch = btn_compact.get_allocated_height()
            assert ch == 32, f"Expected compact button height 32px, got {ch}px"
            for nb_btn in nav_btns:
                bw, bh = nb_btn.get_allocated_width(), nb_btn.get_allocated_height()
                assert (bw, bh) == (32, 32), f"Expected 32x32 toolbar icon button, got {bw}x{bh}"
            sh = search_entry.get_allocated_height()
            assert sh == 32, f"Expected 32px toolbar search height, got {sh}px"
            eh = inp_normal.get_allocated_height()
            assert eh == 36, f"Expected 36px standard entry height, got {eh}px"

            SCREENSHOT_OUT.parent.mkdir(parents=True, exist_ok=True)
            gdk_win = win.get_window()
            w, h = win.get_allocated_width(), win.get_allocated_height()
            pb = Gdk.pixbuf_get_from_window(gdk_win, 0, 0, w, h)
            assert pb is not None, "Failed to capture GdkWindow pixbuf"
            # Guard against bright-white Adwaita background leaks anywhere in the window
            raw = pb.get_pixels()
            rowstride = pb.get_rowstride()
            n_ch = pb.get_n_channels()
            bright_pixels = 0
            total_samples = 0
            for sy in range(0, h, 8):
                for sx in range(0, w, 8):
                    off = sy * rowstride + sx * n_ch
                    pr, pg, pb_c = raw[off], raw[off + 1], raw[off + 2]
                    total_samples += 1
                    if pr > 235 and pg > 235 and pb_c > 235:
                        bright_pixels += 1
            bright_ratio = bright_pixels / max(1, total_samples)
            assert bright_ratio < 0.03, (
                f"Detected bright white background bleed ({bright_ratio:.1%} bright pixels)"
            )
            pb.savev(str(SCREENSHOT_OUT), "png", [], [])
            print(f"GALLERY_QA_OK: {SCREENSHOT_OUT} ({w}x{h}, bright_ratio={bright_ratio:.3%})")
        except Exception as exc:
            print(f"GALLERY_QA_FAIL: {exc}", file=sys.stderr)
            exit_code = 1
        finally:
            Gtk.main_quit()
        return False

    GLib.timeout_add(350, capture_and_quit)
    Gtk.main()
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
