# MutaraOS v0.4.0 Full Frosted Glass, Rounded Borders, Downloadable macOS Dock Pack, Kitty Terminal, XInput 2.4 Gestures & Sub-2 GiB ISO Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Deliver system-wide `picom` frosted glass with `12px` rounded window borders, an on-demand downloadable `macos-glass` dock + native `Mutara Launchpad` layout pack, `kitty` as the sole primary terminal, unprivileged XInput 2.4 3-finger touchpad workspace gestures, and a `< 2.00 GiB` public ISO ready for GitHub Releases.

**Architecture:** `design-system/build-tokens.py` compiles `Mutara-Glass` XFWM4 window borders, high-translucency GTK3/GTK4 glass overlays, `picom` GLX/XRender configs, `kitty.conf`, `Plank` `Mutara-MacGlass`/`Mutara-MacSolid` themes, and `mutara-launchpad.svg` from `tokens.json`. `apps/mutara-osd` adds unprivileged XInput `2.4` `XIGrabSwipeGestureBegin` touchpad swipe handling and a zero-extra-daemon C11/GTK3/Cairo `Mutara Launchpad` `6 x 4` paginated app grid routed by `desktop_layout=mutara_top|macos_dock`. `Mutara Control Center` + Polkit `mutara-sysadmin-helper install-theme macos-glass` gate the `plank` download before switching layouts, `mutara-profile sync-ui` orchestrates `picom`/`xfwm4`/`kitty`/`xfce4-panel`/`plank` live, and `scripts/02`,`03`,`05` purge `~530 MB` of orphaned bloat packages to keep `mutara-os-0.4.0-amd64.iso` strictly under `2,136,997,888` bytes.

**Tech Stack:** Python 3 (`design-system`), C11 + GTK3 + Cairo + X11/XInput2 `2.4` + GIO (`mutara-osd`), Rust + GTK4 (`mutara-control-center`, `mutara-tuner`, `mutara-app-center`), Bash (`mutara-profile`, chroot/ISO build & verification scripts), `picom`, `kitty`, `plank`, XFCE4 (`xfwm4`, `xfce4-panel`).

**Spec:** `docs/superpowers/specs/2026-12-23-mutara-full-glass-macos-kitty-design.md`

## Global Constraints

- Author & Copyright: `Mukti <theyogapratama87@gmail.com>` (`Copyright (C) 2026 Mukti`, `GPL-3.0-or-later`); zero legacy `Mukutist` strings and zero excluded third-party AI companion mentions anywhere.
- Zero emojis anywhere in source code, comments, UI labels, SVGs, CSS, QSS, scripts, commit messages, or documentation.
- Default mode remains `Solid Slate` (`visual_style=solid`, `switcher_mode=compact`, `touchpad_gestures=true`, `desktop_layout=mutara_top`) with `0 MB` `picom` and `0 MB` `plank` resident RAM.
- `xfwm4` internal compositor (`use_compositing`) MUST be forced `false` whenever `picom` is active so two compositors never contend for `_NET_WM_CM_S0`.
- `RAM Saver` (`active-profile = ram-saver`) MUST terminate `picom` (`0 MB`), force `kitty` opacity `1.0`, restore `Mutara-Dark` solid CSS/QSS/XFWM4, and switch `plank` (if active) to `Mutara-MacSolid` without `zoom-enabled`, while preserving user preferences in `~/.config/mutara/desktop-ui.conf`.
- `plank` MUST NOT be pre-installed in the base ISO; it is installed on demand via `mutara-sysadmin-helper install-theme macos-glass` (`mutara-profile install theme-macos-glass`), and `/etc/xdg/autostart/plank.desktop` MUST be masked (`Hidden=true`) so only `mutara-profile sync-ui` manages `plank`.
- `kitty` replaces `xfce4-terminal` everywhere as the sole pre-installed terminal emulator.
- Public ISO ceiling: `mutara-os-0.4.0-amd64.iso` MUST verify `< 2,136,997,888` bytes (`2,038 MiB` < `2,147,483,648` GitHub Releases hard limit).
- Storage & thermal safety: all build artifacts and temporary directories stay on HDD `/mnt/hdd/home/mukti/.cache/mutara-build/` (`CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1`); never run `sudo`, `git push`, or `gh release` autonomously.

## Review Focus

1. `desktop_layout=macos_dock` configured in `desktop-ui.conf` when `plank` is not installed: `mutara_desktop_ui_resolve_effective_with_plank(..., false)` and `mutara-profile sync-ui` must resolve `effective_layout = mutara_top` so the user keeps the full 32px top bar (with Tasklist) and Whisker Menu instead of ending up without a dock or window list.
2. Live toggling `touchpad_gestures=false` -> `true` on XInput 2.4 and handling `XIGestureSwipeEventCancelled`: `mutara-osd` must ungrab/re-grab `XIGrabSwipeGestureBegin` immediately on config reload without restarting the daemon, and cancelled swipe events must reset the swipe state without triggering a workspace switch.
3. Switching to `ram-saver` while `visual_style=glass` and `desktop_layout=macos_dock` are active: `sync-ui` must stop `picom`, force `Mutara-Dark` + `kitty` opacity `1.0` + `Mutara-MacSolid` (`zoom-enabled=false`), and preserve `visual_style=glass` and `desktop_layout=macos_dock` on disk so returning to `daily` restores glass automatically.
4. `Mutara Launchpad` `.desktop` ingestion with `NoDisplay=true`/`Hidden=true` entries (including `mutara-launchpad.desktop` itself), duplicate desktop IDs in user vs system application dirs, and `Exec=` field codes (`%U`, `%f`, `%i`, `%c`, `%k`): Launchpad must hide `NoDisplay`/`Hidden` entries, deduplicate by desktop ID, and strip field codes cleanly when building launch `argv`.
5. `mutara-profile sync-ui` running against a pre-existing corrupted `/panels/panel-1/background-rgba` xfconf property or a software X11 display lacking GLX: `sync-ui` must reset (`-r`) `/panels/panel-1/background-rgba` before writing the 4-double array and select `picom-glass-xrender.conf` when GLX is unavailable without exiting non-zero.

---

### Task 1: Design System Compiler - `Mutara-Glass` XFWM4, `picom` Configs, `kitty.conf`, `Plank` Themes & Full-Glass CSS

**Files:**
- Modify: `design-system/svg_catalog.py`
- Modify: `design-system/build-tokens.py`
- Test: `tests/test_design_system.py`

**Interfaces:**
- Consumes: `design-system/tokens.json` (`meta.version = "0.4.0"`, Slate palette & typography tokens).
- Produces:
  - `usr/share/themes/Mutara-Glass/{index.theme,gtk-3.0/gtk.css,gtk-4.0/gtk.css,xfwm4/themerc,xfwm4/*.xpm,xfwm4/*.png}` (`2px` `#334155`/`#1E293B` glass borders + 32-bit RGBA smoked glass titlebar assets)
  - `usr/share/mutara/design-system/mutara-glass-gtk3.css` (`rgba(11, 15, 25, 0.58)` `.xfce4-panel`, `rgba(11, 15, 25, 0.66)` `#whiskermenu-window` + `rgba(24, 34, 53, 0.50)` panes/search entry, `rgba(17, 24, 39, 0.72)` menus/popovers/`#XfceNotifyWindow`)
  - `usr/share/mutara/design-system/mutara-glass-gtk4.css` (`rgba(17, 24, 39, 0.64)` `.mutara-sidebar`, `rgba(11, 15, 25, 0.64)` `.mc-sidebar`, `rgba(17, 24, 39, 0.68)` `.mc-topbar`, `rgba(11, 15, 25, 0.78)` `.mutara-canvas`, `rgba(17, 24, 39, 0.78)` `.mc-workspace`, `rgba(17, 24, 39, 0.72)` `.surface-card`, `rgba(24, 34, 53, 0.72)` `.mc-card`)
  - `etc/xdg/mutara/picom-glass-glx.conf` (`backend = "glx"; corner-radius = 12; round-borders = 1; frame-opacity = 0.74; blur: { method = "dual_kawase"; strength = 6; background = true; };`) and `etc/xdg/mutara/picom-glass-xrender.conf` (`backend = "xrender"; corner-radius = 12; frame-opacity = 0.82;`)
  - `etc/skel/.config/kitty/kitty.conf` and `etc/skel/.config/kitty/mutara-glass-active.conf` (`dynamic_background_opacity yes`, `include mutara-glass-active.conf`, default `background_opacity 1.0`)
  - `usr/share/plank/themes/Mutara-MacGlass/dock.theme` and `usr/share/plank/themes/Mutara-MacSolid/dock.theme`
  - `usr/share/icons/Mutara-Icons/scalable/apps/mutara-launchpad.svg`

- [ ] **Step 1: Add failing assertions in `tests/test_design_system.py` for `Mutara-Glass`, `picom`, `kitty`, `Plank`, `mutara-launchpad.svg`, and upgraded GTK3/GTK4 glass alpha tokens**

Extend `expected_files` and content assertions in `tests/test_design_system.py`:
```python
                "usr/share/themes/Mutara-Glass/index.theme",
                "usr/share/themes/Mutara-Glass/xfwm4/themerc",
                "usr/share/themes/Mutara-Glass/xfwm4/title-1-active.xpm",
                "usr/share/themes/Mutara-Glass/xfwm4/title-1-active.png",
                "usr/share/themes/Mutara-Glass/xfwm4/left-active.png",
                "usr/share/icons/Mutara-Icons/scalable/apps/mutara-launchpad.svg",
                "usr/share/plank/themes/Mutara-MacGlass/dock.theme",
                "usr/share/plank/themes/Mutara-MacSolid/dock.theme",
                "etc/xdg/mutara/picom-glass-glx.conf",
                "etc/xdg/mutara/picom-glass-xrender.conf",
                "etc/skel/.config/kitty/kitty.conf",
                "etc/skel/.config/kitty/mutara-glass-active.conf",
```
Assert:
- `picom-glass-glx.conf` contains `'backend = "glx";'`, `'corner-radius = 12;'`, `'round-borders = 1;'`, `'frame-opacity = 0.74;'`, `'method = "dual_kawase";'`, `"window_type = 'dock'"`, `"class_g = 'Plank'"`, and `"class_g = 'Mutara-osd'"`.
- `picom-glass-xrender.conf` contains `'backend = "xrender";'` and `'corner-radius = 12;'`.
- `kitty.conf` contains `'font_family JetBrains Mono'`, `'background #0B0F19'`, `'foreground #F1F5F9'`, `'dynamic_background_opacity yes'`, and `'include mutara-glass-active.conf'`; `mutara-glass-active.conf` ends with `'background_opacity 1.0'`.
- `Mutara-MacGlass/dock.theme` contains `'Roundness=14'` and `'FillRgba=17;;24;;39;;168'`; `Mutara-MacSolid/dock.theme` contains `'FillRgba=17;;24;;39;;245'`.
- `mutara-glass-gtk3.css` contains `'rgba(11, 15, 25, 0.58)'`, `'rgba(11, 15, 25, 0.66)'`, `'#whiskermenu-window entry'`, and `'rgba(17, 24, 39, 0.72)'`.
- `mutara-glass-gtk4.css` contains `'rgba(17, 24, 39, 0.64)'`, `'rgba(11, 15, 25, 0.78)'`, and `'rgba(17, 24, 39, 0.72)'` (updating the previous `0.94` assertions).
- Zero-emoji scan also checks `.conf` files.

- [ ] **Step 2: Run `tests/test_design_system.py` and verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest -v tests/test_design_system.py`
Expected: FAIL with `Missing compiled artifact: usr/share/themes/Mutara-Glass/index.theme`.

- [ ] **Step 3: Implement `mutara-launchpad.svg` in `design-system/svg_catalog.py` and compile `Mutara-Glass`, `picom`, `kitty`, `Plank`, and upgraded Glass CSS in `design-system/build-tokens.py`**

1. In `design-system/svg_catalog.py`, add `mutara-launchpad.svg` to `materialize_source_svgs()` (`48x48` Slate rounded squircle `#111827` with `#2563EB` -> `#06B6D4` `3x3` app-grid capsules, zero emojis).
2. In `design-system/build-tokens.py`:
   - Copy `ICONS_SRC / "mutara-launchpad.svg"` to `icons_dir / "scalable/apps/mutara-launchpad.svg"`.
   - Update `build_glass_gtk3_css(t)` and `build_glass_gtk4_css(t)` (plus `build_qt5_qss(t, glass=True)` `QMainWindow`/`QToolBar`/`PlacesPanel` alpha `0.76`–`0.82`) to the spec's Section 4.1 translucency values so `picom` `dual_kawase` blur is clearly visible through Top Panel, Whisker Menu, Control Center, App Center, Dolphin, context menus, and notifications.
   - Add pure-Python RGBA PNG writer (`zlib` + `struct`, zero external image lib dependency) + `compile_xfwm4_glass(xfwm_dir: Path, t: dict)` generating `Mutara-Glass` (`index.theme`, `gtk-3.0/gtk.css`, `gtk-4.0/gtk.css`, `xfwm4/themerc`, `.xpm` masks, and 32-bit RGBA `.png` smoked-glass titlebar `rgba(17, 24, 39, 184)` active / `rgba(11, 15, 25, 168)` inactive + `2px` `#334155` active / `#1E293B` inactive glass borders & circular window buttons).
   - Add `compile_picom_configs(xdg_mutara_dir: Path)` writing `picom-glass-glx.conf` and `picom-glass-xrender.conf` with exact exclusions:
     - `rounded-corners-exclude = [ "window_type = 'dock'", "window_type = 'desktop'", "class_g = 'Plank'", "class_g = 'Mutara-osd'", "_NET_WM_STATE@:32a *= '_NET_WM_STATE_FULLSCREEN'" ];`
     - `blur-background-exclude = [ "window_type = 'desktop'", "class_g = 'Plank'", "class_g = 'Xfce4-screenshooter'", "class_g = 'Mutara-osd'" ];`
   - Add `compile_kitty_config(kitty_dir: Path, t: dict)` writing `kitty.conf` (`font_family JetBrains Mono`, `font_size 10.5`, `window_padding_width 10`, `confirm_os_window_close 0`, `enable_audio_bell no`, `dynamic_background_opacity yes`, `background_opacity 1.0`, `color0`..`color15` from `terminal_ansi`, `include mutara-glass-active.conf`) and `mutara-glass-active.conf` (`background_opacity 1.0`).
   - Add `compile_plank_themes(plank_themes_dir: Path)` writing `Mutara-MacGlass/dock.theme` and `Mutara-MacSolid/dock.theme`.

- [ ] **Step 4: Run `tests/test_design_system.py` and verify GREEN**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest -v tests/test_design_system.py`
Expected: PASS (`OK`, including Xvfb `GTK3_CSS_OK` and `GTK4_CSS_OK` on base and glass overlays).

- [ ] **Step 5: Commit Task 1**

```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS
git add design-system/svg_catalog.py design-system/build-tokens.py tests/test_design_system.py
git commit -m "feat(design-system): compile Mutara-Glass xfwm4, picom, kitty, Plank themes, and full-glass CSS"
```

---

### Task 2: `mutara-osd` - `desktop_layout` Schema, Unprivileged XInput 2.4 Touchpad Swipes & Native `Mutara Launchpad`

**Files:**
- Modify: `apps/mutara-osd/src/config_ui.h`
- Modify: `apps/mutara-osd/src/config_ui.c`
- Create: `apps/mutara-osd/src/launchpad_core.h`
- Create: `apps/mutara-osd/src/launchpad_core.c`
- Create: `apps/mutara-osd/src/launchpad.h`
- Create: `apps/mutara-osd/src/launchpad.c`
- Modify: `apps/mutara-osd/src/main.c`
- Modify: `apps/mutara-osd/Makefile`
- Modify: `apps/mutara-osd/tests/test_osd_core.c`
- Create: `apps/mutara-osd/tests/test_launchpad_core.c`
- Modify: `apps/mutara-osd/tests/test_osd_x11_e2e.sh`

**Interfaces:**
- Consumes: `MutaraVisualStyle` (`MUTARA_STYLE_SOLID`, `MUTARA_STYLE_GLASS`), `mutara_capture_frosted_backdrop`, `mutara_paint_surface_card`, `mutara_apply_rounded_window_shape`, `MutaraSwipeTracker` (`mutara_swipe_begin`/`mutara_swipe_update`/`mutara_swipe_end`), XInput `2.4` (`XIGrabSwipeGestureBegin`, `XIUngrabSwipeGestureBegin`, `XIGestureSwipeEvent`).
- Produces:
  - `typedef enum { MUTARA_LAYOUT_MUTARA_TOP = 0, MUTARA_LAYOUT_MACOS_DOCK = 1 } MutaraDesktopLayout;`
  - `MutaraDesktopUiConfig.desktop_layout` (`desktop_layout=mutara_top|macos_dock` in `desktop-ui.conf`, default `MUTARA_LAYOUT_MUTARA_TOP`)
  - `MutaraEffectiveDesktopUi.desktop_layout` + `mutara_desktop_ui_resolve_effective_with_plank(const MutaraDesktopUiConfig *cfg, const char *active_profile, bool plank_installed)` (`mutara_desktop_ui_resolve_effective` delegates by probing `/usr/bin/plank` or `MUTARA_MACOS_PACK_INSTALLED=1|0`)
  - `launchpad_core.{h,c}` pure C helpers:
    - `typedef enum { MUTARA_LP_CAT_ALL = 0, MUTARA_LP_CAT_SYSTEM, MUTARA_LP_CAT_DEV, MUTARA_LP_CAT_INTERNET, MUTARA_LP_CAT_UTILITIES, MUTARA_LP_CAT_MEDIA } MutaraLaunchpadCategory;`
    - `MutaraLaunchpadCategory mutara_launchpad_classify_categories(const char *xdg_categories);`
    - `bool mutara_launchpad_entry_matches(const char *name, const char *generic_name, const char *keywords, MutaraLaunchpadCategory item_cat, MutaraLaunchpadCategory filter_cat, const char *query);`
    - `bool mutara_launchpad_strip_exec_codes(const char *raw_exec, char *out_cmd, size_t cap);`
    - `void mutara_launchpad_paginate(int total_items, int page_size, int requested_page, int *out_page, int *out_total_pages, int *out_start_idx, int *out_count);`
  - `launchpad.{h,c}` GTK3/Cairo frosted-glass `6 x 4` (`24` items/page) application launcher overlay:
    - `MutaraLaunchpad *mutara_launchpad_create(void);`
    - `void mutara_launchpad_destroy(MutaraLaunchpad *lp);`
    - `bool mutara_launchpad_is_open(const MutaraLaunchpad *lp);`
    - `void mutara_launchpad_toggle(MutaraLaunchpad *lp, MutaraVisualStyle style);`
    - `void mutara_launchpad_close(MutaraLaunchpad *lp);`
    - `void mutara_launchpad_set_style(MutaraLaunchpad *lp, MutaraVisualStyle style);`
    - `void mutara_launchpad_populate_preview_mock(MutaraLaunchpad *lp, MutaraVisualStyle style);`
  - CLI & IPC commands in `mutara-osd`:
    - `--launchpad` (`MUTARA_IPC_CMD_LAUNCHPAD = 3L`)
    - `--app-menu` (`MUTARA_IPC_CMD_APP_MENU = 4L`: opens `Mutara Launchpad` when `eff_ui.desktop_layout == MUTARA_LAYOUT_MACOS_DOCK`, else spawns `xfce4-popup-whiskermenu`)
    - `--preview-launchpad <glass|solid> <out.png>`
  - Unprivileged XInput `2.4` swipe grab in `main.c`: `sync_xi_swipe_grab(MutaraOsdApp *app, bool enable)` on `DefaultRootWindow` + `XI_GestureSwipeBegin`/`Update`/`End` (`XIGestureSwipeEventCancelled` safe) routed to `on_gesture_action`, bypassing `/dev/input` `gesture_watcher` whenever XInput `>= 2.4` swipe support is available.

- [ ] **Step 1: Write failing unit tests in `apps/mutara-osd/tests/test_osd_core.c` and `apps/mutara-osd/tests/test_launchpad_core.c`**

1. In `apps/mutara-osd/tests/test_osd_core.c`, add assertions for:
   - `mutara_desktop_ui_default().desktop_layout == MUTARA_LAYOUT_MUTARA_TOP`
   - `mutara_desktop_ui_parse_text` / `mutara_desktop_ui_save_file_atomic` round-tripping `desktop_layout=macos_dock` and `desktop_layout=mutara_top`
   - `mutara_desktop_ui_resolve_effective_with_plank(&cfg, "daily", false)` falling back to `MUTARA_LAYOUT_MUTARA_TOP` when `plank_installed == false`, and resolving `MUTARA_LAYOUT_MACOS_DOCK` when `plank_installed == true` (including under `ram-saver` where `style` becomes `MUTARA_STYLE_SOLID`).
2. Create `apps/mutara-osd/tests/test_launchpad_core.c` testing:
   - Category classification (`System;Settings;` -> `MUTARA_LP_CAT_SYSTEM`, `Development;IDE;` -> `MUTARA_LP_CAT_DEV`, `Network;WebBrowser;` -> `MUTARA_LP_CAT_INTERNET`, `AudioVideo;` -> `MUTARA_LP_CAT_MEDIA`, `Utility;` -> `MUTARA_LP_CAT_UTILITIES`)
   - Case-insensitive query + category filtering across `name`, `generic_name`, and `keywords`
   - `mutara_launchpad_strip_exec_codes` stripping `%U`, `%u`, `%F`, `%f`, `%i`, `%c`, `%k` while preserving `%%` -> `%` and real flags (`kitty --single-instance`, `/usr/bin/firefox %u` -> `/usr/bin/firefox`)
   - `mutara_launchpad_paginate` clamping out-of-range page numbers and handling `0`, `24`, and `25` items cleanly.
3. Register `$(BUILD_DIR)/test_launchpad_core` in `apps/mutara-osd/Makefile`.

- [ ] **Step 2: Run `make -C apps/mutara-osd test` to verify RED failure**

Run: `make -C /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-osd test`
Expected: FAIL with missing `MUTARA_LAYOUT_MUTARA_TOP` / `launchpad_core.h`.

- [ ] **Step 3: Implement `desktop_layout` in `config_ui.{h,c}`, `launchpad_core.{h,c}`, `launchpad.{h,c}`, and XInput 2.4 swipe + Launchpad IPC in `main.c`**

1. Update `config_ui.{h,c}` with `MutaraDesktopLayout`, `desktop_layout` parsing/saving, and `mutara_desktop_ui_resolve_effective_with_plank` (checking `MUTARA_MACOS_PACK_INSTALLED` env override `"1"`/`"0"` first, then `access("/usr/bin/plank", X_OK) == 0`).
2. Implement `launchpad_core.{h,c}` and `launchpad.{h,c}`:
   - Load visible `GAppInfo` entries via `g_app_info_get_all()`, skipping `!g_app_info_should_show(info)` (which automatically excludes `NoDisplay=true` and `Hidden=true`, plus explicit check excluding `mutara-launchpad.desktop`), deduplicated by `g_app_info_get_id()`, sorted alphabetically by display name.
   - Render centered `min(1020, mon.width - 96) x min(620, mon.height - 96)` `20px`-rounded frosted-glass card (`mutara_capture_frosted_backdrop` + `mutara_paint_surface_card`), top search bar (live typed characters update query immediately + Backspace clears + clear `x` hit target), 6 category filter pills (`All`, `System`, `Development`, `Internet`, `Utilities`, `Media`), `6 x 4` hover/selection grid (`48px` `GtkIconTheme` vector icons + crisp Pango labels), bottom pagination dots, arrow/PageUp/PageDown/Tab/Enter/Escape keyboard handling, scroll-wheel page turn, and click-outside dismiss.
   - Add `--preview-launchpad glass $(QA_DIR)/launchpad-glass.png` to `Makefile` `preview-screenshots`.
3. In `src/main.c`:
   - Negotiate `XIQueryVersion(xdpy, &major, &minor)` requesting `2.4` in `start_super_tap_watch`.
   - Implement `sync_xi_swipe_grab(MutaraOsdApp *app, bool enable)` using `XIGrabSwipeGestureBegin` / `XIUngrabSwipeGestureBegin` on `DefaultRootWindow(app->xi_dpy)` with an X11 error trap so headless Xvfb servers without gesture devices never abort.
   - Handle `XI_GestureSwipeBegin`, `XI_GestureSwipeUpdate`, and `XI_GestureSwipeEnd` in `on_xi_io_ready`: if `(gsw->flags & XIGestureSwipeEventCancelled)` reset `app->xi_swipe_tracker`; otherwise feed `gsw->detail` (fingers) and `-gsw->delta_unaccel_x, -gsw->delta_unaccel_y` (or matching natural touchpad swipe direction consistent with `gesture.c`: check `gesture.c` signs so 3-finger right -> next workspace, left -> prev workspace, up -> overview, down -> previous workspace!) into `mutara_swipe_begin`/`mutara_swipe_update`/`mutara_swipe_end` -> `on_gesture_action`.
   - Call `sync_xi_swipe_grab(app, app->eff_ui.touchpad_gestures)` inside `reload_desktop_ui_config`, and only start fallback `mutara_gesture_watcher_start` when `!app->xi_swipe_supported`.
   - Route solo `Super` key tap and `--app-menu` (`MUTARA_IPC_CMD_APP_MENU`) through `trigger_primary_app_menu(app)`: toggles `app->launchpad` when `app->eff_ui.desktop_layout == MUTARA_LAYOUT_MACOS_DOCK`, otherwise closes Launchpad if open and spawns `xfce4-popup-whiskermenu`.
   - Add `--launchpad` (`MUTARA_IPC_CMD_LAUNCHPAD`) and `--preview-launchpad <glass|solid> <out.png>`.
4. Extend `apps/mutara-osd/tests/test_osd_x11_e2e.sh` to test `--launchpad` and `--app-menu` routing under `desktop_layout=mutara_top` vs `desktop_layout=macos_dock` (`MUTARA_MACOS_PACK_INSTALLED=1` vs `0`).

- [ ] **Step 4: Run `make -C apps/mutara-osd test release preview-screenshots`, run `test_osd_x11_e2e.sh`, and visually inspect `launchpad-glass.png`**

Run: `make -C /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-osd test release preview-screenshots && bash /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-osd/tests/test_osd_x11_e2e.sh`
Expected: PASS (`ALL MUTARA-OSD CORE TESTS PASSED`, `ALL LAUNCHPAD CORE TESTS PASSED`, E2E exit `0`, and `launchpad-glass.png` rendered cleanly).

- [ ] **Step 5: Commit Task 2**

```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS
git add apps/mutara-osd/Makefile apps/mutara-osd/src/ apps/mutara-osd/tests/
git commit -m "feat(osd): add XInput 2.4 touchpad swipe grab, desktop_layout config, and frosted Mutara Launchpad"
```

---

### Task 3: `Mutara Control Center`, `Mutara App Center` & `mutara-sysadmin-helper` - Downloadable `macos-glass` Theme Pack & Layout Switcher

**Files:**
- Modify: `apps/mutara-control-center/crates/mutara-tuner/src/sysadmin.rs`
- Modify: `apps/mutara-control-center/crates/mutara-tuner/tests/sysadmin_tests.rs`
- Modify: `apps/mutara-control-center/src/config_desktop.rs`
- Modify: `apps/mutara-control-center/src/ui/pages/settings.rs`
- Modify: `apps/mutara-control-center/tests/gtk_lifecycle.rs`
- Modify: `apps/mutara-app-center/src/ui/theme.rs`

**Interfaces:**
- Consumes: `~/.config/mutara/desktop-ui.conf` (`desktop_layout=mutara_top|macos_dock`), `mutara-osd --apply-desktop-style`, `usr/share/mutara/design-system/mutara-glass-gtk4.css`.
- Produces:
  - `SysAdminCommand::InstallThemeMacosGlass` parsed from `["install-theme", "macos-glass"]` in `mutara_tuner::sysadmin::parse_sysadmin_args`:
    - Runs `apt-get update -o Acquire::ForceIPv4=true` if `/var/lib/apt/lists` lacks package lists or installs directly via `apt-get install -y --no-install-recommends plank -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold` (retrying after `apt-get update` if first install returns non-zero)
    - Masks `/etc/xdg/autostart/plank.desktop` (`Hidden=true`)
    - Writes `/etc/udev/rules.d/70-mutara-touchpad-gesture.rules` and triggers `udevadm` if present
    - Writes `/var/lib/mutara/themes/macos-glass.stamp`
  - `DesktopLayout::{MutaraTop, MacosDock}` (`as_conf_str() -> "mutara_top" | "macos_dock"`), `DesktopUiConfig.desktop_layout`, `EffectiveDesktopUi.desktop_layout`, and `is_macos_pack_installed() -> bool` (`MUTARA_MACOS_PACK_INSTALLED` `"1"`/`"0"` env override for tests, else `Path::new("/usr/bin/plank").is_file()`) in `apps/mutara-control-center/src/config_desktop.rs`
  - `SettingsPage` 4th desktop row `Panel & App Menu`:
    - Left button: `Mutara Top Bar`
    - Right button: `Download macOS Pack` when `!is_macos_pack_installed()` (spawns background thread running `MUTARA_SYSADMIN_HELPER_BIN` or `pkexec /usr/libexec/mutara-sysadmin-helper install-theme macos-glass`, then persists `desktop_layout=macos_dock` and triggers `mutara-osd --apply-desktop-style`), or `macOS Top + Dock` when installed
    - Test helpers on `SettingsPage`: `set_desktop_layout_instant_for_test(DesktopLayout)`, `macos_layout_button_label_for_test() -> String`, `trigger_macos_layout_or_download_for_test()`
  - Updated `FALLBACK_MUTARA_GLASS_GTK4_CSS` in both `apps/mutara-control-center/src/config_desktop.rs` and `apps/mutara-app-center/src/ui/theme.rs` matching Task 1's `0.64`–`0.78` glass alphas.

- [ ] **Step 1: Write failing tests in `sysadmin_tests.rs`, `config_desktop.rs`, and `gtk_lifecycle.rs`**

1. In `apps/mutara-control-center/crates/mutara-tuner/tests/sysadmin_tests.rs`, add `install_theme_macos_glass_installs_plank_masks_autostart_and_Rejects_unknown_themes`:
   - `parse_sysadmin_args(["install-theme", "macos-glass"]) == Ok(SysAdminCommand::InstallThemeMacosGlass)`
   - `parse_sysadmin_args(["install-theme", "other"])` returns `Err`
   - `execute_sysadmin_command(&SysAdminCommand::InstallThemeMacosGlass, &mut runner)` installs `plank` with `--no-install-recommends`, writes `Hidden=true` to `/etc/xdg/autostart/plank.desktop`, writes `/var/lib/mutara/themes/macos-glass.stamp`, and keeps `PackId::ALL.len() == 10`.
2. In `apps/mutara-control-center/src/config_desktop.rs` unit tests and `apps/mutara-control-center/tests/gtk_lifecycle.rs`:
   - Update struct literals to include `desktop_layout: DesktopLayout::MutaraTop`
   - Test `MUTARA_MACOS_PACK_INSTALLED=0`: `macos_layout_button_label_for_test() == "Download macOS Pack"`, `resolve_effective_desktop_ui` falls back `desktop_layout` to `DesktopLayout::MutaraTop`, and clicking/triggering `trigger_macos_layout_or_download_for_test()` with a fake `MUTARA_SYSADMIN_HELPER_BIN` script invokes `install-theme macos-glass`, flips `MUTARA_MACOS_PACK_INSTALLED` / marker, updates button label to `"macOS Top + Dock"`, persists `desktop_layout=macos_dock` without dirtying `settings.conf`, and fits within `win_860.width() <= 860`.

- [ ] **Step 2: Run `cargo test` on `mutara-tuner` and `gtk_lifecycle` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center && CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 cargo test -p mutara-tuner --test sysadmin_tests`
Expected: FAIL with missing `SysAdminCommand::InstallThemeMacosGlass`.

- [ ] **Step 3: Implement `SysAdminCommand::InstallThemeMacosGlass`, `DesktopLayout`, `SettingsPage` `Panel & App Menu` row, and synced `FALLBACK_MUTARA_GLASS_GTK4_CSS`**

1. Implement `SysAdminCommand::InstallThemeMacosGlass` in `crates/mutara-tuner/src/sysadmin.rs`.
2. Extend `src/config_desktop.rs` with `DesktopLayout`, `is_macos_pack_installed()` (supporting `MUTARA_MACOS_PACK_INSTALLED` `"1"`/`"0"` or `MUTARA_PLANK_BIN` path override for deterministic integration tests, else `/usr/bin/plank`), and updated `FALLBACK_MUTARA_GLASS_GTK4_CSS`.
3. Update `src/ui/pages/settings.rs`:
   - Add `ellipsize(End)` on `lbl` in `build_desktop_pair_row` so `860px` window width never overflows.
   - Add `Panel & App Menu` row (`layout_top_btn`, `layout_macos_btn`) after `3-Finger Touchpad Swipe` (making `gest_row` non-last and `layout_row` last).
   - Wire async download worker via `std::thread::spawn` + `glib::MainContext::default().invoke_local(...)` (or `mpsc` + `glib::timeout_add_local`) invoking `MUTARA_SYSADMIN_HELPER_BIN` (if set) or `pkexec /usr/libexec/mutara-sysadmin-helper install-theme macos-glass`, disabling the button with `"Installing..."` while in flight, and on exit `0` persisting `desktop_layout = DesktopLayout::MacosDock` + calling `trigger_apply_desktop_style_async(None)`.
4. Sync `FALLBACK_MUTARA_GLASS_GTK4_CSS` in `apps/mutara-app-center/src/ui/theme.rs` and format both workspaces with `cargo fmt --all`.

- [ ] **Step 4: Run `cargo fmt --all -- --check` and full `cargo test` in `mutara-control-center` and `mutara-app-center`**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center && \
  cargo fmt --all -- --check && \
  CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 cargo test -p mutara-tuner && \
  NO_AT_BRIDGE=1 GTK_A11Y=none xvfb-run -a -s "-screen 0 1366x768x24" \
    env CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 \
    cargo test --test gtk_lifecycle && \
cd /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-app-center && \
  cargo fmt --all -- --check && \
  CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 cargo test
```
Expected: PASS (`0` formatting diffs, all unit and GTK4 lifecycle tests green).

- [ ] **Step 5: Commit Task 3**

```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS
git add apps/mutara-control-center/ apps/mutara-app-center/src/ui/theme.rs
git commit -m "feat(control-center): add Polkit macos-glass theme pack installer and Panel & App Menu layout switcher"
```

---

### Task 4: Rootfs Overlay, `mutara-profile sync-ui` (`picom` + `kitty` + `plank`/Panel Layout), `kitty` Default Terminal & Sub-2 GiB ISO Pipeline

**Files:**
- Create: `rootfs-overlay/usr/share/applications/mutara-launchpad.desktop`
- Create: `rootfs-overlay/etc/skel/.config/xfce4/helpers.rc`
- Modify: `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml`
- Modify: `rootfs-overlay/etc/skel/.config/xfce4/panel/whiskermenu-1.rc`
- Modify: `rootfs-overlay/etc/skel/.config/kdeglobals`
- Modify: `rootfs-overlay/etc/xdg/kdeglobals`
- Modify: `rootfs-overlay/usr/local/bin/mutara-profile`
- Modify: `scripts/02-debloat-and-base.sh`
- Modify: `scripts/03-build-apps-in-chroot.sh`
- Modify: `scripts/04-apply-design-system.sh`
- Modify: `scripts/05-pack-iso.sh`
- Modify: `scripts/apply-live-osd-system.sh`
- Modify: `tests/test_v030_overlay_scripts.sh`
- Modify: `tests/test_rootfs_audit.sh`
- Modify: `tests/test_iso_verify.sh`

**Interfaces:**
- Consumes: Task 1 compiled artifacts (`Mutara-Glass`, `picom-glass-{glx,xrender}.conf`, `kitty.conf`, `Mutara-MacGlass`/`Mutara-MacSolid`), Task 2 `mutara-osd --launchpad` / `--app-menu`, Task 3 `mutara-sysadmin-helper install-theme macos-glass`.
- Produces:
  - `mutara-profile install theme-macos-glass` (alias `macos-glass`) -> invokes `run_helper install-theme macos-glass`
  - `mutara-profile sync-ui` orchestrating:
    - GTK3/GTK4 `mutara-glass-active.css`, `qt5ct.conf` QSS, and `~/.config/kitty/mutara-glass-active.conf` (`background_opacity 0.74` in Glass, `1.0` in Solid/RAM Saver + `pkill -USR1 -u "$(id -u)" -x kitty`)
    - `picom` lifecycle (`xfwm4` `/general/use_compositing = false` + `/general/theme = Mutara-Glass` + `picom` with GLX/XRender config when `eff_style == glass`; `pkill -u "$(id -u)" -x picom` + `/general/theme = Mutara-Dark` + `use_compositing` only for `live_preview` when `eff_style == solid`)
    - Panel & Dock switching (`xfconf-query -c xfce4-panel -p /panels/panel-1/background-rgba -r` before `-n -a -t double ...` with `0.58` alpha in Glass / `1.0` in Solid; `mutara_top` = `32px` panel with `[1,2,3,4,5,6,7,8,9,10]` and `plank` stopped; `macos_dock` when `plank` exists = `28px` status bar with `[11,4,5,6,7,8,9,10]` omitting `tasklist`, seeded `~/.config/plank/dock1/launchers/*.dockitem`, `dconf` `/net/launchpad/plank/docks/dock1/` theme `Mutara-MacGlass`/`Mutara-MacSolid`, and `plank` running; falls back to `mutara_top` if `plank` is missing!)
  - `kitty` as sole default terminal across shortcuts (`<Super>Return`, `<Primary><Alt>t`), `<Alt>F1` -> `mutara-osd --app-menu`, `helpers.rc` (`TerminalEmulator=kitty` + `custom-TerminalEmulator.desktop` not needed when `kitty` or custom helper is registered cleanly - include `~/.local/share/xfce4/helpers/kitty.desktop` / `/usr/share/xfce4/helpers/kitty.desktop` so `exo-open --launch TerminalEmulator` works 100% natively in XFCE 4.16!), `kdeglobals` (`TerminalApplication=kitty`, `TerminalService=kitty.desktop`), Whisker favorites, chroot scripts, and rootfs audit
  - Sub-`2.00 GiB` ISO pipeline (`02`, `03` purging `xfce4-terminal`, `libwebkit2gtk-*`, `libjavascriptcoregtk-*`, `libqt5webkit5`, `libllvm13`, `libicu-dev`, `mythes-*`, `libpinyin-data`, `ibus-data`; `05-pack-iso.sh` XZ `-b 1M -Xbcj x86` trigger lowered to `1,910,000,000` bytes; `test_iso_verify.sh` default `MAX_BYTES=2136997888`).

- [ ] **Step 1: Add failing tests in `tests/test_v030_overlay_scripts.sh`**

Extend `tests/test_v030_overlay_scripts.sh` to assert:
- `mutara-launchpad.desktop`, `usr/share/xfce4/helpers/kitty.desktop`, and `etc/skel/.config/xfce4/helpers.rc` (`TerminalEmulator=kitty`) exist.
- `xfce4-keyboard-shortcuts.xml`, `whiskermenu-1.rc`, and `kdeglobals` reference `kitty` (zero `xfce4-terminal`) and `<Alt>F1` invokes `mutara-osd --app-menu`.
- `mutara-profile install theme-macos-glass` calls helper `install-theme macos-glass`.
- `mutara-profile sync-ui` in isolated temp sandbox with mock `xfconf-query`, `picom`, `plank`, and `dconf`:
  1. `visual_style=glass` + `desktop_layout=mutara_top` writes `background_opacity 0.74` to `kitty/mutara-glass-active.conf`, resets (`-r`) then creates `-a` `background-rgba` with `0.58`, sets `xfwm4` `use_compositing=false` and `theme=Mutara-Glass`, and launches `picom` (falling back to `picom-glass-xrender.conf` when GLX check fails).
  2. `desktop_layout=macos_dock` without `plank` in `PATH` falls back safely to `mutara_top` (`size=32`, tasklist preserved).
  3. `desktop_layout=macos_dock` with mock `plank` in `PATH` configures `28px` status top bar, seeds `plank/dock1/launchers/` (`mutara-launchpad.dockitem`, `org.kde.dolphin.dockitem`, `kitty.dockitem`), sets `Mutara-MacGlass` theme, and launches `plank`.
  4. `mutara-profile apply ram-saver --user-only` stops `picom`, sets `kitty` `background_opacity 1.0`, switches XFWM4 back to `Mutara-Dark`, switches `plank` theme to `Mutara-MacSolid` (`zoom-enabled=false`), and preserves `visual_style=glass` & `desktop_layout=macos_dock` in `desktop-ui.conf`.
- `scripts/02-debloat-and-base.sh` & `scripts/03-build-apps-in-chroot.sh` install `kitty` and `picom`, purge `xfce4-terminal` and `libwebkit2gtk-4.1-0`/`libllvm13`, `scripts/05-pack-iso.sh` triggers XZ at `1910000000`, and `tests/test_iso_verify.sh` defaults to `2136997888` (`< 2147483648`).

- [ ] **Step 2: Run `bash tests/test_v030_overlay_scripts.sh` to verify RED failure**

Run: `bash /mnt/hdd/home/mukti/Projects/MutaraOS/tests/test_v030_overlay_scripts.sh`
Expected: FAIL on missing `mutara-launchpad.desktop` / `kitty` / `mutara-profile` assertions.

- [ ] **Step 3: Implement overlay configs, `mutara-profile` orchestrator, chroot/ISO scripts, and audit updates**

1. Create `rootfs-overlay/usr/share/applications/mutara-launchpad.desktop` (`NoDisplay=true`, `Exec=mutara-osd --launchpad`, `Icon=mutara-launchpad`), `rootfs-overlay/usr/share/xfce4/helpers/kitty.desktop` (`X-XFCE-Binaries=kitty;`, `X-XFCE-Category=TerminalEmulator`, `X-XFCE-Commands=%B;`, `X-XFCE-CommandsWithParameter=%B -e "%s";`), and `rootfs-overlay/etc/skel/.config/xfce4/helpers.rc` (`TerminalEmulator=kitty`).
2. Update `xfce4-keyboard-shortcuts.xml`, `whiskermenu-1.rc`, and both `kdeglobals` files to `kitty` and `<Alt>F1` -> `mutara-osd --app-menu`.
3. Upgrade `rootfs-overlay/usr/local/bin/mutara-profile` with Kitty sync, GLX-vs-XRender `picom` lifecycle (`MUTARA_PICOM_BIN`, `MUTARA_PICOM_FORCE_XRENDER`, `glxinfo` / `xdpyinfo -queryExtensions | grep -q GLX` check), `xfconf-query -r` + `-n -a` 4-double `background-rgba`, `mutara_top` vs `macos_dock` (`plank` + `dconf` + dock launchers + panel `plugin-11` Launchpad launcher), and `install theme-macos-glass`.
4. Update `scripts/02-debloat-and-base.sh`, `scripts/03-build-apps-in-chroot.sh`, `scripts/04-apply-design-system.sh` (ensuring `Mutara-Glass`, `plank/themes`, `etc/xdg/mutara/picom-*`, and `etc/skel/.config/kitty` are synced cleanly and legacy `etc/skel/.config/xfce4/terminal` removed if unused), `scripts/05-pack-iso.sh` (`1910000000` XZ threshold), `scripts/apply-live-osd-system.sh` (installs `kitty picom` if APT available, deploys `Mutara-Glass`, `plank/themes`, `etc/xdg/mutara/picom-*`, `kitty.conf`, `mutara-sysadmin-helper`, `mutara-control-center`, `mutara-osd`, `mutara-launchpad.desktop`, and `usr/share/xfce4/helpers/kitty.desktop`), `tests/test_rootfs_audit.sh` (`kitty` + `picom` required, `xfce4-terminal` + `plank` forbidden in base rootfs), and `tests/test_iso_verify.sh` (`MAX_BYTES="${2:-2136997888}"`).

- [ ] **Step 4: Run overlay, wine, and storage guard test suites to verify GREEN**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS && \
  bash tests/test_v030_overlay_scripts.sh && \
  bash tests/test_mutara_wine.sh && \
  bash tests/test_storage_guard.sh
```
Expected: PASS (`0` errors across all three script suites).

- [ ] **Step 5: Commit Task 4**

```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS
git add rootfs-overlay/ scripts/ tests/test_v030_overlay_scripts.sh tests/test_rootfs_audit.sh tests/test_iso_verify.sh
git commit -m "feat(overlay,iso): wire full-glass picom/kitty/plank sync-ui, kitty default terminal, and <2GiB ISO budget"
```

---

### Task 5: Live `:0` User-Space Deployment, Documentation Sync (`README.md`, `CHANGELOG.md`) & Full Verification

**Files:**
- Modify: `README.md`
- Modify: `CHANGELOG.md`
- Modify: `tests/test_repo_governance.py`

**Interfaces:**
- Consumes: All deliverables from Tasks 1–4.
- Produces:
  - Updated `README.md` and `CHANGELOG.md` documenting system-wide `picom` Frosted Glass & `12px` rounded window borders (`Mutara-Glass`), downloadable `theme-macos-glass` (`macOS Top + Dock` with `Plank` & native `Mutara Launchpad`), `kitty` primary terminal, unprivileged XInput `2.4` 3-finger touchpad gestures, and `< 2.00 GiB` single-asset GitHub Release ISO.
  - Built release binaries on HDD (`/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target/release/{mutara-control-center,mutara-sysadmin-helper,mutara-app-center}` and `mutara-osd`) + live user-space deployment to `:0` (`~/.local/bin/mutara-osd`, `~/.local/bin/mutara-profile`, `~/.local/share/{themes/Mutara-Dark,themes/Mutara-Glass,icons/Mutara-Icons,plank/themes,mutara/design-system,applications/mutara-launchpad.desktop,xfce4/helpers/kitty.desktop}`, `~/.config/{kitty,gtk-3.0,gtk-4.0,qt5ct}`) with `mutara-osd --daemon` restarted on `:0` so 3-finger touchpad swipes work immediately via XInput `2.4`!

- [ ] **Step 1: Add failing assertions in `tests/test_repo_governance.py` for new `v0.4.0` documentation sections**

Require `README.md` and `CHANGELOG.md` to document `Mutara-Glass`, `picom`, `kitty`, `Mutara Launchpad`, `theme-macos-glass`, and `XInput 2.4`, while preserving zero-emoji and identity/companion hygiene checks.

- [ ] **Step 2: Run `python3 -m unittest -v tests/test_repo_governance.py` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest -v tests/test_repo_governance.py`
Expected: FAIL on missing `Mutara-Glass` / `theme-macos-glass` / `kitty` documentation entries.

- [ ] **Step 3: Update `README.md` and `CHANGELOG.md`, build release binaries on HDD, and deploy user-space artifacts + live `:0` `mutara-osd` daemon**

1. Update `README.md` and `CHANGELOG.md` cleanly (strictly zero emojis, zero `Mukutist`, zero excluded companion references).
2. Build `cargo build --release` (`nice -n 10`, `CARGO_BUILD_JOBS=1`, `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target`) for `mutara-control-center` (including `mutara-sysadmin-helper`) and `mutara-app-center`.
3. Compile design tokens to HDD temp dir, install user-space themes/icons/configs into `~/.local/share` and `~/.config`, copy release `mutara-osd` and `mutara-profile` into `~/.local/bin/`, restart `systemctl --user restart mutara-osd.service` (or daemon on `:0`), and run `DISPLAY=:0 ~/.local/bin/mutara-profile sync-ui`.

- [ ] **Step 4: Run complete project verification across all test suites and check live `:0` `mutara-osd` XInput 2.4 daemon status**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS && \
  python3 -m unittest -v tests/test_repo_governance.py && \
  python3 -m unittest -v tests/test_design_system.py && \
  bash tests/test_v030_overlay_scripts.sh && \
  bash tests/test_mutara_wine.sh && \
  bash tests/test_storage_guard.sh && \
  make -C apps/mutara-osd test && \
  bash apps/mutara-osd/tests/test_osd_x11_e2e.sh && \
  pgrep -a mutara-osd
```
Expected: PASS across every suite and active `~/.local/bin/mutara-osd --daemon` process on `:0`.

- [ ] **Step 5: Commit Task 5**

```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS
git add README.md CHANGELOG.md tests/test_repo_governance.py
git commit -m "docs(v0.4.0): document full frosted glass, downloadable macOS dock pack, Kitty, XInput 2.4 swipes, and <2GiB ISO"
```
