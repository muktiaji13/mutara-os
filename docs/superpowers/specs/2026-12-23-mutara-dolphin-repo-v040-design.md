# MutaraOS v0.4.0 — Desktop UX Bug Fixes, Native Wi-Fi Flyout, Dolphin Slate UI & Professional Repository Design

**Date:** 2026-12-23  
**Branch Target:** `feat/mutara-os-v0.3.0` -> `main` (release tag `v0.4.0`)  
**Status:** Approved

---

## 1. Intent & Why

Before bumping MutaraOS from `v0.3.0` to `v0.4.0` and building a new release ISO, a live desktop UX and bug audit uncovered concrete usability flaws alongside the planned Dolphin theme overhaul and GitHub repository upgrade:

1. **Confusing Internet / Wi-Fi Menu UX & Invisible GTK3 Menu Checkmarks:**
   - `nm-applet` displays a legacy `GtkCheckMenuItem` always labeled `"Enable Wi-Fi"` even when Wi-Fi is already ON, and clutters the menu with virtual container bridges (`docker0`, `pterodactyl0`, `lxcbr0`, `vh0`).
   - Compounding this, `Mutara-Dark/gtk-3.0/gtk.css` never styled `menuitem check`, `menuitem radio`, `menuitem:disabled`, or `menuitem arrow` (and cleared `background-image` on `checkbutton check` without setting `-gtk-icon-source`), making checkmarks `[✓]` and active Wi-Fi radio dots **100% invisible** across all GTK3 menus (`nm-applet`, PulseAudio `"Mute audio"`, XFCE panel, Mousepad, Terminal) while highlighting non-clickable disabled section headers in bright blue on hover.
2. **Additional Desktop UX Bugs Found in Audit:**
   - **Broken Laptop Window Snapping (`xfce4-keyboard-shortcuts.xml`):** Only `<Super>KP_Left`/`KP_Right` (Numpad) were bound — standard `<Super>Left` / `<Super>Right` / `<Super>Up` / `<Super>Down` arrow snapping does nothing on numpad-less laptops (such as VivoBook 14"), and `KP_Up`/`KP_Down` were inverted (`KP_Up` -> `tile_down_key`).
   - **Dolphin `"Open Terminal Here"` (`Shift+F4`) Failure (`kdeglobals`):** Missing `TerminalApplication=xfce4-terminal` under `[General]` causes Dolphin to invoke `/usr/bin/konsole` (not installed) and fail.
   - **`.deb` Double-Click Hijacked by Archive Manager (`mimeapps.list`):** `mutara-app-center <file.deb>` already implements a verified `.deb` installer dialog, yet `mimeapps.list` omitted `application/vnd.debian.binary-package` and `application/x-deb`.
   - **Missing Native Image Viewer:** Neither `ristretto`, `feh`, nor `eog` is installed, forcing `.png`/`.jpg`/`.webp` files opened in Dolphin into Firefox or an app-chooser prompt.
   - **Unmasked `geoclue-demo-agent.desktop` Autostart:** Left enabled in `/etc/xdg/autostart/`.
3. **KDE Dolphin Visual Gap:** Dolphin currently runs with plain `qt5ct` `Fusion` bevels (`stylesheets=@Invalid()`) and `Papirus-Dark` bright blue/multi-colored fallback icons instead of matching `mutara-files` Slate UI and `Mutara-Icons`.
4. **Repository & Version Presentation (`0.3.0` -> `0.4.0`):** GitHub About/topics are empty, root `LICENSE`, `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, and `.github/` CI/templates are missing, and OS metadata still reads `0.3.0`.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
1. **Desktop UX & Internet Menu Overhaul (Phase 1):**
   - Fix GTK3 & GTK4 CSS menu checkmarks, radios, disabled headers, and submenu arrows globally in `design-system/build-tokens.py` + `svg_catalog.py`.
   - Add a native **Mutara Wi-Fi & Network Quick Flyout** inside `mutara-osd` (`0 MB` extra daemon) featuring explicit **`Disable Wi-Fi`** (when ON) / **`Enable Wi-Fi`** (when OFF) toggle text, filtered real network status (hiding `docker*`/`lxc*`/`pterodactyl*`/`veth*` bridge clutter, showing active SSID + IPv4 + optional VPN/Tailscale pill), 1-click saved network connect + inline password entry for new secured networks via async `nmcli`, and quick buttons for `Rescan`, `Advanced` (`nm-connection-editor`), and `Network Monitor`; hide duplicate `nm-applet` tray autostart (`Hidden=true`).
   - Fix `<Super>Left`/`Right`/`Up`/`Down` window snapping + inverted `KP_Up`/`KP_Down`, Dolphin `TerminalApplication=xfce4-terminal`, `.deb` & archive/image `mimeapps.list` associations, lightweight `ristretto` image viewer integration in base scripts, and `geoclue-demo-agent.desktop` autostart masking.
2. **Dolphin Slate UI & Expanded `Mutara-Icons` (Phase 2 — Approach A):**
   - Compile `mutara-slate-dark.qss` and `mutara-glass-dark.qss` from `design-system/tokens.json` (synced via `mutara-profile sync-ui`, compatible with both system `/usr/share/qt5ct/qss/` and user `~/.config/qt5ct/qss/`) so Dolphin matches `mutara-files` (`#0B0F19` canvas/URL capsule, `#111827` sidebars/toolbars/tabs, `#182235` buttons, `2px` `#3B82F6` active tab underline, rounded pill selections, `6px` slim scrollbars).
   - Switch `kdeglobals` and `qt5ct.conf` to `Mutara-Icons` (`Inherits=Papirus-Dark,Adwaita,hicolor`) and expand `Mutara-Icons` pure-vector SVGs for all Folders/Places, Drives/Trash, Core MIME Types, and Dolphin toolbar actions.
3. **Professional Repository & `v0.4.0` Release Readiness (Phase 3 & 4):**
   - Bump OS distro version to `0.4.0` across `os-release`, `lsb-release`, `tokens.json`, `build-tokens.py`, `boot_assets.py`, ISO scripts (`03`..`07`), and test suites.
   - Add root `LICENSE` (`GPL-3.0`), rewritten `README.md`, `CHANGELOG.md` (`v0.1.0`..`v0.4.0`), `CONTRIBUTING.md`, `SECURITY.md`, and `.github/` (`workflows/ci.yml`, issue/PR templates).
   - Provide verified `sudo` ISO build commands + `gh repo edit` / tag / `v0.4.0` ISO release commands.

### Non-Goals & Anti-Goals
- No `qt5-style-kvantum` or `breeze-icon-theme` bloat.
- No pre-bundling of optional Mutara APT apps (`mutara-files`, `mutara-remote`, `mutara-pterodactyl`, `rust-gravity`) into base ISO.
- No bump of standalone app crate versions (`mutara-control-center` `0.3.3`, `mutara-app-center` `0.3.0`) that publish independent `.deb` packages.
- Strict exclusion of any third-party experimental AI companion package, zero emojis in code/assets/overlay, zero `Mukutist` attribution, and zero autonomous `sudo` or `git push`.

---

## 3. Approaches Considered

### Dolphin Styling (Operator Selected Approach A)
- **Approach A (Selected):** Native `qt5ct` + Breeze/Fusion-compatible `mutara-slate-dark.qss` (+ `mutara-glass-dark.qss`) compiled from `tokens.json` + expanded `Mutara-Icons` SVG catalog (`0 MB` extra engine overhead).
- **Approach B (Rejected):** `qt5-style-kvantum` SVG theme engine (adds APT package size and extra widget engine overhead).

### Internet / Wi-Fi Tray Menu UX
- **Combined Approach (Proposed):**
  1. Fix GTK3 `menuitem check`/`radio`/`disabled`/`arrow` CSS in `Mutara-Dark` so every GTK3 menu renders crisp visible checkmarks and non-hoverable headers; **and**
  2. Integrate a native **Mutara Wi-Fi Quick Flyout** into `mutara-osd` (`src/wifi_popup.{h,c}`) with explicit **`Disable Wi-Fi`** / **`Enable Wi-Fi`** toggle button, filtered SSID list, inline WPA2/WPA3 password prompt, and solid/frosted-glass card parity with the Brightness popup, while masking `nm-applet` autostart (`nm-connection-editor` stays available via the `Advanced` button).
  - *Why both:* Fixing GTK3 CSS repairs checkmarks across the whole OS (PulseAudio, Mousepad, XFCE menus), while the `mutara-osd` Wi-Fi flyout directly solves `nm-applet`'s static `"Enable Wi-Fi"` wording, container-bridge clutter, and dated UX at `0 MB` extra daemon cost.

---

## 4. Architecture & Component Breakdown

### 4.1 Phase 1 — Internet Menu & Desktop UX Bug Fixes
1. **GTK3 & GTK4 Menu / Control CSS (`design-system/svg_catalog.py`, `design-system/build-tokens.py`):**
   - Add stroke-free symbolic SVGs `object-select-symbolic.svg`, `pan-end-symbolic.svg`, `pan-down-symbolic.svg`, `pan-up-symbolic.svg`, `pan-start-symbolic.svg`, `network-wireless-signal-excellent-symbolic.svg` (and good/ok/weak/none/offline + lock symbolic icons) into `Mutara-Icons`.
   - Style `menuitem check`, `menuitem radio`, `checkbutton check`, `radiobutton radio` (`16x16`, `@bg_primary` resting, `@accent_primary` `:checked` with `-gtk-icon-source: -gtk-icontheme("object-select-symbolic")` for check and inner pill/dot for radio), `menuitem:disabled` / `menuitem:disabled:hover` (`color: @fg_disabled; background-color: transparent;`), and `menuitem arrow` (`-gtk-icon-source: -gtk-icontheme("pan-end-symbolic")`).
2. **Native Wi-Fi Quick Flyout in `mutara-osd` (`apps/mutara-osd/src/wifi_popup.{h,c}`, `main.c`):**
   - Pure C11 + GTK3 popup anchored below the top panel systray icon (matching `mutara_compute_popup_position` and `mutara_paint_surface_card` Solid/Frosted-Glass rendering).
   - Pure helper module (`wifi_core` / `wifi_popup`) with unit-tested `nmcli -t -e yes` output parsers (handling escaped `\:` and `\\` in SSIDs, deduplicating BSSIDs by strongest signal per SSID, filtering out virtual `docker*`, `pterodactyl*`, `lxcbr*`, `veth*`, `br-*`, `virbr*`, `lo` interfaces while surfacing active `wifi`, `ethernet`, and `tun`/`wireguard` VPN badges).
   - Non-blocking `GSubprocess` execution for `nmcli radio wifi on|off`, `nmcli device wifi list --rescan auto|yes`, `nmcli connection up id <SSID>` / `nmcli device wifi connect <SSID> [password <PASS>]`, and `nmcli device disconnect <IFACE>`.
   - Header displays current state (`Wi-Fi Connected` / `Wi-Fi On` / `Wi-Fi Off`) and a primary toggle button whose label dynamically switches between **`Disable Wi-Fi`** (when enabled) and **`Enable Wi-Fi`** (when disabled).
   - Mask `nm-applet` autostart via `rootfs-overlay/etc/skel/.config/autostart/nm-applet.desktop` (`Hidden=true`) and `/etc/xdg/autostart/nm-applet.desktop` handling in `02-debloat-and-base.sh` so only one clean Wi-Fi tray icon runs.
3. **Desktop Shortcut, Dolphin Terminal, MIME & Viewer Fixes:**
   - `xfce4-keyboard-shortcuts.xml`: bind `<Super>Left` -> `tile_left_key`, `<Super>Right` -> `tile_right_key`, `<Super>Up` -> `maximize_window_key`, `<Super>Down` -> `tile_down_key`, and fix `<Super>KP_Up` -> `tile_up_key`, `<Super>KP_Down` -> `tile_down_key`.
   - `rootfs-overlay/etc/xdg/kdeglobals` & `etc/skel/.config/kdeglobals`: add `TerminalApplication=xfce4-terminal` under `[General]`.
   - `rootfs-overlay/etc/skel/.config/mimeapps.list`: map `application/vnd.debian.binary-package` & `application/x-deb` -> `org.mutara.AppCenter.desktop;`, archives (`.zip`, `.tar.gz`, `.tar.xz`, `.tar.zst`, `.7z`, `.rar`) -> `org.gnome.FileRoller.desktop;`, and images (`.png`, `.jpeg`, `.gif`, `.webp`, `.bmp`, `.svg+xml`) -> `org.xfce.ristretto.desktop;`.
   - `scripts/02-debloat-and-base.sh` & `tests/test_rootfs_audit.sh`: add `ristretto` (`--no-install-recommends`) and mask `geoclue-demo-agent.desktop` (`rootfs-overlay/etc/skel/.config/autostart/geoclue-demo-agent.desktop` with `Hidden=true`).

### 4.2 Phase 2 — Dolphin Slate UI & Enriched `Mutara-Icons`
- Compile `usr/share/qt5ct/colors/Mutara-Slate-Dark.conf`, `usr/share/qt5ct/qss/mutara-slate-dark.qss`, and `usr/share/qt5ct/qss/mutara-glass-dark.qss` from `design-system/tokens.json`.
- Expand `Mutara-Icons` (`index.theme` directories: `scalable/apps,scalable/places,scalable/mimetypes,scalable/devices,scalable/actions,scalable/status`) with cohesive Slate `#243247`/`#182235` + Electric Blue `#3B82F6` / Cyan `#06B6D4` vector SVGs for all standard user folders, drives, trash, common file types, and Dolphin toolbar actions.
- Configure `kdeglobals` & `qt5ct.conf` to use `Mutara-Icons` and `mutara-slate-dark.qss` (with `mutara-profile sync-ui` dynamically switching between `mutara-slate-dark.qss` and `mutara-glass-dark.qss`, falling back cleanly to `~/.config/qt5ct/qss/` when user-deployed without `sudo`).
- Deploy live to `~/.config` / `~/.local/share/icons/Mutara-Icons` on `:0` and capture live Dolphin + Wi-Fi flyout QA screenshots (`qa-dolphin-mutara-slate.png`, `qa-wifi-flyout.png`).

### 4.3 Phase 3 & 4 — `v0.4.0` Version Sync, Professional Repo & ISO Release Handoff
- Synchronize `0.4.0` across `os-release`, `lsb-release`, `tokens.json`, `build-tokens.py`, `boot_assets.py`, `03`..`07` scripts, and test suites (`test_design_system.py`, `test_v030_overlay_scripts.sh`, `test_rootfs_audit.sh`, `test_iso_verify.sh`).
- Create root `LICENSE` (`GPL-3.0`), comprehensive `README.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, `.github/workflows/ci.yml`, `.github/ISSUE_TEMPLATE/{bug_report.md,feature_request.md}`, and `.github/pull_request_template.md`.
- Merge into local `main` after full regression verification, then deliver copy-paste commands for incremental HDD ISO build (`mutara-os-0.4.0-amd64.iso`), `gh repo edit` (About + topics), `git push`, and `gh release create v0.4.0`.
