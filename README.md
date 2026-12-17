# MutaraOS 0.2.0 LTS ("Slate")

**MutaraOS** is a lightweight, modern, developer-focused Linux desktop distribution remastered from **Ubuntu 22.04.5 LTS (Jammy Jellyfish, `amd64`)** for everyday performance on low-power hardware (`Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600` integrated graphics).

> **Design Philosophy:** *"Premium appearance without unnecessary resource consumption. Every pixel must have a purpose. Every component must follow a system. Every visual effect must justify its resource cost."*

---

## Key Architecture & Features (`v0.2.0`)

1. **Centralized Design System (`design-system/tokens.json` -> `build-tokens.py`)**
   - Single source of truth generating synchronized color (`#0B0F19` Deep Slate, `#111827` Surface, `#182235` Soft Navy, `#2563EB` Electric Blue, `#06B6D4` Cyan), spacing (`4px`/`8px` grid), corner-radius (`4px`/`6px`/`10px`/`12px`), flat hover-only `x` controls (`button.mutara-flat-close`), and typography (`Inter` + `JetBrains Mono`) stylesheets across the entire OS:
     - `Mutara-Dark` GTK3, GTK4, and XFWM4 window decorations
     - `Mutara-Icons` pure-vector SVG icon theme inheriting `Papirus-Dark` (zero emojis or bitmap icons)
     - `mutara-grub` hybrid Legacy BIOS + UEFI boot menu theme
     - `mutara-plymouth` animated boot and shutdown splash screens (zero console noise)
     - `xfce4-terminal` palette and Calamares QSS graphical installer branding
2. **Full Boot-to-Shutdown Native Desktop Stack**
   - **Mutara Greeter (`/usr/sbin/mutara-greeter`):** Custom C + GTK3 LightDM login form (`< 18 MB` RAM) with Soft Navy glass-accent card, fixed-height validation slot, SVG password visibility toggle, `nopasswdlogin` 1-keystroke `Enter` Live session UX, and password-enforced security after disk installation.
   - **Kali-Pro XFCE 4.16 Desktop:** Single docked `32px` top panel (`rgba(11, 15, 25, 0.90)`), lightweight shadowless XFWM4 XRender compositing (`use_compositing=true` with all frame/popup/dock shadows disabled and zero GPU blur), and Kali-style 2-line Zsh prompt in Electric Blue (`#2563EB`) and Cyan (`#06B6D4`) paired with `fastfetch`.
   - **Mutara Control Center & Mutara Tuner (`/usr/bin/mutara-control-center`, `/usr/bin/mutara-tuner`):** Native Rust + GTK `4.6` 10-module system control suite (`Dashboard`, `Device Health`, `Task Manager`, `Storage Analyzer`, `Network Monitor`, `Startup Manager`, `System Care`, `Backup & Recovery`, `System Tuner`, `Settings`) consuming centralized `tokens.css` with a `176px` monochrome-SVG sidebar, 1-click `mutara-profile` environment switcher, Polkit-governed reversible hardware tuning (`org.mutara.SystemTuner.policy`), and a low-RAM 6-column tabular Task Manager (`<= 42 MiB` active private `RssAnon` under Cairo no-GL rendering, `UserProcesses` default, and `malloc_trim(0)` on tab exit).
   - **Mutara Files `v0.2.0` (`/usr/bin/mutara-files`):** Native Rust + GTK `4.6` Dolphin-grade file manager with separated `8px` multi-select blue cards, auto-selection & reveal of newly pasted/auto-renamed items, dimmed `.dotfiles` (`0.58` opacity) and cut-pending items (`0.42` opacity), and flat borderless hover-only `x` controls.
   - **RustGravity `v0.1.3` (`/usr/bin/rustgravity`):** Lightweight native Rust + GTK4 Antigravity client pre-installed out of the box, preserving its upstream Antigravity 2.0 interior UI while framed by `Mutara-Dark` XFWM4 window borders.
   - **Debloated Jammy Foundation:** Complete purge of GNOME Shell, `gdm3`, `snapd` (blocked via `/etc/apt/preferences.d/nosnap.pref`), LibreOffice, Thunderbird, Tracker, PackageKit, Apport, and background auto-upgrade timers. Ships official Mozilla APT `.deb` Firefox, `zram` (`zstd`, 50% RAM), and **Calamares** graphical disk installer.

---

## Repository Layout

```text
MutaraOS/
|-- design-system/
|   |-- tokens.json                 # Single source of truth for colors, spacing, radii, typography
|   |-- build-tokens.py             # Generates GTK3/4, XFWM4, icons, wallpaper, GRUB, Plymouth, Calamares
|   |-- svg_catalog.py              # Vector SVG generator & zero-emoji compliance asset builder
|   |-- boot_assets.py              # GRUB 2 & Plymouth boot/shutdown theme generator
|   `-- qa-gallery/gtk3_gallery.py  # Headless GTK3 component & alignment audit harness
|-- apps/
|   |-- mutara-control-center/      # Native Rust + GTK 4.6 10-module Control Center + Mutara Tuner
|   |-- mutara-files/               # Native Rust + GTK 4.6 Dolphin-grade file manager
|   `-- mutara-greeter/             # Native C + GTK3 LightDM greeter (<18 MB RAM)
|-- rootfs-overlay/                 # Declarative /etc, /usr/lib/os-release, XFCE XML, Zsh, Calamares configs
|-- scripts/
|   |-- lib/common.sh               # HDD-only storage guard (zero SSD '/' or RAM '/tmp' consumption)
|   |-- lib/chroot-guard.sh         # Trap-safe bind-mount lifecycle & pre-pack mount safety check
|   |-- 01-extract-iso.sh           # Extracts source Ubuntu 22.04.5 ISO, MBR/EFI blobs, and squashfs
|   |-- 02-debloat-and-base.sh      # Purges GNOME/Snapd bloat; installs XFCE, LightDM, Firefox .deb, Zsh
|   |-- 03-build-apps-in-chroot.sh  # Compiles greeter, files, control-center, tuner, and rustgravity on glibc 2.35
|   |-- 04-apply-design-system.sh   # Installs compiled tokens, Casper live hooks, Plymouth, and rebuilds initramfs
|   |-- 05-pack-iso.sh              # Compresses Zstd-15 squashfs (-processors 1) & builds hybrid BIOS+UEFI ISO
|   `-- 06-vm-visual-and-perf-qa.sh # Live QEMU/KVM QMP screendump + SSH telemetry 15-frame QA suite
`-- tests/                          # Automated unit, rootfs hygiene, design-token, and ISO verification tests
```

---

## Building MutaraOS (100% HDD-Backed & Thermal-Safe Pipeline)

All heavy build directories, Cargo caches, unpacked rootfs trees, and output ISOs default to `/mnt/hdd/home/mukti/.cache/mutara-build` so host SSD `/` remains untouched.

### 1. Run Unit & Design System Verification Suites

```bash
bash tests/test_storage_guard.sh
sudo bash tests/test_chroot_guard.sh
python3 tests/test_design_system.py -v
make -C apps/mutara-greeter test
CARGO_BUILD_JOBS=1 cargo test -j 1 --manifest-path apps/mutara-files/Cargo.toml
CARGO_BUILD_JOBS=1 cargo test -j 1 --manifest-path apps/mutara-control-center/Cargo.toml
```

### 2. Full Clean Remaster Build (`mutara-os-0.2.0-amd64.iso`, `<= 2,252 MiB`)

```bash
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.2.0-amd64.iso
```

### 3. Personal Offline Build Bundling `agy` CLI (`--with-agy`, `<= 2,457 MiB`)

```bash
sudo bash scripts/03-build-apps-in-chroot.sh --with-agy
sudo bash scripts/05-pack-iso.sh --with-agy
bash tests/test_iso_verify.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.2.0-personal-agy-amd64.iso \
  2576351232
```

### 4. Automated Live QEMU/KVM 15-Frame Visual & Performance QA

```bash
bash scripts/06-vm-visual-and-perf-qa.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.2.0-personal-agy-amd64.iso
```

Generates all 15 multi-resolution (`1366x768`, `1920x1080`, and resized `900x600`) live framebuffer screenshots plus `telemetry-report.txt` under `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/vm/`.

---

## Environment Profiles & On-Demand Toolchains (`mutara-profile`)

```bash
mutara-profile status
mutara-profile apply daily          # Balanced daily desktop profile
mutara-profile apply developer      # Developer workflow profile
mutara-profile apply security       # Security audit profile
mutara-profile apply ram-saver      # Trims optional background desktop helpers
mutara-profile install dev-rust     # Rustup stable toolchain (rustc, cargo, clippy, rustfmt)
mutara-profile install dev-node     # Node.js LTS + npm via NodeSource APT
mutara-profile install dev-flutter  # Flutter SDK native build prerequisites (clang, cmake, ninja)
mutara-profile install sec-core     # Curated network & security CLI suite (nmap, tcpdump, socat, sqlmap, john)
mutara-profile install agy          # Google Antigravity CLI setup helper for RustGravity
```
