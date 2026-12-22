# MutaraOS 0.3.0 LTS ("Slate")

**MutaraOS** is a lightweight, modern, developer-focused Linux desktop distribution remastered from **Ubuntu 22.04.5 LTS (Jammy Jellyfish, `amd64`)** for everyday performance on low-power hardware (`Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600` integrated graphics).

> **Design Philosophy:** *"Premium appearance without unnecessary resource consumption. Every pixel must have a purpose. Every component must follow a system. Every visual effect must justify its resource cost."*

---

## Key Architecture & Features (`v0.3.0`)

1. **Centralized Design System (`design-system/tokens.json` -> `build-tokens.py`)**
   - Single source of truth generating synchronized color (`#0B0F19` Deep Slate, `#111827` Surface, `#182235` Soft Navy, `#2563EB` Electric Blue, `#06B6D4` Cyan), spacing (`4px`/`8px` grid), corner-radius (`4px`/`6px`/`10px`/`12px`), flat hover-only `x` controls (`button.mutara-flat-close`), and typography (`Inter` + `JetBrains Mono`) stylesheets across the entire OS:
     - `Mutara-Dark` GTK3, GTK4, and XFWM4 window decorations
     - `Mutara-Icons` pure-vector SVG icon theme inheriting `Papirus-Dark,Adwaita,hicolor` (zero emojis or bitmap icons)
     - `mutara-grub` hybrid Legacy BIOS + UEFI boot menu theme
     - `mutara-plymouth` animated boot and shutdown splash screens (zero console noise)
     - `xfce4-terminal` palette and Calamares QSS graphical installer branding
2. **Full Boot-to-Shutdown Native Desktop Stack**
   - **Mutara Greeter (`/usr/sbin/mutara-greeter`):** Custom C + GTK3 LightDM login form (`< 18 MB` RAM) with Soft Navy glass-accent card, fixed-height validation slot, SVG password visibility toggle, `nopasswdlogin` 1-keystroke `Enter` Live session UX, and password-enforced security after disk installation.
   - **Kali-Pro XFCE 4.16 Desktop:** Single docked `32px` top panel (`rgba(11, 15, 25, 0.90)`), lightweight shadowless XFWM4 XRender compositing (`use_compositing=true` with all frame/popup/dock shadows disabled and zero GPU blur), VivoBook touchpad `libinput` ergonomics (`Tapping`, `NaturalScrolling`, `DisableWhileTyping`), hardware Fn brightness rules, and Kali-style 2-line Zsh prompt in Electric Blue (`#2563EB`) and Cyan (`#06B6D4`) paired with `fastfetch`.
   - **Mutara Control Center & Mutara Tuner `v0.3.0` (`/usr/bin/mutara-control-center`, `/usr/bin/mutara-tuner`, `/usr/libexec/mutara-sysadmin-helper`):** Native Rust + GTK `4.6` 11-module system control suite (`Dashboard`, `Device Health`, `Task Manager`, `Storage Analyzer`, `Network Monitor`, `Startup Manager`, `System Care`, `Backup & Recovery`, `System Tuner`, **`Software & Updates`**, and `Settings`) with a scroll-safe `176px` monochrome-SVG sidebar (`900x600` to `1920x1080`), hardened Polkit helpers (`org.mutara.SystemTuner.policy` & `org.mutara.SysAdmin.policy`), and `<= 42 MiB` active private `RssAnon` under Cairo no-GL rendering:
     - **Real OS Environment Modes (`Daily` | `Developer` | `Security` | `RAM Saver`):** `RAM Saver` disables XFWM4 compositing (`use_compositing=false`), stops `bluetooth.service`, `waydroid-container.service`, `cups`, and `avahi-daemon`, blocks Bluetooth via `rfkill`, and flushes clean kernel pagecache. Switching back to `Daily`/`Developer`/`Security` restores compositing without **ever** auto-starting Bluetooth or Android.
     - **4 Strictly Separated `Software & Updates` Tabs:**
       1. `System Updates (APT)`: Event-driven on-demand APT scanner & upgrader (`0` background auto-update timers).
       2. `Developer Toolchains`: 5 independent cards (`dev-rust`, `dev-node`, `dev-python`, `dev-flutter`, `dev-agy`).
       3. `Kali-Sec Packs`: 3 modular Ubuntu Jammy security packs (`sec-recon`, `sec-web`, `sec-audit`), strictly separated from Developer Toolchains.
       4. `Android (.apk)`: On-demand **Waydroid + Cage X11 Kiosk Bridge** (`android-waydroid`) + direct `.apk` installation from GUI or double-clicking `.apk` files in `Mutara Files` (`0 MB` idle RAM when stopped).
   - **Never-Auto-On Bluetooth (`/usr/local/bin/mutara-bluetooth`):** Pre-installed `bluez`, `blueman`, and `rfkill` with `bluetooth.service` disabled at boot, `AutoEnable=false`, `blueman-applet` autostart hidden (`0 MB` boot RAM), 1-click activation from `Software & Updates`, and automatic shutdown on `RAM Saver`.
   - **KDE Dolphin Default File Manager (`dolphin` + `kio-extras` + `file-roller`):** Styled to match MutaraOS Slate Dark (`qt5ct` + `kdeglobals`, `Papirus-Dark` / `Mutara-Icons` icons, Baloo indexing disabled via `baloofilerc` & `Hidden=true` autostart for `0 MB` background overhead without altering desktop UI icons).
   - **Mutara App Center `v0.3.0` (`/usr/bin/mutara-app-center`, `/usr/libexec/mutara-appcenter-helper`):** Pure Rust + GTK `4.6` unified package store (Mutara Official APT Repo, Ubuntu APT, optional Flatpak, and verified local `.deb` installer) with anti-elongation Xfwm4 viewport geometry (`PolicyType::Never` horizontal scroll, `800x600` to `1920x1080`).
   - **Official Signed Mutara APT Repository (`https://muktiaji13.github.io/mutara-apt-repo`):** Pre-configured GPG keyring (`/usr/share/keyrings/mutara-archive-keyring.gpg`) delivering optional Mutara ecosystem apps on demand (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`, `rust-gravity`) so the base OS stays minimal (only `Mutara Control Center` and `Mutara App Center` pre-installed).
   - **Hardware Stability & System-Wide Dark Portal:** Out-of-the-box `iwd` wireless backend (`wpa_supplicant` masked), Realtek `rtw8821c` `24.11` firmware, `pcie_aspm.policy=performance` ACPI `_OSC` ownership, Jammy HWE `6.8.0-149-generic` kernel, and system-wide `prefer-dark` across `dconf`, `xdg-desktop-portal`, and X11 `xsettings`.
   - **Debloated Jammy Foundation & Secure-Boot-Safe UEFI Calamares Installer:** Complete purge of GNOME Shell, `gdm3`, `snapd` (blocked via `/etc/apt/preferences.d/nosnap.pref`), LibreOffice, Thunderbird, Tracker, PackageKit, Apport, and background auto-upgrade timers. Ships official Mozilla APT `.deb` Firefox, `zram` (`zstd`, 50% RAM), and **Calamares** graphical disk installer with post-`bootloader` UEFI ESP synchronization (`mutara-efi-postinstall`) for both Secure Boot ON and OFF.

---

## Repository Layout

```text
MutaraOS/
|-- design-system/
|   |-- tokens.json                    # Single source of truth for colors, spacing, radii, typography
|   |-- build-tokens.py                # Generates GTK3/4, XFWM4, icons, wallpaper, GRUB, Plymouth, Calamares
|   |-- svg_catalog.py                 # Vector SVG generator & zero-emoji compliance asset builder
|   |-- boot_assets.py                 # GRUB 2 & Plymouth boot/shutdown theme generator
|   `-- qa-gallery/gtk3_gallery.py     # Headless GTK3 component & alignment audit harness
|-- apps/
|   |-- mutara-app-center/             # Pure Rust + GTK 4.6 unified App Center + helper + catalog
|   |-- mutara-control-center/         # Native Rust + GTK 4.6 11-module Control Center + Tuner + SysAdmin Helper
|   |-- mutara-files/                  # Optional lightweight Rust + GTK 4.6 file manager (in Mutara APT repo)
|   |-- mutara-greeter/                # Native C + GTK3 LightDM greeter (<18 MB RAM)
|   |-- mutara-pterodactyl/            # Optional on-demand local Pterodactyl Panel & Wings controller (in Mutara APT repo)
|   `-- mutara-remote/                 # Optional remote desktop & PTY client/host suite (in Mutara APT repo)
|-- rootfs-overlay/                    # Declarative /etc, /usr/lib/os-release, Dolphin qt5ct, Mutara APT keyring, Calamares
|-- scripts/
|   |-- lib/common.sh                  # HDD-only storage guard (zero SSD '/' or RAM '/tmp' consumption)
|   |-- lib/chroot-guard.sh            # Trap-safe bind-mount lifecycle & pre-pack mount safety check
|   |-- 01-extract-iso.sh              # Extracts source Ubuntu 22.04.5 ISO, MBR/EFI blobs, and squashfs
|   |-- 02-debloat-and-base.sh         # Purges bloat; installs XFCE, Dolphin, qt5ct, LightDM, Firefox .deb, Zsh, BlueZ
|   |-- 03-build-apps-in-chroot.sh     # Compiles greeter, control-center + helpers, and app-center + helper
|   |-- 04-apply-design-system.sh      # Installs compiled tokens, Casper live hooks, Plymouth, and rebuilds initramfs
|   |-- 05-pack-iso.sh                 # Compresses Zstd squashfs (-processors 1) & builds hybrid BIOS+UEFI ISO
|   |-- apply-live-app-center-and-dolphin.sh # Live host setup for Mutara APT repo, Dolphin dark palette & App Center
|   |-- 06-vm-visual-and-perf-qa.sh    # Live QEMU/KVM QMP screendump + SSH telemetry 16-frame QA suite
|   `-- 07-vm-calamares-install-qa.sh  # Two-phase real-Calamares UEFI .qcow2 disk install & post-install boot QA
`-- tests/                             # Automated unit, overlay, rootfs hygiene, design-token, and ISO tests
```

---

## Building MutaraOS (100% HDD-Backed & Thermal-Safe Pipeline)

All heavy build directories, Cargo caches, unpacked rootfs trees, temporary `.qcow2` virtual disks, and output ISOs live under `/mnt/hdd/home/mukti/.cache/mutara-build` so host SSD `/` remains untouched.

### 1. Run Unit, Overlay & Design System Verification Suites

```bash
bash tests/test_storage_guard.sh
sudo bash tests/test_chroot_guard.sh
bash tests/test_v030_overlay_scripts.sh
python3 tests/test_design_system.py -v
make -C apps/mutara-greeter test
CARGO_BUILD_JOBS=1 cargo test -j 1 --manifest-path apps/mutara-files/Cargo.toml
CARGO_BUILD_JOBS=1 cargo test -j 1 --manifest-path apps/mutara-control-center/crates/mutara-tuner/Cargo.toml
CARGO_BUILD_JOBS=1 cargo test -j 1 --manifest-path apps/mutara-control-center/Cargo.toml
```

### 2. Full Clean Remaster Build (`mutara-os-0.3.0-amd64.iso`, `<= 2,252 MiB`)

```bash
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo env MUTARA_ZSTD_LEVEL=12 MUTARA_SQUASHFS_PROCESSORS=1 bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.3.0-amd64.iso
```

### 3. Personal Offline Build Bundling `agy` CLI (`--with-agy`, `<= 2,457 MiB`)

```bash
sudo bash scripts/03-build-apps-in-chroot.sh --with-agy --skip-compile
sudo env MUTARA_ZSTD_LEVEL=12 MUTARA_SQUASHFS_PROCESSORS=1 bash scripts/05-pack-iso.sh --with-agy
bash tests/test_iso_verify.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.3.0-personal-agy-amd64.iso \
  2576351232
```

### 4. Automated Live VM QA & Full Real-Calamares UEFI Disk-Install QA

```bash
bash scripts/06-vm-visual-and-perf-qa.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.3.0-personal-agy-amd64.iso

bash scripts/07-vm-calamares-install-qa.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.3.0-personal-agy-amd64.iso
```

---

## OS Modes, Modular Packs, Bluetooth & Android (`mutara-profile`, `mutara-bluetooth`, `mutara-android`)

```bash
mutara-profile status
mutara-profile apply daily                  # Restores XFWM4 compositing (Bluetooth & Waydroid stay off)
mutara-profile apply developer              # Developer mode (SSH/Docker active if installed)
mutara-profile apply security               # Security audit mode
mutara-profile apply ram-saver              # Disables XFWM4 compositing, stops Bluetooth/Waydroid/CUPS, drops clean cache

# Developer Toolchains (strictly separated from Kali-Sec & Android)
mutara-profile install dev-rust             # Rustup stable toolchain (rustc, cargo, clippy, rustfmt)
mutara-profile install dev-node             # Node.js 20 LTS + npm via NodeSource APT
mutara-profile install dev-python           # Python 3 dev headers, venv & pipx
mutara-profile install dev-flutter          # Flutter & CMake native GTK desktop build dependencies
mutara-profile install dev-agy              # Google Antigravity CLI (agy)

# Kali-Sec Packs (Ubuntu Jammy security tools)
mutara-profile install sec-recon            # nmap, tcpdump, netcat-openbsd, socat, dnsutils, whois, mtr-tiny,arp-scan
mutara-profile install sec-web              # sqlmap, nikto, dirb, gobuster, ffuf, sslscan, whatweb
mutara-profile install sec-audit            # wireshark-qt, tshark, john, hydra, medusa, aircrack-ng, radare2

# Android (.apk) via Waydroid + Cage Nested X11 Kiosk Bridge
mutara-profile install android-waydroid     # Installs Waydroid + Cage on demand (container disabled at boot)
mutara-android launch                       # Opens Android session inside a framed XFWM4 X11 window
mutara-android install-apk ./app.apk        # Installs an .apk directly (or double-click .apk in Mutara Files)
mutara-android stop                         # Shuts down Waydroid session & LXC container (0 MB background RAM)

# On-Demand Bluetooth
mutara-bluetooth status                     # Reports 'off' at cold boot and after RAM Saver
mutara-bluetooth on                         # Unblocks rfkill and starts bluetooth.service on demand
mutara-bluetooth off                        # Stops bluetooth.service and blocks rfkill radio
```
