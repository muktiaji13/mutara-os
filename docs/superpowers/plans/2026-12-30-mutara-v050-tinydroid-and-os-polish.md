# MutaraOS v0.5.0 Dual Android Runtime (TinyDroid + Waydroid) & Full OS/Apps Polish Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Deliver TinyDroid with a native C11/GTK3 X11 window viewer (`mutara-tinydroid-view`) alongside a separate Waydroid option, eliminate `xdg-desktop-portal-gnome` and GTK3/GTK4 `filechooser` glitches, upgrade KDE Dolphin (`Breeze` + disk capacity hover tooltips) and `kitty`/Zsh to NyArch-grade UX in Mutara Slate/Glass tokens, and fix all audited bugs across all 7 Mutara applications and the base `v0.5.0` OS pipeline.

**Architecture:** `apps/mutara-tinydroid-view` implements a lightweight C11 + GTK3 + Cairo + `libpulse-simple` WebSocket client (`127.0.0.1` loopback RLE dirty-rect RGBA32 + 48 kHz PCM16 + drag-and-drop/input) paired with `/usr/local/bin/mutara-tinydroid` (`--no-telemetry`). `design-system/build-tokens.py` upgrades `tokens.json` (`0.5.0`), GTK3/GTK4 `filechooser` CSS, complete `Breeze` `kdeglobals` + high-contrast `#3B82F6` capacity gauges, symbolic Places SVGs + squircle Dolphin app badge, slanted powerline `kitty.conf`, and Kitty-graphics `fastfetch` emblem. `apps/mutara-dolphin-tip` builds `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (`QStorageInfo` mount tooltip hook), `apps/mutara-osd` switches to event-driven X11 icon caching + `nmcli monitor` + composited GPU blur + `logind` sleep-lock shield, and all Rust GTK4 apps (`mutara-app-center`, `mutara-control-center`, `mutara-remote`, `mutara-files`, `mutara-pterodactyl`) receive TDD-verified fixes and `mutara-desktop` OTA + `v0.5.0` ISO script updates.

**Tech Stack:** Python 3 (`design-system`), C11 + GTK3 + Cairo + X11 + `libpulse-simple` (`mutara-tinydroid-view`, `mutara-osd`, `mutara-greeter`), C++17 + Qt5Core/Qt5Widgets (`libmutara-dolphin-places-tip.so`), Rust + GTK 4.6 (`mutara-control-center`, `mutara-tuner`, `mutara-app-center`, `mutara-remote`, `mutara-files`, `mutara-pterodactyl`), Bash/Zsh (`mutara-tinydroid`, `mutara-profile`, `scripts/02..05`, `scripts/apply-live-v050.sh`).

**Spec:** `docs/superpowers/specs/2026-12-30-mutara-v050-tinydroid-and-full-os-audit-design.md`

## Global Constraints

- Author & Copyright: `Mukti <theyogapratama87@gmail.com>` (`Copyright (C) 2026 Mukti`, `GPL-3.0-or-later`); zero legacy author strings and zero excluded third-party companion mentions.
- Zero emojis and zero em-dashes (`U+2014`) anywhere in source code, comments, UI strings, SVGs, CSS, QSS, scripts, commit messages, or documentation.
- `tinydroid` proprietary/noncommercial binary MUST NOT be bundled inside the public `mutara-os` ISO or public `.deb` packages; `mutara-tinydroid install` extracts a user-present local `.tar.xz` or downloads the official release on user request and ALWAYS passes `--no-telemetry`.
- `Waydroid` MUST remain available as an independent card with separate Install / Launch / Stop / Uninstall actions.
- Default boot keeps `0 MB` resident overhead for `picom`, `tinydroid`, `waydroid`, `wineserver`, and `bluetoothd`, and `mutara-profile apply ram-saver` terminates `picom`, `tinydroid`, `mutara-tinydroid-view`, `waydroid`, `wineserver`, and `bluetoothd`.
- Canonical APT repository URL is `https://apt.mutaras.my.id` (with backward-compatible recognition of `muktiaji13.github.io_mutara-apt-repo` in APT list parsers).
- Public ISO ceiling remains `< 2,136,997,888` bytes (`< 2.00 GiB`), and all build/temp paths stay on `/mnt/hdd/home/mukti/.cache/mutara-build/` with `CARGO_BUILD_JOBS=1`.

## Review Focus

1. Malformed or truncated TinyDroid WebSocket binary frames (`len < 12`, out-of-bounds `(x + w > W)` or `(y + n > H)`, or RLE run count exceeding remaining slice): `td_decode_rle_frame()` must reject out-of-bounds runs cleanly without buffer overread/overwrite.
2. Clicking `"Install .deb"` in `Mutara App Center` when `xdg-desktop-portal` returns a user-FUSE `/run/user/<uid>/doc/.../pkg.deb` path or when launched via CLI with a relative `./pkg.deb` or symlink path: dialog must stay open until user responds, stage FUSE files to a root-readable `0644` regular file before `pkexec`, and resolve relative/symlink CLI paths cleanly.
3. Hovering a non-mountpoint string vs a real mountpoint (`/`, `/mnt/hdd`, `/media/usb`) in Dolphin: `mutara_format_mount_tooltip()` must enrich only exact mountpoint roots (`storage.rootPath() == cleanPath`) and leave ordinary tooltips untouched.
4. `PackId::DevFlutter` vs `PackId::DevCppGtk` detection on a host that has `clang`, `cmake`, and `ninja` installed without `flutter` or `dart`: `DevCppGtk` reports `Installed` (only if `pkg-config`, `gtk.h`, and `lzma.h` also exist), while `DevFlutter` reports `Not Installed` (`Available`) until `flutter` and `dart` executables exist.
5. `mutara-remote` `stop_host_service()` when `host.pid` points to a recycled PID belonging to an unrelated process: must verify `/proc/<pid>/comm` or `/proc/<pid>/exe` matches `mutara-remote-host` before sending `SIGTERM`/`SIGKILL`.

---

### Task 1: Native TinyDroid X11 Window Viewer (`apps/mutara-tinydroid-view`) & Wrapper (`mutara-tinydroid`)

**Files:**
- Create: `apps/mutara-tinydroid-view/Makefile`
- Create: `apps/mutara-tinydroid-view/src/protocol.h`
- Create: `apps/mutara-tinydroid-view/src/protocol.c`
- Create: `apps/mutara-tinydroid-view/src/ws_client.h`
- Create: `apps/mutara-tinydroid-view/src/ws_client.c`
- Create: `apps/mutara-tinydroid-view/src/main.c`
- Create: `apps/mutara-tinydroid-view/tests/test_protocol.c`
- Create: `rootfs-overlay/usr/local/bin/mutara-tinydroid`
- Create: `rootfs-overlay/usr/share/applications/mutara-apk-launcher.desktop`
- Modify: `rootfs-overlay/usr/local/bin/mutara-profile`
- Test: `tests/test_mutara_tinydroid.sh`

**Interfaces:**
- Produces:
  - `int td_decode_rle_frame(const uint8_t *buf, size_t len, td_framebuffer_t *fb, td_rect_t *dirty_out)` (returns `0` on valid dirty-rect frame, `1` on audio PCM16 packet `u16[0] == 0`, `< 0` on truncated/out-of-bounds input).
  - `int td_map_gdk_key_to_android(uint32_t keyval)` (maps GDK keysyms to Android `KEYCODE_*`).
  - `/usr/bin/mutara-tinydroid-view --port <PORT> [--title <NAME>] [--child-pid <PID>]`
  - `/usr/local/bin/mutara-tinydroid [status | install | uninstall | launch | run-apk <path.apk> | stop]`

- [ ] **Step 1: Write failing C protocol unit tests (`apps/mutara-tinydroid-view/tests/test_protocol.c`) and wrapper test (`tests/test_mutara_tinydroid.sh`)**
  Test valid literal + solid RLE runs, audio packet detection, out-of-bounds `(x+w > W)` / truncated RLE rejection (Review Focus #1), `--no-telemetry` enforcement, loopback port binding, local archive install from `/home/mukti/Projects/TinyDroid/tinydroid-v0.11.5-linux-x86_64.tar.xz` fallback, and `ram-saver` termination.
- [ ] **Step 2: Run tests to verify RED failure**
  Run: `make -C apps/mutara-tinydroid-view test && bash tests/test_mutara_tinydroid.sh`
  Expected: FAIL (missing `apps/mutara-tinydroid-view/Makefile` and `mutara-tinydroid`).
- [ ] **Step 3: Implement `protocol.c`, RFC6455 localhost `ws_client.c`, GTK3+Cairo+PulseAudio `main.c`, `mutara-tinydroid`, `mutara-apk-launcher.desktop`, and `mutara-profile` integration**
- [ ] **Step 4: Run tests to verify GREEN**
  Run: `make -C apps/mutara-tinydroid-view test release && bash tests/test_mutara_tinydroid.sh`
  Expected: `ALL TINYDROID PROTOCOL TESTS PASSED.` and `ALL MUTARA-TINYDROID WRAPPER TESTS PASSED.`
- [ ] **Step 5: Commit Task 1**

---

### Task 2: Design System v0.5.0 - GTK3/GTK4 `filechooser` CSS, `Breeze` `kdeglobals` Capacity Contrast, Symbolic Places Icons, `kitty.conf` & Graphical `fastfetch` / `.zshrc`

**Files:**
- Modify: `design-system/tokens.json`
- Modify: `design-system/svg_catalog.py`
- Modify: `design-system/build-tokens.py`
- Modify: `rootfs-overlay/etc/skel/.config/kdeglobals`
- Modify: `rootfs-overlay/etc/xdg/kdeglobals`
- Modify: `rootfs-overlay/etc/skel/.config/dolphinrc`
- Modify: `rootfs-overlay/etc/skel/.config/qt5ct/qt5ct.conf`
- Modify: `rootfs-overlay/etc/skel/.zshrc`
- Modify: `rootfs-overlay/etc/skel/.config/fastfetch/config.jsonc`
- Create: `rootfs-overlay/usr/share/xdg-desktop-portal/xfce-portals.conf`
- Modify: `rootfs-overlay/usr/lib/os-release`
- Modify: `rootfs-overlay/etc/apt/sources.list.d/mutara.list`
- Test: `tests/test_design_system.py`

**Interfaces:**
- Produces:
  - Fixed GTK3 & GTK4 `filechooser` rules (no `treeview.view:hover`, `@bg_primary` file view vs `@bg_surface` sidebar, borderless `@accent_primary` row selection, compact `22x22` `placessidebar button.sidebar-button`, `.solid-csd` border).
  - `kdeglobals` & `Mutara-Slate-Dark.conf` with `widgetStyle=Breeze`, `Window=#151E30`, `Base=#0B0F19`, `Highlight=#3B82F6`, `dolphinrc` (`ShowToolTips=true`, `Plugins=imagethumbnail,jpegthumbnail,svgthumbnail,directorythumbnail,ffmpegthumbs,windowsexethumbnail`).
  - Complete `16px` symbolic Places & Devices SVGs in `Mutara-Icons/scalable/{places,devices}` + squircle `org.kde.dolphin.svg` badge + `usr/share/mutara/branding/mutara-fastfetch.png`.
  - Upgraded `kitty.conf` (slanted powerline top tab bar, `placement_strategy center`, `cursor_beam_thickness 1.8`, `url_style curly`, optional `cursor_trail 1` file included only when `kitty >= 0.37`) and `.zshrc` (`Home`/`End`/`Ctrl+Backspace`, `menu select`, Git + exit status truecolor prompt, optional `zsh-autosuggestions` & `zsh-syntax-highlighting` sourcing).

- [ ] **Step 1: Add failing assertions in `tests/test_design_system.py` and `tests/test_v030_overlay_scripts.sh`**
- [ ] **Step 2: Run tests to verify RED failure**
  Run: `python3 -m unittest tests/test_design_system.py`
  Expected: FAIL on new `filechooser`, symbolic Places SVGs, `Breeze`, `kitty` powerline tab bar, and `0.5.0` assertions.
- [ ] **Step 3: Implement design system, portal config, Dolphin/Breeze configs, `kitty.conf`, `.zshrc`, `mutara.list` (`https://apt.mutaras.my.id`), and `os-release` (`0.5.0`)**
- [ ] **Step 4: Run tests to verify GREEN**
  Run: `python3 -m unittest tests/test_design_system.py && bash tests/test_v030_overlay_scripts.sh`
  Expected: `OK` and `ALL v0.3.0 OVERLAY & SCRIPT TESTS PASSED.`
- [ ] **Step 5: Commit Task 2**

---

### Task 3: KDE Dolphin Mount Capacity Tooltip Hook (`apps/mutara-dolphin-tip`)

**Files:**
- Create: `apps/mutara-dolphin-tip/Makefile`
- Create: `apps/mutara-dolphin-tip/src/places_tip.h`
- Create: `apps/mutara-dolphin-tip/src/places_tip.cpp`
- Create: `apps/mutara-dolphin-tip/tests/test_places_tip.cpp`
- Modify: `rootfs-overlay/usr/local/bin/dolphin`

**Interfaces:**
- Produces:
  - `QString mutara_format_mount_tooltip(const QString &raw_text)` (returns enriched `"<label> (<mount>)\n<free> GiB free of <total> GiB (<pct>% used)"` when `raw_text` is an active mountpoint root, or `raw_text` unchanged otherwise - Review Focus #3).
  - `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (installs global `QApplication` `QEvent::ToolTip` / `QToolTip` hook inside `/usr/local/bin/dolphin`).

- [ ] **Step 1: Write failing Qt5 unit test `apps/mutara-dolphin-tip/tests/test_places_tip.cpp`**
- [ ] **Step 2: Run `make -C apps/mutara-dolphin-tip test` to verify RED failure**
- [ ] **Step 3: Implement `places_tip.cpp` and preloading in `rootfs-overlay/usr/local/bin/dolphin`**
- [ ] **Step 4: Run `make -C apps/mutara-dolphin-tip test release` to verify GREEN**
- [ ] **Step 5: Commit Task 3**

---

### Task 4: `Mutara App Center` Bug & UX Fixes (`AC-01` .. `AC-08`)

**Files:**
- Modify: `apps/mutara-app-center/Cargo.toml`
- Modify: `apps/mutara-app-center/catalog/apps.json`
- Modify: `apps/mutara-app-center/src/app.rs`
- Modify: `apps/mutara-app-center/src/security/validation.rs`
- Modify: `apps/mutara-app-center/src/package/apt.rs`
- Modify: `apps/mutara-app-center/src/package/mutara.rs`
- Modify: `apps/mutara-app-center/src/bin/mutara-appcenter-helper.rs`
- Modify: `apps/mutara-app-center/src/ui/mod.rs`
- Modify: `apps/mutara-app-center/src/ui/widgets.rs`
- Modify: `apps/mutara-app-center/src/ui/queue.rs`
- Modify: `apps/mutara-app-center/src/ui/installed.rs`
- Modify: `apps/mutara-app-center/src/ui/settings.rs`
- Modify: `apps/mutara-app-center/src/catalog/loader.rs`

**Interfaces:**
- Produces: `Mutara App Center v0.5.0` retaining `deb_chooser_hold: RefCell<Option<gtk4::FileChooserNative>>`, user-FUSE `.deb` staging + relative/symlink CLI path resolution (Review Focus #2), `https://apt.mutaras.my.id` canonical URL + `apt.rs` recognition, atomic `~/.local/share/<pkg>/VERSION` write, zero duplicate `APT`+`Mutara` rows, fixed `org.mutara.AppCenter` catalog icon, scrollable `1366x768` confirm modal, `connect_fullscreened_notify`, and incremental `GtkTextView` queue log.

- [ ] **Step 1: Add failing Rust unit & GTK tests for `FileChooserNative` retention, relative/FUSE `.deb` staging, `apt.mutaras.my.id` label detection, `VERSION` persistence, and `APT` vs `Mutara` deduplication**
- [ ] **Step 2: Run `cargo test` in `apps/mutara-app-center` to verify RED failure**
- [ ] **Step 3: Implement `AC-01` .. `AC-08` fixes in `apps/mutara-app-center`**
- [ ] **Step 4: Run `cargo fmt --check`, `cargo clippy -- -D warnings`, and `cargo test` in `apps/mutara-app-center` to verify GREEN**
- [ ] **Step 5: Commit Task 4**

---

### Task 5: `Mutara Control Center` & `Mutara System Tuner` v0.5.0 - Dual Android (`TinyDroid` + `Waydroid`), Split `DevFlutter` + `DevCppGtk`, `UninstallPack`, & `1366x768` Responsiveness (`CC-01` .. `CC-07`)

**Files:**
- Modify: `apps/mutara-control-center/Cargo.toml`
- Modify: `apps/mutara-control-center/crates/mutara-tuner/Cargo.toml`
- Modify: `apps/mutara-control-center/crates/mutara-tuner/src/sysadmin.rs`
- Modify: `apps/mutara-control-center/crates/mutara-tuner/tests/sysadmin_tests.rs`
- Modify: `apps/mutara-control-center/src/main.rs`
- Modify: `apps/mutara-control-center/src/system/software_updates.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/software_updates.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/storage_analyzer.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/task_manager.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/startup_manager.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/settings.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/backup_recovery.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/system_tuner.rs`
- Modify: `apps/mutara-control-center/resources/desktop/org.mutara.ControlCenter.desktop`
- Modify: `apps/mutara-control-center/packaging/debian/org.mutara.ControlCenter.desktop`
- Modify: `apps/mutara-control-center/tests/gtk_lifecycle.rs`

**Interfaces:**
- Produces:
  - `PackId::DevCppGtk`, `PackId::DevFlutter` (real `flutter` + `dart` SDK installer & probe - Review Focus #4), `PackId::AndroidTinydroid`, `PackId::AndroidWaydroid`, accurate probes for all packs (`~/.gemini/bin`, `$PATH` executable bit, Node `>= 20` + `npm`, `rustup` + `clippy` + `rustfmt`, `python3-config`, `apt-get update` fallback, `dumpcap` capability), and `SysAdminCommand::UninstallPack(PackId)`.
  - Dual-card `Android (.apk)` UI (`TinyDroid` + `Waydroid` separate Install / Uninstall / Launch / Run `.apk` / Stop buttons), non-blocking background tab state refresh, `"Choose Folder..."` in `Storage Analyzer`, `1366x768`-clean scrollable layouts, and fixed `Icon=org.mutara.ControlCenter`.

- [ ] **Step 1: Write failing tests in `crates/mutara-tuner/tests/sysadmin_tests.rs` and `tests/gtk_lifecycle.rs`**
- [ ] **Step 2: Run `cargo test -p mutara-tuner` to verify RED failure**
- [ ] **Step 3: Implement `CC-01` .. `CC-07` and Dual Android UI in `apps/mutara-control-center`**
- [ ] **Step 4: Run `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets -- -D warnings`, `cargo test -p mutara-tuner`, `cargo test --lib --bins`, and `gtk_lifecycle` under Xvfb to verify GREEN**
- [ ] **Step 5: Commit Task 5**

---

### Task 6: `mutara-osd` & `mutara-greeter` Optimization & Hardening (`OS-01` .. `OS-04`)

**Files:**
- Modify: `apps/mutara-osd/Makefile`
- Modify: `apps/mutara-osd/src/main.c`
- Modify: `apps/mutara-osd/src/dock.c`
- Modify: `apps/mutara-osd/src/wifi_popup.c`
- Modify: `apps/mutara-osd/src/config_ui.c`
- Modify: `apps/mutara-osd/src/launchpad.c`
- Modify: `apps/mutara-osd/src/switcher.c`
- Modify: `apps/mutara-osd/src/workspace_overview.c`
- Modify: `apps/mutara-osd/tests/test_osd_core.c`
- Modify: `apps/mutara-osd/tests/test_osd_x11_e2e.sh`
- Modify: `apps/mutara-greeter/Makefile`
- Modify: `apps/mutara-greeter/src/main.c`

**Interfaces:**
- Produces: Event-driven `_NET_WM_ICON` Dock cache (0 X11 icon queries on 220ms pointer hover ticks), `nmcli monitor` event stream (0 idle 10s `nmcli` forks), composited 32-bit RGBA mode skipping 1-bit `XShape` + CPU `XGetImage` when `picom` GLX is active, Plank-free `macos_dock` readiness + Launchpad wheel paging, `logind` `PrepareForSleep` X11 lock shield, CapsLock indicator in `mutara-greeter`, and portable `${BUILD_DIR}` Makefiles with zero hardcoded `/mnt/hdd/home/mukti` paths.

- [ ] **Step 1: Add failing unit/hygiene tests in `apps/mutara-osd/tests/test_osd_core.c` and `test_osd_x11_e2e.sh`**
- [ ] **Step 2: Run `make -C apps/mutara-osd test` to verify RED failure**
- [ ] **Step 3: Implement `OS-01` .. `OS-04` fixes in `apps/mutara-osd` and `apps/mutara-greeter`**
- [ ] **Step 4: Run `make -C apps/mutara-greeter test release`, `make -C apps/mutara-osd test release`, `strings` path-leak audit, and `bash apps/mutara-osd/tests/test_osd_x11_e2e.sh` to verify GREEN**
- [ ] **Step 5: Commit Task 6**

---

### Task 7: Ecosystem App Fixes (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`)

**Files:**
- Modify: `apps/mutara-remote/apps/host-service/src/service_ctl.rs`
- Modify: `apps/mutara-remote/packaging/systemd/mutara-remote-host.service`
- Modify: `apps/mutara-remote/apps/desktop-client/src/ui/mod.rs`
- Modify: `apps/mutara-remote/apps/desktop-client/src/ui/transfer_view.rs`
- Modify: `apps/mutara-remote/apps/desktop-client/src/ui/host_view.rs`
- Modify: `apps/mutara-files/src/main.rs`
- Modify: `apps/mutara-files/crates/files-ui/src/dialogs.rs`
- Modify: `apps/mutara-files/crates/files-ui/src/window.rs`
- Modify: `apps/mutara-files/crates/files-core/src/desktop.rs`
- Modify: `apps/mutara-pterodactyl/src/ui.rs`
- Modify: `apps/mutara-pterodactyl/src/services.rs`
- Modify: `apps/mutara-pterodactyl/src/logs.rs`
- Modify: `apps/mutara-pterodactyl/system/mutara-ptero-helper`
- Modify: `apps/mutara-pterodactyl/system/pteroq.service`
- Modify: `apps/mutara-pterodactyl/system/wings.service`

**Interfaces:**
- Produces: Verified `/proc/<pid>/comm` check before `SIGTERM`/`SIGKILL` (Review Focus #5), `FileChooserNative` Browse/Save buttons + streaming chunk file I/O + separated incoming/outgoing device lists in `mutara-remote`; `HANDLES_COMMAND_LINE` folder routing + off-thread indexing + fixed theme dropdown & `1366x768` geometry in `mutara-files`; embedded `@define-color` CSS fallback + dynamic login readout + exit-127 vs 126 split + bounded `SeekFrom::End` log tailing + valid `[Unit]` `StartLimitIntervalSec` in `mutara-pterodactyl`.

- [ ] **Step 1: Add failing unit tests in each crate (`service_ctl`, `logs`, CLI arg/theme mapping)**
- [ ] **Step 2: Run targeted `cargo test` in each app to verify RED failure**
- [ ] **Step 3: Implement fixes across `mutara-remote`, `mutara-files`, and `mutara-pterodactyl`**
- [ ] **Step 4: Run `cargo test` and `cargo clippy -- -D warnings` across all 3 apps to verify GREEN**
- [ ] **Step 5: Commit Task 7**

---

### Task 8: Base OS `v0.5.0` Scripts (`02..05`), `mutara-desktop` `.deb` Packaging, Live Upgrade Script (`scripts/apply-live-v050.sh`) & Full Verification

**Files:**
- Modify: `scripts/02-debloat-and-base.sh`
- Modify: `scripts/03-build-apps-in-chroot.sh`
- Modify: `scripts/04-apply-design-system.sh`
- Modify: `scripts/05-pack-iso.sh`
- Create: `scripts/build-mutara-desktop-deb.sh`
- Create: `scripts/apply-live-v050.sh`
- Modify: `README.md`
- Modify: `CHANGELOG.md`
- Modify: `tests/test_repo_governance.py`
- Modify: `tests/test_v030_overlay_scripts.sh`

**Interfaces:**
- Produces:
  - `mutara-desktop_0.5.0_amd64.deb` + updated app `.deb` packages ready for `https://apt.mutaras.my.id`.
  - `scripts/apply-live-v050.sh` (one-shot idempotent upgrade script for the running laptop: purges `xdg-desktop-portal-gnome` & `thunar`, installs `kde-style-breeze`, `xdg-desktop-portal-gtk`, `libnotify-bin`, `zsh-autosuggestions`, `zsh-syntax-highlighting`, `ffmpegthumbs`, installs TinyDroid from `/home/mukti/Projects/TinyDroid/tinydroid-v0.11.5-linux-x86_64.tar.xz` + `mutara-tinydroid-view` + `libmutara-dolphin-places-tip.so` + `v0.5.0` apps/themes, cleans stale `~/.local/bin` duplicates, and syncs live `:0`).
  - Updated `v0.5.0` chroot/ISO build pipeline (`mutara-os-0.5.0-amd64.iso` `< 2.00 GiB`).

- [ ] **Step 1: Add failing assertions in `tests/test_v030_overlay_scripts.sh` and `tests/test_repo_governance.py` for `xdg-desktop-portal-gnome` & `thunar` purge, `kde-style-breeze`, `mutara-tinydroid-view`, `libmutara-dolphin-places-tip.so`, and `[0.5.0]` changelog/README**
- [ ] **Step 2: Run `python3 -m unittest tests/test_repo_governance.py && bash tests/test_v030_overlay_scripts.sh` to verify RED failure**
- [ ] **Step 3: Implement script updates, `scripts/build-mutara-desktop-deb.sh`, `scripts/apply-live-v050.sh`, `README.md`, and `CHANGELOG.md`**
- [ ] **Step 4: Run full repository verification suites and build `.deb` packages on `/mnt/hdd/home/mukti/.cache/mutara-build/`**
- [ ] **Step 5: Commit Task 8 & run whole-branch fresh review**
