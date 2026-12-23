# MutaraOS v0.4.0 — System-Wide Frosted Glass, Rounded Borders, Downloadable macOS Dock Pack, Kitty Terminal, XInput 2.4 Gestures & Sub-2 GiB ISO Design Specification

**Date:** 2026-12-23
**Author:** Mukti (`theyogapratama87@gmail.com`)
**Target Release:** `MutaraOS 0.4.0 LTS ("Slate")` (`mutara-os-0.4.0-amd64.iso` `< 2,147,483,648` bytes)
**Selected Architecture:** Approach A (`picom` on-demand blur & rounded corners + downloadable `theme-macos-glass` pack with `plank` & native C/GTK3 `Mutara Launchpad` + `kitty` primary terminal + XInput 2.4 `XIGrabSwipeGestureBegin`)

---

## 1. Intent & Why

1. **GitHub Release 2.00 GiB Asset Ceiling (`2,147,483,648` bytes):** The initial `v0.4.0` Zstd ISO measured `2,214,842,368` bytes (`2.06 GiB`, `64 MiB` above GitHub Releases' hard per-asset limit) due to `~530 MB` of orphaned packages inside `squashfs-root` (`libwebkit2gtk-4.0/4.1`, `libjavascriptcoregtk-4.0/4.1`, duplicate `libllvm13`, `libicu-dev`, `ibus-data`, `libpinyin-data`, `mythes-de*`) and an overly high XZ fallback threshold in `scripts/05-pack-iso.sh`. The public ISO must stay strictly under `2,136,997,888` bytes (`2,038 MiB` < `2.00 GiB`) so single-file `gh release create` always succeeds.
2. **True System-Wide Frosted Glass & Rounded Window Borders:** Previously, enabling `Frosted Glass` primarily visibly affected `mutara-osd` popups while the top panel, Whisker Menu, window frames, and terminal lacked real backdrop blur and rounded MacBook-style corners. Users who opt into `Frosted Glass` expect cohesive blur, translucent surfaces, and smooth rounded window borders across the entire desktop—while users on `Solid Slate` (default) or `RAM Saver` keep `0 MB` compositor overhead.
3. **Optional Downloadable macOS Layout (`Top Status Bar + Bottom Floating Glass Dock & App Grid`):** Users want the choice between the standard **Mutara Top Bar** layout and a **macOS-inspired layout** (slim top status bar for Wi-Fi/clock/volume/battery + floating bottom glass dock for apps and a macOS-style frosted app grid launcher replacing Whisker), gated as an **on-demand downloadable theme pack** (`theme-macos-glass`) so the base OS stays lean and users explicitly download the theme before activating it.
4. **Kitty as Primary Default Terminal:** `kitty` (`1.6 MB` `.deb`, GPU-accelerated glyph rendering on Intel UHD 600, `0 MB` idle when closed, native `background_opacity` with live `SIGUSR1` reload) replaces `xfce4-terminal` across all shortcuts, menus, and Dolphin `"Open Terminal Here"`.
5. **Unprivileged 3-Finger Touchpad Swipes on Live & Installed Systems:** Direct `/dev/input/event*` opening failed with `EACCES` on running systems where `70-mutara-touchpad-gesture.rules` had not yet been applied as root. Ubuntu 22.04's Xorg `21.1` natively supports XInput `2.4` (`XIGrabSwipeGestureBegin`), allowing `mutara-osd` to capture and toggle 3-finger touchpad swipes directly over X11 in pure user-space without `/dev/input` permission failures.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
- Keep **Solid Slate** (`visual_style=solid`, `desktop_layout=mutara_top`) as the zero-compositor default (`0 MB` `picom`, `0 MB` `plank`, `kitty` opacity `1.0`).
- When **Frosted Glass** (`visual_style=glass`, non-`ram-saver`) is enabled, activate `picom` (`dual_kawase` blur on GLX with automatic XRender fallback in software VMs, `corner-radius = 12`, `round-borders = 1`) and `Mutara-Glass` XFWM4 window borders so Top Panel, Whisker Menu, all application window edges/titlebars, Kitty Terminal, Mutara Control Center, Mutara App Center, Dolphin, context menus, notifications, and `mutara-osd` overlays all exhibit cohesive frosted glass and rounded corners.
- Provide a **Desktop Layout** selector in `Mutara Control Center -> Settings` (`Mutara Top Bar` vs `macOS Top + Dock`), requiring a 1-click download of `theme-macos-glass` before `macOS Top + Dock` can be activated.
- Make **`kitty`** the sole pre-installed terminal emulator in MutaraOS.
- Fix **3-finger touchpad gestures** (`Left`/`Right` workspace cycle, `Up` 4-workspace overview, `Down` previous workspace) via XInput `2.4` `XIGrabSwipeGestureBegin` / `XIUngrabSwipeGestureBegin` on `DefaultRootWindow`, with `libinput` `/dev/input/event*` retained only as fallback when XInput `< 2.4`.
- Guarantee `mutara-os-0.4.0-amd64.iso` `< 2,136,997,888` bytes (`2,038 MiB` < `2,147,483,648` GitHub Release limit).

### Non-Goals
- Replacing XFWM4 with KWin, Mutter, or Wayland compositors.
- Bundling `plank` in the base ISO (it must be downloaded on demand via `theme-macos-glass` so the user downloads the theme pack first as requested).

### Anti-Goals
- Running two compositors simultaneously (`xfwm4` `use_compositing` MUST be forced `false` whenever `picom` is running).
- Leaving `picom` or `plank` resident when `RAM Saver` is active (`RAM Saver` suspends `picom`, forces `Solid Slate` opacity `1.0`, and if `plank` is used, disables glass blur/zoom).
- Any emojis, legacy `Mukutist` attribution, or excluded third-party AI companion apps anywhere in code, configs, or docs.

---

## 3. Approaches Considered

1. **Approach A (Selected): On-Demand `picom` Compositor + `Mutara-Glass` XFWM4 + Downloadable `theme-macos-glass` (`plank` + Native `mutara-osd --launchpad` App Grid) + `kitty` + XInput 2.4 Gesture Grab**
   - *Pros:* Genuine rounded corners (`12px`), luminous glass window borders, real `dual_kawase` frosted blur across panels/menus/Kitty/apps, authentic macOS floating dock physics (`plank` `~11 MB` RAM) + zero-extra-daemon C/GTK3 Launchpad grid inside `mutara-osd`, `0 MB` overhead in Solid Slate mode, and `< 2.00 GiB` base ISO.
   - *Cons:* Requires clean GLX-vs-XRender capability detection in `mutara-profile` so QEMU/Xvfb software displays fall back gracefully without GLX errors.
2. **Approach B: Dual `xfce4-panel` (Top + Bottom) + `rofi` Launcher Pack**
   - *Rejected:* Bottom `xfce4-panel` lacks macOS dock icon magnification/auto-sizing ergonomics, and `rofi` styling diverges from native Mutara GTK widgets.
3. **Approach C: `qt5-style-kvantum` + `cairo-dock`**
   - *Rejected:* High RAM/GPU footprint (`~80-110 MB`) on Celeron N4020 + Intel UHD 600.

---

## 4. Detailed Architecture

### 4.1 Centralized Design Tokens & Compiled Artifacts (`design-system/`)

`design-system/build-tokens.py` is extended to compile:
1. **`usr/share/themes/Mutara-Glass/` (GTK3/GTK4 link + translucent XFWM4 glass border theme):**
   - `Mutara-Glass/xfwm4/themerc` + 32-bit RGBA `.png` (and fallback `.xpm`) window decoration assets: smoked translucent titlebar (`rgba(17, 24, 39, 0.72)` active, `rgba(11, 15, 25, 0.66)` inactive), `2px` glass rim (`#334155` active / `#1E293B` inactive) that `picom` `round-borders = 1` + `corner-radius = 12` clips smoothly into rounded MacBook-style window frames, plus crisp circular hover buttons.
2. **Upgraded Frosted-Glass GTK3 & GTK4 Overlays (`usr/share/mutara/design-system/mutara-glass-gtk3.css` & `mutara-glass-gtk4.css`):**
   - **GTK3 (`mutara-glass-gtk3.css`):**
     - `.xfce4-panel, .xfce4-panel.background { background-color: rgba(11, 15, 25, 0.58); border-bottom: 1px solid rgba(148, 163, 184, 0.24); }`
     - `#whiskermenu-window, #whiskermenu-window.background { background-color: rgba(11, 15, 25, 0.66); border: 1px solid rgba(148, 163, 184, 0.28); border-radius: 12px; }`
     - `#whiskermenu-window scrolledwindow, #whiskermenu-window treeview, #whiskermenu-window iconview, #whiskermenu-window entry { background-color: rgba(24, 34, 53, 0.50); }`
     - `menu, .menu, .context-menu, window.popup menu, popover, popover.background, #XfceNotifyWindow { background-color: rgba(17, 24, 39, 0.72); border: 1px solid rgba(148, 163, 184, 0.26); border-radius: 10px; }`
   - **GTK4 (`mutara-glass-gtk4.css`):**
     - Lowers alpha on `.mutara-sidebar` (`0.64`), `.mutara-canvas` (`0.78`), `.mc-sidebar` (`0.64`), `.mc-topbar` (`0.68`), `.mc-workspace` (`0.78`), `.surface-card` / `.mc-card` (`0.72`) with `rgba(148, 163, 184, 0.22)` glass borders so `picom` `dual_kawase` blur diffuses the wallpaper/windows underneath Control Center and App Center while keeping WCAG AA text legibility.
3. **`picom` Configurations (`etc/xdg/mutara/picom-glass-glx.conf` & `etc/xdg/mutara/picom-glass-xrender.conf`):**
   - `picom-glass-glx.conf`: `backend = "glx"; vsync = true; corner-radius = 12; round-borders = 1; blur: { method = "dual_kawase"; strength = 6; background = true; };`
   - `rounded-corners-exclude` excludes fullscreen windows, full-width docked `WINDOW_TYPE_DOCK` (`xfce4-panel` at `y=0, width=screen_width` so the top screen corners don't show black cutouts, while `Plank` floating dock keeps its own crisp rounded glass shelf!), and `mutara-osd` self-shaped popups (`class_g = 'Mutara-osd'`).
   - `blur-background-exclude` excludes `window_type = 'desktop'`, `class_g = 'Plank'`, `class_g = 'Xfce4-screenshooter'`, `_GTK_FRAME_EXTENTS@:c`, and `class_g = 'Mutara-osd'` (since `mutara-osd` renders its own rounded frosted card without rectangular blur bleed).
   - `picom-glass-xrender.conf`: safe software fallback (`backend = "xrender"; corner-radius = 12; shadow = false;`) for headless/Xvfb or no-GL environments.
4. **Kitty Terminal Configurations (`etc/skel/.config/kitty/kitty.conf` & `mutara-glass-active.conf`):**
   - Palette, `JetBrains Mono` `10.5pt`, `window_padding_width 10`, `confirm_os_window_close 0`, `enable_audio_bell no`, `dynamic_background_opacity yes`, `background_opacity 1.0`, and `include mutara-glass-active.conf`.
   - When Glass is active, `mutara-profile sync-ui` writes `background_opacity 0.74` to `~/.config/kitty/mutara-glass-active.conf` (or `background_opacity 1.0` when Solid / `RAM Saver`) and sends `SIGUSR1` to running user `kitty` processes for live reload.
5. **Plank Glass Dock Theme (`usr/share/plank/themes/Mutara-MacGlass/dock.theme` & `usr/share/plank/themes/Mutara-MacSolid/dock.theme`):**
   - Pre-compiled theme definitions (`HorizPadding=6`, `TopPadding=4`, `BottomPadding=4`, `ItemPadding=4`, `IconSize=46`, `Roundness=14`, `FillRgba=17;;24;;39;;168` in Glass / `17;;24;;39;;245` in Solid, `StrokeRgba=148;;163;;184;;72`, `IndicatorSize=5`, `UrgentHueShift=0`) installed into Plank's native `/usr/share/plank/themes/` search path (and mirrored to `~/.local/share/plank/themes/` in user-space sync) so `plank` picks up Mutara's exact tokens immediately without falling back to light defaults.

### 4.2 Desktop Configuration, Downloadable `theme-macos-glass` Pack & Live Orchestrator

1. **`~/.config/mutara/desktop-ui.conf` Schema (C `config_ui.{h,c}` & Rust `config_desktop.rs`):**
   ```ini
   visual_style=solid|glass
   switcher_mode=compact|live_preview
   touchpad_gestures=true|false
   desktop_layout=mutara_top|macos_dock
   ```
   - Defaults: `visual_style=solid`, `switcher_mode=compact`, `touchpad_gestures=true`, `desktop_layout=mutara_top`.
   - If `desktop_layout=macos_dock` is requested in config while `plank` is NOT installed, `resolve_effective` gracefully resolves `effective_layout = mutara_top` so the desktop can never break into a panel-less state.
2. **Downloadable Theme Command `SysAdminCommand::InstallThemeMacosGlass` (`install-theme macos-glass`) in `mutara-sysadmin-helper` & `mutara-profile`:**
   - Dedicated static-allowlist command `mutara-sysadmin-helper install-theme macos-glass` (preserving existing `PackId::ALL` 10-pack invariants in `Software & Updates` while keeping privileged installation strictly inside Polkit):
     - Installs `plank` via `apt-get install -y --no-install-recommends plank` (refreshing APT lists first if needed), writes `/var/lib/mutara/themes/macos-glass.stamp`, and ensures `/etc/udev/rules.d/70-mutara-touchpad-gesture.rules` is installed and triggered.
     - Masks `/etc/xdg/autostart/plank.desktop` (`Hidden=true`) so `plank` NEVER autostarts on its own unless `desktop_layout=macos_dock` is active in `mutara-profile sync-ui`!
   - Also exposed in CLI as `mutara-profile install theme-macos-glass`.
   - In `Mutara Control Center -> Settings -> Desktop Appearance & Multitasking`:
     - Adds a 4th compact row **`Panel & App Menu`**:
       - Left button: **`Mutara Top Bar`**
       - Right button:
         - When `/usr/bin/plank` (or test override `MUTARA_MACOS_PACK_INSTALLED`) is NOT present: **`Download macOS Pack`** (triggers `pkexec /usr/libexec/mutara-sysadmin-helper install-theme macos-glass` asynchronously, updates button to **`macOS Top + Dock`**, and activates the layout upon completion!).
         - When installed: **`macOS Top + Dock`** (switches layout instantaneously via `desktop-ui.conf` + `mutara-osd --apply-desktop-style`!).
3. **`mutara-profile sync-ui` Live State Machine:**
   - Resolves `eff_style` (`solid` | `glass`, forced `solid` under `ram-saver`), `eff_switcher` (`compact` | `live_preview`), and `eff_layout` (`mutara_top` | `macos_dock`, requires `command -v plank`).
   - **Stylesheets & Kitty:** Atomically updates `~/.config/gtk-3.0/mutara-glass-active.css`, `~/.config/gtk-4.0/mutara-glass-active.css`, `~/.config/qt5ct/qt5ct.conf` (`mutara-glass-dark.qss` vs `mutara-slate-dark.qss`), and `~/.config/kitty/mutara-glass-active.conf` (+ `pkill -USR1 -u "$(id -u)" -x kitty`).
   - **Compositor & Window Borders:**
     - If `eff_style == "glass"`: sets `xfwm4` `/general/use_compositing = false`, switches `xfwm4` `/general/theme = Mutara-Glass`, and starts `picom` (testing GLX support once, falling back to `picom-glass-xrender.conf` if GLX unavailable).
     - Else (`eff_style == "solid"`): stops user `picom` (`0 MB`), switches `xfwm4` `/general/theme = Mutara-Dark`, and sets `xfwm4` `/general/use_compositing = true` ONLY if `eff_switcher == "live_preview"` (otherwise `false`).
   - **Panel & Dock Layout (`mutara_top` vs `macos_dock`):**
     - Properly resets `/panels/panel-1/background-rgba` (`xfconf-query -r` then `-n -a -t double -s R -t double -s G -t double -s B -t double -s A` with `A=0.58` for Glass, `A=1.0` for Solid) and toggles GTK theme reload so `xfce4-panel` updates live without stale `<<UNSUPPORTED>>` types.
     - **`mutara_top`:** stops `plank` (`0 MB`), configures `panel-1` (`size=32`, plugins `[1,2,3,4,5,6,7,8,9,10]` = Whisker + Tasklist + Pager + Systray + Audio + Power + Clock).
     - **`macos_dock`:** configures `panel-1` as a slim `28px` macOS Top Status Bar (plugins `[11,4,5,6,7,8,9,10]` where `plugin-11` is a compact Launchpad launcher button, tasklist omitted from top bar, clock & status icons clean on top), seeds `~/.config/plank/dock1/launchers/` (Launchpad, Dolphin, Kitty, Firefox, Mutara App Center, Mutara Control Center) + `dconf` `/net/launchpad/plank/docks/dock1/` (`theme='Mutara-MacGlass'` or `'Mutara-MacSolid'`, `icon-size=46`, `zoom-enabled=true` in Glass / `false` in RAM Saver, `zoom-percent=130`, `hide-mode='intelligent'`), and starts `plank` if not already running.

### 4.3 Native `Mutara Launchpad` App Grid in `mutara-osd` (`apps/mutara-osd/src/launchpad.{h,c}`)

- Built directly into `mutara-osd` (`0 MB` extra resident daemon; widgets/icons loaded on open or cached lightly and hidden on close):
  - CLI & IPC trigger: `mutara-osd --launchpad` (`MUTARA_IPC_CMD_LAUNCHPAD = 3L`) and `mutara-osd --app-menu` (used by `<Alt>F1` and solo `Super` key tap in `on_xi_io_ready`):
    - `eff_layout == MUTARA_LAYOUT_MACOS_DOCK` -> toggles `Mutara Launchpad`
    - `eff_layout == MUTARA_LAYOUT_MUTARA_TOP` -> runs `xfce4-popup-whiskermenu`
  - UI & Interaction:
    - Centered large floating/fullscreen macOS Launchpad frosted-glass canvas (`min(1040px, 88% monitor width) x min(640px, 82% monitor height)`, `20px` corner radius, blurred backdrop in Glass mode / Deep Slate `#0B0F19` in Solid mode).
    - Top search capsule (`Search applications...`, auto-focused so typing immediately filters apps by name, generic name, or keywords) + category filter pills (`All`, `System`, `Development`, `Internet`, `Utilities`, `Media`).
    - `6 x 4` paginated icon grid (`48px` vector/app icons + crisp 2-line ellipsized titles) with page dots at the bottom, arrow-key + `Enter` launch, `PageUp`/`PageDown`/scroll wheel pagination, `Escape` or outside-click close.
    - Preview flag for automated visual QA: `mutara-osd --preview-launchpad <glass|solid> <out.png>`.

### 4.4 Unprivileged XInput 2.4 Touchpad Gesture Engine (`apps/mutara-osd/`)

- In `apps/mutara-osd/src/main.c` (`start_super_tap_watch` & `sync_xi_swipe_grab`):
  - Negotiate `XIQueryVersion(xdpy, &major, &minor)` with `major = 2, minor = 4`.
  - When `major >= 2 && minor >= 4`:
    - Add helper `sync_xi_swipe_grab(MutaraOsdApp *app, bool enable)` calling `XIGrabSwipeGestureBegin` (`XIAllMasterDevices`, `DefaultRootWindow(xdpy)`, `GrabModeAsync`, `GrabModeAsync`, `False`, mask `{XI_GestureSwipeBegin, XI_GestureSwipeUpdate, XI_GestureSwipeEnd}`, `1`, `&XIGrabModifiers{XIAnyModifier, 0}`) when `enable == true`, and `XIUngrabSwipeGestureBegin` when `enable == false`.
    - Handle `XI_GestureSwipeBegin` (`30`), `XI_GestureSwipeUpdate` (`31`), and `XI_GestureSwipeEnd` (`32`) in `on_xi_io_ready`: read `const XIGestureSwipeEvent *gsw = (const XIGestureSwipeEvent *)ev.xcookie.data;` (`int fingers = gsw->detail;`, `double dx = gsw->delta_unaccel_x;`, `double dy = gsw->delta_unaccel_y;`, `bool cancelled = (gsw->flags & XIGestureSwipeEventCancelled) != 0;`) and feed directly into `app->xi_swipe_tracker` -> `on_gesture_action`!
    - Skip starting `libinput` `/dev/input/event*` `gesture_watcher` when `app->xi_has_swipe_grab` is true so events are never processed twice and `/dev/input` `EACCES` errors never occur.

### 4.5 Base Rootfs Trim & Sub-2.00 GiB ISO Budget (`scripts/02`, `03`, `05` & `tests/test_iso_verify.sh`)

- In `scripts/02-debloat-and-base.sh` & `scripts/03-build-apps-in-chroot.sh`:
  - Install `kitty` and `picom` (`--no-install-recommends`).
  - Purge `xfce4-terminal` plus unused leftover bloat packages if present in `squashfs-root`: `libwebkit2gtk-4.0-37`, `libwebkit2gtk-4.1-0`, `libjavascriptcoregtk-4.0-18`, `libjavascriptcoregtk-4.1-0`, `libqt5webkit5`, `libllvm13`, `libicu-dev`, `mythes-*`, `libpinyin-data`, `ibus-data`, followed by `apt-get autoremove --purge -y` and `apt-get clean`.
- In `scripts/05-pack-iso.sh`:
  - Lower the automatic XZ `1 MiB` (`-comp xz -b 1M -Xbcj x86 -Xdict-size 100%`) fallback trigger from `2,202,009,600` down to **`1,910,000,000`** bytes of `filesystem.squashfs` (so `squashfs + 141 MB initrd + 15 MB kernel + 10 MB EFI` always lands `< 2,080,000,000` bytes, well under GitHub's `2,147,483,648`-byte hard limit!).
- In `tests/test_iso_verify.sh`:
  - Enforce default `MAX_BYTES=2136997888` (`2,038 MiB` < `2,147,483,648`).

---

## 5. Builder Decisions & Invariants

- **Live Session Safety:** Deploying to `:0` must work cleanly in user-space (`~/.local/bin`, `~/.local/share`, `~/.config`) for testing, while system-wide packages (`kitty`, `picom`, `plank` via `theme-macos-glass`) install cleanly via `apply-live-osd-system.sh` / Polkit helper and in the ISO build chroot.
- **XFCE Panel Array Typing:** Always remove `/panels/panel-1/background-rgba` (`xfconf-query -r`) before creating it with `-n -a -t double -s ... -t double -s ... -t double -s ... -t double -s ...` so `xfconfd` stores a valid `GPtrArray` of 4 `G_TYPE_DOUBLE` values instead of `<<UNSUPPORTED>>`.
- **Launcher Isolation:** `Mutara-Icons` adds a dedicated pure-vector `mutara-launchpad.svg` (`scalable/apps/mutara-launchpad.svg`) used by `mutara-launchpad.desktop` (`NoDisplay=true` in Whisker so it doesn't clutter app lists while appearing cleanly on the macOS Dock and Top Status Bar).
