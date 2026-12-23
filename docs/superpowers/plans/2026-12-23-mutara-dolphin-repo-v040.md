# MutaraOS v0.4.0 Desktop UX, Dolphin Slate UI & Professional Repository Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix the 7 audited MutaraOS desktop UX bugs (including replacing `nm-applet`'s confusing tray menu with a native `mutara-osd` Wi-Fi Quick Flyout and fixing invisible GTK3 menu checkmarks), style KDE Dolphin and `Mutara-Icons` to match Mutara's Slate UI, upgrade the repository to professional `v0.4.0` standards, and prepare verified ISO build & GitHub release commands.

**Architecture:** We extend `mutara-osd` (C11 + GTK3) with an async `nmcli`-backed Wi-Fi tray icon and Solid/Frosted-Glass flyout (`0 MB` extra daemon), compile GTK3 menu checkmark fixes, Qt5 `mutara-slate-dark.qss` / `mutara-glass-dark.qss`, and expanded pure-vector `Mutara-Icons` directly from `design-system/tokens.json` (`0.4.0`), synchronize declarative XFCE/KDE/MIME configs and `0.4.0` build scripts in `rootfs-overlay/` and `scripts/`, visually verify on live `:0`, and add complete open-source governance, CI, and `v0.4.0` documentation at the repository root.

**Tech Stack:** C11, GTK3, Cairo, GLib/GIO (`GSubprocess`), Python 3 (`build-tokens.py`, `svg_catalog.py`), Qt5 (`qt5ct` QSS + `kdeglobals`), XFCE 4 (`xfconf`), Bash, GitHub Actions YAML.

**Spec:** `/mnt/hdd/home/mukti/Projects/MutaraOS/docs/superpowers/specs/2026-12-23-mutara-dolphin-repo-v040-design.md`

## Global Constraints

- Repository root is `/mnt/hdd/home/mukti/Projects/MutaraOS`; all temporary/build/QA files must live under `/mnt/hdd/home/mukti/.cache/mutara-build/` (`CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1`).
- Strict zero emojis anywhere in source code, scripts, SVGs, stylesheets, configs, or documentation.
- Strict identity hygiene: author `Mukti <theyogapratama87@gmail.com>`, zero `Mukutist` attribution, zero excluded third-party AI companion entries (`bundled_catalog_excludes_aland_and_passes_validation` invariant preserved).
- No `qt5-style-kvantum` or `breeze-icon-theme`; `Mutara-Icons` must preserve `Inherits=Papirus-Dark,Adwaita,hicolor`.
- Standalone app crate versions (`mutara-control-center` `0.3.3`, `mutara-app-center` `0.3.0`, `mutara-files` `0.3.0`, `mutara-remote` `0.3.0`) remain unchanged while OS distro metadata bumps to `0.4.0`.
- Never execute `sudo`, `git push`, `gh repo edit`, or `gh release create` autonomously; hand privileged build and GitHub commands to the operator at the end.

## Review Focus

1. **Escaped or duplicate `nmcli -t -e yes` Wi-Fi scan rows:** SSIDs containing escaped colons (`Cafe\:5G`), backslashes (`Lab\\Net`), blank hidden SSIDs, or multiple BSSIDs per SSID must unescape accurately without splitting mid-SSID, drop empty SSIDs, and deduplicate keeping the highest signal percentage per SSID (tested in Task 1 `test_wifi_core.c`).
2. **Container/virtual bridge clutter & dynamic toggle wording:** `nmcli` device listings containing `docker0`, `pterodactyl0`, `lxcbr0`, `veth*`, `br-*`, `virbr*`, `vh*`, and `lo` must be filtered out of primary network cards while keeping real `wifi`, `ethernet`, and active `tun`/`wireguard` VPN indicators, and the toggle button label must read `"Disable Wi-Fi"` when radio is enabled vs `"Enable Wi-Fi"` when disabled (tested in Task 1 `test_wifi_core.c`).
3. **Stroke-free GTK symbolic SVG recoloring & valid GTK3/GTK4 CSS:** Every `*-symbolic.svg` in `Mutara-Icons` must omit `stroke=` attributes so `GtkSymbolicPaintable` recolors cleanly, and `Mutara-Dark/gtk-3.0/gtk.css` must define `menuitem check`, `menuitem radio`, `menuitem:disabled`, and `menuitem arrow` while passing headless `Gtk.CssProvider` parsing with zero errors (tested in Task 2 `tests/test_design_system.py`).
4. **Non-sudo QSS fallback & symlink safety in `mutara-profile sync-ui`:** `mutara-profile sync-ui` must refuse symlinked `qt5ct.conf`, resolve `/usr/share/qt5ct/qss/mutara-{slate,glass}-dark.qss` first with fallback to `${HOME}/.config/qt5ct/qss/mutara-{slate,glass}-dark.qss`, and force `mutara-slate-dark.qss` under `ram-saver` (tested in Task 3 `tests/test_v030_overlay_scripts.sh`).
5. **Complete `0.4.0` version alignment & zero-slop repo hygiene:** `os-release`, `lsb-release`, `tokens.json`, `grub.cfg`, `branding.desc`, `05-pack-iso.sh`, `README.md`, `CHANGELOG.md`, and `.github/workflows/ci.yml` must contain zero stale `0.3.0` distro version assertions, zero emojis, and valid YAML syntax (tested in Tasks 2, 3, and 5).

---

### Task 1: Native Wi-Fi & Network Quick Flyout in `mutara-osd`

**Files:**
- Create: `apps/mutara-osd/src/wifi_core.h`
- Create: `apps/mutara-osd/src/wifi_core.c`
- Create: `apps/mutara-osd/src/wifi_popup.h`
- Create: `apps/mutara-osd/src/wifi_popup.c`
- Create: `apps/mutara-osd/tests/test_wifi_core.c`
- Modify: `apps/mutara-osd/Makefile`
- Modify: `apps/mutara-osd/src/main.c`

**Interfaces:**
- Consumes: `MutaraVisualStyle`, `mutara_compute_popup_position` (`osd_core.h`), `mutara_paint_surface_card`, `mutara_capture_frosted_backdrop`, `mutara_apply_rounded_window_shape`, `mutara_get_active_monitor_geometry` (`x11_windows.h`).
- Produces:
  - `const char *mutara_wifi_toggle_button_label(bool wifi_enabled)` -> `"Disable Wi-Fi"` or `"Enable Wi-Fi"`.
  - `bool mutara_wifi_is_ignored_interface(const char *ifname, const char *iftype)` -> `true` for `lo`, `docker*`, `pterodactyl*`, `lxcbr*`, `veth*`, `br-*`, `virbr*`, `vh*`, `bridge`, `loopback`, `dummy`.
  - `bool mutara_wifi_parse_radio(const char *line, bool *out_enabled)`
  - `int mutara_wifi_parse_devices(const char *text, MutaraNetDeviceSummary *out_summary)`
  - `int mutara_wifi_parse_scan_list(const char *text, const char *const *saved_ssids, int saved_count, MutaraWifiAp *out_aps, int max_aps)`
  - `int mutara_wifi_parse_saved_connections(const char *text, char out_ssids[][128], int max_ssids)`
  - `MutaraWifiPopup *mutara_wifi_popup_create(void)` / `void mutara_wifi_popup_destroy(MutaraWifiPopup *wp)` / `void mutara_wifi_popup_toggle(MutaraWifiPopup *wp, MutaraVisualStyle style, bool has_icon_rect, GdkRectangle icon_rect)` / `void mutara_wifi_popup_set_style(MutaraWifiPopup *wp, MutaraVisualStyle style)` / `void mutara_wifi_popup_populate_preview_mock(MutaraWifiPopup *wp, MutaraVisualStyle style, bool wifi_enabled)`.
  - CLI preview flag in `mutara-osd`: `--preview-wifi-popup <glass|solid> <on|off> <out.png>`.

- [ ] **Step 1: Write failing unit tests for `wifi_core` (`nmcli` escaped parsing, bridge filtering, deduplication, and toggle labels)**

Create `apps/mutara-osd/tests/test_wifi_core.c` asserting:
- `strcmp(mutara_wifi_toggle_button_label(true), "Disable Wi-Fi") == 0` and `strcmp(mutara_wifi_toggle_button_label(false), "Enable Wi-Fi") == 0`.
- `mutara_wifi_parse_devices` filters `docker0:bridge:connected:docker0`, `pterodactyl0:bridge:connected:pterodactyl0`, `lxcbr0:bridge:connected:lxcbr0`, `vh0:ethernet:unmanaged:`, `lo:loopback:unmanaged:`, while recording `wlan0:wifi:connected:Bamboe_Range` as primary Wi-Fi (`wifi_device="wlan0"`, `active_ssid="Bamboe_Range"`) and `tailscale0:tun:connected (externally):tailscale0` as `vpn_active=true` (`vpn_name="tailscale0"`).
- `mutara_wifi_parse_scan_list` unescapes `*:Cafe\:5G\\Guest:WPA2:84` -> `in_use=true`, `ssid="Cafe:5G\Guest"`, `secured=true`, `signal=84`, drops blank SSID rows (`: :WPA2:40`), deduplicates repeated SSIDs keeping the higher signal (`88` over `52`), marks `is_saved=true` when matched in `saved_ssids`, and sorts active/strongest networks first.

Wire `test_wifi_core` into `apps/mutara-osd/Makefile` `test` target.

- [ ] **Step 2: Run `make -C apps/mutara-osd test` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && make -C apps/mutara-osd test`
Expected: FAIL (missing `src/wifi_core.h` / `src/wifi_core.c`).

- [ ] **Step 3: Implement `wifi_core.{h,c}`, `wifi_popup.{h,c}`, and integrate Wi-Fi tray icon + `--preview-wifi-popup` in `main.c` & `Makefile`**

Key implementation decisions:
- `MutaraWifiPopup` uses a `320px`-wide Solid/Frosted-Glass popup window (`GTK_WINDOW_TOPLEVEL` with `GDK_WINDOW_TYPE_HINT_POPUP_MENU` / `focus-out-event` + `Escape` auto-hide + outside click dismissal, matching `popup_win` in `main.c` while allowing `GtkEntry` typing for inline Wi-Fi passwords).
- All `nmcli` invocations run asynchronously via `g_subprocess_newv` (`G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE`) with explicit `argv` arrays (zero `system()` or shell string interpolation).
- Header row shows status title (`Wi-Fi: Bamboe_Range`, `Wi-Fi On`, or `Wi-Fi Off`) + primary action button labeled via `mutara_wifi_toggle_button_label(wifi_enabled)` (`"Disable Wi-Fi"` when enabled, `"Enable Wi-Fi"` when disabled).
- Active network strip shows SSID, signal percentage, optional `VPN: tailscale0` pill, and `Disconnect` button.
- Scrollable network list (`max 240px` height) shows up to 16 deduplicated APs with signal strength badge, lock tag (`WPA` / `Open`), `Connected` / `Saved` pill; clicking a saved or open network triggers `nmcli connection up id <SSID>` (fallback `nmcli device wifi connect <SSID>`), while clicking an unsaved secured network reveals an inline password `GtkEntry` (`visibility=FALSE` + `Show` toggle) and `Connect` button (`nmcli device wifi connect <SSID> password <PASS>`).
- Footer row provides `Rescan`, `Advanced` (`nm-connection-editor`), and `Monitor` (`mutara-control-center --page network-monitor`).
- `main.c` creates `app.wifi_tray_icon` (`mutara-osd-network`, crisp 16px Cairo vector Wi-Fi signal icon updated every 8s via lightweight async state refresh + immediately on popup open/action) and handles `--preview-wifi-popup <glass|solid> <on|off> <out.png>`.

- [ ] **Step 4: Run `mutara-osd` unit tests, release build, preview render, and X11 E2E suite**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS && \
make -C apps/mutara-osd test release && \
NO_AT_BRIDGE=1 xvfb-run -a /mnt/hdd/home/mukti/.cache/mutara-build/tmp/mutara-osd-build/mutara-osd \
  --preview-wifi-popup glass on /mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/qa-wifi-flyout-glass.png && \
NO_AT_BRIDGE=1 xvfb-run -a /mnt/hdd/home/mukti/.cache/mutara-build/tmp/mutara-osd-build/mutara-osd \
  --preview-wifi-popup solid off /mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/qa-wifi-flyout-off.png && \
bash apps/mutara-osd/tests/test_osd_x11_e2e.sh
```
Expected: `ALL MUTARA-OSD CORE TESTS PASSED.`, `ALL MUTARA-OSD X11 CACHE TESTS PASSED.`, `ALL MUTARA-OSD WIFI CORE TESTS PASSED.`, `ALL MUTARA-OSD X11 E2E TESTS PASSED.`, and both PNGs written cleanly.

- [ ] **Step 5: Commit Task 1**

```bash
git add apps/mutara-osd/Makefile apps/mutara-osd/src/wifi_core.h apps/mutara-osd/src/wifi_core.c \
  apps/mutara-osd/src/wifi_popup.h apps/mutara-osd/src/wifi_popup.c apps/mutara-osd/src/main.c \
  apps/mutara-osd/tests/test_wifi_core.c
git commit -m "feat(osd): add native Wi-Fi quick flyout with explicit Disable/Enable toggle and bridge filtering"
```

---

### Task 2: Design System v0.4.0 — GTK3 Menu Checkmarks, Dolphin `Mutara-Slate-Dark.qss` & Enriched `Mutara-Icons`

**Files:**
- Modify: `design-system/tokens.json`
- Modify: `design-system/svg_catalog.py`
- Modify: `design-system/build-tokens.py`
- Modify: `design-system/boot_assets.py`
- Modify: `tests/test_design_system.py`

**Interfaces:**
- Produces compiled artifacts under `--out-dir`:
  - `usr/share/qt5ct/colors/Mutara-Slate-Dark.conf`
  - `usr/share/qt5ct/qss/mutara-slate-dark.qss`
  - `usr/share/qt5ct/qss/mutara-glass-dark.qss`
  - `usr/share/icons/Mutara-Icons/index.theme` (`Directories=scalable/apps,scalable/places,scalable/mimetypes,scalable/devices,scalable/actions,scalable/status`, `Inherits=Papirus-Dark,Adwaita,hicolor`)
  - Expanded SVGs across `scalable/places/`, `scalable/mimetypes/`, `scalable/devices/`, `scalable/actions/`, `scalable/status/`
  - Updated GTK3 & GTK4 CSS (`menuitem check`, `menuitem radio`, `menuitem:disabled`, `menuitem arrow`, `checkbutton check:checked`)
  - Updated `0.4.0` version strings in `tokens.json`, `grub.cfg`, and `branding.desc`/`show.qml`.

- [ ] **Step 1: Update `tests/test_design_system.py` with failing assertions for v0.4.0, GTK3 menu checkmarks, Qt5 Dolphin QSS, and expanded `Mutara-Icons`**

Assert in `tests/test_design_system.py`:
- `data["meta"]["version"] == "0.4.0"`, `"MutaraOS 0.4.0"` in `grub.cfg`, `"MutaraOS 0.4.0 LTS (Slate)"` in `branding.desc`.
- Expected compiled files include:
  - `usr/share/qt5ct/colors/Mutara-Slate-Dark.conf`
  - `usr/share/qt5ct/qss/mutara-slate-dark.qss`
  - `usr/share/qt5ct/qss/mutara-glass-dark.qss`
  - Places SVGs: `folder.svg`, `inode-directory.svg`, `user-home.svg`, `folder-desktop.svg`, `folder-documents.svg`, `folder-download.svg`, `folder-music.svg`, `folder-pictures.svg`, `folder-videos.svg`, `folder-code.svg`, `folder-templates.svg`, `folder-publicshare.svg`, `user-trash.svg`, `user-trash-full.svg`
  - Device SVGs: `drive-harddisk.svg`, `drive-removable-media.svg`
  - Mimetype SVGs: `text-plain.svg`, `text-markdown.svg`, `application-x-shellscript.svg`, `application-pdf.svg`, `application-zip.svg`, `image-x-generic.svg`, `audio-x-generic.svg`, `video-x-generic.svg`, `application-vnd.android.package-archive.svg`, `application-x-ms-dos-executable.svg`, `application-x-deb.svg`, `application-x-cd-image.svg`
  - Symbolic/action SVGs (stroke-free): `object-select-symbolic.svg`, `pan-end-symbolic.svg`, `network-wireless-signal-excellent-symbolic.svg`, `folder-new-symbolic.svg`, `view-list-details-symbolic.svg`, `view-split-left-right-symbolic.svg`
- `gtk-3.0/gtk.css` contains `"menuitem check"`, `"menuitem radio"`, `"menuitem:disabled"`, `"menuitem arrow"`, `'-gtk-icontheme("object-select-symbolic")'`, and passes headless `Gtk.CssProvider` validation.
- `mutara-slate-dark.qss` contains `QToolBar`, `QTabBar::tab:selected`, `#3B82F6`, `QAbstractItemView`, `QScrollBar:vertical`, `QMenu`, and `#0B0F19`.

- [ ] **Step 2: Run `python3 -m unittest tests/test_design_system.py` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest tests/test_design_system.py`
Expected: FAIL (`0.3.0 != 0.4.0` and missing QSS / expanded SVG artifacts).

- [ ] **Step 3: Implement `tokens.json` (`0.4.0`), `svg_catalog.py` (Places/Devices/Mimetypes/Actions SVGs), `build-tokens.py` (GTK3/GTK4 checkmarks + Qt5 Dolphin QSS + icon compiler + v0.4.0 Calamares), and `boot_assets.py`**

Key implementation details:
- In `svg_catalog.py`:
  - `build_folder_svg(...)`: `#243247` front body, `#1E293B` back tab, `#475569` border, `#3B82F6` / `#06B6D4` top bar accent, crisp `#E2E8F0` inner vector glyph for every folder variant + trash/network/remote.
  - `build_mimetype_svg(bg_card, border_hex, accent_hex, glyph_d, badge_label="")`: clean `64x64` rounded Slate document sheet (`#182235` body, `#334155` `1.5px` stroke, `#243247` folded top-right corner, `3px` accent bar in `#3B82F6` / `#06B6D4` / `#10B981` / `#F59E0B`, crisp vector glyph — no text font dependency so Qt `QSvgRenderer` renders identically everywhere!).
  - `build_device_svg(...)`: clean `64x64` Slate hardware drive card with Cyan/Blue LED indicator.
  - Stroke-free filled paths in `SYMBOLIC_PATHS` for `object-select-symbolic`, `radio-checked-symbolic`, `pan-end-symbolic`, `pan-down-symbolic`, `pan-up-symbolic`, `pan-start-symbolic`, `network-wireless-signal-{excellent,good,ok,weak,none}-symbolic`, `network-wireless-offline-symbolic`, `changes-prevent-symbolic`, `folder-new-symbolic`, `edit-find-symbolic`, `view-list-icons-symbolic`, `view-list-details-symbolic`, `view-list-tree-symbolic`, `view-split-left-right-symbolic`, `application-menu-symbolic`, `go-home-symbolic`, `view-hidden-symbolic`, `view-sort-symbolic`, `configure-symbolic`, `document-properties-symbolic`, plus non-`-symbolic` copies in `scalable/actions/` so KDE `KIconLoader` action lookups (`go-previous`, `view-list-icons`, `view-split-left-right`, `edit-find`, `folder-new`, `application-menu`, etc.) always use Mutara crisp monochrome glyphs.
- In `build-tokens.py`:
  - Fix GTK3 `checkbutton check`, `menuitem check`, `radiobutton radio`, `menuitem radio`, `menuitem:disabled`, `menuitem:disabled:hover`, and `menuitem arrow` (plus GTK4 `checkbutton check`, `popover modelbutton check`).
  - Add `compile_qt5ct_assets(out_dir, t)` generating `Mutara-Slate-Dark.conf`, `mutara-slate-dark.qss`, and `mutara-glass-dark.qss` styled after `mutara-files` (`#0B0F19` canvas & `QLineEdit` capsule, `#111827` `QToolBar`/`QDockWidget`/`QTabBar`/`QStatusBar`, `#182235` `QToolButton`/`QPushButton`, `2px solid #3B82F6` `QTabBar::tab:selected` indicator, `rgba(37, 99, 235, 0.20)` + `1px solid #3B82F6` `QAbstractItemView::item:selected` pill with `border-radius: 6px`, `rgba(30, 41, 59, 0.85)` hover pill, `6px` slim scrollbars, `1px` `#1E293B` splitters, `#111827` `QMenu` with `#334155` border and `6px` item radius).
  - Update Calamares `branding.desc` & `show.qml` strings to `0.4.0`.

- [ ] **Step 4: Run `python3 -m unittest tests/test_design_system.py` to verify GREEN pass**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest tests/test_design_system.py`
Expected: `Ran 2 tests ... OK`.

- [ ] **Step 5: Commit Task 2**

```bash
git add design-system/tokens.json design-system/svg_catalog.py design-system/build-tokens.py \
  design-system/boot_assets.py tests/test_design_system.py
git commit -m "feat(design-system): add Dolphin Slate QSS, expanded Mutara-Icons, GTK3 menu checkmarks, and v0.4.0 tokens"
```

---

### Task 3: Desktop UX Overlay Fixes, Dolphin QSS Sync & v0.4.0 Build Scripts

**Files:**
- Create: `rootfs-overlay/etc/skel/.config/autostart/nm-applet.desktop`
- Create: `rootfs-overlay/etc/skel/.config/autostart/geoclue-demo-agent.desktop`
- Modify: `rootfs-overlay/usr/lib/os-release`
- Modify: `rootfs-overlay/etc/lsb-release`
- Modify: `rootfs-overlay/etc/xdg/kdeglobals`
- Modify: `rootfs-overlay/etc/skel/.config/kdeglobals`
- Modify: `rootfs-overlay/etc/skel/.config/qt5ct/qt5ct.conf`
- Modify: `rootfs-overlay/etc/skel/.config/dolphinrc`
- Modify: `rootfs-overlay/etc/skel/.config/mimeapps.list`
- Modify: `rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml`
- Modify: `rootfs-overlay/usr/local/bin/mutara-profile`
- Modify: `scripts/02-debloat-and-base.sh`
- Modify: `scripts/03-build-apps-in-chroot.sh`
- Modify: `scripts/04-apply-design-system.sh`
- Modify: `scripts/05-pack-iso.sh`
- Modify: `scripts/06-vm-visual-and-perf-qa.sh`
- Modify: `scripts/07-vm-calamares-install-qa.sh`
- Modify: `scripts/apply-live-app-center-and-dolphin.sh`
- Modify: `scripts/apply-live-osd-system.sh`
- Modify: `tests/test_v030_overlay_scripts.sh`
- Modify: `tests/test_rootfs_audit.sh`
- Modify: `tests/test_iso_verify.sh`

**Interfaces:**
- Consumes: Task 2 compiled `usr/share/qt5ct/qss/mutara-{slate,glass}-dark.qss` & `Mutara-Icons`.
- Produces:
  - `mutara-profile sync-ui` QSS synchronization (`MUTARA_QT5CT_CONF`, `MUTARA_QT5CT_QSS_DIR` env overrides for isolated sandbox testing; symlink-safe atomic rewrite of `stylesheets=` in `qt5ct.conf`).
  - Complete `0.4.0` OS metadata & `mutara-os-0.4.0-amd64.iso` / `mutara-os-0.4.0-personal-agy-amd64.iso` targets.

- [ ] **Step 1: Extend `tests/test_v030_overlay_scripts.sh` with failing assertions for v0.4.0, UX bug fixes, and Dolphin QSS sync**

Assert in `tests/test_v030_overlay_scripts.sh`:
- `VERSION_ID="0.4.0"`, `PRETTY_NAME="MutaraOS 0.4.0"`, `DISTRIB_RELEASE=0.4.0`.
- `xfce4-keyboard-shortcuts.xml` binds `<Super>Left`=`tile_left_key`, `<Super>Right`=`tile_right_key`, `<Super>Up`=`maximize_window_key`, `<Super>Down`=`tile_down_key`, `<Super>KP_Up`=`tile_up_key`, `<Super>KP_Down`=`tile_down_key`.
- `kdeglobals` (`/etc/xdg` and `/etc/skel/.config`) has `Theme=Mutara-Icons` and `TerminalApplication=xfce4-terminal`.
- `qt5ct.conf` has `icon_theme=Mutara-Icons` and `stylesheets=/usr/share/qt5ct/qss/mutara-slate-dark.qss`.
- `mimeapps.list` maps `application/vnd.debian.binary-package=org.mutara.AppCenter.desktop;`, `application/zip=org.gnome.FileRoller.desktop;`, `image/png=org.xfce.ristretto.desktop;`.
- `autostart/nm-applet.desktop` and `autostart/geoclue-demo-agent.desktop` exist in `etc/skel/.config/autostart/` with `Hidden=true`.
- Running `mutara-profile sync-ui` in a sandbox switches `qt5ct.conf` `stylesheets=` to `mutara-glass-dark.qss` when `visual_style=glass` (daily mode), reverts to `mutara-slate-dark.qss` under `ram-saver`, and refuses to overwrite a symlinked `qt5ct.conf`.

- [ ] **Step 2: Run `bash tests/test_v030_overlay_scripts.sh` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && bash tests/test_v030_overlay_scripts.sh`
Expected: FAIL on new `0.4.0` / shortcut / MIME / `qt5ct` assertions.

- [ ] **Step 3: Implement all overlay configs, `mutara-profile` QSS sync, `02`..`07` + live-apply scripts, and `test_rootfs_audit.sh` / `test_iso_verify.sh` updates**

Key details:
- `rootfs-overlay/etc/skel/.config/dolphinrc`: set `[General] BrowseThroughArchives=true`, `EditableUrl=false`, `GlobalViewProps=true`, `ShowFullPath=false`, `ShowToolTips=false`, `ShowZoomSlider=false`, `Version=201`; `[MainWindow] MenuBar=Disabled`, `ToolBarsMovable=Disabled`; `[IconsMode] IconSize=64`, `PreviewSize=64`, `MaximumTextLines=2`; `[CompactMode] IconSize=32`; `[DetailsMode] IconSize=22`.
- `scripts/02-debloat-and-base.sh` & `tests/test_rootfs_audit.sh`: add `ristretto` to `apt-get install --no-install-recommends` and `REQ_PKGS`, mask `/etc/xdg/autostart/nm-applet.desktop` and `/etc/xdg/autostart/geoclue-demo-agent.desktop` (`Hidden=true`), assert `Theme=Mutara-Icons` + `TerminalApplication=xfce4-terminal` in `/etc/xdg/kdeglobals`, and assert `VERSION_ID="0.4.0"`.
- `scripts/03`..`07` & `tests/test_iso_verify.sh`: update default ISO filenames and labels from `0.3.0` to `0.4.0` (`mutara-os-0.4.0-amd64.iso`, `mutara-os-0.4.0-personal-agy-amd64.iso`, `MutaraOS 0.4.0 LTS amd64`).

- [ ] **Step 4: Run overlay, Wine, and storage guard test suites to verify GREEN pass**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS && \
bash tests/test_v030_overlay_scripts.sh && \
bash tests/test_mutara_wine.sh && \
bash tests/test_storage_guard.sh
```
Expected: `ALL v0.3.0 OVERLAY & SCRIPT TESTS PASSED.`, `ALL MUTARA-WINE TESTS PASSED`, `PASS: storage guard verified`.

- [ ] **Step 5: Commit Task 3**

```bash
git add rootfs-overlay/ scripts/ tests/test_v030_overlay_scripts.sh tests/test_rootfs_audit.sh tests/test_iso_verify.sh
git commit -m "feat(overlay,scripts): fix desktop UX shortcuts/MIMEs/terminal, sync Dolphin QSS, and bump OS to v0.4.0"
```

---

### Task 4: Live Desktop (`:0`) Deployment & Visual QA (Wi-Fi Flyout + Dolphin Slate UI)

**Files:**
- Create (user-local runtime only, outside repo): `~/.local/share/icons/Mutara-Icons/*`, `~/.local/share/themes/Mutara-Dark/*`, `~/.config/qt5ct/qss/mutara-{slate,glass}-dark.qss`, `~/.config/qt5ct/colors/Mutara-Slate-Dark.conf`, `~/.config/qt5ct/qt5ct.conf`, `~/.config/kdeglobals`, `~/.config/dolphinrc`, `~/.config/mimeapps.list`, `~/.config/autostart/{nm-applet,geoclue-demo-agent}.desktop`, `~/.local/bin/{mutara-osd,mutara-profile}`
- QA Artifacts (on HDD): `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/qa-dolphin-mutara-slate.png`, `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/qa-wifi-flyout-glass.png`

**Interfaces:**
- Consumes: Task 1 `mutara-osd`, Task 2 `build-tokens.py` output, Task 3 user configs & `mutara-profile`.
- Produces: Live `:0` visual confirmation of Dolphin Slate UI & `Mutara-Icons` + native Wi-Fi Quick Flyout.

- [ ] **Step 1: Compile fresh design-system output to HDD and deploy user-space theme, icons, Dolphin QSS, shortcuts, and `mutara-osd` to `:0`**

Run `design-system/build-tokens.py --out-dir /mnt/hdd/home/mukti/.cache/mutara-build/tmp/live-design-v040`, copy `Mutara-Icons` to `~/.local/share/icons/Mutara-Icons`, `Mutara-Dark` to `~/.local/share/themes/Mutara-Dark`, Qt5 QSS/colors to `~/.config/qt5ct/`, sync `~/.config/{kdeglobals,dolphinrc,qt5ct/qt5ct.conf,mimeapps.list}`, apply `<Super>Left`/`Right`/`Up`/`Down` via `xfconf-query` on `:0`, toggle `/Net/IconThemeName` & `/Net/ThemeName` so live GTK3 apps reload `Mutara-Dark` checkmarks & `Mutara-Icons`, stop user `nm-applet`, install stripped `mutara-osd` & `mutara-profile` to `~/.local/bin/`, and restart `mutara-osd.service`.

- [ ] **Step 2: Capture live `:0` Dolphin screenshot and inspect visually alongside Wi-Fi flyout screenshots**

Launch `env DISPLAY=:0 QT_QPA_PLATFORMTHEME=qt5ct /usr/bin/dolphin /home/mukti`, capture `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/qa-dolphin-mutara-slate.png`, and inspect `qa-dolphin-mutara-slate.png`, `qa-wifi-flyout-glass.png`, and `qa-wifi-flyout-off.png` via `read_file`.
Expected:
- Dolphin shows dark `#0B0F19` canvas, `#111827` Places sidebar & toolbar, `#182235` rounded toolbar buttons, `2px` `#3B82F6` active tab underline, rounded pill active place, crisp Slate-Blue/Cyan `Mutara-Icons` folders and `.sh`/`.txt`/`.md` file icons, zero white panels, and zero Konsole error banner.
- Wi-Fi flyout shows `"Disable Wi-Fi"` when enabled, `"Enable Wi-Fi"` when disabled, clean SSID list without `docker0`/`pterodactyl0` bridge noise, and crisp Slate/Glass rendering.
If any visual defect appears, fix it in `build-tokens.py` / `svg_catalog.py` / `wifi_popup.c`, re-run tests, and re-capture until clean.

---

### Task 5: Professional Repository Overhaul (`v0.4.0`), Full Regression Verification & Release Handoff

**Files:**
- Create: `LICENSE`
- Create: `CHANGELOG.md`
- Create: `CONTRIBUTING.md`
- Create: `SECURITY.md`
- Create: `.github/workflows/ci.yml`
- Create: `.github/ISSUE_TEMPLATE/bug_report.md`
- Create: `.github/ISSUE_TEMPLATE/feature_request.md`
- Create: `.github/pull_request_template.md`
- Create: `tests/test_repo_governance.py`
- Modify: `README.md`

**Interfaces:**
- Consumes: All v0.4.0 features and commands from Tasks 1–4.
- Produces: Complete professional open-source repository structure + automated governance/hygiene test (`tests/test_repo_governance.py`).

- [ ] **Step 1: Write failing repository governance & hygiene test `tests/test_repo_governance.py`**

Assert in `tests/test_repo_governance.py`:
- Root files `LICENSE` (contains `"GNU GENERAL PUBLIC LICENSE"` and `"Version 3"`), `README.md` (contains `"MutaraOS 0.4.0"`, badges, architecture, shortcuts table, build & SHA256 verification), `CHANGELOG.md` (contains `"[0.4.0]"`, `"[0.3.0]"`, `"[0.2.0]"`, `"[0.1.0]"`), `CONTRIBUTING.md`, `SECURITY.md`, `.github/workflows/ci.yml`, `.github/ISSUE_TEMPLATE/bug_report.md`, `.github/ISSUE_TEMPLATE/feature_request.md`, and `.github/pull_request_template.md` all exist and are non-empty.
- `.github/workflows/ci.yml` parses cleanly via Python `yaml.safe_load` (or structural syntax check) and executes `test_design_system.py`, `test_repo_governance.py`, `test_v030_overlay_scripts.sh`, `test_mutara_wine.sh`, `test_storage_guard.sh`, `apps/mutara-greeter`, and `apps/mutara-osd`.
- Zero emojis, zero `Mukutist`, and zero excluded third-party AI companion mentions across all root markdown and `.github/` files.

- [ ] **Step 2: Run `python3 -m unittest tests/test_repo_governance.py` to verify RED failure**

Run: `cd /mnt/hdd/home/mukti/Projects/MutaraOS && python3 -m unittest tests/test_repo_governance.py`
Expected: FAIL (missing `LICENSE`, `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, `.github/*`).

- [ ] **Step 3: Create `LICENSE`, `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, `.github/*`, and rewrite `README.md` for `MutaraOS 0.4.0 LTS ("Slate")`**

Author crisp, accurate, human-grade technical documentation reflecting the actual `v0.4.0` architecture, shortcuts (`Super+Tab`, `Alt+Tab`, 3-finger touchpad swipes, `Super+Arrows`, `Super+D`, `Super+E`, `Super+A`, `Super+I`), native Wi-Fi flyout, Dolphin Slate UI, App Center + Signed APT Repo, on-demand Toolchains / Kali-Sec / Waydroid `.apk` / Wine `.exe`, Realtek `iwd` stability, and HDD-backed reproducible ISO build pipeline.

- [ ] **Step 4: Run `test_repo_governance.py` and the complete MutaraOS verification suite**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS && \
python3 -m unittest tests/test_repo_governance.py && \
python3 -m unittest tests/test_design_system.py && \
bash tests/test_v030_overlay_scripts.sh && \
bash tests/test_mutara_wine.sh && \
bash tests/test_storage_guard.sh && \
make -C apps/mutara-greeter test && \
make -C apps/mutara-osd test && \
bash apps/mutara-osd/tests/test_osd_x11_e2e.sh && \
NO_AT_BRIDGE=1 CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 \
  xvfb-run -a cargo test --manifest-path apps/mutara-app-center/Cargo.toml && \
NO_AT_BRIDGE=1 CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target CARGO_BUILD_JOBS=1 \
  xvfb-run -a cargo test --manifest-path apps/mutara-control-center/Cargo.toml
```
Expected: All test suites exit 0 with zero failures.

- [ ] **Step 5: Commit Task 5**

```bash
git add LICENSE README.md CHANGELOG.md CONTRIBUTING.md SECURITY.md .github/ tests/test_repo_governance.py
git commit -m "docs(repo): upgrade MutaraOS v0.4.0 README, CHANGELOG, governance docs, and GitHub CI/templates"
```
