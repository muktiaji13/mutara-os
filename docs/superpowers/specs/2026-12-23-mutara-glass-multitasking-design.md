# MutaraOS Optional Frosted Glass UI, 3-Finger Touchpad Workspace Gestures, & Modern Switcher - Design Specification

## 1. Intent & Why
MutaraOS targets low-power x86_64 laptops (Intel Celeron N4020, Integrated UHD Graphics 600, 4–8 GB RAM) with a signature ~400 MB idle RAM footprint under XFCE + X11. By default, XFWM4 runs with `/general/use_compositing = false` and solid `#0B0F19` / `#111827` Slate surfaces so users get maximum battery life and headroom.

At the same time, laptop users coming from modern desktops want:
1. An **optional Glassmorphism desktop mode** in Settings that feels cohesive and premium without installing heavy continuous-shader compositors (`picom`), and automatically steps down to `Solid Slate` whenever **RAM Saver** is active.
2. **Mac/Windows-grade 3-finger touchpad gestures** for MutaraOS's 4 workspaces (`1..4`) plus a **`Super + Tab` 4-Workspace Overview** with arrow/Enter, number-key, and left-click selection.
3. A **modernized `Alt + Tab` window switcher** (strictly scoped to the active workspace) offering both an ultra-light **Compact** mode (`0 MB` thumbnail memory: app icon + window/tab title) and an optional **Live Preview** mode (real-time XComposite video/content thumbnails rendered on demand only while `Alt` is held).

All runtime desktop shell features execute inside a single extended **native C11** daemon (`mutara-osd`), keeping idle overhead at `~4.5 MB` RSS and `0%` CPU ticks with zero extra background processes.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
1. **Default Solid Slate + Opt-In Frosted Glass (`desktop-ui.conf`):**
   - Out-of-the-box live/installed desktop remains **Solid Slate** (`visual_style = solid`, `switcher_mode = compact`, `touchpad_gestures = true`, `/general/use_compositing = false` in `xfwm4.xml`).
   - Users can switch freely in **Mutara Control Center -> Settings** without logging out.
2. **RAM-Saver Compliance:**
   - Activating `mutara-profile apply ram-saver` enforces effective `solid` + `compact` + `use_compositing = false` without erasing the user's saved preferences in `~/.config/mutara/desktop-ui.conf`.
   - Returning from `ram-saver` to `daily` / `developer` / `security` restores compositing **only** when `visual_style == glass || switcher_mode == live_preview` (fixing `mutara-profile`'s current unconditional `use_compositing = true` enablement).
3. **Zero-Stutter Frosted Glass (`Frosted Glass` Mode):**
   - Translucent smoked-slate surfaces (`alpha ~0.78–0.86` + `1px` specular `@border_glass`) for `xfce4-panel`, Whisker Menu, `xfce4-notifyd`, and native Mutara GTK3/GTK4 shells (`Mutara Control Center`, `Mutara App Center`).
   - 1-shot **Snapshot Frosted Acrylic** (`radius=5, passes=2`, frost micro-grain, dual bevel rim, `6px` feathered drop shadow) reused across all `mutara-osd` popups (`OSD`, `Tray slider`, `Workspace Pill`, `Workspace Overview`, `Alt + Tab Switcher`).
   - Built-in XRender compositing in `xfwm4` (`use_compositing = true`) with drop shadows off (`show_frame_shadow = false`, `show_popup_shadow = false`, `show_dock_shadow = false`) for `~6–10 MB` delta and zero idle shader cost.
4. **3-Finger Touchpad Workspace Gestures (Direct Physical Movement):**
   - Hardware-level `libinput` gesture reading strictly scoped to touchpad input devices (`/dev/input/event*` where `ID_INPUT_TOUCHPAD == 1` via udev `TAG+="uaccess"`), independent of XFCE's `NaturalScrolling=true` two-finger scroll preference:
     - **3 fingers physical Right:** Cycle workspace forward with wraparound (`1 -> 2 -> 3 -> 4 -> 1`) + `750 ms` compact workspace pill.
     - **3 fingers physical Left:** Cycle workspace backward with wraparound (`1 -> 4 -> 3 -> 2 -> 1`) + `750 ms` compact workspace pill.
     - **3 fingers physical Up:** Open **Workspace Overview** (centered 4-workspace selector).
     - **3 fingers physical Down:** Close **Workspace Overview** if currently open; otherwise switch to the last previously active workspace (`previous_ws <-> current_ws`) + `750 ms` compact workspace pill.
5. **`Super + Tab` 4-Workspace Overview:**
   - Displays all 4 workspaces in a crisp horizontal/2x2 adaptive overlay showing workspace number, active indicator, app icon cluster, and running app count.
   - Keyboard (`Left`/`Right`/`Up`/`Down`, repeated `Super+Tab`, `1..4`, `Enter`/`Space`, `Escape`) and mouse (**Left-Click** to switch, click outside or `3-finger Down` to dismiss).
6. **Active-Workspace `Alt + Tab` Switcher (`Compact` vs `Live Preview`):**
   - Strictly lists windows on the currently active workspace (`_NET_WM_DESKTOP == current_ws` or sticky `0xFFFFFFFF`, including minimized `_NET_WM_STATE_HIDDEN` windows on that workspace, ordered MRU via `_NET_CLIENT_LIST_STACKING`).
   - `Compact` mode (default): app icon (`48x48`) + title/tab label + `"Minimized"` badge + bottom untruncated focus title; works identically with compositing OFF or ON (`0 MB` thumbnail buffers).
   - `Live Preview` mode: live `16:9` (`216x124`) XComposite thumbnails refreshed at `12 FPS` (`83 ms` timer **only** while `Alt` is held so videos/apps move live in real time); all timers and XComposite pixmaps are released immediately on close. Minimized windows show their last cached snapshot (max 12 cached thumbnails, `< 1.3 MB`) or app icon fallback.

### Non-Goals
- Real-time GPU blur behind arbitrary third-party X11 application windows (Firefox, Dolphin, Terminal remain solid `#0B0F19` / `#111827` for text crispness and low GPU load).
- 4-finger gestures, pinch-to-zoom desktop actions, or Wayland migration.
- Cross-workspace `Alt + Tab` aggregation (explicitly scoped to the active workspace per user choice).

### Anti-Goals
- Installing external compositors (`picom`, `compton`) or heavyweight gesture daemons (`touchegg`, `fusuma`, Python/Node listeners).
- Granting unprivileged user read access to keyboard or mouse `/dev/input/event*` devices (udev `TAG+="uaccess"` MUST filter exclusively on `ENV{ID_INPUT_TOUCHPAD}=="1"`).
- Using CSS `backdrop-filter` or `filter: blur(...)` anywhere in `design-system/` stylesheets (banned by `tests/test_design_system.py`).

---

## 3. Constraints
- **Target Hardware & OS:** MutaraOS 0.3.0 LTS (Ubuntu 22.04 Jammy base, `ID=mutara`), Xorg 21.1.4 + `xfwm4` 4.16+, Celeron N4020, `1366x768` and `1920x1080` displays.
- **Xorg libinput Driver Reality:** Observed `/usr/lib/x86_64-linux-gnu/xorg/modules/input/libinput_drv.so` (v1.2.1) does **not** forward `XI_GestureSwipe*` (XI 2.4) events to X11 clients (`ASUE1301:00 04F3:3128 Touchpad` exposes only X11 classes `[1, 2, 2, 2, 2, 3, 3]` without `XIGestureClass`). Direct `libinput.so.10` (`libinput_path_create_context`) on the touchpad evdev node is therefore required.
- **Build Environment:** Host has `libgtk-3-dev`, `libx11-dev`, `libxi-dev`, `libxcomposite-dev`, `libxrender-dev`, `libxfixes-dev`, `libxdamage-dev`, and runtime `libinput.so.10`, without `libinput-dev` headers installed. `mutara-osd` MUST compile cleanly (`-std=c11 -O2 -Wall -Wextra -Werror`) without requiring `libinput-dev` headers by using runtime `dlopen("libinput.so.10", RTLD_LAZY)` with an explicit ABI-pinned C wrapper struct/enum header (`src/libinput_dl.h`), verified against `libinput.so.10` (`LIBINPUT_0.12.0` / `LIBINPUT_0.20.0` symbols already confirmed present).
- **Control Center Layout:** All new UI controls in `apps/mutara-control-center/src/ui/pages/settings.rs` MUST respect `min_w = 860px` (`1366x768` screen fit) and pass `cargo fmt --all -- --check`, `cargo clippy --workspace --locked --all-targets -- -D warnings`, and Xvfb GTK4 lifecycle tests.
- **Design System Invariants:** No emojis anywhere; `tokens.json` hex tokens remain primary; `tests/test_design_system.py` must continue passing with zero CSS variables (`--*`) and zero `blur(` / `backdrop-filter`.

---

## 4. Approaches Considered

### Approach A (Selected by User): Unified Native C11 Shell Engine in `apps/mutara-osd`
Extend the existing resident C11 daemon (`mutara-osd --daemon`, currently `~3.8 MB` RSS, `0` idle CPU wakeups) with modular pure-C subsystems (`config_ui.c`, `gesture.c`, `x11_windows.c`, `workspace_overview.c`, `switcher.c`) using `libinput.so.10` (`dlopen`), X11/EWMH + `XComposite`/`XRender`, and `xfwm4`'s native XRender compositor when Glass or Live Preview is enabled.
- **Trade-offs:** Requires careful X11 grab/error-trap discipline in C11, offset by **0 extra daemon processes**, **+0.5–1 MB** resident delta, deterministic memory freeing on key release, and 100% visual parity with `mutara-osd`'s existing Snapshot Frosted Acrylic renderer.

### Approach B (Rejected): `picom` + `touchegg` + Separate GTK4 Overlay Daemon
Install external `picom` compositor, `touchegg` gesture daemon (`root` service), and launch a new GTK4 overlay process.
- **Why rejected:** Adds 3 background processes (`+90–160 MB` RAM), continuous GPU blur passes on low-power UHD 600 iGPU, and noticeably sluggish hotkey/gesture startup latency.

---

## 5. Architecture & Detailed Component Design

### 5.1 Centralized Configuration Contract (`~/.config/mutara/desktop-ui.conf`)
Plain key=value config (safe to read/parse in C11, Rust, and Bash without external JSON dependencies):

```ini
# MutaraOS Desktop Appearance & Multitasking Config
visual_style=solid
switcher_mode=compact
touchpad_gestures=true
```

| Key | Allowed Values | Default | Effect |
| :--- | :--- | :--- | :--- |
| `visual_style` | `solid` \| `glass` | `solid` | Controls panel/menus/CSS/OSD frosted styling and `xfwm4` compositing |
| `switcher_mode` | `compact` \| `live_preview` | `compact` | Controls `Alt + Tab` card rendering (`icon+title` vs live `XComposite` `12 FPS`) |
| `touchpad_gestures` | `true` \| `false` | `true` | Enables/disables 3-finger libinput swipe handling in `mutara-osd` |

**Atomic Persistence & Live Reload:**
- Writers (`mutara-control-center` / `mutara-desktop-ui`) write `desktop-ui.conf.tmp.<pid>` and atomically `rename()` over `desktop-ui.conf` (strictly rejecting symlinks).
- `mutara-osd --daemon` watches `~/.config/mutara/` via `inotify` (`IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE | IN_DELETE`), covering both `desktop-ui.conf` and `~/.config/mutara/active-profile`.

**Effective State Resolution (`desktop_effective_state`):**
```text
effective_style    = (active_profile == "ram-saver") ? SOLID   : configured.visual_style
effective_switcher = (active_profile == "ram-saver") ? COMPACT : configured.switcher_mode
needs_compositing  = (effective_style == GLASS) || (effective_switcher == LIVE_PREVIEW)
```
When entering `ram-saver`: `desktop-ui.conf` is **untouched**, while runtime switches GTK overlays to empty, `xfwm4/use_compositing = false`, panel alpha to `1.0`, and `mutara-osd` to Solid + Compact. Leaving `ram-saver` immediately re-evaluates `desktop-ui.conf` and restores Glass / Live Preview + `use_compositing` only if `needs_compositing == true`.

---

### 5.2 Optional Frosted Glass Design System (`design-system/` + `rootfs-overlay/`)
1. **`design-system/build-tokens.py` Additions:**
   - Generate two additive overlay stylesheets (keeping `tokens.css`, `mutara-gtk4.css`, and base `Mutara-Dark/gtk-{3,4}.0/gtk.css` 100% Solid Slate by default):
     - `usr/share/mutara/design-system/mutara-glass-gtk3.css`
     - `usr/share/mutara/design-system/mutara-glass-gtk4.css`
   - **GTK3 Glass Overlay Targets (`mutara-glass-gtk3.css`):**
     - `.xfce4-panel`, `#whiskermenu-window`, `.xfce4-panel menu`, `window.popup menu`, `#XfceNotifyWindow`: smoked dark slate `background-color: rgba(11, 15, 25, 0.80);`, thin `1px solid rgba(148, 163, 184, 0.22);` glass rim, top inner highlight border, while keeping menus readable (`>= 10:1` text contrast for `#F1F5F9` over `rgba(17, 24, 39, 0.88)`).
     - `xdg-desktop-portal` / Mutara native GTK3 overlays inherit `.mutara-glass-surface` when active.
   - **GTK4 Glass Overlay Targets (`mutara-glass-gtk4.css`, loaded at `STYLE_PROVIDER_PRIORITY_USER + 2` above each app's base `style.css` at `+1`):**
     - Targets the real verified widget classes in both native Rust GTK4 apps (`apps/mutara-control-center/resources/style.css` and `apps/mutara-app-center/resources/style.css`) plus standard GTK4 popovers (`popover.background > contents`, `window.dialog`, `dialog > box`) - **strictly zero `backdrop-filter` and zero `blur()`** (`tests/test_design_system.py` compliant):
       - **Mutara Control Center:** `window.mutara-window` (`background-color: transparent;`), `.mutara-sidebar` (`background-color: rgba(17, 24, 39, 0.80); border-right: 1px solid rgba(148, 163, 184, 0.20);`), `.mutara-canvas` (`background-color: rgba(11, 15, 25, 0.94);` - preserves >= 14:1 contrast and prevents background text bleed behind dense `Task Manager` / `System Tuner` tables), `.surface-card`, `.surface-panel`, `.st-card`, `.st-action-bar` (`background-color: rgba(17, 24, 39, 0.86); border-color: rgba(148, 163, 184, 0.18);`).
       - **Mutara App Center:** `window.mutara-appcenter-window` (`background-color: transparent;`), `.mc-sidebar` (`background-color: rgba(11, 15, 25, 0.80); border-right: 1px solid rgba(148, 163, 184, 0.20);`), `.mc-topbar` (`background-color: rgba(17, 24, 39, 0.84); border-bottom: 1px solid rgba(148, 163, 184, 0.18);`), `.mc-workspace` (`background-color: rgba(17, 24, 39, 0.94);`), `.mc-card`, `.mc-modal-card` (`background-color: rgba(24, 34, 53, 0.86); border-color: rgba(148, 163, 184, 0.18);`).
       - Note on GTK3 Login Greeter: `.mutara-greeter-card` in `apps/mutara-greeter` (GTK3) already consumes `@glass_floating` from `gtk-3.0` and stays unchanged.
     - Both `apps/mutara-control-center/src/ui/theme.rs` and `apps/mutara-app-center/src/ui/theme.rs` load an optional persistent `gtk4::CssProvider` at `STYLE_PROVIDER_PRIORITY_USER + 2` (env override `MUTARA_GLASS_GTK4_CSS` -> `/usr/share/mutara/design-system/mutara-glass-gtk4.css`) populated **only** when `effective_style == glass`, and cleared to empty CSS when `effective_style == solid` (with `inotify`/focus or helper-triggered refresh so live open windows update seamlessly alongside GTK4's native `~/.config/gtk-4.0/mutara-glass-active.css`).
     - Third-party GTK4/GTK3 apps remain solid on their content panes.
   - **Default User Skeleton Files (`etc/skel/.config/gtk-{3,4}.0/`):**
     - `gtk-3.0/gtk.css`: imports `mutara-glass-active.css` (`@import url("mutara-glass-active.css");`).
     - `gtk-4.0/gtk.css`: appends `@import url("mutara-glass-active.css");` at the bottom of the compiled GTK4 stylesheet.
     - `gtk-{3,4}.0/mutara-glass-active.css`: placeholder comment file in `solid` mode; populated with the compiled `mutara-glass-gtk{3,4}.css` contents when `glass` is applied.
2. **XFWM4 & Panel Defaults (`rootfs-overlay/`):**
   - Update `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml` to `<property name="use_compositing" type="bool" value="false"/>` so first boot matches the user's Solid Slate default (`~400 MB` idle RAM).
   - Add `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml` (`theme = Mutara-Dark`, `initial-opacity = 1.0` default; toggled to `0.88` in Glass mode).
3. **Sync Helper (shared between `Settings` Rust helper & `mutara-profile`):**
   - CLI subcommand `mutara-osd --apply-desktop-style` (or lightweight `mutara-profile sync-ui`): reads `desktop-ui.conf` + `active-profile`, writes `~/.config/gtk-{3,4}.0/mutara-glass-active.css`, updates `xfconf-query -c xfwm4 -p /general/use_compositing`, `xfce4-panel` `/panels/panel-1/background-style` & `background-rgba` (solid `#0B0F19` vs `rgba(11,15,25,0.78)`), `xfce4-notifyd` `/initial-opacity`, and calls `xfce4-panel -r` ONLY if GTK3 panel CSS class transitions across solid/glass, keeping Control Center, `mutara-profile`, and Settings 100% consistent.

---

### 5.3 Mutara Control Center UI (`apps/mutara-control-center/src/ui/pages/settings.rs`)
Extend **Settings** right/main section with a card **`DESKTOP APPEARANCE & MULTITASKING`** (preserving all existing tokens, spacing 8px/12px, height 32/36px, zero emojis, fitting `min_w = 860px`):

1. **Row 1 - Visual Style (Segmented 2-button toggle + RAM badge):**
   - `[ Solid Slate (Default) ]` (`+0 MB RAM • Best battery & low-RAM`) vs `[ Frosted Glass ]` (`Translucent panel, menus & acrylic popups • +8 MB XRender`).
2. **Row 2 - `Alt + Tab` Switcher Mode (Segmented 2-button toggle):**
   - `[ Compact (Icon & Tab) ]` (`0 MB buffers • Ultra-fast`) vs `[ Live Preview ]` (`Real-time app/video preview while holding Alt`).
   - Selecting `Live Preview` displays a clear inline note (`"Enables lightweight XFWM4 compositing only so covered windows render live behind Alt+Tab; minimized windows use last snapshot."`).
3. **Row 3 - Touchpad Multitasking (`Switch` + compact legend):**
   - Label: `"3-Finger Workspace Gestures"` with subtitle `"Right/Left: cycle 1..4 (loop)  •  Up / Super+Tab: Overview  •  Down: previous workspace"`.
4. **Live Feedback & Action-Bar Separation (Instant-Apply vs `settings.conf`):**
   - Unlike Control Center's polling intervals (which belong to `settings.conf` and use the bottom `Unsaved` / `Save & Apply` / `Discard Changes` bar), the 3 **`DESKTOP APPEARANCE & MULTITASKING`** toggles operate as **instant-apply OS controls** backed directly by `~/.config/mutara/desktop-ui.conf` (respecting optional `MUTARA_DESKTOP_UI_CONF` env override for isolated tests):
     - Clicking `[ Solid Slate ]`, `[ Frosted Glass ]`, `[ Compact ]`, `[ Live Preview ]`, or toggling `3-Finger Workspace Gestures` immediately atomically writes `desktop-ui.conf`, updates the card's own status badge, reloads Control Center's GTK4 glass CSS provider (`PRIORITY_USER + 2`), and runs `mutara-osd --apply-desktop-style` asynchronously (`< 200 ms`).
     - Bottom `Save & Apply`, `Discard Changes`, and `Reset to Defaults` buttons continue to govern **only** `settings.conf` (`AppConfig` polling intervals), leaving desktop appearance untouched unless the user clicks a dedicated inline `"Reset to Defaults"` button inside the `DESKTOP APPEARANCE & MULTITASKING` card (which resets `desktop-ui.conf` to `solid` / `compact` / `true`).
   - If `active-profile == ram-saver`, show an informational pill (`"Overridden to Solid & Compact while RAM Saver Mode is active"`), while still letting the user adjust their saved preference.

---

### 5.4 3-Finger Touchpad Gesture Engine (`apps/mutara-osd/src/gesture.c` & `libinput_dl.h`)

**1. Non-Privileged Touchpad Device Access:**
- Add `rootfs-overlay/etc/udev/rules.d/70-mutara-touchpad-gesture.rules`:
  ```udev
  SUBSYSTEM=="input", KERNEL=="event*", ENV{ID_INPUT_TOUCHPAD}=="1", TAG+="uaccess"
  ```
- During live deployment (`apply-live-osd-system.sh`), run `udevadm control --reload-rules && udevadm trigger --subsystem-match=input --action=change` (using `ENV{ID_INPUT_TOUCHPAD}` matching `event7`) so `/dev/input/event7` gains active-seat `mukti` read ACL without needing `input` group membership or root daemons.
- **Anti-hijack guard:** `gesture.c` opens `/dev/input/eventN` ONLY if `/sys/class/input/eventN/device/properties` bit 0 (`INPUT_PROP_POINTER`) and bit 2 (`INPUT_PROP_BUTTONPAD` or ABS_MT capability without key-only keyboard class) identify a touchpad, or via `libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_GESTURE)`. If permission is denied (e.g., Xvfb test environment or VM without touchpad), `gesture.c` logs a single diagnostic line and cleanly stays dormant (`0` timers, zero retry spin-loops).

**2. `libinput` Integration & Hotplug:**
- Load `libinput.so.10` via `dlopen("libinput.so.10", RTLD_LAZY)` at daemon startup.
- Use `libinput_path_create_context` (`open_restricted` / `close_restricted` using `open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)`).
- Attach `libinput_get_fd(li)` to GTK/GLib's main `GMainLoop` via `g_unix_fd_add()` (100% event-driven, zero polling!).
- Watch `/dev/input` via `inotify` for external USB touchpad connect/disconnect.

**3. 3-Finger Swipe State Machine (`MutaraGestureState`, pure C unit-tested):**
- Uses `libinput_event_gesture_get_dx_unaccelerated()` and `dy_unaccelerated()` so gesture direction NEVER flips when `NaturalScrolling=true` is enabled for 2-finger scrolling.
- Filter strictly: `finger_count == 3`. Reset state on `SWIPE_BEGIN`, accumulate `(sum_dx, sum_dy)` across `SWIPE_UPDATE`, abort without firing if `SWIPE_END` has `cancelled == 1`.
- **Single-fire Hysteresis & Axis Lock:**
  - Trigger threshold: `hypot(sum_dx, sum_dy) >= 42.0` libinput units AND `|major| >= 1.35 * |minor|` to reject accidental diagonal jitter.
  - Once fired (`fired = true`), ignore remaining `SWIPE_UPDATE` deltas in the same physical stroke until `SWIPE_END` (preventing skipping multiple workspaces in one flick).
  - Mapping:
    - `sum_dx >= +42.0` (3 fingers right): `ws_step(+1)` -> `(current_ws + 1) % count` (`1->2->3->4->1`).
    - `sum_dx <= -42.0` (3 fingers left): `ws_step(-1)` -> `(current_ws + count - 1) % count` (`1->4->3->2->1`).
    - `sum_dy <= -42.0` (3 fingers up): `open_workspace_overview()`.
    - `sum_dy >= +42.0` (3 fingers down): if Workspace Overview is open -> `close_workspace_overview()`; else switch to `previous_ws` (`previous_ws` updated whenever `_NET_CURRENT_DESKTOP` changes to a distinct workspace).
- **Mini Workspace Pill:** On swipe Left / Right / Down workspace switch, displays a crisp `220x48` bottom-center pill (`y = mon_y + mon_h - 68`, matching OSD bottom-center anchor) showing `"Workspace N"` and 4 dot indicators (active dot Electric Blue `#3B82F6`), auto-hiding in `750 ms` using Solid Slate or Snapshot Frosted Acrylic according to `effective_style`.

---

### 5.5 `Super + Tab` 4-Workspace Overview (`apps/mutara-osd/src/workspace_overview.c`)

1. **Keybinding Ownership:**
   - Remove `<property name="&lt;Super&gt;Tab" .../>` from `xfwm4/custom` in `xfce4-keyboard-shortcuts.xml`.
   - `mutara-osd --daemon` registers passive `XGrabKey(Mod4Mask, XK_Tab)` (for modifier combinations `0`, `LockMask`, `Mod2Mask`, `LockMask|Mod2Mask`) directly on the X11 root window AND marks `XK_Super_L` solo-tap tracker as chord-used whenever `Tab` is pressed while `Super` is held (so releasing `Super_L` after `Super + Tab` does NOT trigger Whisker Menu!).
   - Also expose `mutara-osd --workspace-overview` CLI (so tests, scripts, or panel clicks can toggle it).
2. **Visual Layout & Interaction:**
   - Centered floating overlay sized dynamically to monitor width (`1 row x 4 cards` at `1920x1080` and `1366x768`: card width `260px` on 1080p, `220px` on 768p, `16px` gap, outer padding `20px`; fits `960px` wide at `1366x768` with clean margins).
   - Each card (`1..4`) shows:
     - Header: `"Workspace N"` (from `_NET_DESKTOP_NAMES` or `"Workspace 1..4"`) + `"Active"` cyan pill on current workspace or `"Previous"` subtle tag on `previous_ws`.
     - App summary preview area: grid of crisp app icons (`24x24` up to 6 icons, or `"Empty"` muted label if `0` apps) + miniature window geometry rectangles colored subtly to convey layout cleanly.
     - Footer: `"N Apps Open"` metadata text.
     - Focus highlight: `2px` `#3B82F6` border + `#182235` / bright glass highlight on selected workspace; subtle hover state on mouseover.
   - **Controls while open:**
     - **Keyboard:** `Left`/`Right`/`Up`/`Down`, `Tab` / `Super+Tab` moves selection across `0..3` with wraparound; keys `1..4` select & jump immediately; `Return`/`KP_Enter`/`Space` switches `_NET_CURRENT_DESKTOP` and closes; `Escape` cancels.
     - **Mouse:** Hover highlights card; **Left-Click** on a card switches to that workspace and closes; **Left-Click outside** the overlay (via active pointer grab on open) cancels and closes cleanly without leaking clicks.
     - **Touchpad:** **3 fingers Down** closes the Overview; **3 fingers Left/Right** moves selection or switches workspace cleanly.

---

### 5.6 Custom Active-Workspace `Alt + Tab` Switcher (`apps/mutara-osd/src/switcher.c`)

1. **Keybinding Ownership & Safe Grab Fallback:**
   - Unbind `<Alt>Tab` (`cycle_windows_key`) and `<Alt><Shift>Tab` (`cycle_reverse_windows_key`) from `xfwm4/custom` in `xfce4-keyboard-shortcuts.xml` (and sync via `xfconf-query` in live deploy) when `mutara-osd` owns switching. (If `mutara-osd` exits cleanly on `SIGTERM`, optionally keep passive grab lifecycle deterministic via `systemd` / autostart).
   - Passive grabs in `mutara-osd --daemon`: `Mod1Mask + XK_Tab` and `Mod1Mask | ShiftMask + XK_Tab` (plus `XK_ISO_Left_Tab`, with NumLock/CapsLock variants).
   - While Switcher is open: grab keyboard (`XGrabKeyboard`) and pointer (`XGrabPointer`) on `overlay` / `root` so `KeyRelease(Alt_L / Alt_R / Meta_L)`, `Tab`, `Shift+Tab`, `Left`/`Right`, `Escape`, `Return`, and mouse click/hover work deterministically. Add a `100 ms` safety fallback poll `XQueryKeymap` during open state in case an external window/XTest drops the `Alt` `KeyRelease` event, guaranteeing focus never gets stuck.

2. **Window Enumeration (Active Workspace Only - EWMH `x11_windows.c`):**
   - Read `_NET_CURRENT_DESKTOP` (`current_ws`) and `_NET_NUMBER_OF_DESKTOPS`.
   - Read `_NET_CLIENT_LIST_STACKING` (top-to-bottom MRU stacking order). Reverse order so most-recently-focused window is index `0`, and pre-select index `1` on first `Alt + Tab` press (wrapping to `0` if only 1 window exists; if 0 windows exist on `current_ws`, flash `750 ms` pill `"No open windows on Workspace N"` and return cleanly).
   - Filter each client window:
     - Desktop match: `_NET_WM_DESKTOP == current_ws || _NET_WM_DESKTOP == 0xFFFFFFFF`.
     - Exclude `_NET_WM_WINDOW_TYPE` in `{_DOCK, _DESKTOP, _NOTIFICATION, _TOOLTIP, _SPLASH, _COMBO, _DND}`.
     - Exclude `_NET_WM_STATE` containing `_NET_WM_STATE_SKIP_TASKBAR` or `_NET_WM_STATE_SKIP_PAGER`.
     - **Keep** `_NET_WM_STATE_HIDDEN` (minimized windows) flagged `is_minimized = true` so users can unminimize back into them via `Alt + Tab`.
   - Read title via `_NET_WM_NAME` (UTF-8) -> fallback `WM_NAME`, `WM_CLASS`, and highest-res icon (`<= 48px` best match) from `_NET_WM_ICON` -> fallback `GtkIconTheme` using lowercase `WM_CLASS` (`class_name` / `instance_name`) -> generic `application-x-executable`.

3. **Two Render Modes (`Compact` Default vs `Live Preview`):**
   - **`Compact` Mode (Default - `0 MB` Video Buffers):**
     - Horizontal card strip (wrapping cleanly to 2 rows max or horizontal scroll arrows if `> 6` windows on `1366px` / `> 8` windows on `1920px`).
     - Each card (`144x112`): `48x48` sharp icon + app/window title (2 lines ellipsized) + `"Minimized"` muted badge if `is_minimized`.
     - Bottom status bar inside the Switcher card displays the **full, clear title/tab name** of the currently highlighted window (so long YouTube titles/IDE filenames are always legible).
   - **`Live Preview` Mode (`XComposite` + `XRender` On-Demand):**
     - On open, verify `XComposite` and `xfwm4/use_compositing` (`true` required by `live_preview`). If `use_compositing` was somehow externally flipped off, auto-enable or degrade gracefully per-window to Compact card without crashing.
     - Each card (`224x176`): rounded `208x118` (`~16:9`) preview frame + bottom row (`20x20` icon + title + minimized badge) + bottom full-title footer.
     - **On-Demand `12 FPS` (`83 ms`) Live Capture:** For each visible non-minimized window:
       - Call `XCompositeNameWindowPixmap(dpy, xid)` wrapped in an `XSetErrorHandler` trap (falling back gracefully if a window unmaps mid-capture).
       - Create `XRenderPicture` wrapped cleanly and bilinear-scale (`XRenderSetPictureFilter(..., "bilinear", ...)` + `XTransform`) onto an ARGB `cairo_image_surface` (`208x118`), rounding corners seamlessly via Cairo clip.
       - Update cached per-window snapshot (`208x118`, max `<= 12` slots MRU-evicted) so if the user later minimizes that window, the cached frame remains visible under a subtle `"Minimized"` overlay pill instead of going blank.
       - Destroy the `83 ms` `g_timeout_add` timer AND `XFreePixmap` immediately when `Alt + Tab` closes - **`0%` CPU and zero XComposite pixmap churn whenever the Switcher is closed**.

4. **Surface Styling Parity (Glass vs Solid):**
   - When `effective_style == SOLID`: Switcher, Workspace Overview, Workspace Pill, and Brightness/Volume OSD use crisp opaque Slate (`#111827` surface, `#182235` active card, `1px` `#334155` border, `1px` `#3B82F6` focus outline, optional soft `4px` drop shadow when compositing off).
   - When `effective_style == GLASS`: all floating `mutara-osd` windows capture the underlying root backdrop **once on open** (`gdk_pixbuf_get_from_window`), apply the existing `radius=5, passes=2` blur + contrast enhancement + procedural frost micro-grain + `6px` feathered outer drop shadow + `1px` specular bevel rim from `mutara-osd`, keeping active preview frames crisp and unblurred on top.

---

## 6. Files to Create or Modify

| Component | Target File(s) | Purpose |
| :--- | :--- | :--- |
| **Design Spec** | `docs/superpowers/specs/2026-12-23-mutara-glass-multitasking-design.md` | Approved design specification (this document) |
| **Design System** | `design-system/build-tokens.py`, `tests/test_design_system.py` | Compile `mutara-glass-gtk3.css`, `mutara-glass-gtk4.css`, and `etc/skel/.config/gtk-{3,4}.0/mutara-glass-active.css` import hooks |
| **Udev & XFCE Overlay** | `rootfs-overlay/etc/udev/rules.d/70-mutara-touchpad-gesture.rules`, `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/{xfwm4.xml,xfce4-keyboard-shortcuts.xml,xfce4-notifyd.xml}` | Touchpad-only `uaccess` rule; default `use_compositing = false`; unbind `<Super>Tab`, `<Alt>Tab`, `<Alt><Shift>Tab` from `xfwm4` |
| **Profile Switcher** | `rootfs-overlay/usr/local/bin/mutara-profile`, `tests/test_mutara_wine.sh`, `tests/test_rootfs_audit.sh`, `tests/test_v030_overlay_scripts.sh` | Respect `desktop-ui.conf` on `ram-saver` enter/exit instead of forcing `use_compositing = true`; validate new udev/XML/build files |
| **Native Desktop Shell** | `apps/mutara-osd/{Makefile,src/main.c,src/osd_core.h,src/osd_core.c,src/libinput_dl.h,src/config_ui.c,src/config_ui.h,src/gesture.c,src/gesture.h,src/x11_windows.c,src/x11_windows.h,src/workspace_overview.c,src/switcher.c,tests/test_osd_core.c}` | Modular C11 engine: `desktop-ui.conf` + `inotify`, 3-finger `libinput` gestures, Workspace Pill, `Super + Tab` Overview, `Alt + Tab` Switcher (Compact & XComposite Live Preview), Solid/Glass parity, + `--preview-*` screenshot hooks |
| **Control Center** | `apps/mutara-control-center/src/{config_desktop.rs,ui/{mod.rs,theme.rs,pages/settings.rs}}`, `apps/mutara-control-center/tests/gtk_lifecycle.rs` | `"DESKTOP APPEARANCE & MULTITASKING"` instant-apply settings card + atomic `desktop-ui.conf` persistence + live `PRIORITY_USER + 2` GTK4 Glass CSS reload |
| **App Center** | `apps/mutara-app-center/src/ui/{mod.rs,theme.rs}` (plus unit test) | Load `mutara-glass-gtk4.css` at `STYLE_PROVIDER_PRIORITY_USER + 2` when effective style == `glass` (syncs live via `desktop-ui.conf` / `active-profile`) |
| **Build & Live Sync Scripts** | `scripts/02-debloat-and-base.sh`, `scripts/03-build-apps-in-chroot.sh`, `scripts/04-apply-design-system.sh`, `scripts/apply-live-osd-system.sh`, `scripts/apply-live-app-center-and-dolphin.sh` | Ensure `libxcomposite-dev` / `libxrender-dev` in ISO chroot, install udev rule + CSS glass overlays, rebuild/deploy live `mutara-osd`, `mutara-control-center`, and `mutara-app-center` cleanly |

---

## 7. Builder Decisions
1. **Dynamic `libinput.so.10` Loading (`src/libinput_dl.h`) vs Installing `libinput-dev`:** Selected runtime `dlopen("libinput.so.10", RTLD_LAZY)` because `libinput.so.10` (`1.20.0`) is already present on both MutaraOS live host and ISO rootfs while `libinput-dev` is absent, avoiding extra APT build deps and keeping unit tests isolated.
2. **Modular C11 Split inside `apps/mutara-osd/src/`:** Split new functionality (`config_ui`, `gesture`, `x11_windows`, `workspace_overview`, `switcher`) out of the 1,943-line `main.c` so `test_osd_core.c` and new unit tests link cleanly without X11/GTK displays and every file remains concise.
3. **Config File Format (`~/.config/mutara/desktop-ui.conf` Key=Value):** Chosen over JSON so C11 (`mutara-osd`), Bash (`mutara-profile`), and Rust (`mutara-control-center`) parse identically with zero external parser dependencies or allocation bloat.
4. **Live `Live Preview` Card Sizing (`208x118` inside `224x176` card) & `12 FPS` (`83 ms`) Refresh:** Smoothly conveys live YouTube/video playback during `Alt` hold while keeping bilinear XRender CPU usage negligible (`~4–8%` of 1 Celeron core only during the ~1–3s `Alt` hold, `0%` once released) and strictly wrapping up to 2 rows so 10+ windows never clip off `1366x768` screens.
5. **Unbinding `<Alt>Tab` & `<Super>Tab` in `xfwm4`:** Cleanly prevents double-popup races; `mutara-osd --daemon` owns both passive grabs and runs under `xdg/autostart` + user systemd (`Restart=on-failure` when installed system-wide).
6. **Transparent Root + Opaque-Weighted Canvas in GTK4 Glass Mode (`rgba(11,15,25,0.94)` over `transparent` window, Sidebar/Topbar/Cards at `0.80–0.86`):** Because XFWM4 XRender performs alpha blending without background blur, keeping `.mutara-canvas` and `.mc-workspace` high-opacity dark (`0.94`) while allowing sidebars, panels, topbars, cards, and popovers to sit at `0.78–0.86` delivers cohesive translucency without underlying window text bleeding through dense data tables.
7. **Instant-Apply Desktop Toggles Separated from `settings.conf` Save Bar:** Toggling Visual Style, Switcher Mode, or Touchpad Gestures writes `~/.config/mutara/desktop-ui.conf` immediately and syncs live desktop surfaces without disturbing `SettingsPage`'s transactional `Save & Apply` / `Discard Changes` lifecycle for `settings.conf` polling intervals (`AppConfig`).
8. **Include `Mutara App Center` (`PRIORITY_USER + 2` CSS Layer):** Both `mutara-control-center` and `mutara-app-center` register their base `style.css` at `STYLE_PROVIDER_PRIORITY_USER + 1`, so loading the optional glass CSS overlay at `PRIORITY_USER + 2` makes `Frosted Glass` consistent across both Mutara desktop applications as well as `xfce4-panel` and `xfce4-notifyd`.

---

## 8. Verification Plan
1. **Pure-C Unit Tests (`make -C apps/mutara-osd test`):**
   - Test `desktop-ui.conf` parsing + `ram-saver` effective override logic (`solid`, `compact`, `needs_compositing`).
   - Test 3-finger gesture accumulator thresholds (`42.0`), axis-ratio diagonal rejection, single-fire lock until `SWIPE_END`, cancellation handling, workspace cyclic wraparound `(1->2->3->4->1` and `1->4->3->2->1`), and `previous_ws` toggle logic.
   - Test active-workspace EWMH window filtering (includes same workspace, includes sticky `0xFFFFFFFF`, includes minimized `_NET_WM_STATE_HIDDEN`, excludes other workspaces, `_DOCK`, `_DESKTOP`, `_SKIP_TASKBAR`).
2. **Design System & Repo Shell Tests:**
   - `python3 -m unittest tests/test_design_system.py` (verifies `mutara-glass-gtk3.css` and `mutara-glass-gtk4.css` compile cleanly with zero CSS variables, zero `blur()`/`backdrop-filter`, zero emojis).
   - `bash tests/test_rootfs_audit.sh`, `bash tests/test_mutara_wine.sh`, `bash tests/test_v030_overlay_scripts.sh`.
3. **Mutara Control Center Tests:**
   - `cargo fmt --all -- --check`, `cargo clippy --workspace --locked --all-targets -- -D warnings`, `cargo test` + Xvfb GTK4 lifecycle tests verifying `DESKTOP APPEARANCE & MULTITASKING` persistence, live CSS update, and `ram-saver` state badge.
4. **Xvfb End-to-End & Visual Screenshot QA (`read_file` Inspection Mandatory):**
   - Offscreen Xvfb E2E tests verifying `Super + Tab` Overview keyboard/mouse selection & `Alt + Tab` window activation + compositor toggling without regressions to `Super + D` / `Super_L` tap.
   - Real PNG screenshots captured and visually inspected via `read_file` for:
     - `Workspace Overview` (`Solid Slate` & `Frosted Glass`)
     - `Alt + Tab Switcher` (`Compact` & `Live Preview` with a live playing/colored window verified inside the thumbnail frame!)
     - Live `DISPLAY=:0` desktop in `Frosted Glass` vs `Solid Slate` modes + `Mutara Control Center -> Settings` page.
