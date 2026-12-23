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
        for needle in (
            "MutaraOS 0.4.0",
            "img.shields.io",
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
            "mutara-os-0.4.0-amd64.iso",
            "sha256sum",
        ):
            self.assertIn(needle, readme_txt, f"README.md missing expected v0.4.0 content: {needle}")
        self.assertNotIn("MutaraOS 0.3.0 LTS", readme_txt)
        self.assertNotIn("xfce4-terminal", readme_txt)

        changelog_txt = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        for ver_hdr in ("[0.4.0]", "[0.3.0]", "[0.2.0]", "[0.1.0]"):
            self.assertIn(ver_hdr, changelog_txt, f"CHANGELOG.md missing version section: {ver_hdr}")
        for cl_needle in (
            "Mutara-Glass",
            "picom",
            "kitty",
            "Mutara Launchpad",
            "theme-macos-glass",
            "XInput 2.4",
        ):
            self.assertIn(cl_needle, changelog_txt, f"CHANGELOG.md missing expected v0.4.0 entry: {cl_needle}")

        contrib_txt = (REPO_ROOT / "CONTRIBUTING.md").read_text(encoding="utf-8")
        self.assertIn("tokens.json", contrib_txt)
        self.assertIn("CARGO_BUILD_JOBS=1", contrib_txt)

        sec_txt = (REPO_ROOT / "SECURITY.md").read_text(encoding="utf-8")
        self.assertIn("theyogapratama87@gmail.com", sec_txt)
        self.assertIn("Polkit", sec_txt)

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


if __name__ == "__main__":
    unittest.main()
