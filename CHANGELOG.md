# Changelog

All notable changes to **MutaraOS** are documented in this file.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [0.5.0] - 2026-12-30

### Added
- **Dual Android (`.apk`) Runtime Architecture (`TinyDroid` Default + `Waydroid` Full OS):** Added `mutara-tinydroid-view` (native C11 + GTK3 + Cairo X11 window client speaking TinyDroid's binary WebSocket framebuffer/touch protocol with zero web browser dependency) and `mutara-tinydroid` wrapper (`--no-telemetry` enforced, SHA-256 verified on-demand `/opt/tinydroid` or `~/.local/share/tinydroid` installer without bundling proprietary binaries in public ISOs or `.deb`s, `~6 - 39 MiB` PSS, `< 2.2s` startup, and `arm64-v8a -> x86_64` JIT), while keeping **Waydroid** intact as a separate install/launch card in `Mutara Control Center -> Software & Updates -> Android (.apk)`.
- **KDE Dolphin Mount Capacity Tooltip Hook (`libmutara-dolphin-places-tip.so`) & NyArch Slate/Glass Parity:** Added C++17 Qt5 tooltip interceptor `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (with constructor `LD_PRELOAD` self-scrubbing so child processes never inherit it) displaying live `statvfs` free/total GiB disk capacity when hovering Places/Devices mounts (`root`, `/mnt/hdd`, removable drives), paired with `widgetStyle=Breeze`, high-contrast `#151E30` / `#3B82F6` capacity meters, symbolic Places/Devices vector SVGs, `ShowToolTips=true`, and `ffmpegthumbs`.
- **Real Flutter SDK Pack (`dev-flutter`), C++/GTK Pack Split (`dev-cpp-gtk`) & Pack Uninstaller (`mutara-control-center` v0.5.0):** Split `C++ / CMake / GTK Toolchain` (`dev-cpp-gtk`, verified against `clang`/`cmake`/`ninja`/`pkg-config` plus `gtk.h`/`lzma.h` headers) from actual `Flutter SDK (Linux Desktop)` (`dev-flutter` installing official Flutter Linux stable SDK to `~/.local/share/flutter` + `~/.local/bin/{flutter,dart}`), added confirmation-guarded `Uninstall` actions for on-demand packs, added `Choose Folder...` to Storage Analyzer, moved `FastStateScanner` and `statvfs` disk probes off the GTK main thread, and made `1366x768` side inspectors vertically scrollable.
- **`mutara-desktop` OTA Debian Package & Live Upgrade Pipeline (`scripts/build-mutara-desktop-deb.sh`, `scripts/apply-live-v050.sh`):** Packaged `mutara-osd`, `mutara-tinydroid-view`, `libmutara-dolphin-places-tip.so`, compiled `v0.5.0` design-system assets, and portal rules into `mutara-desktop_0.5.0_amd64.deb` for over-the-air upgrades via `https://apt.mutaras.my.id`.
- **Upgraded `kitty`, Zsh & `fastfetch` Experience:** Configured powerline top tab bar, centered window placement, curly URL underlines, PNG logo rendering in `fastfetch`, and `zsh-autosuggestions` + `zsh-syntax-highlighting` + interactive tab-completion menu in `.zshrc`.

### Fixed
- **XFCE Native File & Folder Picker Crash (`xdg-desktop-portal-gtk`):** Purged conflicting `xdg-desktop-portal-gnome` (which closed `GtkFileChooserNative` dialogs after `< 1s` on XFCE without `gnome-shell`), pinned `default=gtk` in `/usr/share/xdg-desktop-portal/xfce-portals.conf` and `UseIn=gnome;xfce;` in `gtk.portal`, retained modal `FileChooserNative` handles across all Mutara GTK4 apps, and styled GTK3/GTK4 `filechooser` widgets in centralized Slate tokens.
- **`Mutara App Center` v0.5.0 UX & Domain Migration:** Migrated repository health checks and `/etc/apt/sources.list.d/mutara.list` to `https://apt.mutaras.my.id`, moved `dpkg-deb -I` inspection off the GTK UI thread, preserved category/filter state after install/remove refreshes, added `Installed` filter view and `Open` action buttons, and resolved custom `.desktop` `Icon=` metadata.
- **`mutara-osd` & `mutara-greeter` v0.5.0 Performance & Security Hardening:** Replaced 10-second `nmcli` polling forks with an event-driven `nmcli monitor` stream (`0` idle forks), cached `_NET_WM_ICON` Dock surfaces on X11 `PropertyNotify`, skipped `XGetImage` backdrop reads in Solid Slate mode and `2x`-downsampled blur in Glass mode, made `macos-glass` layout activation Plank-free (`macos-glass.stamp`), added smooth 2-finger scroll accumulation in Launchpad, added `logind` `PrepareForSleep` X11 lock protection, and added a CapsLock warning label to `mutara-greeter`.
- **Ecosystem Hardening (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`):** Added `/proc/<pid>/exe` + `comm` verification before signaling `host.pid`, `64 KiB` streaming chunk file upload/download + `Browse...`/`Save As...` pickers, and outgoing-only `DevicesView` in `mutara-remote`; added `HANDLES_COMMAND_LINE` single-instance folder routing, `kitty` priority, truthful theme dropdown mapping, background Home indexing, and `1260x680` `1366x768`-safe geometry in `mutara-files`; added embedded `@define-color` standalone CSS fallback, bounded `64 KiB` `SeekFrom::End` log tailing, exit-127 vs Polkit-126 separation, `[Unit]` `StartLimitIntervalSec`, and credential-free header metadata in `mutara-pterodactyl`.

## [0.4.0] - 2026-12-23

### Added
- **System-Wide Frosted Glass, `12px` Rounded Corners & `Mutara-Glass` XFWM4 Borders:** Compiled 32-bit RGBA `Mutara-Glass` window decorations and hardware-accelerated `picom` configs (`picom-glass-glx.conf` with `dual_kawase` blur `strength = 8`, `background-fixed = true`, `corner-radius = 12`, `round-borders = 1`, plus `picom-glass-xrender.conf` VM fallback) from `design-system/tokens.json`, keeping `Solid Slate` at `0 MB` compositor overhead by default and shutting `picom` down automatically in `RAM Saver`.
- **Downloadable `macOS Top + Dock` Theme Pack (`theme-macos-glass`), Floating Glass `Mutara Dock` & Native `Mutara Launchpad`:** Added on-demand `Download macOS Pack` (`mutara-sysadmin-helper install-theme macos-glass` / `mutara-profile install theme-macos-glass`) and `Panel & App Menu` layout switcher (`Mutara Top Bar` vs `macOS Top + Dock` with clean `28px` status-only top bar, native `12px`-floating frosted-glass `Mutara Dock`, and `6 x 4` paginated frosted-glass `Mutara Launchpad` inside `mutara-osd`).
- **`kitty` Primary Terminal Emulator:** Replaced legacy terminal packages with `kitty` across base ISO, `<Super>Return` / `<Primary><Alt>t`, XFCE `TerminalEmulator` helper, Whisker favorites, Plank dock launchers, and Dolphin `Shift + F4` (`TerminalApplication=kitty`), with live `SIGUSR1` opacity switching (`1.0` Solid Slate vs `0.74` Frosted Glass).
- **Native Wi-Fi & Network Quick Flyout (`mutara-osd`):** Async `nmcli`-backed Wi-Fi tray icon and Solid/Frosted-Glass popup (`0 MB` extra daemon) with explicit `Disable Wi-Fi` / `Enable Wi-Fi` toggle wording, automatic filtering of container/virtual bridges (`docker0`, `pterodactyl0`, `lxcbr0`, `veth*`, `vh*`), inline WPA passphrase prompt, and 1-click `Rescan`, `Advanced`, and `Monitor` actions.
- **KDE Dolphin Slate Dark QSS & Enriched `Mutara-Icons`:** Compiled `Mutara-Slate-Dark.conf`, `mutara-slate-dark.qss`, and `mutara-glass-dark.qss` from `design-system/tokens.json` plus pure-vector Slate-Blue/Cyan SVGs for standard user folders, storage devices, common MIME types (`.sh`, `.md`, `.txt`, `.py`, `.rs`, `.json`, `.pdf`, `.zip`, `.deb`, `.apk`, `.exe`, `.iso`, media), and toolbar actions.
- **Multitasking OSD & Workspace Overview (`mutara-osd`):** Bottom-center Brightness & Volume interactive pill OSDs, `Super + Tab` 4-workspace overview, `Alt + Tab` current-workspace window switcher (`Compact List` & `Live Window Preview`), and `Super + D` Windows-style desktop toggle.
- **Mutara App Center & Official Signed Mutara APT Repository:** Native Rust + GTK 4.6 package center (`mutara-app-center`) and GPG-signed repository (`https://apt.mutaras.my.id`) keeping the base ISO lean while delivering optional ecosystem packages (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`, `rust-gravity`) on demand.
- **Windows (`.exe` / `.msi`) Modular Runtime (`windows-wine`):** 1-click WineHQ Official Stable 64/32-bit runtime installer in `Mutara Control Center -> Software & Updates` with WebView2 fallback guidance and zero idle `wineserver` boot footprint.
- **Repository Governance & CI:** Root `LICENSE` (GPL-3.0), `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, GitHub Issue/PR templates, and GitHub Actions verification workflow (`.github/workflows/ci.yml`).

### Fixed
- **Hybrid `XInput 2.4` + Direct `libinput` 3-Finger Touchpad Swipes & Accidental Desktop Scroll Guard:** Paired Xorg `XInput 2.4` swipe grabs with an always-active `uaccess`-governed `libinput.so.10` reader and `220 ms` deduplication in `mutara-osd` so 3-finger swipes work reliably on Ubuntu 22.04 `xf86-input-libinput 1.2.x` touchpads over any window, while disabling `xfwm4` `scroll_workspaces` to prevent accidental 2-finger desktop scrolling.
- **Sub-`2.00 GiB` Single-Asset Public ISO Budget:** Purged orphaned WebKitGTK, LLVM 13, Yelp/Zenity, IBus/Pinyin/MyThes, and leftover `-dev` bloat from the base rootfs and enabled `1 MiB` x86 BCJ XZ squashfs packing (`< 2,136,997,888` bytes) to fit cleanly under GitHub Releases' `2,147,483,648`-byte ceiling.
- **GTK3 Dark Menu Indicators & Laptop Window Snapping:** Styled `menuitem check`, `menuitem radio`, `menuitem:disabled`, and `menuitem arrow` in `Mutara-Dark/gtk-3.0/gtk.css` and bound `<Super>Left` / `Right` / `Up` / `Down` window snapping shortcuts.
- **MIME Associations & Autostart Hygiene:** Mapped `.deb` packages to `Mutara App Center`, archives to `File Roller`, and images to `Ristretto`, and masked `nm-applet.desktop`, `geoclue-demo-agent.desktop`, `picom.desktop`, and `plank.desktop` autostarts.

## [0.3.0] - 2026-12-20

### Added
- **On-Demand Software & Updates Hub (`mutara-control-center`):** Separated `System Updates (APT)`, `Developer Toolchains` (`dev-rust`, `dev-node`, `dev-python`, `dev-flutter`, `dev-agy`), `Kali-Sec Packs` (`sec-recon`, `sec-web`, `sec-audit`), and `Android (.apk)` (`Waydroid + Cage` nested X11 bridge).
- **Never-Auto-On Bluetooth (`mutara-bluetooth`):** Disabled `bluetooth.service` and `blueman-applet` at boot (`0 MB` idle RAM) with 1-click toggle and automatic shutdown on `RAM Saver`.
- **Realtek RTL8821CE Anti-Freeze Wireless Stack:** Switched NetworkManager Wi-Fi backend to `iwd`, masked `wpa_supplicant`, bundled `rtw8821c` `24.11` firmware, disabled deep LPS/ASPM on `rtw88`, and set `pcie_aspm.policy=performance`.
- **System-Wide Dark Portal & UEFI ESP Post-Install Sync:** Added `dconf` / `xdg-desktop-portal` `prefer-dark` defaults and `mutara-efi-postinstall` Secure-Boot-compatible UEFI ESP mirroring.

## [0.2.0] - 2026-12-18

### Added
- **Mutara Control Center & Mutara System Tuner:** Native Rust + GTK 4.6 11-module system management & reversible transactional performance tuning suite (`<= 42 MiB` active private `RssAnon`).
- **Centralized Token Refinements:** Flat hover-only close buttons (`button.mutara-flat-close`), separated selection pills, and stroke-free symbolic SVG catalog.

## [0.1.0] - 2026-12-16

### Added
- **Initial MutaraOS LTS ("Slate") Remaster Architecture:** Ubuntu 22.04.5 Jammy debloat pipeline (Snapd/GNOME purge, Mozilla APT Firefox `.deb`, `zram`), centralized `design-system/tokens.json` compiler, `mutara-greeter` LightDM login screen, GRUB 2 & Plymouth vector themes, and HDD-guarded hybrid BIOS/UEFI ISO builder.
