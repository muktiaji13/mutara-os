import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path("/mnt/hdd/home/mukti/Projects/MutaraOS")
TOKENS_PATH = REPO_ROOT / "design-system" / "tokens.json"
COMPILER_PATH = REPO_ROOT / "design-system" / "build-tokens.py"
HDD_TMP_BASE = Path("/mnt/hdd/home/mukti/.cache/mutara-build/tmp")

EMOJI_RE = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF]")


def hex_to_srgb(hex_color: str) -> tuple[float, float, float]:
    h = hex_color.lstrip("#")
    r, g, b = (int(h[i : i + 2], 16) / 255.0 for i in (0, 2, 4))

    def lin(c: float) -> float:
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    return lin(r), lin(g), lin(b)


def wcag_contrast(fg_hex: str, bg_hex: str) -> float:
    r1, g1, b1 = hex_to_srgb(fg_hex)
    r2, g2, b2 = hex_to_srgb(bg_hex)
    l1 = 0.2126 * r1 + 0.7152 * g1 + 0.0722 * b1
    l2 = 0.2126 * r2 + 0.7152 * g2 + 0.0722 * b2
    hi, lo = max(l1, l2), min(l1, l2)
    return (hi + 0.05) / (lo + 0.05)


class MutaraDesignSystemTests(unittest.TestCase):
    def test_tokens_schema_and_wcag_contrast(self) -> None:
        self.assertTrue(TOKENS_PATH.is_file(), f"Missing {TOKENS_PATH}")
        data = json.loads(TOKENS_PATH.read_text(encoding="utf-8"))
        self.assertEqual(data["meta"]["version"], "0.5.0")

        colors = data["color"]
        self.assertEqual(colors["bg"]["primary"], "#0B0F19")
        self.assertEqual(colors["bg"]["surface"], "#111827")
        self.assertEqual(colors["bg"]["elevated"], "#182235")
        self.assertEqual(colors["accent"]["primary"], "#2563EB")
        self.assertEqual(colors["accent"]["primary_hover"], "#3B82F6")
        self.assertEqual(colors["accent"]["secondary"], "#06B6D4")
        self.assertEqual(colors["text"]["primary"], "#F1F5F9")
        self.assertEqual(colors["text"]["secondary"], "#94A3B8")
        self.assertEqual(colors["border"]["subtle"], "#1E293B")
        self.assertEqual(colors["border"]["control"], "#334155")
        self.assertEqual(colors["semantic"]["danger"], "#DC2626")

        self.assertEqual(data["spacing"]["scale"], [4, 8, 12, 16, 24, 32])
        for s in data["spacing"]["scale"]:
            self.assertEqual(s % 4, 0)

        self.assertEqual(data["radius"], {"sm": 4, "md": 6, "lg": 10, "xl": 12})
        self.assertEqual(data["components"]["button"]["height_compact"], 32)
        self.assertEqual(data["components"]["button"]["height_standard"], 36)
        self.assertEqual(data["components"]["input"]["height_standard"], 36)

        self.assertGreaterEqual(
            wcag_contrast(colors["text"]["primary"], colors["bg"]["primary"]), 15.0
        )
        self.assertGreaterEqual(
            wcag_contrast(colors["text"]["secondary"], colors["bg"]["surface"]), 5.5
        )
        self.assertGreaterEqual(
            wcag_contrast("#F8FAFC", colors["accent"]["primary"]), 4.5
        )

    def test_compiler_outputs_no_css_vars_no_blur_no_emojis_and_valid_gtk_css(self) -> None:
        self.assertTrue(COMPILER_PATH.is_file(), f"Missing {COMPILER_PATH}")
        HDD_TMP_BASE.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=str(HDD_TMP_BASE)) as tmp:
            out_dir = Path(tmp) / "design-out"
            subprocess.run(
                [sys.executable, str(COMPILER_PATH), "--out-dir", str(out_dir)],
                check=True,
            )

            expected_files = [
                "usr/share/mutara/design-system/tokens.css",
                "usr/share/mutara/design-system/mutara-gtk4.css",
                "usr/share/mutara/design-system/mutara-glass-gtk3.css",
                "usr/share/mutara/design-system/mutara-glass-gtk4.css",
                "usr/share/mutara/design-system/mutara-notify-dark.css",
                "usr/share/mutara/design-system/mutara-notify-glass.css",
                "usr/share/themes/Mutara-Dark/index.theme",
                "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css",
                "usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css",
                "usr/share/themes/Mutara-Dark/xfce-notify-4.0/gtk.css",
                "usr/share/themes/Mutara-Dark/xfwm4/themerc",
                "usr/share/themes/Mutara-Dark/xfwm4/close-active.xpm",
                "usr/share/themes/Mutara-Dark/xfwm4/title-1-active.xpm",
                "usr/share/themes/Mutara-Glass/index.theme",
                "usr/share/themes/Mutara-Glass/gtk-3.0/gtk.css",
                "usr/share/themes/Mutara-Glass/gtk-4.0/gtk.css",
                "usr/share/themes/Mutara-Glass/xfce-notify-4.0/gtk.css",
                "usr/share/themes/Mutara-Glass/xfwm4/themerc",
                "usr/share/themes/Mutara-Glass/xfwm4/title-1-active.xpm",
                "usr/share/themes/Mutara-Glass/xfwm4/title-1-active.png",
                "usr/share/themes/Mutara-Glass/xfwm4/left-active.png",
                "usr/share/icons/Mutara-Icons/index.theme",
                "usr/share/icons/Mutara-Icons/scalable/apps/mutara-logo.svg",
                "usr/share/icons/Mutara-Icons/scalable/apps/mutara-launchpad.svg",
                "usr/share/icons/Mutara-Icons/scalable/apps/org.kde.dolphin.svg",
                "usr/share/icons/Mutara-Icons/scalable/apps/kitty.svg",
                "usr/share/icons/Mutara-Icons/scalable/apps/utilities-terminal.svg",
                "usr/share/icons/Mutara-Icons/16x16/places/user-home.svg",
                "usr/share/icons/Mutara-Icons/22x22/places/folder-documents.svg",
                "usr/share/icons/Mutara-Icons/16x16/devices/drive-harddisk.svg",
                "usr/share/icons/Mutara-Icons/22x22/devices/drive-harddisk.svg",
                "etc/skel/.config/fastfetch/config.jsonc",
                "usr/share/icons/Mutara-Icons/scalable/apps/org.mutara.AppCenter.svg",
                "usr/share/icons/Mutara-Icons/scalable/apps/org.mutara.FileManager.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-home-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-desktop-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-documents-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-download-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-downloads-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-music-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-pictures-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-videos-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-trash-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/network-workgroup-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/devices/drive-harddisk-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/devices/drive-harddisk-root-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/devices/drive-removable-media-symbolic.svg",
                "usr/share/mutara/branding/mutara-fastfetch.png",
                "usr/share/mutara/branding/mutara-fastfetch-kitty021.png",
                "usr/share/icons/Mutara-Icons/16x16/places/inode-directory.svg",
                "usr/share/icons/Mutara-Icons/16x16/places/folder-network.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/inode-directory.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-home.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-desktop.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-documents.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-download.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-music.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-pictures.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-videos.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-code.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-templates.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-publicshare.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/folder-public.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-trash.svg",
                "usr/share/icons/Mutara-Icons/scalable/places/user-trash-full.svg",
                "usr/share/icons/Mutara-Icons/scalable/devices/drive-harddisk.svg",
                "usr/share/icons/Mutara-Icons/scalable/devices/drive-removable-media.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/text-plain.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/text-markdown.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-x-shellscript.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-pdf.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-zip.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/image-x-generic.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/audio-x-generic.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/video-x-generic.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-vnd.android.package-archive.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-x-ms-dos-executable.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-x-deb.svg",
                "usr/share/icons/Mutara-Icons/scalable/mimetypes/application-x-cd-image.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/system-search-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/object-select-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/pan-end-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/network-wireless-signal-excellent-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/folder-new-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/view-list-details-symbolic.svg",
                "usr/share/icons/Mutara-Icons/scalable/actions/view-split-left-right-symbolic.svg",
                "usr/share/qt5ct/colors/Mutara-Slate-Dark.conf",
                "usr/share/qt5ct/qss/mutara-slate-dark.qss",
                "usr/share/qt5ct/qss/mutara-glass-dark.qss",
                "usr/share/backgrounds/mutara/mutara-slate-1080p.png",
                "usr/share/backgrounds/mutara/mutara-slate-768p.png",
                "etc/gtk-3.0/settings.ini",
                "etc/gtk-4.0/settings.ini",
                "etc/skel/.config/gtk-3.0/settings.ini",
                "etc/skel/.config/gtk-3.0/gtk.css",
                "etc/skel/.config/gtk-3.0/mutara-glass-active.css",
                "etc/skel/.config/gtk-4.0/settings.ini",
                "etc/skel/.config/gtk-4.0/gtk.css",
                "etc/skel/.config/gtk-4.0/mutara-glass-active.css",
                "etc/skel/.config/kitty/kitty.conf",
                "etc/skel/.config/kitty/mutara-glass-active.conf",
                "etc/xdg/mutara/picom-glass-glx.conf",
                "etc/xdg/mutara/picom-glass-xrender.conf",
                "usr/share/plank/themes/Mutara-MacGlass/dock.theme",
                "usr/share/plank/themes/Mutara-MacSolid/dock.theme",
                "etc/skel/.config/xfce4/terminal/terminalrc",
                "etc/calamares/branding/mutara/branding.desc",
                "etc/calamares/branding/mutara/stylesheet.qss",
                "etc/calamares/branding/mutara/logo.png",
                "etc/calamares/branding/mutara/welcome.png",
                "boot/grub/themes/mutara/theme.txt",
                "boot/grub/themes/mutara/background.png",
                "boot/grub/themes/mutara/select_c.png",
                "boot/grub/grub.cfg",
                "boot/grub/loopback.cfg",
                "usr/share/plymouth/themes/mutara-os/mutara-os.plymouth",
                "usr/share/plymouth/themes/mutara-os/splash.script",
                "usr/share/plymouth/themes/mutara-os/emblem.png",
                "usr/share/plymouth/themes/mutara-os/wordmark.png",
                "usr/share/plymouth/themes/mutara-os/track.png",
                "usr/share/plymouth/themes/mutara-os/fill.png",
            ]
            for rel in expected_files:
                self.assertTrue((out_dir / rel).is_file(), f"Missing compiled artifact: {rel}")

            ply_script = (
                out_dir / "usr/share/plymouth/themes/mutara-os/splash.script"
            ).read_text(encoding="utf-8")
            self.assertIn("Plymouth.GetMode()", ply_script)
            self.assertIn('"shutdown"', ply_script)
            self.assertIn('"reboot"', ply_script)
            self.assertIn("0.0431, 0.0588, 0.0980", ply_script)

            grub_cfg = (out_dir / "boot/grub/grub.cfg").read_text(encoding="utf-8")
            self.assertIn(
                "quiet splash loglevel=0 systemd.show_status=false vt.global_cursor_default=0 intel_idle.max_cstate=1 i915.enable_psr=0 i915.enable_fbc=0 nvme_core.default_ps_max_latency_us=0 pcie_aspm.policy=performance",
                grub_cfg,
            )
            self.assertNotIn("pcie_aspm=off", grub_cfg)
            self.assertIn("modprobe.blacklist=rtw88_8821ce,rtw88_pci", grub_cfg)
            self.assertIn("mutara_autologin=1", grub_cfg)
            self.assertIn("MutaraOS 0.5.0", grub_cfg)

            cal_desc = (out_dir / "etc/calamares/branding/mutara/branding.desc").read_text(encoding="utf-8")
            self.assertIn("sidebarBackground:", cal_desc)
            self.assertIn("sidebarText:", cal_desc)
            self.assertIn("sidebarTextSelect:", cal_desc)
            self.assertIn("MutaraOS 0.5.0 LTS (Slate)", cal_desc)
            cal_qss = (out_dir / "etc/calamares/branding/mutara/stylesheet.qss").read_text(encoding="utf-8")
            self.assertIn("#sidebarApp", cal_qss)

            gtk3_ini = (out_dir / "etc/gtk-3.0/settings.ini").read_text(encoding="utf-8")
            self.assertIn("gtk-theme-name=Mutara-Dark", gtk3_ini)
            self.assertIn("gtk-icon-theme-name=Mutara-Icons", gtk3_ini)

            # Symbolic SVGs must use pure filled outlines (no stroke= attributes) for GTK4 GtkSymbolicPaintable
            for sym_svg in (out_dir / "usr/share/icons/Mutara-Icons/scalable/actions").glob("*-symbolic.svg"):
                sym_txt = sym_svg.read_text(encoding="utf-8")
                self.assertNotIn("stroke=", sym_txt, f"Stroke attribute breaks GTK4 symbolic recoloring in {sym_svg}")

            # v0.2.0: Mutara Control Center vector icons & stroke-free symbolic SVGs
            for app_icon in ("mutara-control-center.svg", "org.mutara.ControlCenter.svg"):
                p = out_dir / "usr/share/icons/Mutara-Icons/scalable/apps" / app_icon
                self.assertTrue(p.is_file(), f"Missing {p}")
            for sym in (
                "mutara-dashboard-symbolic.svg",
                "mutara-health-symbolic.svg",
                "mutara-tasks-symbolic.svg",
                "mutara-storage-symbolic.svg",
                "mutara-network-symbolic.svg",
                "mutara-tuner-symbolic.svg",
                "mutara-shield-symbolic.svg",
                "mutara-software-symbolic.svg",
                "edit-clear-symbolic.svg",
            ):
                sp = out_dir / "usr/share/icons/Mutara-Icons/scalable/actions" / sym
                self.assertTrue(sp.is_file(), f"Missing {sp}")
                self.assertNotIn("stroke=", sp.read_text(encoding="utf-8"))

            # v0.2.0: Flat hover-only close buttons (high-specificity :hover/:active/:focus/:focus-visible) & separated gridview tiles
            gtk4_css_txt = (out_dir / "usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css").read_text(encoding="utf-8")
            gtk3_css_txt = (out_dir / "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css").read_text(encoding="utf-8")
            for needle in (
                "button.mutara-flat-close",
                "button.mutara-flat-close:hover",
                "button.mutara-flat-close:active",
                "button.mutara-flat-close:focus",
            ):
                self.assertIn(needle, gtk4_css_txt)
                self.assertIn(needle, gtk3_css_txt)
            self.assertIn("button.mutara-flat-close:focus-visible", gtk4_css_txt)
            self.assertIn("gridview > child", gtk4_css_txt)
            self.assertNotIn("gridview child:selected .bx-icon-card", gtk4_css_txt)

            # v0.5.0: GTK3 & GTK4 filechooser polish (no treeview.view:hover flash, compact sidebar eject buttons, solid-csd)
            self.assertNotIn("treeview.view:hover", gtk3_css_txt)
            for fc3_rule in (
                "placessidebar button.sidebar-button",
                "filechooser #pathbarbox",
                ".solid-csd decoration",
            ):
                self.assertIn(fc3_rule, gtk3_css_txt)
            for fc4_rule in (
                "filechooser",
                "placessidebar",
                "columnview",
                ".path-bar",
            ):
                self.assertIn(fc4_rule, gtk4_css_txt)

            # v0.5.0: Dolphin app icon is a dedicated squircle badge, and folder.svg uses vibrant Slate-Blue (#2563EB / #1D4ED8)
            dolphin_app_svg = (out_dir / "usr/share/icons/Mutara-Icons/scalable/apps/org.kde.dolphin.svg").read_text(encoding="utf-8")
            folder_place_svg = (out_dir / "usr/share/icons/Mutara-Icons/scalable/places/folder.svg").read_text(encoding="utf-8")
            self.assertNotEqual(dolphin_app_svg, folder_place_svg)
            self.assertIn('rx="14"', dolphin_app_svg)
            self.assertIn("#2563EB", folder_place_svg)
            self.assertNotIn('fill="#243247"', folder_place_svg)

            # v0.4.0+: GTK3 menu checkmarks/radios/disabled headers & Dolphin Qt5 Slate QSS
            for gtk3_menu_rule in (
                "menuitem check",
                "menuitem radio",
                "menuitem:disabled",
                "menuitem arrow",
                '-gtk-icontheme("object-select-symbolic")',
            ):
                self.assertIn(gtk3_menu_rule, gtk3_css_txt)

            dolphin_qss = (out_dir / "usr/share/qt5ct/qss/mutara-slate-dark.qss").read_text(encoding="utf-8")
            for qss_needle in (
                "QToolBar",
                "QTabBar::tab:selected",
                "#3B82F6",
                "QAbstractItemView",
                "QMainWindow::separator",
                "QScrollBar:vertical",
                "QMenu",
                "#0B0F19",
            ):
                self.assertIn(qss_needle, dolphin_qss)
            dolphin_glass_qss = (out_dir / "usr/share/qt5ct/qss/mutara-glass-dark.qss").read_text(encoding="utf-8")
            self.assertIn("rgba(17, 24, 39,", dolphin_glass_qss)

            icon_idx_txt = (out_dir / "usr/share/icons/Mutara-Icons/index.theme").read_text(encoding="utf-8")
            self.assertIn("Inherits=Papirus-Dark,Adwaita,hicolor", icon_idx_txt)
            self.assertIn("scalable/mimetypes", icon_idx_txt)
            self.assertIn("scalable/devices", icon_idx_txt)

            # GRUB theme.txt item_font must match embedded PFF2NAME in mutara_14.pf2
            pf2_bytes = (out_dir / "boot/grub/themes/mutara/mutara_14.pf2").read_bytes()
            name_idx = pf2_bytes.find(b"NAME")
            self.assertGreaterEqual(name_idx, 0, "PFF2 NAME chunk missing in mutara_14.pf2")
            name_len = int.from_bytes(pf2_bytes[name_idx + 4 : name_idx + 8], "big")
            pf2_name = pf2_bytes[name_idx + 8 : name_idx + 8 + name_len].rstrip(b"\x00").decode("utf-8")
            grub_theme = (out_dir / "boot/grub/themes/mutara/theme.txt").read_text(encoding="utf-8")
            self.assertIn(f'item_font = "{pf2_name}"', grub_theme)

            for gtk_rel in [
                "usr/share/mutara/design-system/tokens.css",
                "usr/share/mutara/design-system/mutara-gtk4.css",
                "usr/share/mutara/design-system/mutara-glass-gtk3.css",
                "usr/share/mutara/design-system/mutara-glass-gtk4.css",
                "usr/share/mutara/design-system/mutara-notify-dark.css",
                "usr/share/mutara/design-system/mutara-notify-glass.css",
                "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css",
                "usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css",
                "usr/share/themes/Mutara-Dark/xfce-notify-4.0/gtk.css",
                "usr/share/themes/Mutara-Glass/xfce-notify-4.0/gtk.css",
            ]:
                css_text = (out_dir / gtk_rel).read_text(encoding="utf-8")
                self.assertNotIn("var(--", css_text, f"Forbidden CSS var(-- in {gtk_rel}")
                self.assertNotIn("backdrop-filter", css_text, f"Forbidden blur in {gtk_rel}")
                self.assertNotIn("filter: blur(", css_text, f"Forbidden filter blur in {gtk_rel}")

            notify_dark_txt = (out_dir / "usr/share/themes/Mutara-Dark/xfce-notify-4.0/gtk.css").read_text(encoding="utf-8")
            for nd_sel in (
                "window#XfceNotifyWindow",
                "#XfceNotifyWindow.xfce4-notifyd",
                "#111827",
                "#334155",
                "border-radius: 12px;",
                "#XfceNotifyWindow label#summary",
                "#XfceNotifyWindow label#body",
                "#XfceNotifyWindow button",
                "#XfceNotifyWindow progressbar",
            ):
                self.assertIn(nd_sel, notify_dark_txt)

            notify_glass_txt = (out_dir / "usr/share/themes/Mutara-Glass/xfce-notify-4.0/gtk.css").read_text(encoding="utf-8")
            for ng_sel in (
                "window#XfceNotifyWindow",
                "#XfceNotifyWindow.xfce4-notifyd",
                "rgba(24, 36, 58, 0.34)",
                "linear-gradient(160deg, rgba(76, 106, 150, 0.46), rgba(24, 36, 58, 0.34) 52%, rgba(15, 23, 42, 0.44))",
                "border: 1px solid rgba(226, 232, 240, 0.34);",
                "border-radius: 12px;",
                "box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.18);",
                "#XfceNotifyWindow label#summary",
                "#XfceNotifyWindow label#body",
                "#XfceNotifyWindow button",
                "#XfceNotifyWindow progressbar",
            ):
                self.assertIn(ng_sel, notify_glass_txt)

            glass_gtk3_txt = (out_dir / "usr/share/mutara/design-system/mutara-glass-gtk3.css").read_text(encoding="utf-8")
            for sel in (
                ".xfce4-panel",
                "#whiskermenu-window",
                "#whiskermenu-window entry",
                "window#XfceNotifyWindow",
                "#XfceNotifyWindow.xfce4-notifyd",
                "rgba(24, 36, 58, 0.34)",
                "linear-gradient(180deg, rgba(71, 98, 138, 0.44), rgba(15, 23, 42, 0.30))",
                "linear-gradient(160deg, rgba(76, 106, 150, 0.46), rgba(24, 36, 58, 0.34) 52%, rgba(15, 23, 42, 0.44))",
                "border-bottom: 1px solid rgba(226, 232, 240, 0.28)",
                "rgba(15, 23, 42, 0.58)",
                "rgba(24, 34, 53, 0.46)",
                "rgba(17, 24, 39, 0.66)",
            ):
                self.assertIn(sel, glass_gtk3_txt)

            glass_gtk4_txt = (out_dir / "usr/share/mutara/design-system/mutara-glass-gtk4.css").read_text(encoding="utf-8")
            for sel in (
                "window.mutara-window",
                ".mutara-sidebar",
                ".mutara-canvas",
                ".surface-card",
                "window.mutara-appcenter-window",
                ".mc-sidebar",
                ".mc-topbar",
                ".mc-workspace",
                ".mc-card",
                "popover.background > contents",
                "rgba(17, 24, 39, 0.64)",
                "rgba(11, 15, 25, 0.64)",
                "rgba(17, 24, 39, 0.68)",
                "rgba(11, 15, 25, 0.78)",
                "rgba(17, 24, 39, 0.78)",
                "rgba(17, 24, 39, 0.72)",
                "rgba(24, 34, 53, 0.72)",
            ):
                self.assertIn(sel, glass_gtk4_txt)

            picom_glx = (out_dir / "etc/xdg/mutara/picom-glass-glx.conf").read_text(encoding="utf-8")
            for p_needle in (
                'backend = "glx";',
                "corner-radius = 12;",
                "round-borders = 1;",
                "frame-opacity = 0.74;",
                'method = "dual_kawase";',
                "strength = 8;",
                "background-fixed = true;",
                "window_type = 'dock' && class_g != 'Mutara-dock'",
                "window_type = 'notification'",
                "class_g = 'Xfce4-notifyd'",
                "notification = { fade = false; shadow = false; opacity = 1.0; };",
                "class_g = 'Plank'",
                "class_g = 'Mutara-osd'",
            ):
                self.assertIn(p_needle, picom_glx)
            blur_excl_block = picom_glx.split("blur-background-exclude", 1)[1].split("];", 1)[0]
            self.assertNotIn("Mutara-dock", blur_excl_block)
            self.assertNotIn("Xfce4-notifyd", blur_excl_block)
            self.assertNotIn("notification", blur_excl_block)

            picom_xr = (out_dir / "etc/xdg/mutara/picom-glass-xrender.conf").read_text(encoding="utf-8")
            for px_needle in (
                'backend = "xrender";',
                "corner-radius = 12;",
                "frame-opacity = 0.82;",
                "window_type = 'dock' && class_g != 'Mutara-dock'",
            ):
                self.assertIn(px_needle, picom_xr)

            kitty_conf = (out_dir / "etc/skel/.config/kitty/kitty.conf").read_text(encoding="utf-8")
            for k_needle in (
                "font_family JetBrains Mono",
                "background #0B0F19",
                "foreground #F1F5F9",
                "placement_strategy center",
                "cursor_beam_thickness 1.8",
                "url_style curly",
                "tab_bar_edge top",
                "tab_bar_min_tabs 1",
                "tab_bar_style powerline",
                "tab_powerline_style slanted",
                "dynamic_background_opacity yes",
                "include mutara-glass-active.conf",
            ):
                self.assertIn(k_needle, kitty_conf)
            ff_cfg = (out_dir / "etc/skel/.config/fastfetch/config.jsonc").read_text(encoding="utf-8")
            self.assertIn('"keyColor": "cyan"', ff_cfg)
            kitty_glass = (out_dir / "etc/skel/.config/kitty/mutara-glass-active.conf").read_text(encoding="utf-8")
            self.assertEqual(kitty_glass.strip().splitlines()[-1], "background_opacity 1.0")

            plank_glass = (out_dir / "usr/share/plank/themes/Mutara-MacGlass/dock.theme").read_text(encoding="utf-8")
            self.assertIn("TopRoundness=16", plank_glass)
            self.assertIn("BottomRoundness=16", plank_glass)
            self.assertIn("FillStartColor=24;;36;;58;;112", plank_glass)
            self.assertNotIn("FillRgba=", plank_glass)
            plank_solid = (out_dir / "usr/share/plank/themes/Mutara-MacSolid/dock.theme").read_text(encoding="utf-8")
            self.assertIn("FillStartColor=17;;24;;39;;245", plank_solid)
            self.assertNotIn("FillRgba=", plank_solid)

            glass_png_hdr = (out_dir / "usr/share/themes/Mutara-Glass/xfwm4/title-1-active.png").read_bytes()[:8]
            self.assertEqual(glass_png_hdr, b"\x89PNG\r\n\x1a\n")

            skel3_css = (out_dir / "etc/skel/.config/gtk-3.0/gtk.css").read_text(encoding="utf-8")
            self.assertIn('@import url("mutara-glass-active.css");', skel3_css)
            skel4_css = (out_dir / "etc/skel/.config/gtk-4.0/gtk.css").read_text(encoding="utf-8")
            self.assertIn('@import url("mutara-glass-active.css");', skel4_css)
            self.assertEqual(
                (out_dir / "etc/skel/.config/gtk-3.0/mutara-glass-active.css").read_text(encoding="utf-8").strip().splitlines()[-1],
                "/* Inactive in Solid Slate default mode */",
            )
            self.assertEqual(
                (out_dir / "etc/skel/.config/gtk-4.0/mutara-glass-active.css").read_text(encoding="utf-8").strip().splitlines()[-1],
                "/* Inactive in Solid Slate default mode */",
            )

            for p in list(out_dir.rglob("*")) + list((REPO_ROOT / "design-system").rglob("*")):
                if p.is_file() and p.suffix in {".css", ".svg", ".qss", ".desc", ".theme", ".json", ".xpm", ".conf"}:
                    txt = p.read_text(encoding="utf-8")
                    self.assertIsNone(
                        EMOJI_RE.search(txt), f"Forbidden emoji character found in {p}"
                    )

            gtk3_css = out_dir / "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css"
            check_script = (
                "import sys, gi; gi.require_version('Gtk', '3.0'); "
                "from gi.repository import Gtk; "
                "errs = []; p = Gtk.CssProvider(); "
                "p.connect('parsing-error', lambda _p, s, e: errs.append(f'{s.get_start_line()}:{e.message}')); "
                "p.load_from_path(sys.argv[1]); "
                "assert not errs, f'GTK3 CSS parse errors: {errs}'; "
                "print('GTK3_CSS_OK')"
            )
            env = os.environ.copy()
            env["NO_AT_BRIDGE"] = "1"
            res = subprocess.run(
                ["xvfb-run", "-a", sys.executable, "-c", check_script, str(gtk3_css)],
                check=True,
                capture_output=True,
                text=True,
                env=env,
            )
            self.assertIn("GTK3_CSS_OK", res.stdout)

            gtk4_css = out_dir / "usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css"
            check_gtk4 = (
                "import sys, gi; gi.require_version('Gtk', '4.0'); "
                "from gi.repository import Gtk; "
                "errs = []; p = Gtk.CssProvider(); "
                "p.connect('parsing-error', lambda _p, s, e: errs.append(f'{s.get_start_location().lines}:{e.message}')); "
                "p.load_from_path(sys.argv[1]); "
                "assert not errs, f'GTK4 CSS parse errors: {errs}'; "
                "print('GTK4_CSS_OK')"
            )
            res4 = subprocess.run(
                ["xvfb-run", "-a", sys.executable, "-c", check_gtk4, str(gtk4_css)],
                check=True,
                capture_output=True,
                text=True,
                env=env,
            )
            self.assertIn("GTK4_CSS_OK", res4.stdout)

            # Validate optional glass overlays concatenated with tokens.css in Xvfb GTK3 & GTK4
            tokens_css = (out_dir / "usr/share/mutara/design-system/tokens.css").read_text(encoding="utf-8")
            combined_g3 = Path(tmp) / "test-glass-gtk3.css"
            combined_g3.write_text(
                tokens_css + "\n" + (out_dir / "usr/share/mutara/design-system/mutara-glass-gtk3.css").read_text(encoding="utf-8"),
                encoding="utf-8",
            )
            res_g3 = subprocess.run(
                ["xvfb-run", "-a", sys.executable, "-c", check_script, str(combined_g3)],
                check=True,
                capture_output=True,
                text=True,
                env=env,
            )
            self.assertIn("GTK3_CSS_OK", res_g3.stdout)

            for notify_rel in (
                "usr/share/themes/Mutara-Dark/xfce-notify-4.0/gtk.css",
                "usr/share/themes/Mutara-Glass/xfce-notify-4.0/gtk.css",
            ):
                res_nt = subprocess.run(
                    ["xvfb-run", "-a", sys.executable, "-c", check_script, str(out_dir / notify_rel)],
                    check=True,
                    capture_output=True,
                    text=True,
                    env=env,
                )
                self.assertIn("GTK3_CSS_OK", res_nt.stdout)

            combined_g4 = Path(tmp) / "test-glass-gtk4.css"
            combined_g4.write_text(
                tokens_css + "\n" + (out_dir / "usr/share/mutara/design-system/mutara-glass-gtk4.css").read_text(encoding="utf-8"),
                encoding="utf-8",
            )
            res_g4 = subprocess.run(
                ["xvfb-run", "-a", sys.executable, "-c", check_gtk4, str(combined_g4)],
                check=True,
                capture_output=True,
                text=True,
                env=env,
            )
            self.assertIn("GTK4_CSS_OK", res_g4.stdout)


if __name__ == "__main__":
    unittest.main()
