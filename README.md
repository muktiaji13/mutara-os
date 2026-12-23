# MutaraOS 0.4.0 LTS ("Slate")

[![Release](https://img.shields.io/badge/release-v0.4.0%20LTS-2563EB)](https://github.com/muktiaji13/mutara-os/releases)
[![Base](https://img.shields.io/badge/base-Ubuntu%2022.04.5%20HWE-06B6D4)](https://ubuntu.com/)
[![Desktop](https://img.shields.io/badge/desktop-XFCE%204.16%20%2B%20Mutara%20Slate-182235)](#architecture--core-components)
[![Idle RAM](https://img.shields.io/badge/cold--boot%20RAM-~480%20MiB-10B981)](#performance--hardware-profile)
[![CI](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml/badge.svg)](https://github.com/muktiaji13/mutara-os/actions/workflows/ci.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-334155)](LICENSE)

**MutaraOS** is a lightweight, cohesive, developer- and security-focused Linux desktop operating system remastered from **Ubuntu 22.04.5 LTS (`amd64`, HWE Kernel `6.8`)** for responsive everyday workflows on low-power laptops and workstations (tested directly on `Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600`, `Realtek RTL8821CE`).

> **Design Principle:** *"Premium appearance without unnecessary resource consumption. Every pixel has a purpose, every component follows a single token system, and every background service must justify its memory footprint."*

---

## What's New in `v0.4.0`

- **Native Mutara Wi-Fi & Network Quick Flyout (`mutara-osd`):** Replaces `nm-applet`'s static checkbox menu with an async `nmcli`-backed Solid/Frosted-Glass tray flyout (`0 MB` extra daemon) featuring explicit **`Disable Wi-Fi`** / **`Enable Wi-Fi`** action labels, automatic filtering of virtual/container bridges (`docker0`, `pterodactyl0`, `lxcbr0`, `veth*`, `vh*`), inline WPA passphrase connection, and 1-click `Rescan`, `Advanced`, and `Monitor` actions.
- **KDE Dolphin Slate Edition & Expanded `Mutara-Icons`:** Compiled `qt5ct` QPalette + `mutara-slate-dark.qss` / `mutara-glass-dark.qss` stylesheets directly from `design-system/tokens.json` alongside pure-vector Slate-Blue/Cyan SVGs across folders, drives, MIME file types, and toolbar glyphs (`Inherits=Papirus-Dark,Adwaita,hicolor`), paired with `xfce4-terminal` (`Shift + F4`) integration and `0 MB` Baloo background overhead.
- **Optional Frosted-Glass UI & Multitasking Shell (`mutara-osd`):** Solid Slate by default (`0` compositor overhead) with an instant `Frosted Glass` visual toggle, `Super + Tab` 4-workspace overview, `Alt + Tab` current-workspace window switcher (`Compact List` or `Live Window Preview`), 3-finger `libinput` touchpad swipe gestures, bottom-center Brightness & Volume pill OSDs, and `Super + D` toggle-desktop support.
- **Desktop UX Polish:** Added `<Super>Left` / `Right` / `Up` / `Down` window snapping for numpad-less laptops, fixed GTK3 dark menu checkmarks/radios and disabled header states in `Mutara-Dark`, registered `.deb` -> `Mutara App Center`, archives -> `File Roller`, and images -> `Ristretto`, and masked unused `geoclue-demo-agent` / `nm-applet` autostarts.

---

## Architecture & Core Components

| Layer | Component | Implementation & Resource Profile |
| :--- | :--- | :--- |
| **Design Tokens** | `design-system/tokens.json` + `build-tokens.py` | Single source of truth generating GTK3, GTK4, Qt5 (`mutara-slate-dark.qss` & `mutara-glass-dark.qss`), XFWM4, `Mutara-Icons` vector SVGs, wallpapers, GRUB 2, Plymouth, Terminal, and Calamares QSS |
| **Display Greeter** | `mutara-greeter` (`/usr/sbin/mutara-greeter`) | Native C11 + GTK3 LightDM greeter (`< 18 MiB` RAM), 1-keystroke `Enter` Live login (`nopasswdlogin`), enforced password auth on installed systems |
| **Desktop & OSD** | XFCE `4.16` + `mutara-osd` (`/usr/bin/mutara-osd`) | Single `32px` top bar, C11 + GTK3 + Cairo + X11/XInput2 daemon (`~6 MiB` PSS) powering Brightness/Volume pills, Wi-Fi Quick Flyout, `Super + Tab`, `Alt + Tab`, `Super + D`, and 3-finger touchpad gestures |
| **File Manager** | KDE Dolphin (`dolphin` + `qt5ct` + `kio-extras`) | Native Slate Dark QSS, custom `Mutara-Icons` places/MIME SVGs, `File Roller` archive integration, `xfce4-terminal` (`Shift + F4`), Baloo indexer disabled |
| **System Control** | `mutara-control-center` + `mutara-tuner` | Native Rust + GTK `4.6` 11-module control suite (`<= 42 MiB` active private `RssAnon`), Polkit-hardened helpers, OS Modes (`Daily`, `Developer`, `Security`, `RAM Saver`), and modular `Software & Updates` |
| **Package Store** | `mutara-app-center` + Signed Mutara APT Repo | Native Rust + GTK `4.6` store managing Ubuntu APT, GPG-signed Mutara APT packages, optional Flatpak, and local `.deb` packages |
| **Cross-Platform** | `mutara-android` + `mutara-wine` (On-Demand) | Zero-boot-overhead modular installers for **Waydroid + Cage** Android (`.apk`) and **WineHQ Official Stable** Windows 64/32-bit (`.exe` / `.msi`) runtimes |
| **Wireless & Kernel** | Ubuntu `6.8` HWE + `iwd` + `rtw88` tuning | `iwd` wireless backend (`wpa_supplicant` masked), Realtek `rtw8821c` `24.11` firmware, `disable_aspm=y`, `disable_lps_deep=y`, `pcie_aspm.policy=performance` |
| **Disk Installer** | Calamares `3.2` + `mutara-efi-postinstall` | Custom Slate QSS installer with automated UEFI ESP shim/GRUB synchronization (`/EFI/MutaraOS`, `/EFI/ubuntu`, `/EFI/BOOT`) for Secure Boot ON/OFF |

---

## Performance & Hardware Profile

- **Cold-Boot Effective RAM:** `~450 - 520 MiB` (`zram` `zstd` compressed swap pre-enabled; `snapd`, GNOME Shell, `gdm3`, PackageKit, Tracker, Apport, and background auto-upgrade timers completely purged).
- **Zero-Autostart Radio & Container Policy:** Bluetooth (`bluetooth.service`, `blueman-applet`), Waydroid (`waydroid-container.service`), and `wineserver` consume **`0 MB`** at boot and automatically shut down whenever `RAM Saver` mode is activated.
- **Solid Slate Default, Frosted Glass On Demand:** `xfwm4` compositing defaults to `false` for zero XRender compositing cost, automatically enabling shadowless compositing only when `Frosted Glass` or `Live Window Preview` is selected in `Mutara Control Center -> Settings` (and automatically suspending under `RAM Saver`).

---

## Keyboard Shortcuts & Touchpad Gestures

| Input / Shortcut | Action |
| :--- | :--- |
| `Super` (single tap) or `Alt + F1` | Open Whisker Application Launcher |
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
| `Super + Return` or `Ctrl + Alt + T` | Launch `xfce4-terminal` (`Zsh` + `fastfetch`) |
| `Super + L` | Lock screen (`LightDM` / `mutara-greeter`) |
| `Print` / `Shift + Print` / `Alt + Print` | Fullscreen / Region / Active Window Screenshot |
| **3-Finger Swipe Left / Right** | Switch to next / previous workspace (wrap-around `1 <-> 4`) |
| **3-Finger Swipe Up** | Toggle 4-Workspace Overview |
| **3-Finger Swipe Down** | Jump back to last visited workspace |

---

## Download, Integrity Verification & Flashing

Download `mutara-os-0.4.0-amd64.iso` and `mutara-os-0.4.0-amd64.iso.sha256` from [GitHub Releases](https://github.com/muktiaji13/mutara-os/releases), verify the SHA-256 checksum, and write the hybrid BIOS/UEFI image to a USB drive (`>= 4 GB`):

```bash
sha256sum -c mutara-os-0.4.0-amd64.iso.sha256

# Replace /dev/sdX with your target USB block device (verify via lsblk first)
sudo dd if=mutara-os-0.4.0-amd64.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

---

## On-Demand Profiles & Runtime CLI (`mutara-profile`)

All developer toolchains, security auditing tools, Android `.apk` support, and Windows `.exe` support can be managed graphically from `Mutara Control Center -> Software & Updates` or via CLI:

```bash
mutara-profile status
mutara-profile apply daily                  # Default responsive desktop profile
mutara-profile apply developer              # Developer profile
mutara-profile apply security               # Security audit profile (stops Waydroid/Bluetooth)
mutara-profile apply ram-saver              # Disables compositing/glass, stops Bluetooth/Waydroid/Wine, drops clean pagecache
mutara-profile sync-ui                      # Synchronizes GTK3, GTK4, Qt5 Dolphin QSS, and XFWM4 compositor state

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
|-- design-system/
|   |-- tokens.json                    # Centralized v0.4.0 palette, spacing, radii & typography tokens
|   |-- build-tokens.py                # Compiles GTK3/4, Qt5 QSS, XFWM4, Mutara-Icons, GRUB, Plymouth, Calamares
|   |-- svg_catalog.py                 # Pure-vector SVG icon & wallpaper generator (strict zero emojis)
|   `-- boot_assets.py                 # GRUB 2 & Plymouth boot/shutdown asset compiler
|-- apps/
|   |-- mutara-greeter/                # Native C11 + GTK3 LightDM greeter
|   |-- mutara-osd/                    # Native C11 + GTK3 OSD, Wi-Fi Quick Flyout, Workspace/Window Switcher & Gestures
|   |-- mutara-control-center/         # Native Rust + GTK 4.6 11-module Control Center, System Tuner & Polkit helpers
|   |-- mutara-app-center/             # Native Rust + GTK 4.6 unified App Center & APT/Flatpak/.deb Polkit helper
|   |-- mutara-files/                  # Optional Rust + GTK 4.6 file manager (distributed via Mutara APT repo)
|   |-- mutara-remote/                 # Optional remote desktop & PTY suite (distributed via Mutara APT repo)
|   `-- mutara-pterodactyl/            # Optional local Pterodactyl Panel & Wings manager (distributed via Mutara APT repo)
|-- rootfs-overlay/                    # Declarative /etc, /usr/lib/os-release, XFCE/Dolphin/qt5ct configs, Calamares, firmware
|-- scripts/
|   |-- lib/{common,chroot-guard}.sh   # HDD storage boundary guard & trap-safe chroot mount lifecycle
|   |-- 01-extract-iso.sh              # Unpacks Ubuntu 22.04.5 ISO, MBR/EFI boot images & squashfs
|   |-- 02-debloat-and-base.sh         # Purges Snap/GNOME bloat; installs XFCE, Dolphin, qt5ct, Firefox .deb, iwd, Zsh
|   |-- 03-build-apps-in-chroot.sh     # Builds native Jammy (glibc 2.35) C & Rust binaries (-j 1 thermal-safe)
|   |-- 04-apply-design-system.sh      # Applies compiled design tokens, Casper hooks, Plymouth & initramfs
|   |-- 05-pack-iso.sh                 # Packs Zstd squashfs & hybrid BIOS/UEFI GPT ISO (mutara-os-0.4.0-amd64.iso)
|   |-- 06-vm-visual-and-perf-qa.sh    # Automated QEMU/KVM Live boot, SSH telemetry & multi-resolution visual QA
|   `-- 07-vm-calamares-install-qa.sh  # Automated two-phase UEFI OVMF Calamares disk installation & reboot QA
`-- tests/                             # Design system, governance, overlay, Wine, chroot-guard, rootfs & ISO test suites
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

### 2. Build Hybrid BIOS + UEFI ISO (`mutara-os-0.4.0-amd64.iso`)

```bash
# Step 01 & 02 are only needed on initial extraction; incremental rebuilds can start at Step 03
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo env MUTARA_ZSTD_LEVEL=12 MUTARA_SQUASHFS_PROCESSORS=1 bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.4.0-amd64.iso
```

---

## Mutara Ecosystem Repositories

- **[mutara-os](https://github.com/muktiaji13/mutara-os)** — OS remaster pipeline, centralized design system, `mutara-greeter`, `mutara-osd`, and declarative rootfs overlay
- **[mutara-system](https://github.com/muktiaji13/mutara-system)** — `Mutara Control Center`, `Mutara System Tuner`, and Polkit privileged helpers
- **[mutara-app-center](https://github.com/muktiaji13/mutara-app-center)** — `Mutara App Center` unified GTK4 software store
- **[mutara-apt-repo](https://github.com/muktiaji13/mutara-apt-repo)** — Signed official APT repository (`https://muktiaji13.github.io/mutara-apt-repo`)
- **[mutara-remote](https://github.com/muktiaji13/mutara-remote)** — Native remote desktop & terminal session suite
- **[mutara-files](https://github.com/muktiaji13/mutara-files)** — Lightweight Rust + GTK4 file manager

---

## License

MutaraOS is free and open-source software licensed under the [GNU General Public License v3.0](LICENSE).
Copyright (C) 2026 Mukti (`theyogapratama87@gmail.com`).
