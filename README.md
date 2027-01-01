# MutaraOS 0.5.0 LTS ("Slate")

[![Release](https://img.shields.io/badge/release-v0.5.0%20LTS-2563EB)](https://github.com/muktiaji13/mutara-os/releases)
[![Base](https://img.shields.io/badge/base-Ubuntu%2022.04.5%20HWE-06B6D4)](https://ubuntu.com/)
[![Desktop](https://img.shields.io/badge/desktop-XFCE%204.16%20%2B%20Mutara%20Slate%2FGlass-182235)](#architecture--core-components)
[![ISO Size](https://img.shields.io/badge/public%20ISO-%3C%202.00%20GiB-0EA5E9)](#download-integrity-verification--flashing)
[![Idle RAM](https://img.shields.io/badge/cold--boot%20RAM-~480%20MiB-10B981)](#performance--hardware-profile)
[![CI](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml/badge.svg)](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-334155)](LICENSE)

> [!IMPORTANT]
> ## Personal & Purpose-Built Development OS
> **MutaraOS is a specialized operating system built primarily for my personal development environment.**
> Most of its system defaults, hardware tuning, desktop workflows, and native ecosystem applications are specifically designed around my own day-to-day development needs rather than as a general-purpose distribution for everyone. That said, the repository and ISO releases are public, so **anyone who wants to try it out, explore it, or adapt it is completely welcome**.

**MutaraOS** is a lightweight, cohesive, developer- and security-focused Linux desktop operating system remastered from **Ubuntu 22.04.5 LTS (`amd64`, HWE Kernel `6.8`)** for responsive everyday workflows on low-power laptops and workstations (tested directly on `Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600`, `Realtek RTL8821CE`).

> **Design Principle:** *"Premium appearance without unnecessary resource consumption. Every pixel has a purpose, every component follows a single token system, and every background service must justify its memory footprint."*

---

## What's New in `v0.5.0`

- **Dual Android (`.apk`) Architecture: `TinyDroid` Default Runner + Optional `Waydroid` Full OS:** Benchmarked on `Intel Celeron N4020`, **TinyDroid** runs Android `.apk` apps directly as native Linux processes (`~6 - 39 MiB` kernel `PSS`, `< 2.2s` cold boot, `116 MB` disk, built-in `arm64-v8a -> x86_64` JIT, zero background container) inside a native C11 + GTK3 X11 window (`mutara-tinydroid-view` + `mutara-tinydroid --no-telemetry`), while **Waydroid** remains available as a separate 1-click install/launch card in `Mutara Control Center -> Software & Updates -> Android (.apk)` for full Android 13 OS apps.
- **KDE Dolphin NyArch-Grade Polish & Live Mount Capacity Tooltips (`libmutara-dolphin-places-tip.so`):** Upgraded KDE Dolphin to `Breeze` widget engine + Mutara Slate/Glass tokens (`mutara-slate-dark.qss` / `mutara-glass-dark.qss`), high-contrast `#151E30` / `#3B82F6` inline storage meters, symbolic Places/Devices vector icons, `ffmpegthumbs` video previews, and `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (`statvfs` tooltip hook so hovering `root` or secondary drives like `/mnt/hdd` shows live free/total GiB capacity instead of bare mount paths).
- **Reliable Native XFCE File & Folder Pickers (`xdg-desktop-portal-gtk`):** Purged conflicting `xdg-desktop-portal-gnome` from XFCE, pinned `default=gtk` (`xfce-portals.conf` + `gtk.portal` `UseIn=gnome;xfce;`), and styled GTK3/GTK4 `filechooser` dialogs in Mutara Slate tokens so `.deb` / `.apk` / folder pickers open reliably without closing prematurely.
- **`Mutara Control Center v0.5.0`, `Mutara App Center v0.5.0` & Ecosystem Audit Fixes:** Split `C++ / CMake / GTK Toolchain` (`dev-cpp-gtk`) from real **`Flutter SDK (Linux Desktop)`** (`dev-flutter`), added 1-click **`Uninstall`** across all on-demand packs, added **`Choose Folder...`** to Storage Analyzer, migrated APT sources and App Center checks to **`https://apt.mutaras.my.id`**, upgraded **`kitty`** (powerline top tabs, centered placement, curly URLs) + Zsh (`zsh-autosuggestions`, `zsh-syntax-highlighting`) + `fastfetch`, switched `mutara-osd` Wi-Fi monitoring to event-driven `nmcli monitor` (`0` idle forks) with `logind` sleep-lock protection, and hardened `mutara-remote`, `mutara-files`, and `mutara-pterodactyl`.
- **System-Wide Frosted Glass, `Mutara Dock`, `Mutara Launchpad` & `mutara-desktop` OTA Package:** Solid Slate remains the `0 MB` compositor default, while `Frosted Glass` activates 32-bit RGBA `Mutara-Glass` frames, `picom` `dual_kawase` blur (`12px` rounded corners), `0.74` `kitty` opacity, Plank-free floating `Mutara Dock`, and `Mutara Launchpad` (`theme-macos-glass`), all upgradable over-the-air via `mutara-desktop` on `https://apt.mutaras.my.id`.

---

## Desktop & Feature Showcase

![MutaraOS Frosted Glass Desktop, Mutara Dock, kitty Terminal, Brightness OSD Pill, and 32-Bit RGBA Frosted-Glass Notification](docs/screenshots/01-frosted-glass-desktop-and-notify.png)

*System-wide Frosted Glass mode (`macOS Top + Dock` layout): `28px` frosted status bar, live `dual_kawase` blurred `kitty` terminal (`0.74` opacity), floating frosted-glass `Mutara Dock`, interactive bottom Brightness OSD pill, and 32-bit RGBA Frosted-Glass `xfce4-notifyd` OS Notification.*

| Feature Preview | Feature Preview |
| :---: | :---: |
| ![Mutara Launchpad Frosted Glass App Grid](docs/screenshots/02-mutara-launchpad-glass.png)<br>**`Mutara Launchpad` (`6 x 4` Paginated Glass App Grid)**<br>Triggered via `Super` or `Alt + F1` under `macOS Top + Dock` with smooth touchpad scrolling, instant search filtering, and pure-vector `Mutara-Icons`. | ![MutaraOS 4-Workspace Overview](docs/screenshots/03-workspace-overview-glass.png)<br>**4-Workspace Overview (`Super + Tab` & 3-Finger Swipe Up)**<br>Native C11 + GTK3 + Cairo multitasking switcher inside `mutara-osd` (`~6 MiB` PSS) with arrow navigation and click-to-focus. |
| ![Mutara Control Center Desktop Appearance and Multitasking](docs/screenshots/04-mutara-control-center-settings.png)<br>**`Mutara Control Center v0.5.0` (`Desktop Appearance & Multitasking`)**<br>Live 1-click toggle between `Solid Slate` (`0 MB` compositor) and `Frosted Glass`, `Compact List` vs `Live Preview` `Alt + Tab`, 3-finger gestures, and Plank-free layout switching. | ![Mutara Control Center Software and Modular Toolchains](docs/screenshots/05-mutara-software-and-toolchains.png)<br>**`Software & Updates` (OS Modes & Dual Android Runtimes)**<br>Switch between `Daily`, `Developer`, `Security`, and `RAM Saver` modes, control Never-Auto-On Bluetooth, and install/uninstall `Toolchains` (including real `Flutter SDK`), `Kali-Sec`, `TinyDroid` / `Waydroid` (`.apk`), and `WineHQ` (`.exe`). |
| ![KDE Dolphin Mutara Slate and Glass Edition](docs/screenshots/06-dolphin-mutara-slate-glass.png)<br>**KDE Dolphin (`Mutara Slate & Glass Edition`)**<br>Styled via `Breeze` + `qt5ct` (`mutara-slate-dark.qss` / `mutara-glass-dark.qss`), `libmutara-dolphin-places-tip.so` live mount capacity tooltips, `Mutara-Icons`, `kitty` (`Shift + F4`), and `File Roller`. | ![Mutara App Center Unified Software Store](docs/screenshots/07-mutara-app-center.png)<br>**`Mutara App Center v0.5.0` & `https://apt.mutaras.my.id`**<br>Native Rust + GTK 4.6 store managing Ubuntu APT, GPG-signed Mutara ecosystem packages (`mutara-desktop`, `mutara-control-center`, `mutara-remote`, `mutara-files`, `mutara-pterodactyl`), Flatpak, and local `.deb` installers. |

---

## Architecture & Core Components

| Layer | Component | Implementation & Resource Profile |
| :--- | :--- | :--- |
| **Design Tokens** | `design-system/tokens.json` + `build-tokens.py` | Single source of truth generating GTK3/GTK4 (including `filechooser`), Qt5 (`Mutara-Slate-Dark.conf`, `mutara-slate-dark.qss`, `mutara-glass-dark.qss`), `Mutara-Dark` & `Mutara-Glass` XFWM4, `picom`, `kitty`, `Mutara-Icons` SVGs, GRUB 2, Plymouth, and Calamares QSS |
| **Display Greeter** | `mutara-greeter` (`/usr/sbin/mutara-greeter`) | Native C11 + GTK3 LightDM greeter (`< 18 MiB` RAM), CapsLock warning indicator, 1-keystroke `Enter` Live login (`nopasswdlogin`), enforced password auth on installed systems |
| **Desktop & OSD** | XFCE `4.16` + `mutara-osd` + optional `picom` | `32px` Mutara Top Bar (or `28px` status bar + native floating `Mutara Dock`), C11 + GTK3 + Cairo + XInput 2.4 daemon (`~6 MiB` PSS) with event-driven `nmcli monitor` Wi-Fi Quick Flyout (`Disable Wi-Fi` / `Enable Wi-Fi`), Brightness/Volume pills, `Mutara Launchpad`, `Super + Tab`, `Alt + Tab`, `Super + D`, `logind` sleep lock, and 3-finger swipes |
| **Terminal** | `kitty` (`~/.config/kitty/kitty.conf`) | Primary GPU-accelerated terminal with powerline top tabs, live `SIGUSR1` Solid (`1.0`) / Frosted Glass (`0.74`) opacity switching, Zsh (`zsh-autosuggestions` + `zsh-syntax-highlighting`), and PNG-branded `fastfetch` |
| **File Manager** | KDE Dolphin + `libmutara-dolphin-places-tip.so` | `Breeze` + Slate/Glass Dark QSS, high-contrast storage capacity bars, `statvfs` mount capacity hover tooltips, symbolic Places/Devices SVGs, `ffmpegthumbs`, `File Roller`, `kitty` (`Shift + F4`), Baloo disabled |
| **System Control** | `mutara-control-center` + `mutara-tuner` (`v0.5.0`) | Native Rust + GTK `4.6` 11-module control suite (`<= 42 MiB` active private `RssAnon`), Polkit helpers, OS Modes, Desktop Appearance & Layout Switcher, custom folder Storage Analyzer, and `Software & Updates` with install + uninstall |
| **Package Store** | `mutara-app-center` + `https://apt.mutaras.my.id` | Native Rust + GTK `4.6` store managing Ubuntu APT, GPG-signed Mutara Official APT packages (including `mutara-desktop` OTA upgrades), optional Flatpak, and `xdg-desktop-portal-gtk` `.deb` installers |
| **Cross-Platform** | `mutara-tinydroid` + `mutara-android` + `mutara-wine` | Dual Android `.apk` support (**TinyDroid** `~6-39 MiB` native X11 runner via `mutara-tinydroid-view` + optional **Waydroid** full container) and **WineHQ Official Stable** Windows 64/32-bit (`.exe` / `.msi`) runtime |
| **Wireless & Kernel** | Ubuntu `6.8` HWE + `iwd` + `rtw88` tuning | `iwd` wireless backend (`wpa_supplicant` masked), Realtek `rtw8821c` `24.11` firmware, `disable_aspm=y`, `disable_lps_deep=y`, `pcie_aspm.policy=performance` |
| **Disk Installer** | Calamares `3.2` + `mutara-efi-postinstall` | Custom Slate QSS installer with automated UEFI ESP shim/GRUB synchronization (`/EFI/MutaraOS`, `/EFI/ubuntu`, `/EFI/BOOT`) for Secure Boot ON/OFF |

---

## Performance & Hardware Profile

- **Cold-Boot Effective RAM:** `~450 - 520 MiB` (`zram` `zstd` compressed swap pre-enabled; `snapd`, GNOME Shell, `gdm3`, `xdg-desktop-portal-gnome`, `thunar`, PackageKit, Tracker, Apport, WebKit bloat, and background auto-upgrade timers completely purged).
- **Zero-Autostart Radio, Compositor & Container Policy:** Bluetooth (`bluetooth.service`, `blueman-applet`), `picom`, TinyDroid (`mutara-tinydroid`), Waydroid (`waydroid-container.service`), and `wineserver` consume **`0 MB`** on default Solid Slate boot, and `picom` / Bluetooth / Waydroid / Wine automatically shut down whenever `RAM Saver` mode is activated.
- **Solid Slate Default, System-Wide Frosted Glass On Demand:** `xfwm4` compositing defaults to `false` (`0 MB`). Enabling `Frosted Glass` activates `Mutara-Glass` `12px` rounded window borders and `picom` `dual_kawase` blur (`~18-24 MiB` on Intel UHD 600); switching back to `Solid Slate` or `RAM Saver` terminates `picom` immediately and skips X11 backdrop capture inside `mutara-osd`.

---

## Keyboard Shortcuts & Touchpad Gestures

| Input / Shortcut | Action |
| :--- | :--- |
| `Super` (single tap) or `Alt + F1` | Open Whisker Menu (`Mutara Top Bar`) or `Mutara Launchpad` (`macOS Top + Dock`) |
| `Super + Tab` | Open 4-Workspace Overview (`mutara-osd`) |
| `Alt + Tab` / `Alt + Shift + Tab` | Switch windows in active workspace (`Compact List` or `Live Preview`) |
| `Super + D` | Toggle Show Desktop (minimize all / restore all) |
| `Super + Left` / `Super + Right` | Snap active window to left / right half of screen |
| `Super + Up` / `Super + Down` | Maximize active window / snap to bottom half |
| `Super + E` | Launch Dolphin File Manager (Mutara Slate Edition) |
| `Super + A` | Launch Mutara App Center |
| `Super + I` | Launch Mutara Control Center |
| `Super + U` | Open `Mutara Control Center -> Software & Updates` |
| `Ctrl + Shift + Esc` | Open `Mutara Control Center -> Task Manager` |
| `Super + Return` or `Ctrl + Alt + T` | Launch `kitty` Terminal (`Zsh` + `fastfetch`) |
| `Super + L` | Lock screen (`mutara-osd --lock-screen` / `LightDM` `mutara-greeter`) |
| `Print` / `Shift + Print` / `Alt + Print` | Fullscreen / Region / Active Window Screenshot |
| **3-Finger Swipe Left / Right (`XInput 2.4`)** | Switch to next / previous workspace (wrap-around `1 <-> 4`) |
| **3-Finger Swipe Up (`XInput 2.4`)** | Toggle 4-Workspace Overview |
| **3-Finger Swipe Down (`XInput 2.4`)** | Jump back to last visited workspace |

---

## Download, Integrity Verification & Flashing

Download `mutara-os-0.5.0-amd64.iso` (`< 2.00 GiB` single-file hybrid BIOS/UEFI image) and `mutara-os-0.5.0-amd64.iso.sha256` from [GitHub Releases](https://github.com/muktiaji13/mutara-os/releases), verify the SHA-256 checksum, and write the image to a USB drive (`>= 4 GB` via `dd`, Ventoy, or Rufus):

```bash
# 1. Verify ISO SHA-256 integrity (Linux / macOS)
sha256sum -c mutara-os-0.5.0-amd64.iso.sha256

# 2. Flash to USB (replace /dev/sdX with your target USB block device; verify via lsblk first)
sudo dd if=mutara-os-0.5.0-amd64.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

On Windows (`cmd.exe`):

```bat
certutil -hashfile mutara-os-0.5.0-amd64.iso SHA256
```

### Over-the-Air (OTA) Desktop Updates (No ISO Re-Download Needed)

Installed `MutaraOS` systems trust the GPG-signed **Mutara Official APT Repository** (`https://apt.mutaras.my.id`). Full `v0.5.0` desktop upgrades (`mutara-desktop`, `mutara-control-center`, `mutara-app-center`, and optional ecosystem apps) can be installed directly via **`Mutara App Center`** or APT without downloading or flashing a new ISO:

```bash
sudo apt update && sudo apt install -y mutara-control-center
sudo apt install -y mutara-desktop mutara-app-center
mutara-profile sync-ui
```

---

## On-Demand Profiles, Theme Packs & Runtime CLI (`mutara-profile` & `mutara-tinydroid`)

All desktop theme packs, developer toolchains, security auditing tools, Dual Android `.apk` runtimes, and Windows `.exe` support can be managed graphically from `Mutara Control Center` or via CLI:

```bash
mutara-profile status
mutara-profile apply daily                  # Default responsive desktop profile
mutara-profile apply developer              # Developer profile
mutara-profile apply security               # Security audit profile (stops Waydroid/Bluetooth)
mutara-profile apply ram-saver              # Stops picom/Bluetooth/Waydroid/Wine, forces solid themes, drops clean pagecache
mutara-profile sync-ui                      # Synchronizes GTK3/4, Dolphin QSS, kitty opacity, picom/XFWM4, and Panel/Dock layout

# Optional Desktop Theme Pack
mutara-profile install theme-macos-glass    # Activates Plank-free macOS Top + Floating Glass Mutara Dock & Mutara Launchpad

# Developer Toolchains (all support mutara-profile uninstall <pack-id>)
mutara-profile install dev-rust             # Rustup stable toolchain (rustc, cargo, clippy, rustfmt)
mutara-profile install dev-node             # Node.js 20 LTS & npm (NodeSource APT)
mutara-profile install dev-python           # Python 3 venv, dev headers & pipx
mutara-profile install dev-cpp-gtk          # CMake, Ninja, Clang & GTK desktop build dependencies
mutara-profile install dev-flutter          # Official Flutter SDK (Linux Desktop) + CMake/Ninja/Clang/GTK3
mutara-profile install dev-agy              # Google Antigravity CLI (agy)

# Modular Security Packs
mutara-profile install sec-recon            # nmap, tcpdump, socat, whois, traceroute, arp-scan
mutara-profile install sec-web              # gobuster, ffuf, sqlmap, nikto, whatweb
mutara-profile install sec-audit            # tshark, wireshark, john, hydra

# Cross-Platform Runtimes (0 MB idle boot footprint)
mutara-profile install android-tinydroid    # TinyDroid lightweight native .apk runner (~6-39 MiB PSS, X11 window)
mutara-tinydroid run-apk /path/to/app.apk   # Run an Android .apk directly in mutara-tinydroid-view (--no-telemetry)
mutara-profile install android-waydroid     # Optional Waydroid + Cage full Android 13 container
mutara-profile install windows-wine         # WineHQ Official Stable 64/32-bit runtime (.exe / .msi double-click support)
```

---

## Repository Structure

```text
MutaraOS/
|-- .github/                           # GitHub Actions CI workflow, Issue & Pull Request templates
|-- docs/screenshots/                  # Desktop & feature showcase screenshots embedded in README.md
|-- design-system/
|   |-- tokens.json                    # Centralized v0.5.0 palette, spacing, radii & typography tokens
|   |-- build-tokens.py                # Compiles GTK3/4, Qt5 QSS, Mutara-Dark/Mutara-Glass XFWM4, picom, kitty, GRUB, Plymouth
|   |-- svg_catalog.py                 # Pure-vector SVG icon & wallpaper generator (strict zero emojis)
|   `-- boot_assets.py                 # GRUB 2 & Plymouth boot/shutdown asset compiler
|-- apps/
|   |-- mutara-greeter/                # Native C11 + GTK3 LightDM greeter (with CapsLock indicator)
|   |-- mutara-osd/                    # Native C11 + GTK3 OSD, Wi-Fi Flyout, Floating Dock, Launchpad, Switcher & XInput 2.4 Gestures
|   |-- mutara-tinydroid-view/         # Native C11 + GTK3 + Cairo X11 window viewer for TinyDroid (.apk runner)
|   |-- mutara-dolphin-tip/            # C++17 Qt5 hook (libmutara-dolphin-places-tip.so) for Dolphin mount disk capacity tooltips
|   |-- mutara-control-center/         # Native Rust + GTK 4.6 11-module Control Center, System Tuner & Polkit helpers
|   |-- mutara-app-center/             # Native Rust + GTK 4.6 unified App Center & APT/Flatpak/.deb Polkit helper
|   |-- mutara-files/                  # Optional Rust + GTK 4.6 file manager (distributed via https://apt.mutaras.my.id)
|   |-- mutara-remote/                 # Optional remote desktop & PTY suite (distributed via https://apt.mutaras.my.id)
|   `-- mutara-pterodactyl/            # Optional local Pterodactyl Panel & Wings manager (distributed via https://apt.mutaras.my.id)
|-- rootfs-overlay/                    # Declarative /etc, /usr/lib/os-release, XFCE/kitty/Dolphin/qt5ct/portal configs, firmware
|-- scripts/
|   |-- lib/{common,chroot-guard}.sh   # HDD storage boundary guard & trap-safe chroot mount lifecycle
|   |-- 01-extract-iso.sh              # Unpacks Ubuntu 22.04.5 ISO, MBR/EFI boot images & squashfs
|   |-- 02-debloat-and-base.sh         # Purges Snap/GNOME/portal-gnome/thunar bloat; installs XFCE, kitty, picom, Dolphin, Firefox .deb
|   |-- 03-build-apps-in-chroot.sh     # Builds native Jammy (glibc 2.35) C, C++ & Rust binaries (-j 1 thermal-safe)
|   |-- 04-apply-design-system.sh      # Applies compiled design tokens, xdg-desktop-portal-gtk rules, Casper hooks & initramfs
|   |-- 05-pack-iso.sh                 # Packs squashfs (XZ 1 MiB BCJ < 2.00 GiB fallback) & hybrid BIOS/UEFI GPT ISO
|   |-- build-mutara-desktop-deb.sh    # Builds mutara-desktop_0.5.0_amd64.deb and v0.5.0 ecosystem .deb packages
|   |-- apply-live-v050.sh             # Idempotent live upgrade script for running MutaraOS laptops
|   |-- 06-vm-visual-and-perf-qa.sh    # Automated QEMU/KVM Live boot, SSH telemetry & multi-resolution visual QA
|   `-- 07-vm-calamares-install-qa.sh  # Automated two-phase UEFI OVMF Calamares disk installation & reboot QA
`-- tests/                             # Design system, governance, overlay, TinyDroid, Wine, chroot-guard, rootfs & <2 GiB ISO suites
```

---

## Building from Source

The remaster pipeline runs entirely inside an HDD-backed workspace (`/mnt/hdd/home/mukti/.cache/mutara-build`) with single-worker thermal throttling (`CARGO_BUILD_JOBS=1`, `MUTARA_SQUASHFS_PROCESSORS=1`) so low-power laptops and host SSDs stay cool and unburdened.

### 1. Run Automated Verification Suites

```bash
python3 -m unittest tests/test_repo_governance.py
python3 -m unittest tests/test_design_system.py
bash tests/test_v030_overlay_scripts.sh
bash tests/test_mutara_tinydroid.sh
bash tests/test_mutara_wine.sh
bash tests/test_storage_guard.sh
make -C apps/mutara-greeter test
make -C apps/mutara-osd test
make -C apps/mutara-tinydroid-view test
make -C apps/mutara-dolphin-tip test
bash apps/mutara-osd/tests/test_osd_x11_e2e.sh
```

### 2. Build Hybrid BIOS + UEFI ISO (`mutara-os-0.5.0-amd64.iso`, `< 2.00 GiB`)

```bash
# Step 01 & 02 are only needed on initial extraction; incremental rebuilds can start at Step 03
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo env MUTARA_ZSTD_LEVEL=15 MUTARA_SQUASHFS_PROCESSORS=1 bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.5.0-amd64.iso
```

---

## Mutara Ecosystem Repositories

- **[mutara-os](https://github.com/muktiaji13/mutara-os)** - OS remaster pipeline, centralized design system, `mutara-greeter`, `mutara-osd`, `mutara-tinydroid-view`, `mutara-dolphin-tip`, and declarative rootfs overlay
- **[mutara-system](https://github.com/muktiaji13/mutara-system)** - `Mutara Control Center`, `Mutara System Tuner`, and Polkit privileged helpers
- **[mutara-app-center](https://github.com/muktiaji13/mutara-app-center)** - `Mutara App Center` unified GTK4 software store
- **[mutara-apt-repo](https://github.com/muktiaji13/mutara-apt-repo)** - Signed official APT repository (`https://apt.mutaras.my.id`)
- **[mutara-remote](https://github.com/muktiaji13/mutara-remote)** - Native remote desktop & terminal session suite
- **[mutara-files](https://github.com/muktiaji13/mutara-files)** - Lightweight Rust + GTK4 file manager

---

## License

MutaraOS is free and open-source software licensed under the [GNU General Public License v3.0](LICENSE).
Copyright (C) 2026 Mukti (`theyogapratama87@gmail.com`).
