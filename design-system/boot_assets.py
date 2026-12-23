#!/usr/bin/env python3
"""Compiles MutaraOS GRUB 2 bootloader theme and Plymouth boot/shutdown animation from tokens.json."""
from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw
from svg_catalog import ICONS_SRC


def hex_to_rgba(hex_str: str, alpha: int = 255) -> tuple[int, int, int, int]:
    h = hex_str.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), alpha)


def hex_to_norm_rgb(hex_str: str) -> tuple[float, float, float]:
    r, g, b, _ = hex_to_rgba(hex_str)
    return (round(r / 255.0, 4), round(g / 255.0, 4), round(b / 255.0, 4))


def rasterize_svg_file(svg_path: Path, png_path: Path, w: int, h: int) -> None:
    """Rasterize an SVG file to PNG via rsvg-convert with GdkPixbuf fallback."""
    png_path.parent.mkdir(parents=True, exist_ok=True)
    rsvg = shutil.which("rsvg-convert")
    if rsvg:
        subprocess.run(
            [rsvg, "-w", str(w), "-h", str(h), str(svg_path), "-o", str(png_path)],
            check=True,
        )
        return
    import gi

    gi.require_version("GdkPixbuf", "2.0")
    from gi.repository import GdkPixbuf

    pb = GdkPixbuf.Pixbuf.new_from_file_at_scale(str(svg_path), w, h, False)
    if pb is None:
        raise RuntimeError(f"Failed to rasterize SVG with GdkPixbuf: {svg_path}")
    pb.savev(str(png_path), "png", [], [])


def render_svg_to_png(svg_content: str, out_png: Path, w: int, h: int) -> None:
    out_png.parent.mkdir(parents=True, exist_ok=True)
    tmp_svg = out_png.with_suffix(".tmp.svg")
    tmp_svg.write_text(svg_content, encoding="utf-8")
    try:
        rasterize_svg_file(tmp_svg, out_png, w, h)
    finally:
        tmp_svg.unlink(missing_ok=True)


def write_9slice_box(
    out_dir: Path, prefix: str, fill_hex: str, border_hex: str
) -> None:
    fill = hex_to_rgba(fill_hex, 240)
    border = hex_to_rgba(border_hex, 255)

    # 6x6 corner/edge tiles for GRUB pixmap_style
    for name in ("nw", "n", "ne", "w", "c", "e", "sw", "s", "se"):
        im = Image.new("RGBA", (6, 6), fill)
        px = im.load()
        for y in range(6):
            for x in range(6):
                is_edge = (
                    ("n" in name and y == 0)
                    or ("s" in name and y == 5)
                    or ("w" in name and x == 0)
                    or ("e" in name and x == 5)
                )
                if is_edge:
                    px[x, y] = border
        im.save(out_dir / f"{prefix}_{name}.png")


def write_3slice_pill(
    out_dir: Path, prefix: str, fill_hex: str, border_hex: str
) -> None:
    fill = hex_to_rgba(fill_hex, 255)
    border = hex_to_rgba(border_hex, 255)
    for name in ("w", "c", "e"):
        im = Image.new("RGBA", (8, 36), fill)
        px = im.load()
        for y in range(36):
            for x in range(8):
                if y in (0, 35) or (name == "w" and x == 0) or (name == "e" and x == 7):
                    px[x, y] = border
        im.save(out_dir / f"{prefix}_{name}.png")


def compile_grub(boot_grub_dir: Path, t: dict) -> None:
    c = t["color"]
    theme_dir = boot_grub_dir / "themes" / "mutara"
    theme_dir.mkdir(parents=True, exist_ok=True)

    grub_bg_svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1920 1080" width="1920" height="1080">
  <rect width="1920" height="1080" fill="{c['bg']['primary']}"/>
  <polygon points="0,1080 0,760 720,1080" fill="{c['bg']['surface']}" fill-opacity="0.65"/>
  <polygon points="1920,0 1320,0 1920,440" fill="{c['bg']['surface']}" fill-opacity="0.50"/>
  <line x1="280" y1="900" x2="1640" y2="220" stroke="{c['accent']['primary_hover']}" stroke-opacity="0.12" stroke-width="2"/>
  <g transform="translate(888,186)">
    <rect x="4" y="4" width="56" height="56" rx="14" fill="{c['bg']['elevated']}" stroke="{c['accent']['primary_hover']}" stroke-width="1.5" stroke-opacity="0.4"/>
    <path d="M16 46V18L32 34L48 18V46" fill="none" stroke="{c['accent']['primary']}" stroke-width="5.5" stroke-linecap="round" stroke-linejoin="round"/>
    <path d="M24 18L32 26L40 18" fill="none" stroke="{c['accent']['secondary']}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
    <circle cx="32" cy="44" r="3" fill="{c['accent']['secondary']}"/>
    <text x="76" y="42" font-family="Inter, DejaVu Sans, sans-serif" font-size="30" font-weight="600" fill="{c['text']['primary']}">MutaraOS</text>
  </g>
  <text x="960" y="278" text-anchor="middle" font-family="Inter, DejaVu Sans, sans-serif" font-size="15" fill="{c['text']['secondary']}">Select boot environment</text>
</svg>
"""
    render_svg_to_png(grub_bg_svg, theme_dir / "background.png", 1920, 1080)
    write_9slice_box(theme_dir, "menu", c["bg"]["surface"], c["border"]["subtle"])
    write_3slice_pill(theme_dir, "select", c["accent"]["primary"], c["accent"]["primary_hover"])

    # Build GRUB .pf2 font from Inter (or DejaVu fallback) and match exact embedded PFF2NAME
    font_line = ""
    if shutil.which("grub-mkfont"):
        for candidate_ttf in [
            "/usr/share/fonts/opentype/inter/Inter-Regular.otf",
            "/usr/share/fonts/inter/InterVariable.ttf",
            "/usr/share/fonts/TTF/Inter-Regular.ttf",
            "/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
            "/usr/share/fonts/TTF/DejaVuSans.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        ]:
            if Path(candidate_ttf).is_file():
                pf2_out = theme_dir / "mutara_14.pf2"
                res = subprocess.run(
                    ["grub-mkfont", "-s", "14", "-o", str(pf2_out), candidate_ttf],
                    capture_output=True,
                )
                if res.returncode == 0 and pf2_out.is_file():
                    pf2_bytes = pf2_out.read_bytes()
                    nidx = pf2_bytes.find(b"NAME")
                    if nidx >= 0:
                        nlen = int.from_bytes(pf2_bytes[nidx + 4 : nidx + 8], "big")
                        pf2_name = pf2_bytes[nidx + 8 : nidx + 8 + nlen].rstrip(b"\x00").decode("utf-8", errors="replace")
                        font_line = f'item_font = "{pf2_name}"\n'
                    else:
                        font_line = 'item_font = "Inter Regular 14"\n'
                    break

    (theme_dir / "theme.txt").write_text(
        f"""# MutaraOS Centralized GRUB 2 Theme
title-text: ""
desktop-image: "background.png"
desktop-color: "{c['bg']['primary']}"
terminal-box: "menu_*.png"

+ boot_menu {{
  left = 27%
  top = 33%
  width = 46%
  height = 36%
  {font_line}item_color = "{c['text']['secondary']}"
  selected_item_color = "{c['text']['on_accent']}"
  item_height = 38
  item_padding = 14
  item_spacing = 8
  menu_pixmap_style = "menu_*.png"
  selected_item_pixmap_style = "select_*.png"
  scrollbar = false
}}

+ label {{
  top = 74%
  left = 20%
  width = 60%
  height = 24
  align = "center"
  id = "__timeout__"
  text = "Starting selected entry in %d seconds"
  color = "{c['text']['disabled']}"
}}
""",
        encoding="utf-8",
    )

    ver = t.get("meta", {}).get("version", "0.3.0")
    kargs_quiet = "quiet splash loglevel=0 systemd.show_status=false vt.global_cursor_default=0 intel_idle.max_cstate=1 i915.enable_psr=0 i915.enable_fbc=0 nvme_core.default_ps_max_latency_us=0 pcie_aspm.policy=performance"
    grub_cfg = f"""set timeout=5
set default=0

if loadfont /boot/grub/fonts/unicode.pf2 ; then
  set gfxmode=1920x1080,1366x768,1024x768,auto
  set gfxpayload=keep
  insmod all_video
  insmod gfxterm
  insmod png
  terminal_output gfxterm
fi

if [ -f ($root)/boot/grub/themes/mutara/mutara_14.pf2 ]; then
  loadfont ($root)/boot/grub/themes/mutara/mutara_14.pf2
fi
if [ -f ($root)/boot/grub/themes/mutara/theme.txt ]; then
  set theme=($root)/boot/grub/themes/mutara/theme.txt
  export theme
fi

menuentry "MutaraOS {ver} Live" {{
  set gfxpayload=keep
  linux /casper/vmlinuz file=/cdrom/preseed/ubuntu.seed boot=casper {kargs_quiet} ---
  initrd /casper/initrd
}}

menuentry "MutaraOS {ver} Live (Auto-Login)" {{
  set gfxpayload=keep
  linux /casper/vmlinuz file=/cdrom/preseed/ubuntu.seed boot=casper mutara_autologin=1 {kargs_quiet} ---
  initrd /casper/initrd
}}

menuentry "MutaraOS {ver} Live (Safe Wi-Fi Off)" {{
  set gfxpayload=keep
  linux /casper/vmlinuz file=/cdrom/preseed/ubuntu.seed boot=casper modprobe.blacklist=rtw88_8821ce,rtw88_pci {kargs_quiet} ---
  initrd /casper/initrd
}}

menuentry "MutaraOS {ver} (Safe Graphics)" {{
  set gfxpayload=keep
  linux /casper/vmlinuz file=/cdrom/preseed/ubuntu.seed boot=casper nomodeset {kargs_quiet} ---
  initrd /casper/initrd
}}
"""
    (boot_grub_dir / "grub.cfg").write_text(grub_cfg, encoding="utf-8")
    (boot_grub_dir / "loopback.cfg").write_text(
        "source /boot/grub/grub.cfg\n", encoding="utf-8"
    )


def compile_plymouth(ply_dir: Path, t: dict) -> None:
    ply_dir.mkdir(parents=True, exist_ok=True)
    c = t["color"]
    r_bg, g_bg, b_bg = hex_to_norm_rgb(c["bg"]["primary"])

    # 1. Emblem 72x72
    rasterize_svg_file(ICONS_SRC / "mutara-logo.svg", ply_dir / "emblem.png", 72, 72)

    # 2. Wordmark "MutaraOS" 220x36
    wordmark_svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 220 36" width="220" height="36">
  <text x="110" y="26" text-anchor="middle" font-family="Inter, DejaVu Sans, sans-serif" font-size="24" font-weight="600" fill="{c['text']['primary']}">MutaraOS</text>
</svg>
"""
    render_svg_to_png(wordmark_svg, ply_dir / "wordmark.png", 220, 36)

    # 3. 180x4 rounded progress track (#1E293B) and Electric Blue -> Cyan fill
    track_svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 180 4" width="180" height="4">
  <rect x="0" y="0" width="180" height="4" rx="2" fill="{c['border']['subtle']}"/>
</svg>
"""
    fill_svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 180 4" width="180" height="4">
  <defs>
    <linearGradient id="pg" x1="0" y1="0" x2="180" y2="0" gradientUnits="userSpaceOnUse">
      <stop offset="0%" stop-color="{c['accent']['primary']}"/>
      <stop offset="100%" stop-color="{c['accent']['secondary']}"/>
    </linearGradient>
  </defs>
  <rect x="0" y="0" width="180" height="4" rx="2" fill="url(#pg)"/>
</svg>
"""
    render_svg_to_png(track_svg, ply_dir / "track.png", 180, 4)
    render_svg_to_png(fill_svg, ply_dir / "fill.png", 180, 4)

    (ply_dir / "mutara-os.plymouth").write_text(
        """[Plymouth Theme]
Name=MutaraOS
Description=MutaraOS Minimalist Vector Boot and Shutdown Theme
ModuleName=script

[script]
ImageDir=/usr/share/plymouth/themes/mutara-os
ScriptFile=/usr/share/plymouth/themes/mutara-os/splash.script
""",
        encoding="utf-8",
    )

    (ply_dir / "splash.script").write_text(
        f"""# MutaraOS Boot & Shutdown Animation (Plymouth script module)
# Palette generated from design-system/tokens.json (#0B0F19 Deep Slate)

Window.SetBackgroundTopColor({r_bg:.4f}, {g_bg:.4f}, {b_bg:.4f});
Window.SetBackgroundBottomColor({r_bg:.4f}, {g_bg:.4f}, {b_bg:.4f});

imgs.emblem = Image("emblem.png");
imgs.wordmark = Image("wordmark.png");
imgs.track = Image("track.png");
imgs.fill = Image("fill.png");

sprites.emblem = Sprite(imgs.emblem);
sprites.wordmark = Sprite(imgs.wordmark);
sprites.track = Sprite(imgs.track);
sprites.fill = Sprite();
sprites.caption = Sprite();
sprites.pw_prompt = Sprite();

state.mode = Plymouth.GetMode();
state.tick = 0;
state.progress = 0.0;
state.is_teardown = (state.mode == "shutdown" || state.mode == "reboot");

if (state.is_teardown) {{
    label_txt = "Shutting down...";
    if (state.mode == "reboot") {{
        label_txt = "Restarting...";
    }}
    cap_img = Image.Text(label_txt, 0.580, 0.639, 0.722, 1, "Inter 11");
    if (cap_img) {{
        sprites.caption.SetImage(cap_img);
    }}
    state.progress = 1.0;
}}

fun clamp01(v) {{
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}}

fun ease_out_cubic(t) {{
    u = 1.0 - clamp01(t);
    return 1.0 - (u * u * u);
}}

fun render_frame() {{
    wx = Window.GetX();
    wy = Window.GetY();
    ww = Window.GetWidth();
    wh = Window.GetHeight();

    cx = wx + ww / 2;
    cy = wy + wh / 2;

    if (state.is_teardown) {{
        alpha = 1.0 - 0.35 * ease_out_cubic((state.tick - 60) / 40.0);
        eff_p = clamp01(1.0 - ease_out_cubic(state.tick / 75.0));
        y_off = 0;
    }} else {{
        fade_t = ease_out_cubic(state.tick / 22.0);
        alpha = fade_t;
        y_off = Math.Int(10 * (1.0 - fade_t));
        tick_p = ease_out_cubic(state.tick / 140.0) * 0.92;
        if (state.progress > tick_p) {{
            eff_p = clamp01(state.progress);
        }} else {{
            eff_p = clamp01(tick_p);
        }}
    }}

    em_x = cx - imgs.emblem.GetWidth() / 2;
    em_y = cy - 72 + y_off;
    wm_x = cx - imgs.wordmark.GetWidth() / 2;
    wm_y = em_y + 84;
    tr_x = cx - imgs.track.GetWidth() / 2;
    tr_y = wm_y + 52;

    sprites.emblem.SetPosition(Math.Int(em_x), Math.Int(em_y), 2);
    sprites.emblem.SetOpacity(alpha);

    sprites.wordmark.SetPosition(Math.Int(wm_x), Math.Int(wm_y), 2);
    sprites.wordmark.SetOpacity(alpha);

    sprites.track.SetPosition(Math.Int(tr_x), Math.Int(tr_y), 1);
    sprites.track.SetOpacity(alpha);

    fill_w = Math.Int(4 + 176 * eff_p);
    if (fill_w > 180) fill_w = 180;
    cropped = imgs.fill.Crop(0, 0, fill_w, 4);
    sprites.fill.SetImage(cropped);
    sprites.fill.SetPosition(Math.Int(tr_x), Math.Int(tr_y), 3);
    sprites.fill.SetOpacity(alpha);

    if (state.is_teardown && sprites.caption.GetImage()) {{
        cap_w = sprites.caption.GetImage().GetWidth();
        sprites.caption.SetPosition(Math.Int(cx - cap_w / 2), Math.Int(tr_y + 18), 2);
        sprites.caption.SetOpacity(alpha);
    }}
}}

fun on_refresh() {{
    state.tick = state.tick + 1;
    render_frame();
}}

fun on_boot_progress(duration, progress) {{
    state.progress = clamp01(progress);
}}

fun on_display_password(prompt, bullets) {{
    dots = "";
    for (i = 0; i < bullets; i++) {{
        dots = dots + "* ";
    }}
    txt = prompt + "  " + dots;
    pimg = Image.Text(txt, 0.945, 0.961, 0.976, 1, "Inter 12");
    if (pimg) {{
        sprites.pw_prompt.SetImage(pimg);
        wx = Window.GetX();
        wy = Window.GetY();
        ww = Window.GetWidth();
        wh = Window.GetHeight();
        sprites.pw_prompt.SetPosition(Math.Int(wx + ww / 2 - pimg.GetWidth() / 2), Math.Int(wy + wh / 2 + 96), 5);
        sprites.pw_prompt.SetOpacity(1);
    }}
}}

fun on_display_normal() {{
    sprites.pw_prompt.SetOpacity(0);
}}

Plymouth.SetRefreshFunction(on_refresh);
Plymouth.SetBootProgressFunction(on_boot_progress);
Plymouth.SetDisplayPasswordFunction(on_display_password);
Plymouth.SetDisplayNormalFunction(on_display_normal);
render_frame();
""",
        encoding="utf-8",
    )
