# Changelog

All notable changes to **MutaraOS** are documented in this file.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [0.4.0] - 2026-12-23

### Added
- **Native Wi-Fi & Network Quick Flyout (`mutara-osd`):** Async `nmcli`-backed Wi-Fi tray icon and Solid/Frosted-Glass popup (`0 MB` extra daemon) with explicit `Disable Wi-Fi` / `Enable Wi-Fi` toggle wording, automatic filtering of container/virtual bridges (`docker0`, `pterodactyl0`, `lxcbr0`, `veth*`, `vh*`), inline WPA passphrase prompt, and 1-click `Rescan`, `Advanced`, and `Monitor` actions.
- **KDE Dolphin Slate Dark QSS & Enriched `Mutara-Icons`:** Compiled `Mutara-Slate-Dark.conf`, `mutara-slate-dark.qss`, and `mutara-glass-dark.qss` from `design-system/tokens.json` plus pure-vector Slate-Blue/Cyan SVGs for standard user folders, storage devices, common MIME types (`.sh`, `.md`, `.txt`, `.py`, `.rs`, `.json`, `.pdf`, `.zip`, `.deb`, `.apk`, `.exe`, `.iso`, media), and toolbar actions.
- **Optional Frosted-Glass UI & Multitasking Suite (`mutara-osd`):** Bottom-center Brightness & Volume interactive pill OSDs, `Super + Tab` 4-workspace overview, `Alt + Tab` current-workspace window switcher (`Compact List` & `Live Window Preview`), 3-finger `libinput` touchpad workspace gestures, and `Super + D` Windows-style desktop toggle.
- **Mutara App Center & Official Signed Mutara APT Repository:** Native Rust + GTK 4.6 package center (`mutara-app-center`) and GPG-signed repository (`https://muktiaji13.github.io/mutara-apt-repo`) keeping the base ISO lean while delivering optional ecosystem packages (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`, `rust-gravity`) on demand.
- **Windows (`.exe` / `.msi`) Modular Runtime (`windows-wine`):** 1-click WineHQ Official Stable 64/32-bit runtime installer in `Mutara Control Center -> Software & Updates` with WebView2 fallback guidance and zero idle `wineserver` boot footprint.
- **Repository Governance & CI:** Root `LICENSE` (GPL-3.0), `CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`, GitHub Issue/PR templates, and GitHub Actions verification workflow (`.github/workflows/ci.yml`).

### Fixed
- **GTK3 Dark Menu Indicators:** Styled `menuitem check`, `menuitem radio`, `menuitem:disabled`, and `menuitem arrow` in `Mutara-Dark/gtk-3.0/gtk.css` so checkboxes and radio indicators are always visible and disabled headers no longer highlight on hover.
- **Laptop Window Snapping Shortcuts:** Bound `<Super>Left`, `<Super>Right`, `<Super>Up` (maximize), and `<Super>Down` alongside corrected `<Super>KP_Up` / `<Super>KP_Down` in `xfce4-keyboard-shortcuts.xml`.
- **Dolphin Terminal Integration:** Configured `TerminalApplication=xfce4-terminal` in `kdeglobals` so Dolphin `Open Terminal Here` (`Shift + F4`) launches `xfce4-terminal` cleanly without Konsole errors.
- **MIME Associations & Autostart Hygiene:** Mapped `.deb` packages to `Mutara App Center`, archives to `File Roller`, and images to `Ristretto`, and masked `nm-applet.desktop` and `geoclue-demo-agent.desktop` autostarts.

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
