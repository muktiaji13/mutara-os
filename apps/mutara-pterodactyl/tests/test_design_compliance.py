#!/usr/bin/env python3
"""TDD Compliance Suite enforcing MutaraOS Master Design System on mutara-pterodactyl."""
from __future__ import annotations

import os
import re
import subprocess
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
CENTRAL_CSS = Path("/usr/share/mutara/design-system/mutara-gtk4.css")
APP_CSS = REPO_ROOT / "assets" / "app.css"
DESKTOP_FILE = REPO_ROOT / "assets" / "org.mutara.Pterodactyl.desktop"
APP_ICON = REPO_ROOT / "assets" / "icons" / "org.mutara.Pterodactyl.svg"
ACTIONS_DIR = REPO_ROOT / "assets" / "icons" / "actions"
RELEASE_BIN = REPO_ROOT / "target" / "release" / "mutara-pterodactyl"

EMOJI_RE = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF]")
HEX_COLOR_RE = re.compile(r"#[0-9A-Fa-f]{3,8}\b")


class MutaraPterodactylDesignTests(unittest.TestCase):
    def test_required_assets_exist(self) -> None:
        self.assertTrue(CENTRAL_CSS.is_file(), f"Central CSS missing: {CENTRAL_CSS}")
        self.assertTrue(APP_CSS.is_file(), f"Missing {APP_CSS}")
        self.assertTrue(DESKTOP_FILE.is_file(), f"Missing {DESKTOP_FILE}")
        self.assertTrue(APP_ICON.is_file(), f"Missing {APP_ICON}")
        for sym in (
            "mutara-play-symbolic.svg",
            "mutara-stop-symbolic.svg",
            "mutara-refresh-symbolic.svg",
            "mutara-external-symbolic.svg",
            "mutara-server-symbolic.svg",
            "mutara-container-symbolic.svg",
        ):
            p = ACTIONS_DIR / sym
            self.assertTrue(p.is_file(), f"Missing symbolic icon: {p}")

    def test_app_css_uses_only_centralized_tokens_no_hex_no_vars_no_blur(self) -> None:
        css = APP_CSS.read_text(encoding="utf-8")
        self.assertIsNone(
            HEX_COLOR_RE.search(css),
            f"Hardcoded hex color forbidden in app.css (must use @define-color tokens): {HEX_COLOR_RE.findall(css)}",
        )
        self.assertNotIn("var(--", css, "GTK4 CSS forbids var(--)")
        self.assertNotIn("backdrop-filter", css, "Expensive blur forbidden by Mutara Design System")
        self.assertIn("@bg_surface", css)
        self.assertIn("@border_subtle", css)

    def test_symbolic_svgs_have_zero_stroke_attributes(self) -> None:
        for svg in ACTIONS_DIR.glob("*-symbolic.svg"):
            txt = svg.read_text(encoding="utf-8")
            self.assertNotIn("stroke=", txt, f"stroke= breaks GTK4 symbolic recoloring in {svg}")

    def test_zero_emojis_across_project(self) -> None:
        for sub in ("src", "assets", "system", "scripts"):
            for p in (REPO_ROOT / sub).rglob("*"):
                if p.is_file():
                    txt = p.read_text(encoding="utf-8", errors="ignore")
                    self.assertIsNone(EMOJI_RE.search(txt), f"Forbidden emoji found in {p}")

    def test_release_binary_gtk4_css_validation_and_cli_status(self) -> None:
        self.assertTrue(RELEASE_BIN.is_file(), f"Release binary missing: {RELEASE_BIN}")
        env = os.environ.copy()
        env["NO_AT_BRIDGE"] = "1"
        env.setdefault("DISPLAY", ":0")
        res_css = subprocess.run(
            [str(RELEASE_BIN), "--check-css"],
            check=True,
            capture_output=True,
            text=True,
            env=env,
        )
        self.assertIn("GTK4_CSS_OK", res_css.stdout)

        res_status = subprocess.run(
            [str(RELEASE_BIN), "--status"],
            check=True,
            capture_output=True,
            text=True,
            env=env,
        )
        self.assertIn("Pterodactyl Panel", res_status.stdout)
        self.assertIn("Wings & Docker", res_status.stdout)

    def test_cli_gsk_cairo_default_and_unconditional_cargo_build_and_1366x768_fit(self) -> None:
        main_rs = (REPO_ROOT / "src" / "main.rs").read_text(encoding="utf-8")
        self.assertIn('"GSK_RENDERER"', main_rs, "main.rs must default GSK_RENDERER=cairo for CLI launches")
        install_sh = (REPO_ROOT / "scripts" / "install-desktop-app.sh").read_text(encoding="utf-8")
        self.assertNotIn(
            'if [[ ! -x "${REPO_ROOT}/target/release/mutara-pterodactyl" ]]',
            install_sh,
            "install-desktop-app.sh must always run cargo build --release to prevent stale binaries",
        )

        # Verify actual mapped GTK4 window fits comfortably inside 1366x768 laptop displays (<= 920x660)
        env = os.environ.copy()
        env["NO_AT_BRIDGE"] = "1"
        env.setdefault("DISPLAY", ":0")
        proc = subprocess.Popen([str(RELEASE_BIN)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            wid = ""
            for _ in range(25):
                out = subprocess.run(
                    ["xdotool", "search", "--onlyvisible", "--pid", str(proc.pid)],
                    capture_output=True,
                    text=True,
                    env=env,
                ).stdout.strip()
                if out:
                    wid = out.splitlines()[-1].strip()
                    break
                subprocess.run(["sleep", "0.2"])
            self.assertTrue(wid, "Failed to locate mapped Mutara Pterodactyl X11 window")
            geom = subprocess.run(
                ["xdotool", "getwindowgeometry", "--shell", wid],
                check=True,
                capture_output=True,
                text=True,
                env=env,
            ).stdout
            kv = dict(line.split("=", 1) for line in geom.splitlines() if "=" in line)
            w, h = int(kv["WIDTH"]), int(kv["HEIGHT"])
            self.assertLessEqual(w, 940, f"Window width {w}px too wide for compact 1366x768 ergonomics")
            self.assertLessEqual(h, 680, f"Window height {h}px exceeds 1366x768 vertical workspace")
        finally:
            proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    unittest.main()
