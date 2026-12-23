# Contributing to MutaraOS

Thank you for your interest in contributing to **MutaraOS**. MutaraOS is engineered for deterministic visual cohesion and low resource usage on modest x86_64 hardware. Please review the architectural invariants below before opening a Pull Request.

---

## Core Engineering Rules

1. **Single Design Source of Truth (`design-system/tokens.json`)**
   - Do not hardcode ad-hoc hex palettes or widget stylesheets when modifying desktop themes.
   - Update `design-system/tokens.json`, `design-system/svg_catalog.py`, or `design-system/build-tokens.py` and verify output via `python3 -m unittest tests/test_design_system.py`.
2. **Strict Zero-Emoji & Pure-Vector Policy**
   - Emojis are prohibited across all source files, UI labels, SVGs, stylesheets, shell scripts, and documentation (`tests/test_design_system.py` and `tests/test_repo_governance.py` enforce this automatically).
   - Symbolic icons (`*-symbolic.svg`) must use stroke-free filled vector paths (`<path .../>` without `stroke=`) so `GtkSymbolicPaintable` recolors cleanly.
3. **Zero Idle Daemon Bloat**
   - Optional subsystems (Bluetooth, Waydroid Android containers, Wine `wineserver`, local server stacks) must never auto-start at boot and must shut down cleanly when `mutara-profile apply ram-saver` runs.
   - GTK3/GTK4 stylesheets must not use `var(--*)`, `backdrop-filter`, or `filter: blur(...)`. Frosted-glass backdrops in `mutara-osd` use bounded X11 box-blur snapshots captured once on popup map.
4. **Privilege Separation & Safe Subprocess Execution**
   - Privileged actions must execute through audited Polkit helpers (`mutara-sysadmin-helper`, `mutara-tuner-helper`, `mutara-appcenter-helper`) with fixed argument allowlists and `PATH=/usr/sbin:/usr/bin:/sbin:/bin`.
   - Never pass user-controlled strings (such as Wi-Fi SSIDs, passwords, or file paths) through `system()` or shell string interpolation; always pass explicit `argv` vectors.
5. **Thermal-Safe & Storage-Safe Builds**
   - Constrain local Rust and SquashFS builds on dual/quad-core laptops with `CARGO_BUILD_JOBS=1` and `MUTARA_SQUASHFS_PROCESSORS=1`.

---

## Pre-Submission Test Checklist

Run the automated test suites before submitting changes:

```bash
python3 -m unittest tests/test_repo_governance.py
python3 -m unittest tests/test_design_system.py
bash tests/test_v030_overlay_scripts.sh
bash tests/test_mutara_wine.sh
make -C apps/mutara-greeter test
make -C apps/mutara-osd test
bash apps/mutara-osd/tests/test_osd_x11_e2e.sh
```

For Rust GTK4 applications (`apps/mutara-control-center`, `apps/mutara-app-center`), verify formatting and tests:

```bash
cargo fmt --manifest-path apps/mutara-app-center/Cargo.toml --all -- --check
CARGO_BUILD_JOBS=1 xvfb-run -a cargo test --manifest-path apps/mutara-app-center/Cargo.toml
CARGO_BUILD_JOBS=1 xvfb-run -a cargo test --manifest-path apps/mutara-control-center/Cargo.toml
```

---

## Commit Style

Use concise Conventional Commit prefixes (`feat(osd): ...`, `fix(design-system): ...`, `docs(repo): ...`, `test(overlay): ...`) authored under your real Git identity and describing the concrete behavioral change.
