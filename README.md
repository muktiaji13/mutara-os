# MutaraOS 0.1.0 LTS ("Slate")

**MutaraOS** is a lightweight, modern, developer-focused Linux desktop distribution remastered from **Ubuntu 22.04.5 LTS (Jammy Jellyfish, `amd64`)** for everyday performance on low-power hardware (`Intel Celeron N4020`, `4-8 GB RAM`, `Intel UHD 600` integrated graphics).

> **Design Philosophy:** *"Premium appearance without unnecessary resource consumption. Every pixel must have a purpose. Every component must follow a system. Every visual effect must justify its resource cost."*

---

## Key Architecture & Features

1. **Centralized Design System (`design-system/tokens.json` -> `build-tokens.py`)**
   - Single source of truth generating synchronized color, spacing (`4px`/`8px` grid), corner-radius (`4px`/`6px`/`10px`/`12px`), and typography (`Inter` + `JetBrains Mono`) stylesheets across the entire OS:
     - `Mutara-Dark` GTK3, GTK4, and XFWM4 window decorations
     - `Mutara-Icons` pure-vector SVG icon theme inheriting `Papirus-Dark` (zero emojis or bitmap icons)
     - `mutara-grub` hybrid Legacy BIOS + UEFI boot menu theme
     - `mutara-plymouth` animated boot and shutdown splash screens (zero console noise)
     - `xfce4-terminal` palette and Calamares QSS graphical installer branding
2. **Full Boot-to-Shutdown Native Desktop Stack**
   - **Mutara Greeter (`/usr/sbin/mutara-greeter`):** Custom C + GTK3 LightDM login form (`< 18 MB` RAM) with Soft Navy glass-accent card, fixed-height validation slot, SVG password visibility toggle, `nopasswdlogin` 1-keystroke `Enter` Live session UX, and password-enforced security after disk installation.
   - **Kali-Pro XFCE 4.16 Desktop:** Single docked `32px` top panel (`rgba(11, 15, 25, 0.90)`), lightweight shadowless XFWM4 XRender compositing (`use_compositing=true` with all frame/popup/dock shadows disabled and zero GPU blur), and Kali-style 2-line Zsh prompt in Electric Blue (`#2563EB`) and Cyan (`#06B6D4`) paired with `fastfetch`.
   - **Mutara Files (`/usr/bin/mutara-files`):** Native Rust + GTK `4.6` file manager showcase consuming centralized design tokens (`40px` toolbar, `32x32` SVG navigation controls, Breadcrumbs, permanently visible `240x32` Search entry, `160px` monochrome-symbolic sidebar, `64x64` uniform icon grid, and scrollable `224px` inspector).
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
|   |-- mutara-files/               # Native Rust + GTK 4.6 showcase file manager
|   `-- mutara-greeter/             # Native C + GTK3 LightDM greeter (<18 MB RAM)
|-- rootfs-overlay/                 # Declarative /etc, /usr/lib/os-release, XFCE XML, Zsh, Calamares configs
|-- scripts/
|   |-- lib/common.sh               # HDD-only storage guard (zero SSD '/' or RAM '/tmp' consumption)
|   |-- lib/chroot-guard.sh         # Trap-safe bind-mount lifecycle & pre-pack mount safety check
|   |-- 01-extract-iso.sh           # Extracts source Ubuntu 22.04.5 ISO, MBR/EFI blobs, and squashfs
|   |-- 02-debloat-and-base.sh      # Purges GNOME/Snapd bloat; installs XFCE, LightDM, Firefox .deb, Zsh
|   |-- 03-build-apps-in-chroot.sh  # Compiles mutara-greeter, mutara-files, and rustgravity natively on glibc 2.35
|   |-- 04-apply-design-system.sh   # Installs compiled tokens, Casper live hooks, Plymouth, and rebuilds initramfs
|   |-- 05-pack-iso.sh              # Compresses Zstd-15 squashfs and builds hybrid BIOS + UEFI ISO via xorriso
|   `-- 06-vm-visual-and-perf-qa.sh # Live QEMU/KVM QMP screendump + SSH telemetry 12-point QA suite
`-- tests/                          # Automated unit, rootfs hygiene, design-token, and ISO verification tests
```

---

## Building MutaraOS (100% HDD-Backed Pipeline)

All heavy build directories, Cargo caches, unpacked rootfs trees, and output ISOs default to `/mnt/hdd/home/mukti/.cache/mutara-build` so host SSD `/` remains untouched.

### 1. Run Unit & Design System Verification Suites

```bash
bash tests/test_storage_guard.sh
sudo bash tests/test_chroot_guard.sh
python3 tests/test_design_system.py -v
make -C apps/mutara-greeter test
cargo test --manifest-path apps/mutara-files/Cargo.toml
```

### 2. Full Clean Remaster Build (`mutara-os-0.1.0-amd64.iso`, `<= 2.20 GiB`)

```bash
sudo bash scripts/01-extract-iso.sh
sudo bash scripts/02-debloat-and-base.sh
sudo bash scripts/03-build-apps-in-chroot.sh
sudo bash scripts/04-apply-design-system.sh
sudo bash scripts/05-pack-iso.sh
bash tests/test_iso_verify.sh /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.1.0-amd64.iso
```

### 3. Personal Offline Build Bundling `agy` CLI (`--with-agy`)

By default, `mutara-os-0.1.0-amd64.iso` omits Google's proprietary `agy` binary so the base ISO remains clean, compact, and redistributable. To produce a personal offline-ready ISO with `/usr/bin/agy` pre-bundled:

```bash
sudo bash scripts/03-build-apps-in-chroot.sh --with-agy
sudo bash scripts/04-apply-design-system.sh
sudo bash scripts/05-pack-iso.sh --output-name mutara-os-0.1.0-personal-agy-amd64.iso
bash tests/test_iso_verify.sh \
  /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.1.0-personal-agy-amd64.iso \
  2576980377
```

### 4. Automated Live QEMU/KVM 12-Point Visual & Performance QA

```bash
bash scripts/06-vm-visual-and-perf-qa.sh
```

Generates all 12 multi-resolution (`1366x768`, `1920x1080`, and resized `900x600`) live framebuffer screenshots plus `telemetry-report.txt` under `/mnt/hdd/home/mukti/.cache/mutara-build/qa-screenshots/vm/`.

---

## On-Demand Toolchains (`mutara-profile`)

Inside MutaraOS, heavy developer and security ecosystems are installed on demand rather than bloating the base Live image:

```bash
mutara-profile status
mutara-profile install dev-rust     # Rustup stable toolchain (rustc, cargo, clippy, rustfmt)
mutara-profile install dev-node     # Node.js LTS + npm via NodeSource APT
mutara-profile install dev-flutter  # Flutter SDK native build prerequisites (clang, cmake, ninja)
mutara-profile install sec-core     # Curated network & security CLI suite (nmap, tcpdump, socat, sqlmap, john)
mutara-profile install agy          # Google Antigravity CLI setup helper for RustGravity
```

---

## Booting in `virt-manager`, QEMU/KVM, or Physical USB

- **QEMU/KVM Quick Test (with SSH forwarded to `127.0.0.1:2222`):**
  ```bash
  qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 -vga virtio \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:2222-:22 -device virtio-net-pci,netdev=n0 \
    -cdrom /mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.1.0-amd64.iso
  ```
- **Virtual Machine Manager (`virt-manager`):**
  - Choose *Local install media (ISO image)* -> select `mutara-os-0.1.0-amd64.iso` (OS profile: `Ubuntu 22.04 LTS`), `2048 MiB` RAM, `2` vCPUs, `VirtIO` video & disk (`20+ GiB` virtual disk if testing **Install MutaraOS** via Calamares).
- **Bootable Physical USB Flash Drive:**
  - Copy `mutara-os-0.1.0-amd64.iso` directly onto a **Ventoy** USB drive, or write raw hybrid blocks:
    ```bash
    sudo dd if=/mnt/hdd/home/mukti/.cache/mutara-build/output/mutara-os-0.1.0-amd64.iso \
      of=/dev/sdX bs=4M status=progress oflag=sync
    ```
    *(Replace `/dev/sdX` carefully with your target USB block device.)*
