# MutaraOS 0.4.0 LTS ("Slate")

[![Release](https://img.shields.io/badge/release-v0.4.0%20LTS-2563EB)](https://github.com/muktiaji13/mutara-os/releases)
[![Base](https://img.shields.io/badge/base-Ubuntu%2022.04.5%20HWE-06B6D4)](https://ubuntu.com/)
[![Desktop](https://img.shields.io/badge/desktop-XFCE%204.16%20%2B%20Mutara%20Slate%2FGlass-182235)](#architecture--core-components)
[![ISO Size](https://img.shields.io/badge/public%20ISO-%3C%202.00%20GiB-0EA5E9)](#download-integrity-verification--flashing)
[![Idle RAM](https://img.shields.io/badge/cold--boot%20RAM-~480%20MiB-10B981)](#performance--hardware-profile)
[![CI](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml/badge.svg)](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-334155)](LICENSE)

**MutaraOS** is a lightweight, cohesive, developer- and security-focused Linux desktop operating system remastered from **Ubuntu 22.04.5 LTS (`amd64`, HWE Kernel `6.8`)** for responsive everyday workflows on low-power laptops and workstations (tested directly on `Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600`, `Realtek RTL8821CE`).

> **Design Principle:** *"Premium appearance without unnecessary resource consumption. Every pixel has a purpose, every component follows a single token system, and every background service must justify its memory footprint."*

---

## What's New in `v0.4.0`

- **System-Wide Frosted Glass, `12px` Rounded Corners & `Mutara-Glass` Window Borders:** Solid Slate remains the zero-compositor default (`0 MB`), while toggling **`Frosted Glass`** in `Mutara Control Center -> Settings` switches `xfwm4` to 32-bit RGBA **`Mutara-Glass`** frames and launches a tuned **`picom`** compositor (`glx` `dual_kawase` blur `strength = 8`, `background-fixed = true`, `corner-radius = 12`, `round-borders = 1`, with automatic `picom-glass-xrender.conf` fallback on software VMs) across the frosted ice-slate top panel, Whisker Menu, window borders, **`kitty`** (`0.74` live opacity), Control Center, App Center, KDE Dolphin (`mutara-glass-dark.qss`), notifications, `Mutara Dock`, and `mutara-osd` popups.
- **Downloadable `macOS Top + Dock` Theme Pack (`theme-macos-glass`), Floating Glass `Mutara Dock` & `Mutara Launchpad`:** Optional 1-click theme pack in `Mutara Control Center -> Settings -> Panel & App Menu` (or `mutara-profile install theme-macos-glass`) that reconfigures `xfce4-panel` into a clean `28px` status-only top bar (removing Whisker Menu and open-apps Tasklist from the top-left; keeping workspace pager, Wi-Fi/Brightness tray, audio, power, and clock on the right), renders a native floating frosted-glass **`Mutara Dock`** (`12px` floating margin above the bottom edge with live GPU `dual_kawase` blur, hover lift, running indicators, and intelligent auto-hide), and routes `Super` / `Alt + F1` to **`Mutara Launchpad`** (`6 x 4` paginated frosted-glass app launcher inside `mutara-osd`).
- **`kitty` as Sole Primary Terminal Emulator:** Replaces legacy GTK3 terminal packages with GPU/font-tuned **`kitty`** (`JetBrains Mono`, zero audio bell, zero close confirmation, live `SIGUSR1` opacity reload between `1.0` Solid Slate and `0.74` Frosted Glass) across `<Super>Return`, `<Primary><Alt>t`, XFCE helpers, Whisker favorites, `Mutara Dock`, and Dolphin `Shift + F4`.
- **Hybrid `XInput 2.4` + Direct `libinput` 3-Finger Touchpad Workspace Gestures:** `mutara-osd` combines **`XInput 2.4`** (`XIGrabSwipeGestureBegin`) with a direct `uaccess`-governed **`libinput`** touchpad reader (so Ubuntu 22.04 `xf86-input-libinput 1.2.x` laptops get reliable 3-finger swipes over any open window while accidental 2-finger desktop scroll workspace switching is disabled) with instant live `Enabled`/`Disabled` toggling.
- **Native Wi-Fi Quick Flyout, Dolphin Slate Edition & `< 2.00 GiB` Public ISO:** Async `nmcli` Wi-Fi tray flyout with explicit **`Disable Wi-Fi`** / **`Enable Wi-Fi`** wording and virtual bridge filtering, `mutara-slate-dark.qss` + pure-vector `Mutara-Icons` for KDE Dolphin, and an audited `< 2.00 GiB` (`< 2,147,483,648` bytes) hybrid BIOS/UEFI ISO for single-file GitHub Releases.

---

## Desktop & Feature Showcase

![MutaraOS Frosted Glass Desktop, Mutara Dock, kitty Terminal, Brightness OSD Pill, and 32-Bit RGBA Frosted-Glass Notification](docs/screenshots/01-frosted-glass-desktop-and-notify.png)

*System-wide Frosted Glass mode (`macOS Top + Dock` layout): `28px` frosted status bar, live `dual_kawase` blurred `kitty` terminal (`0.74` opacity), floating frosted-glass `Mutara Dock`, interactive bottom Brightness OSD pill, and 32-bit RGBA Frosted-Glass `xfce4-notifyd` OS Notification (`OTA v0.4.1`).*

| Feature Preview | Feature Preview |
| :---: | :---: |
| ![Mutara Launchpad Frosted Glass App Grid](docs/screenshots/02-mutara-launchpad-glass.png)<br>**`Mutara Launchpad` (`6 x 4` Paginated Glass App Grid)**<br>Triggered via `Super` or `Alt + F1` under `macOS Top + Dock` with instant search filtering and pure-vector `Mutara-Icons`. | ![MutaraOS 4-Workspace Overview](docs/screenshots/03-workspace-overview-glass.png)<br>**4-Workspace Overview (`Super + Tab` & 3-Finger Swipe Up)**<br>Native C11 + GTK3 + Cairo multitasking switcher inside `mutara-osd` (`~6 MiB` PSS) with arrow navigation and click-to-focus. |
| ![Mutara Control Center Desktop Appearance and Multitasking](docs/screenshots/04-mutara-control-center-settings.png)<br>**`Mutara Control Center v0.4.1` (`Desktop Appearance & Multitasking`)**<br>Live 1-click toggle between `Solid Slate` (`0 MB` compositor) and `Frosted Glass`, `Compact List` vs `Live Preview` `Alt + Tab`, 3-finger gestures, and layout switching. | ![Mutara Control Center Software and Modular Toolchains](docs/screenshots/05-mutara-software-and-toolchains.png)<br>**`Software & Updates` (OS Modes & On-Demand Packs)**<br>Switch between `Daily`, `Developer`, `Security`, and `RAM Saver` modes, control Never-Auto-On Bluetooth, and install `Toolchains`, `Kali-Sec`, `Android (.apk)`, and `Windows (.exe)`. |
| ![KDE Dolphin Mutara Slate and Glass Edition](docs/screenshots/06-dolphin-mutara-slate-glass.png)<br>**KDE Dolphin (`Mutara Slate & Glass Edition`)**<br>Styled via `qt5ct` (`mutara-slate-dark.qss` / `mutara-glass-dark.qss`) and pure-vector `Mutara-Icons` with `kitty` (`Shift + F4`) and `File Roller` integration. | ![Mutara App Center Unified Software Store](docs/screenshots/07-mutara-app-center.png)<br>**`Mutara App Center` & Official Signed APT Repository**<br>Native Rust + GTK 4.6 store managing Ubuntu APT, GPG-signed Mutara ecosystem packages (including OTA desktop upgrades), Flatpak, and local `.deb` installers. |

---

## Architecture & Core Components

| Layer | Component | Implementation & Resource Profile |
| :--- | :--- | :--- |
| **Design Tokens** | `design-system/tokens.json` + `build-tokens.py` | Single source of truth generating GTK3, GTK4, Qt5 (`mutara-slate-dark.qss` & `mutara-glass-dark.qss`), `Mutara-Dark` & `Mutara-Glass` XFWM4, `picom`, `kitty`, `Plank`, `Mutara-Icons` vector SVGs, GRUB 2, Plymouth, and Calamares QSS |
| **Display Greeter** | `mutara-greeter` (`/usr/sbin/mutara-greeter`) | Native C11 + GTK3 LightDM greeter (`< 18 MiB` RAM), 1-keystroke `Enter` Live login (`nopasswdlogin`), enforced password auth on installed systems |
| **Desktop & OSD** | XFCE `4.16` + `mutara-osd` + optional `picom` / `Plank` | `32px` Mutara Top Bar (or `28px` status bar + `Plank` dock), C11 + GTK3 + Cairo + XInput 2.4 daemon (`~6 MiB` PSS) powering Brightness/Volume pills, Wi-Fi Quick Flyout, `Mutara Launchpad`, `Super + Tab`, `Alt + Tab`, `Super + D`, and 3-finger swipes |
| **Terminal** | `kitty` (`~/.config/kitty/kitty.conf`) | Primary hardware-accelerated terminal emulator with live `SIGUSR1` Solid (`1.0`) / Frosted Glass (`0.74`) opacity switching (`Zsh` + `fastfetch`) |
| **File Manager** | KDE Dolphin (`dolphin` + `qt5ct` + `kio-extras`) | Native Slate Dark & Glass Dark QSS, custom `Mutara-Icons` places/MIME SVGs, `File Roller` archive integration, `kitty` (`Shift + F4`), Baloo indexer disabled |
| **System Control** | `mutara-control-center` + `mutara-tuner` | Native Rust + GTK `4.6` 11-module control suite (`<= 42 MiB` active private `RssAnon`), Polkit-hardened helpers, OS Modes (`Daily`, `Developer`, `Security`, `RAM Saver`), Desktop Appearance & Layout Switcher, and `Software & Updates` |
| **Package Store** | `mutara-app-center` + Signed Mutara APT Repo | Native Rust + GTK `4.6` store managing Ubuntu APT, GPG-signed Mutara APT packages, optional Flatpak, and local `.deb` packages |
| **Cross-Platform** | `mutara-android` + `mutara-wine` (On-Demand) | Zero-boot-overhead modular installers for **Waydroid + Cage** Android (`.apk`) and **WineHQ Official Stable** Windows 64/32-bit (`.exe` / `.msi`) runtimes |
| **Wireless & Kernel** | Ubuntu `6.8` HWE + `iwd` + `rtw88` tuning | `iwd` wireless backend (`wpa_supplicant` masked), Realtek `rtw8821c` `24.11` firmware, `disable_aspm=y`, `disable_lps_deep=y`, `pcie_aspm.policy=performance` |
| **Disk Installer** | Calamares `3.2` + `mutara-efi-postinstall` | Custom Slate QSS installer with automated UEFI ESP shim/GRUB synchronization (`/EFI/MutaraOS`, `/EFI/ubuntu`, `/EFI/BOOT`) for Secure Boot ON/OFF |

---

## Performance & Hardware Profile

- **Cold-Boot Effective RAM:** `~450 - 520 MiB` (`zram` `zstd` compressed swap pre-enabled; `snapd`, GNOME Shell, `gdm3`, PackageKit, Tracker, Apport, WebKit bloat, and background auto-upgrade timers completely purged).
- **Zero-Autostart Radio, Compositor & Container Policy:** Bluetooth (`bluetooth.service`, `blueman-applet`), `picom`, `Plank`, Waydroid (`waydroid-container.service`), and `wineserver` consume **`0 MB`** on default Solid Slate boot, and `picom` / Bluetooth / Waydroid / Wine automatically shut down whenever `RAM Saver` mode is activated.
- **Solid Slate Default, System-Wide Frosted Glass On Demand:** `xfwm4` compositing defaults to `false` (`0 MB`). Enabling `Frosted Glass` activates `Mutara-Glass` `12px` rounded window borders and `picom` `dual_kawase` blur (`~18-24 MiB` on Intel UHD 600); switching back to `Solid Slate` or `RAM Saver` terminates `picom` immediately.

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
| `Super + L` | Lock screen (`LightDM` / `mutara-greeter`) |
| `Print` / `Shift + Print` / `Alt + Print` | Fullscreen / Region / Active Window Screenshot |
| **3-Finger Swipe Left / Right (`XInput 2.4`)** | Switch to next / previous workspace (wrap-around `1 <-> 4`) |
| **3-Finger Swipe Up (`XInput 2.4`)** | Toggle 4-Workspace Overview |
| **3-Finger Swipe Down (`XInput 2.4`)** | Jump back to last visited workspace |

---

## Download, Integrity Verification & Flashing

Download `mutara-os-0.4.0-amd64.iso.part*` and `mutara-os-0.4.0-amd64.iso.sha256` (or the single-file `< 2.00 GiB` `mutara-os-0.4.0-amd64.iso` when available) from [GitHub Releases](https://github.com/muktiaji13/mutara-os/releases), reassemble the split chunks if downloading the multi-part assets, verify the SHA-256 checksum, and write the hybrid BIOS/UEFI image to a USB drive (`>= 4 GB` via `dd`, Ventoy, or Rufus):

```bash
# 1. Reassemble split release parts (Linux / macOS)
cat mutara-os-0.4.0-amd64.iso.part* > mutara-os-0.4.0-amd64.iso

# 2. Verify full-ISO (and per-part) SHA-256 integrity
sha256sum -c mutara-os-0.4.0-amd64.iso.sha256
sha256sum -c SHA256SUMS.txt

# 3. Flash to USB (replace /dev/sdX with your target USB block device; verify via lsblk first)
sudo dd if=mutara-os-0.4.0-amd64.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

On Windows (`cmd.exe`):

```bat
copy /b mutara-os-0.4.0-amd64.iso.part* mutara-os-0.4.0-amd64.iso
certutil -hashfile mutara-os-0.4.0-amd64.iso SHA256
```

### Over-the-Air (OTA) Desktop Updates (No ISO Re-Download Needed)

Installed `MutaraOS v0.4.0` systems already trust the GPG-signed **Mutara Official APT Repository** (`https://muktiaji13.github.io/mutara-apt-repo`). New desktop UI upgrades, theme assets, and `mutara-profile` enhancements (such as **`Mutara Control Center v0.4.1`** with true 32-bit RGBA Frosted-Glass OS Notifications) can be applied directly via **`Mutara App Center`** or APT without downloading or flashing a new ISO:

```bash
sudo apt update && sudo apt install -y mutara-control-center
mutara-profile sync-ui
```

---

## On-Demand Profiles, Theme Packs & Runtime CLI (`mutara-profile`)

All desktop theme packs, developer toolchains, security auditing tools, Android `.apk` support, and Windows `.exe` support can be managed graphically from `Mutara Control Center` or via CLI:

```bash
mutara-profile status
mutara-profile apply daily                  # Default responsive desktop profile
mutara-profile apply developer              # Developer profile
mutara-profile apply security               # Security audit profile (stops Waydroid/Bluetooth)
mutara-profile apply ram-saver              # Stops picom/Bluetooth/Waydroid/Wine, forces solid themes, drops clean pagecache
mutara-profile sync-ui                      # Synchronizes GTK3/4, Dolphin QSS, kitty opacity, picom/XFWM4, and Panel/Plank layout

# Optional Desktop Theme Pack
mutara-profile install theme-macos-glass    # Installs Plank dock runtime for macOS Top + Dock & Mutara Launchpad layout

# Developer Toolchains
mutara-profile install dev-rust             # Rustup stable toolchain (rustc, cargo, clippy, rustfmt)
mutara-profile install dev-node             # Node.js 20 LTS & npm (NodeSource APT)
mutara-profile install dev-python           # Python 3 venv, dev headers & pipx
mutara-profile install dev-flutter          # CMake, Ninja, Clang & GTK desktop build dependencies
mutara-profile install dev-agy              # Google Antigravity CLI (agy)

# Modular Security Packs
mutara-profile install sec-recon            # nmap, tcpdump, socat, whois, traceroute, arp-scan
mutara-profile install sec-web              # gobuster, ffuf, sqlmap, nikto, whatweb
mutara-profile install sec-audit            # tshark, wireshark, john, hydra

# Cross-Platform Runtimes (0 MB idle boot footprint)
mutara-profile install android-waydroid     # Waydroid + Cage X11 window bridge (.apk double-click support)
mutara-profile install windows-wine         # WineHQ Official Stable 64/32-bit runtime (.exe / .msi double-click support)
```

---

## Repository Structure

```text
MutaraOS/
|-- .github/                           # GitHub Actions CI workflow, Issue & Pull Request templates
|-- docs/screenshots/                  # Desktop & feature showcase screenshots embedded in README.md
|-- design-system/
|   |-- tokens.json                    # Centralized v0.4.0 palette, spacing, radii & typography tokens
|   |-- build-tokens.py                # Compiles GTK3/4, Qt5 QSS, Mutara-Dark/Mutara-Glass XFWM4, picom, kitty, Plank, GRUB, Plymouth
|   |-- svg_catalog.py                 # Pure-vector SVG icon & wallpaper generator (strict zero emojis)
|   `-- boot_assets.py                 # GRUB 2 & Plymouth boot/shutdown asset compiler
|-- apps/
|   |-- mutara-greeter/                # Native C11 + GTK3 LightDM greeter
|   |-- mutara-osd/                    # Native C11 + GTK3 OSD, Wi-Fi Quick Flyout, Mutara Launchpad, Switcher & XInput 2.4 Gestures
|   |-- mutara-control-center/         # Native Rust + GTK 4.6 11-module Control Center, System Tuner & Polkit helpers
|   |-- mutara-app-center/             # Native Rust + GTK 4.6 unified App Center & APT/Flatpak/.deb Polkit helper
|   |-- mutara-files/                  # Optional Rust + GTK 4.6 file manager (distributed via Mutara APT repo)
|   |-- mutara-remote/                 # Optional remote desktop & PTY suite (distributed via Mutara APT repo)
|   `-- mutara-pterodactyl/            # Optional local Pterodactyl Panel & Wings manager (distributed via Mutara APT repo)
|-- rootfs-overlay/                    # Declarative /etc, /usr/lib/os-release, XFCE/kitty/Dolphin/qt5ct configs, Calamares, firmware
|-- scripts/
|   |-- lib/{common,chroot-guard}.sh   # HDD storage boundary guard & trap-safe chroot mount lifecycle
|   |-- 01-extract-iso.sh              # Unpacks Ubuntu 22.04.5 ISO, MBR/EFI boot images & squashfs
|   |-- 02-debloat-and-base.sh         # Purges Snap/GNOME/WebKit bloat; installs XFCE, kitty, picom, Dolphin, Firefox .deb, iwd, Zsh
|   |-- 03-build-apps-in-chroot.sh     # Builds native Jammy (glibc 2.35) C & Rust binaries (-j 1 thermal-safe)
|   |-- 04-apply-design-system.sh      # Applies compiled design tokens, Casper hooks, Plymouth & initramfs
|   |-- 05-pack-iso.sh                 # Packs squashfs (XZ 1 MiB BCJ < 2.00 GiB fallback) & hybrid BIOS/UEFI GPT ISO
|   |-- 06-vm-visual-and-perf-qa.sh    # Automated QEMU/KVM Live boot, SSH telemetry & multi-resolution visual QA
|   `-- 07-vm-calamares-install-qa.sh  # Automated two-phase UEFI OVMF Calamares disk installation & reboot QA
`-- tests/                             # Design system, governance, overlay, Wine, chroot-guard, rootfs & <2 GiB ISO test suites
```

---

## Building from Source

The remaster pipeline runs entirely inside an HDD-backed workspace (`/mnt/hdd/home/mukti/.cache/mutara-build`) with single-worker thermal throttling (`CARGO_BUILD_JOBS=1`, `MUTARA_SQUASHFS_PROCESSORS=1`) so low-power laptops and host SSDs stay cool and unburdened.

### 1. Run Automated Verification Suites

```bash
python3 -m unittest tests/test_repo_governance.py
python3 -m unittest tests/test_design_system.py
bash tests/test_v030_overlay_scripts.sh
bash tests/test_mutara_wine.sh
bash tests/test_storage_guard.sh
make -C apps/mutara-greeter test
make -C apps/mutara-osd test
bash apps/mutara-osd/tests/test_osd_x11_e2e.sh
```

### 2. Build Hybrid BIOS + UEFI ISO (`mutara-os-0.4.0-amd64.iso`, `< 2.00 GiB`)

```bash
# Step 01 & 02 are only needed on initial extraction; incremental rebuilds can start at Step 03
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo env MUTARA_ZSTD_LEVEL=15 MUTARA_SQUASHFS_PROCESSORS=1 bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.4.0-amd64.iso
```

---

## Mutara Ecosystem Repositories

- **[mutara-os](https://github.com/muktiaji13/mutara-os)** - OS remaster pipeline, centralized design system, `mutara-greeter`, `mutara-osd`, and declarative rootfs overlay
- **[mutara-system](https://github.com/muktiaji13/mutara-system)** - `Mutara Control Center`, `Mutara System Tuner`, and Polkit privileged helpers
- **[mutara-app-center](https://github.com/muktiaji13/mutara-app-center)** - `Mutara App Center` unified GTK4 software store
- **[mutara-apt-repo](https://github.com/muktiaji13/mutara-apt-repo)** - Signed official APT repository (`https://muktiaji13.github.io/mutara-apt-repo`)
- **[mutara-remote](https://github.com/muktiaji13/mutara-remote)** - Native remote desktop & terminal session suite
- **[mutara-files](https://github.com/muktiaji13/mutara-files)** - Lightweight Rust + GTK4 file manager

---

## License

MutaraOS is free and open-source software licensed under the [GNU General Public License v3.0](LICENSE).
Copyright (C) 2026 Mukti (`theyogapratama87@gmail.com`).
