import re
import unittest
from pathlib import Path

import yaml

REPO_ROOT = Path("/mnt/hdd/home/mukti/Projects/MutaraOS")
EMOJI_RE = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF]")
FORBIDDEN_AUTHOR_RE = re.compile("\x6d\x75\x6b\x75\x74\x69\x73\x74", re.IGNORECASE)
FORBIDDEN_COMPANION_RE = re.compile(r"\b\x61\x6c\x61\x6e\x64\b", re.IGNORECASE)


class MutaraRepoGovernanceTests(unittest.TestCase):
    def test_required_governance_files_and_v040_contents(self) -> None:
        required = [
            "LICENSE",
            "README.md",
            "CHANGELOG.md",
            "CONTRIBUTING.md",
            "SECURITY.md",
            ".github/workflows/ci.yml",
            ".github/ISSUE_TEMPLATE/bug_report.md",
            ".github/ISSUE_TEMPLATE/feature_request.md",
            ".github/pull_request_template.md",
        ]
        for rel in required:
            p = REPO_ROOT / rel
            self.assertTrue(p.is_file(), f"Missing required repository governance file: {rel}")
            self.assertGreater(p.stat().st_size, 64, f"Governance file unexpectedly empty: {rel}")

        lic_txt = (REPO_ROOT / "LICENSE").read_text(encoding="utf-8")
        self.assertIn("GNU GENERAL PUBLIC LICENSE", lic_txt)
        self.assertIn("Version 3, 29 June 2007", lic_txt)

        readme_txt = (REPO_ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("> [!IMPORTANT]", readme_txt)
        self.assertIn("Personal & Purpose-Built Development OS", readme_txt)
        self.assertLess(
            readme_txt.index("Personal & Purpose-Built Development OS"),
            readme_txt.index("## What's New in"),
            "Personal OS notice must appear prominently at the top of README.md",
        )
        for needle in (
            "MutaraOS 0.5.0",
            "img.shields.io",
            "TinyDroid",
            "Waydroid",
            "mutara-tinydroid",
            "libmutara-dolphin-places-tip.so",
            "https://apt.mutaras.my.id",
            "mutara-desktop",
            "Disable Wi-Fi",
            "mutara-slate-dark.qss",
            "mutara-glass-dark.qss",
            "Mutara-Glass",
            "picom",
            "kitty",
            "Mutara Launchpad",
            "theme-macos-glass",
            "XInput 2.4",
            "Super + Tab",
            "Alt + Tab",
            "Super + Left",
            "mutara-os-0.5.0-amd64.iso",
            "sha256sum",
        ):
            self.assertIn(needle, readme_txt, f"README.md missing expected v0.5.0 content: {needle}")
        self.assertNotIn("MutaraOS 0.3.0 LTS", readme_txt)
        self.assertNotIn("MutaraOS 0.4.0 LTS", readme_txt)
        self.assertNotIn("xfce4-terminal", readme_txt)

        changelog_txt = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        for ver_hdr in ("[0.5.0]", "[0.4.0]", "[0.3.0]", "[0.2.0]", "[0.1.0]"):
            self.assertIn(ver_hdr, changelog_txt, f"CHANGELOG.md missing version section: {ver_hdr}")
        for cl_needle in (
            "TinyDroid",
            "libmutara-dolphin-places-tip.so",
            "xdg-desktop-portal-gtk",
            "Mutara-Glass",
            "picom",
            "kitty",
            "Mutara Launchpad",
            "theme-macos-glass",
            "XInput 2.4",
        ):
            self.assertIn(cl_needle, changelog_txt, f"CHANGELOG.md missing expected v0.5.0 entry: {cl_needle}")

        contrib_txt = (REPO_ROOT / "CONTRIBUTING.md").read_text(encoding="utf-8")
        self.assertIn("tokens.json", contrib_txt)
        self.assertIn("CARGO_BUILD_JOBS=1", contrib_txt)

        sec_txt = (REPO_ROOT / "SECURITY.md").read_text(encoding="utf-8")
        self.assertIn("theyogapratama87@gmail.com", sec_txt)
        self.assertIn("Polkit", sec_txt)

    def test_feature_showcase_screenshots_exist_and_are_embedded_in_readme(self) -> None:
        expected_screenshots = [
            "docs/screenshots/01-frosted-glass-desktop-and-notify.png",
            "docs/screenshots/02-mutara-launchpad-glass.png",
            "docs/screenshots/03-workspace-overview-glass.png",
            "docs/screenshots/04-mutara-control-center-settings.png",
            "docs/screenshots/05-mutara-software-and-toolchains.png",
            "docs/screenshots/06-dolphin-mutara-slate-glass.png",
            "docs/screenshots/07-mutara-app-center.png",
        ]
        readme_txt = (REPO_ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("## Desktop & Feature Showcase", readme_txt)
        self.assertIn("sudo apt update && sudo apt install -y mutara-control-center", readme_txt)

        for rel in expected_screenshots:
            shot_path = REPO_ROOT / rel
            self.assertTrue(shot_path.is_file(), f"Missing showcase screenshot: {rel}")
            self.assertGreater(
                shot_path.stat().st_size,
                32 * 1024,
                f"Showcase screenshot unexpectedly small (<32 KiB): {rel}",
            )
            with shot_path.open("rb") as fh:
                magic = fh.read(8)
            self.assertEqual(magic, b"\x89PNG\r\n\x1a\n", f"Invalid PNG header in {rel}")
            self.assertIn(rel, readme_txt, f"README.md does not embed showcase screenshot: {rel}")

    def test_ci_workflow_valid_yaml_and_runs_core_suites(self) -> None:
        ci_path = REPO_ROOT / ".github/workflows/ci.yml"
        self.assertTrue(ci_path.is_file(), "Missing .github/workflows/ci.yml")
        ci_txt = ci_path.read_text(encoding="utf-8")
        parsed = yaml.safe_load(ci_txt)
        self.assertIsInstance(parsed, dict)
        self.assertIn("jobs", parsed)

        for suite in (
            "tests/test_repo_governance.py",
            "tests/test_design_system.py",
            "tests/test_v030_overlay_scripts.sh",
            "tests/test_mutara_wine.sh",
            "tests/test_storage_guard.sh",
            "apps/mutara-greeter",
            "apps/mutara-osd",
            "python3-gi-cairo",
            "wmctrl",
            "xdotool",
        ):
            self.assertIn(suite, ci_txt, f"CI workflow missing test target or dependency: {suite}")

    def test_zero_emojis_and_identity_hygiene_across_repo_docs(self) -> None:
        targets = [
            REPO_ROOT / "LICENSE",
            REPO_ROOT / "README.md",
            REPO_ROOT / "CHANGELOG.md",
            REPO_ROOT / "CONTRIBUTING.md",
            REPO_ROOT / "SECURITY.md",
        ]
        gh_dir = REPO_ROOT / ".github"
        if gh_dir.is_dir():
            targets.extend(p for p in gh_dir.rglob("*") if p.is_file())

        for p in targets:
            if not p.is_file():
                continue
            txt = p.read_text(encoding="utf-8")
            self.assertIsNone(EMOJI_RE.search(txt), f"Forbidden emoji character in {p}")
            self.assertIsNone(FORBIDDEN_AUTHOR_RE.search(txt), f"Forbidden legacy author handle in {p}")
            self.assertIsNone(
                FORBIDDEN_COMPANION_RE.search(txt),
                f"Forbidden excluded third-party companion reference in {p}",
            )
            self.assertNotIn("\u2014", txt, f"Forbidden em-dash character found in {p}")

    def test_zero_em_dashes_across_all_repo_sources_and_docs(self) -> None:
        text_exts = {
            ".md",
            ".txt",
            ".rs",
            ".c",
            ".h",
            ".py",
            ".sh",
            ".css",
            ".qss",
            ".qml",
            ".xml",
            ".yml",
            ".yaml",
            ".json",
            ".toml",
            ".conf",
            ".desktop",
            ".policy",
            ".desc",
            ".theme",
        }
        offenders: list[str] = []
        for p in sorted(REPO_ROOT.rglob("*")):
            if not p.is_file() or ".git" in p.parts or "target" in p.parts:
                continue
            if p.suffix.lower() not in text_exts and p.name not in {
                "LICENSE",
                "Makefile",
                "control",
                "copyright",
                ".zshrc",
                "mutara-profile",
                "mutara-android",
                "mutara-bluetooth",
                "mutara-wine",
                "mutara-efi-postinstall",
            }:
                continue
            txt = p.read_text(encoding="utf-8")
            if "\u2014" in txt:
                offenders.append(f"{p.relative_to(REPO_ROOT)} ({txt.count(chr(0x2014))})")
        self.assertEqual(offenders, [], f"Em-dash (U+2014) is forbidden across repository files: {offenders[:15]}")


if __name__ == "__main__":
    unittest.main()
