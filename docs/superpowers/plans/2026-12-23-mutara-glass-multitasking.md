# Mutara Glass UI, 3-Finger Workspace Gestures, & Modern Switcher Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an opt-in Frosted Glass desktop theme, 3-finger touchpad workspace swipe gestures, a `Super + Tab` 4-workspace overview, and an active-workspace `Alt + Tab` window switcher (Compact + XComposite Live Preview) while keeping MutaraOS's lightweight Solid Slate default intact.

**Architecture:** Extend MutaraOS's single resident C11 daemon (`apps/mutara-osd`) with `config_ui` (`inotify` on `desktop-ui.conf` + `active-profile`), `dlopen("libinput.so.10")` 3-finger swipe tracking on touchpad nodes, EWMH/XComposite window capture, and GTK3/Cairo overlays matching Solid or Frosted Acrylic skins. Pair it with additive CSS glass overlays (`design-system/build-tokens.py`), a touchpad-only udev `uaccess` rule (`rootfs-overlay/`), `mutara-profile` sync, and instant-apply UI controls in `apps/mutara-control-center` + `PRIORITY_USER + 2` glass support in `apps/mutara-app-center`.

**Tech Stack:** C11 (`-Wall -Wextra -Werror`, GTK3, Cairo, X11, XInput2, XComposite, XRender, `dlopen` `libinput.so.10`), Python 3 (`build-tokens.py`, `unittest`), Rust/GTK4 (`mutara-control-center`, `mutara-app-center`), Bash/udev/xfconf.

**Spec:** `docs/superpowers/specs/2026-12-23-mutara-glass-multitasking-design.md` (commit `02fb454`)

## Global Constraints

- Hardware/thermal guard: compile Rust crates with `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 nice -n 10`; stage all C build/test temp paths under `/mnt/hdd/home/mukti/.cache/mutara-build/tmp/`.
- Zero emojis anywhere in code, CSS, UI text, tests, or commits; keep author attribution cleanly `Mukti`.
- Never invoke `sudo` in automated tool runs; deploy user-session artifacts to `~/.local/` and `~/.config/` and provide `sudo bash scripts/apply-live-osd-system.sh` separately if system-wide sync is needed.
- `apps/mutara-osd` MUST compile cleanly with `-std=c11 -O2 -Wall -Wextra -Werror` and without `libinput-dev` headers (`dlopen("libinput.so.10", RTLD_LAZY)`).
- All compiled CSS files MUST contain zero `var(--`, zero `backdrop-filter`, zero `blur(`, and parse with zero errors in GTK3/GTK4 `CssProvider`.

## Review Focus

- Corrupt or symlinked `~/.config/mutara/desktop-ui.conf` and non-destructive `ram-saver` overrides (never overwrite user's saved glass/live preferences; restore `use_compositing` only when `glass || live_preview`).
- 3-finger diagonal jitter filtering (`hypot >= 42.0`, `|major| >= 1.35 * |minor|`), single-fire lock until `SWIPE_END`, cancelled gesture rejection, and unaccelerated deltas unaffected by `NaturalScrolling=true`.
- X11 `BadWindow`/`BadMatch` safety around `XCompositeNameWindowPixmap` on unmapped, minimized, or closing windows via `XSetErrorHandler` trap + immediate pixmap/timer teardown when Switcher closes.
- `Super + Tab` solo-`Super_L` Whisker suppression + `Alt + Tab` active-workspace-only EWMH filter + `100 ms` `XQueryKeymap` fallback ensuring grabbed `Alt` state never gets stuck.
- GTK4 `STYLE_PROVIDER_PRIORITY_USER + 2` glass overlay keeping `.mutara-canvas` and `.mc-workspace` high-contrast (`0.94`) while sidebars/topbars/cards use smoked slate (`0.80–0.86`).

---

### Task 1: Design System Optional Glass CSS Overlays & Host SVG Fallback

**Files:**
- Modify: `design-system/build-tokens.py`
- Modify: `tests/test_design_system.py`

**Interfaces:**
- Produces compiled templates `/usr/share/mutara/design-system/mutara-glass-gtk3.css`, `/usr/share/mutara/design-system/mutara-glass-gtk4.css`, and empty/hook skeleton files `etc/skel/.config/gtk-{3,4}.0/mutara-glass-active.css` imported by `gtk.css`.

- [ ] **Step 1: Write failing test assertions in `tests/test_design_system.py`**
Assert presence and Xvfb GTK3/GTK4 CSS parse validation of `mutara-glass-gtk3.css`, `mutara-glass-gtk4.css`, and `etc/skel/.config/gtk-{3,4}.0/{gtk.css,mutara-glass-active.css}`, verifying zero `var(--`, zero `backdrop-filter`, zero `blur(`, and real Mutara Control Center / App Center / XFCE selectors.

- [ ] **Step 2: Run test to verify it fails**
Run: `python3 -m unittest tests/test_design_system.py`
Expected: FAIL on missing glass artifacts and/or missing `rsvg-convert` if unset on host.

- [ ] **Step 3: Implement `build_glass_gtk3_css`, `build_glass_gtk4_css`, `GdkPixbuf` SVG fallback, and `@import` hooks in `design-system/build-tokens.py`**
Add `build_glass_gtk3_css(tokens)` and `build_glass_gtk4_css(tokens)` with exact verified selectors (`window.mutara-window`, `.mutara-sidebar`, `.mutara-canvas`, `.surface-card`, `window.mutara-appcenter-window`, `.mc-sidebar`, `.mc-topbar`, `.mc-workspace`, `.mc-card`, `popover.background > contents`, `.xfce4-panel`, `#whiskermenu-window`, `#XfceNotifyWindow`) and `GdkPixbuf` SVG->PNG fallback in `render_svg_png`.

- [ ] **Step 4: Run test to verify it passes**
Run: `python3 -m unittest tests/test_design_system.py`
Expected: PASS (`OK`).

- [ ] **Step 5: Commit**
```bash
git add design-system/build-tokens.py tests/test_design_system.py
git commit -m "feat(design-system): compile optional GTK3/GTK4 smoked-slate glass overlays"
```

---

### Task 2: Touchpad Udev Rule, XFCE Solid Default & Shortcut Handoff, and `mutara-profile` Sync

**Files:**
- Create: `rootfs-overlay/etc/udev/rules.d/70-mutara-touchpad-gesture.rules`
- Create: `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml`
- Modify: `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml`
- Modify: `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml`
- Modify: `rootfs-overlay/usr/local/bin/mutara-profile`
- Modify: `scripts/03-build-apps-in-chroot.sh`, `scripts/apply-live-osd-system.sh`, `tests/test_v030_overlay_scripts.sh`

**Interfaces:**
- Consumes Task 1 `mutara-glass-gtk{3,4}.css`.
- Produces `mutara-profile sync-ui` and non-destructive `ram-saver` `use_compositing` sync reading `MUTARA_DESKTOP_UI_CONF` (default `~/.config/mutara/desktop-ui.conf`).

- [ ] **Step 1: Update `tests/test_v030_overlay_scripts.sh` with failing assertions**
Verify `70-mutara-touchpad-gesture.rules` (`ENV{ID_INPUT_TOUCHPAD}=="1"`, `TAG+="uaccess"`), `xfwm4.xml` default `use_compositing=false`, unbinding `<Alt>Tab` / `<Alt><Shift>Tab` / `<Super>Tab` in `xfce4-keyboard-shortcuts.xml`, and `mutara-profile` (`daily`+`solid` -> `false`, `daily`+`glass` -> `true` + populates CSS, `daily`+`solid`+`live_preview` -> `true` + clears CSS, `ram-saver` -> `false` + clears CSS without modifying `desktop-ui.conf`).

- [ ] **Step 2: Run test to verify it fails**
Run: `bash tests/test_v030_overlay_scripts.sh`
Expected: FAIL on missing udev rule and old `use_compositing` assumptions.

- [ ] **Step 3: Implement overlay files, `mutara-profile sync-ui`, and build/deploy script updates**
Add udev rule, `xfce4-notifyd.xml`, updated `xfwm4.xml` & `xfce4-keyboard-shortcuts.xml`, `sync_desktop_ui()` in `mutara-profile`, `libxcomposite-dev`/`libxrender-dev` in `scripts/03-build-apps-in-chroot.sh`, and udev/glass install steps in `scripts/apply-live-osd-system.sh`.

- [ ] **Step 4: Run tests to verify pass**
Run: `bash tests/test_v030_overlay_scripts.sh && bash tests/test_mutara_wine.sh`
Expected: PASS on both suites.

- [ ] **Step 5: Commit**
```bash
git add rootfs-overlay scripts tests
git commit -m "feat(overlay): add touchpad uaccess rule, solid default, and profile glass sync"
```

---

### Task 3: `mutara-osd` Pure-C Config, 3-Finger `libinput` Gestures & EWMH/XComposite Core

**Files:**
- Create: `apps/mutara-osd/src/config_ui.h`, `apps/mutara-osd/src/config_ui.c`
- Create: `apps/mutara-osd/src/libinput_dl.h`, `apps/mutara-osd/src/gesture.h`, `apps/mutara-osd/src/gesture.c`
- Create: `apps/mutara-osd/src/x11_windows.h`, `apps/mutara-osd/src/x11_windows.c`
- Modify: `apps/mutara-osd/src/osd_core.h`, `apps/mutara-osd/src/osd_core.c`, `apps/mutara-osd/Makefile`, `apps/mutara-osd/tests/test_osd_core.c`

**Interfaces:**
- Produces: `mutara_desktop_ui_{default,parse_text,load_file,save_file_atomic,resolve_effective}`, `mutara_swipe_{begin,update,end}`, `mutara_workspace_cycle`, `mutara_ws_history_{on_change,toggle_target}`, `mutara_switcher_window_eligible`, `mutara_gesture_watcher_{start,set_enabled,stop}`, `mutara_x11_{query_workspaces,switch_workspace,query_active_ws_windows,activate_window,capture_window_preview,free_snapshots}`.

- [ ] **Step 1: Add unit tests to `apps/mutara-osd/tests/test_osd_core.c` and update `Makefile` test target**
Test `config_ui` parsing/defaults/symlink rejection/`ram-saver` overrides, `MutaraSwipeTracker` (diagonal rejection, `42.0` threshold, single-fire lock, cancel guard), cyclic workspace wraparound, `MutaraWorkspaceHistory`, and `mutara_switcher_window_eligible` (active + sticky + minimized allowed; other workspace / dock / skip-taskbar excluded).

- [ ] **Step 2: Run `make -C apps/mutara-osd test` to verify it fails**
Run: `make -C apps/mutara-osd test`
Expected: FAIL (missing `config_ui.h` / undefined functions).

- [ ] **Step 3: Implement `config_ui`, pure-C gesture/workspace helpers in `osd_core`, `gesture.{h,c}` (`libinput_dl.h`), and `x11_windows.{h,c}`**
Use X11 error traps around `XCompositeNameWindowPixmap` and bilinear `XRenderComposite` into `208x118` ARGB Cairo surfaces + 12-slot MRU snapshot cache for minimized windows.

- [ ] **Step 4: Run `make -C apps/mutara-osd test` to verify pass**
Run: `make -C apps/mutara-osd test`
Expected: PASS (`ALL MUTARA-OSD CORE TESTS PASSED.`).

- [ ] **Step 5: Commit**
```bash
git add apps/mutara-osd/Makefile apps/mutara-osd/src apps/mutara-osd/tests/test_osd_core.c
git commit -m "feat(osd): add desktop-ui config, 3-finger libinput swipe engine, and X11/XComposite core"
```

---

### Task 4: `mutara-osd` Overlays - Solid/Glass Skin Parity, Workspace Pill, `Super + Tab` Overview & `Alt + Tab` Switcher

**Files:**
- Create: `apps/mutara-osd/src/workspace_overview.h`, `apps/mutara-osd/src/workspace_overview.c`
- Create: `apps/mutara-osd/src/switcher.h`, `apps/mutara-osd/src/switcher.c`
- Create: `apps/mutara-osd/tests/test_osd_x11_e2e.sh`
- Modify: `apps/mutara-osd/src/main.c`, `apps/mutara-osd/Makefile`

**Interfaces:**
- Consumes Task 3 `config_ui`, `gesture`, `x11_windows`, and `osd_core` Backdrop helpers.
- Produces `--workspace-overview`, `--apply-desktop-style`, `--preview-workspace-overview`, `--preview-switcher-compact`, `--preview-switcher-live`, and daemon passive grabs for `<Super>Tab`, `<Alt>Tab`, `<Alt><Shift>Tab`.

- [ ] **Step 1: Write `apps/mutara-osd/tests/test_osd_x11_e2e.sh` (RED)**
Test `--preview-workspace-overview` (`solid` & `glass`), `--preview-switcher-compact`, `--preview-switcher-live`, plus Xvfb live `xfwm4` E2E: `Alt+Tab` switches between same-workspace windows (never cross-workspace), `Super+Tab` / `--workspace-overview` switches workspace via `Right`/`Right`/`Return` without triggering Whisker, and `<Super>d` + solo `Super_L` stay intact.

- [ ] **Step 2: Run E2E test to verify it fails**
Run: `bash apps/mutara-osd/tests/test_osd_x11_e2e.sh`
Expected: FAIL (`--preview-workspace-overview` / overview / switcher unimplemented).

- [ ] **Step 3: Implement shared Solid/Glass backdrop helper, Workspace Pill, `workspace_overview.c`, `switcher.c`, passive key grabs, `inotify` config watcher, and `--apply-desktop-style` IPC**

- [ ] **Step 4: Build & run unit, preview screenshot, and E2E tests**
Run: `make -C apps/mutara-osd test release preview-screenshots && bash apps/mutara-osd/tests/test_osd_x11_e2e.sh`
Expected: All unit tests, release compile (`-Werror`), previews, and Xvfb E2E pass. Inspect preview PNGs with `read_file`.

- [ ] **Step 5: Commit**
```bash
git add apps/mutara-osd
git commit -m "feat(osd): add workspace pill, Super+Tab overview, and active-workspace Alt+Tab switcher"
```

---

### Task 5: Mutara Control Center Settings Card & App Center GTK4 Glass Overlay

**Files:**
- Create: `apps/mutara-control-center/src/config_desktop.rs`
- Modify: `apps/mutara-control-center/src/lib.rs`, `apps/mutara-control-center/src/ui/mod.rs`, `apps/mutara-control-center/src/ui/theme.rs`, `apps/mutara-control-center/src/ui/pages/settings.rs`, `apps/mutara-control-center/tests/gtk_lifecycle.rs`
- Modify: `apps/mutara-app-center/src/ui/theme.rs`

**Interfaces:**
- Consumes `~/.config/mutara/desktop-ui.conf` format (`Task 3`) and invokes `mutara-osd --apply-desktop-style` asynchronously.
- Produces instant-apply `DESKTOP APPEARANCE & MULTITASKING` Settings UI and `STYLE_PROVIDER_PRIORITY_USER + 2` glass provider in both Control Center and App Center.

- [ ] **Step 1: Add failing Rust unit & GTK4 lifecycle tests**
Test `config_desktop.rs` atomic read/write/ram-saver resolve, Control Center instant-apply toggles keeping `SettingsPage::is_dirty() == false` for `settings.conf`, live `PRIORITY_USER + 2` CSS reload, `min_w = 860px` fit, and App Center `resolve_effective_glass_css`.

- [ ] **Step 2: Run tests to verify failure**
Run: `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 nice -n 10 cargo test --manifest-path apps/mutara-control-center/Cargo.toml`
Expected: FAIL (missing `config_desktop` / tests).

- [ ] **Step 3: Implement `config_desktop.rs`, Control Center Settings UI & `theme.rs` overlay, and App Center `theme.rs` overlay**

- [ ] **Step 4: Run `fmt`, `clippy`, and full Xvfb `cargo test` for both apps**
Run:
```bash
CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 nice -n 10 bash -c '
  set -euo pipefail
  cargo fmt --manifest-path apps/mutara-control-center/Cargo.toml --all -- --check
  cargo clippy --manifest-path apps/mutara-control-center/Cargo.toml --workspace --locked --all-targets -- -D warnings
  NO_AT_BRIDGE=1 xvfb-run -a cargo test --manifest-path apps/mutara-control-center/Cargo.toml
  cargo fmt --manifest-path apps/mutara-app-center/Cargo.toml --all -- --check
  cargo clippy --manifest-path apps/mutara-app-center/Cargo.toml --no-default-features --locked --all-targets -- -D warnings
  NO_AT_BRIDGE=1 xvfb-run -a cargo test --manifest-path apps/mutara-app-center/Cargo.toml --no-default-features
'
```
Expected: All format, clippy, and unit/lifecycle tests PASS with 0 warnings.

- [ ] **Step 5: Commit**
```bash
git add apps/mutara-control-center apps/mutara-app-center
git commit -m "feat(control-center,app-center): add instant-apply glass, switcher, and gesture settings"
```

---

### Task 6: Live Session Deployment, Visual Screenshot QA (`read_file`), & Final Verification

- [ ] **Step 1: Install updated binaries/stylesheets to `/home/mukti/.local/` & reload live `:0` session**
Deploy compiled CSS templates to `/home/mukti/.local/share/mutara/design-system/`, install stripped `mutara-osd`, `mutara-control-center`, `mutara-app-center`, and `mutara-profile` to `/home/mukti/.local/bin/`, unbind `/xfwm4/custom/<Alt>Tab`, `<Alt><Shift>Tab`, `<Super>Tab` in live `xfconf-query`, and restart `mutara-osd.service`.

- [ ] **Step 2: Capture and visually inspect live screenshots via `read_file`**
Capture `qa-settings-glass-multitasking.png`, `qa-workspace-overview-glass.png`, `qa-switcher-compact-glass.png`, and `qa-switcher-live-glass.png` under `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/`, inspect every PNG with `read_file`, then reset user default `desktop-ui.conf` back to `solid` + `compact` + `touchpad_gestures=true` and run `mutara-osd --apply-desktop-style`.

- [ ] **Step 3: Whole-branch code review & final regression suite**
Run `review-package`, dispatch a fresh `research` reviewer against `03a6715..HEAD`, resolve any Critical/Important issues via TDD RED->GREEN, and confirm all repo suites (`test_design_system.py`, `test_v030_overlay_scripts.sh`, `test_mutara_wine.sh`, `test_storage_guard.sh`, `make -C apps/mutara-osd test`, `test_osd_x11_e2e.sh`, Control Center + App Center `cargo test`) pass cleanly.
