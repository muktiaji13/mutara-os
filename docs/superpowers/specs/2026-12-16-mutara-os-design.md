# MutaraOS v0.1.0 Design Specification

- **Status:** Approved
- **Author:** Mukti & Antigravity
- **Date:** 2026-12-16
- **Project Name:** **MutaraOS** (renamed from working title `MuktOS`)
- **Version / Codename:** `0.1.0 LTS` (`Slate`, Ubuntu 22.04.5 LTS Jammy base)
- **Target Architecture:** `x86_64` (`amd64`, Hybrid UEFI + Legacy BIOS Live/Installable ISO)
- **Build & Artifact Workspace:** `/mnt/hdd/home/mukti/Projects/MutaraOS` (mirrored spec in `/home/mukti/Projects/MuktOS/docs/superpowers/specs/2026-12-16-mutara-os-design.md`)

---

## 1. Intent and Why

Existing Linux distributions force a daily compromise on the operator's hardware (ASUS VivoBook X415MA, Intel Celeron N4020 2C/2T @ 1.10 GHz, 8 GB RAM, Intel UHD Graphics 600):

- **Kali Linux XFCE** offers the fast, familiar top-panel XFCE desktop and 2-line Zsh terminal workflow the operator is most comfortable coding and working in, but carries rolling pentest repository churn and non-daily-driver defaults.
- **Ubuntu Desktop / Nyarch Linux** offer broad LTS software/VPS compatibility (`22.04 Jammy`) or attractive rice presets, but ship heavy GNOME/Snapd background services or GPU-taxing compositors that waste RAM and CPU.
- **BANYUX OS (`0.1.3`)** proved lightweight Ubuntu remastering and custom Rust/GTK apps work on this hardware, but its apps defined styles independently per repository and exhibited rough visual inconsistencies (decorative header badges, mismatched button heights, clipped dialog/inspector controls, and stock Mint `slick-greeter` login).

**MutaraOS** is a lightweight, modern, cohesive Linux desktop operating system engineered around two inseparable pillars:

1. **Ergonomic Daily Developer & System Workflow:** Ubuntu 22.04.5 LTS reliability stripped of all GNOME and Snapd bloat, paired with a Kali-inspired XFCE desktop layout, 2-line Zsh developer shell, pre-installed **RustGravity `v0.1.3`**, and essential developer tooling.
2. **Cohesive End-to-End Visual Identity (`Mutara Master Design System`):** A single centralized token architecture governing every screen from power-on to power-off - **GRUB Bootloader → Animated Plymouth Boot Splash → Custom Native LightDM Login Form → XFCE Panel & Window Manager → Showcase File Manager → Calamares Installer → Animated Plymouth Shutdown** - delivering a premium dark interface without expensive GPU blur or background resource overhead.

**Primary Design Philosophy:**
> *"Premium appearance without unnecessary resource consumption."*
> *"Every pixel must have a purpose. Every component must follow a system. Every visual effect must justify its resource cost."*

---

## 2. Goals, Non-Goals, and Anti-Goals

### Goals (`v0.1.0`)
1. **Centralized Mutara Design System First:** Establish a single canonical token specification (`design-system/tokens.json`) and generator (`design-system/build-tokens.py`) that compiles system-wide GTK3 (`Mutara-Dark`), GTK4 (`mutara-gtk4.css`), XFWM4 window borders, SVG icon theme (`Mutara-Icons`), LightDM greeter styles, GRUB theme, Plymouth assets, terminal palette, and Calamares installer QSS from one source of truth.
2. **Validate Before Full OS Rollout:** Validate the design system on representative UI surfaces (**Mutara File Manager**, **Mutara Login Greeter**, and **XFCE Top Panel / GTK Widget Gallery**) via real rendered screenshots and the 12-point Visual QA checklist before packing the final ISO.
3. **Full Boot-to-Shutdown Transformation:**
   - Custom **GRUB 2** bootloader theme (`mutara-grub`) for both UEFI and Legacy BIOS.
   - Custom animated **Plymouth Boot Splash** and **Plymouth Shutdown / Reboot Animation** (`mutara-plymouth`) with smooth, short, purposeful vector-derived sprite motion and zero leaked kernel/systemd console noise.
   - Custom native **Login Form (`mutara-greeter`)** built directly against `liblightdm-gobject-1-0` and GTK3 using Mutara Design System tokens (replacing stock `slick-greeter`).
   - Branded desktop wallpaper, `/usr/lib/os-release`, `fastfetch` Mutara emblem, and **Calamares** graphical installer.
4. **File Manager Visual Showcase (`mutara-files`):** Refactor the operator's native Rust + GTK4 file manager codebase onto Ubuntu 22.04's native GTK `4.6` (`libgtk-4-1`) and centralized Mutara Design Tokens, eliminating every visual defect seen in `banyux-files` (zero decorative header badges, strict `32px` toolbar geometry, integrated predictable-width toolbar Search input, crisp Breadcrumb bar, uniform tabs, strict `64px × 64px` SVG/thumbnail bounding boxes across all file types, zero clipped labels/buttons, clean context menus and Properties dialog).
5. **Kali-Inspired Professional XFCE Desktop:** Single `32px` top panel with Mutara SVG launcher, running app indicators, workspace controls, system tray, network, audio, battery (when present), and clock/calendar; clean window decorations; Kali-style 2-line Zsh terminal in Mutara Electric Blue & Cyan.
6. **Low-End Hardware Performance:**
   - Complete removal of GNOME, `gdm3`, `snapd` (with APT pin blocking reinstallation), `tracker*`, `packagekit`, `apport`, `whoopsie`, and background auto-upgrade CPU spikes.
   - Cold-boot idle desktop RAM **`<= 550 MiB`** (measured in 2–4 GiB VM) and **`< 0.5%`** idle CPU on dual-core Celeron N4020, with `zram` (`zstd`, 50% RAM) active by default.
   - Live/Installable ISO size **`<= 2.2 GiB`** (down from `4.5 GiB` stock Ubuntu 22.04.5 Desktop ISO).
7. **Automated HDD Build + QEMU/KVM SSH & Screenshot QA Loop:** Reproducible scripts running 100% on HDD (`/mnt/hdd`) plus an automated QEMU/KVM test harness with forwarded SSH (`127.0.0.1:2222 -> :22`) and framebuffer/X11 screenshot capture at **`1366×768`** and **`1920×1080`**.

### Non-Goals (`v0.1.0`)
- **No Custom Kernel Compilation:** Uses Ubuntu 22.04.5 LTS signed HWE kernel (`linux-generic-hwe-22.04`) for out-of-the-box Wi-Fi, USB tethering, NVMe/SATA, Intel UHD 600 KMS, and Secure Boot compatibility.
- **No Pre-Installed Multi-Gigabyte Pentest Dump:** Keeps the base OS fast and lean; includes an on-demand `mutara-profile` CLI helper (`dev-rust`, `dev-node`, `sec-core`) so heavy toolchains or security packages install cleanly via APT/script only when wanted.
- **No Light Mode in `v0.1.0`:** Dark mode is the primary visual identity; the token schema reserves semantic naming so a light token map can be added in a future release without touching component rules.
- **No Unaudited Prototype Apps:** Rough `banyux-*` prototype apps are not shipped unrefactored. MutaraOS ships **`mutara-files`** (design-system showcase), **`mutara-greeter`** (custom login), **`rustgravity` (`v0.1.3`)**, and native GTK3 XFCE utilities (`xfce4-terminal`, `thunar --daemon`, `xfce4-settings`, `pavucontrol`, `nm-applet`) unified under `Mutara-Dark` and `Mutara-Icons`.

### Anti-Goals (Failure Conditions Even If Functional)
- Any misaligned toolbar, inconsistent button height, clipped widget, random corner radius, mixed icon style, decorative non-functional badge, or **any emoji used as a UI icon**.
- Expensive real-time GPU blur (`picom` dual-kawase blur, CSS `backdrop-filter: blur()`), continuous idle animations, particle effects, or background UI polling loops.
- Consuming space on the `22 GB` free Nyarch SSD (`/`) or `3.8 GB` RAM `/tmp` during extraction, compilation, squashfs packing, or VM testing.
- Shipping any UI screen verified only by code compilation rather than actual rendered screenshot inspection.

---

## 3. Constraints

1. **Host & Chroot Execution Topology:**
   - Physical host runs BANYUX OS on HDD (`/dev/sda2`, `381 GB` free, mounted inside our Nyarch chroot at `/mnt/hdd`).
   - Current agent session runs inside a Nyarch Linux chroot on SSD (`/dev/nvme0n1p3` mounted at `/`, only `22 GB` free; `/dev/pts` mounted).
   - **Hard Storage Constraint:** Source ISO (`/mnt/hdd/home/mukti/Projects/ubuntu-22.04.5-desktop-amd64.iso`), unpacked ISO tree, unpacked `squashfs-root` (~11 GB), APT package caches, Rust `CARGO_HOME` / `CARGO_TARGET_DIR`, QEMU `.qcow2` disks, and generated `mutara-os-0.1.0-amd64.iso` **must all reside under `/mnt/hdd/home/mukti/Projects/MutaraOS` and `/mnt/hdd/home/mukti/.cache/mutara-build`**.
   - **Host Privilege Model:** Build scripts `scripts/01`–`05` run with root privileges on the host via standard `sudo` (needed for `unsquashfs` device/ownership preservation, `/proc`/`/sys`/`/dev` bind mounts, `chroot`, and `mksquashfs`). No passwords are ever hardcoded in scripts or committed to Git; `scripts/06-vm-visual-and-perf-qa.sh` runs unprivileged via `/dev/kvm`.
2. **ABI & Library Compatibility (`Ubuntu 22.04.5 Jammy`):**
   - Base userspace links against `glibc 2.35`, `libgtk-3-0` (`3.24.33`), `libgtk-4-1` (`4.6.9`), `liblightdm-gobject-1-0`, and `libwebkit2gtk-4.1-0`.
   - All custom native binaries (`mutara-greeter`, `mutara-files`, `rustgravity`) **must be compiled inside the Ubuntu 22.04.5 chroot** (bind-mounting the HDD Cargo toolchain/cache directory and unmounting before `mksquashfs`), never copied from the Nyarch `glibc 2.40` host.
3. **Network IPv6 Resilience:**
   - Because USB tethering on the host intermittently blackholes IPv6 (`ENETUNREACH`), the chroot build pipeline must write `Acquire::ForceIPv4 "true";` to `/etc/apt/apt.conf.d/99force-ipv4` during build (and retain a clean IPv4-first `gai.conf` preference (`precedence ::ffff:0:0/96  100`) in the target OS so APT, `curl`, `git`, and Cargo never stall on broken IPv6 routes).
4. **Target Hardware Budget:**
   - Must feel instantaneous on `4 GB`–`8 GB` RAM systems with low-power dual-core Intel Celeron/Pentium CPUs and integrated Intel UHD Graphics (`GSK_RENDERER=cairo` default for GTK4 apps to avoid OpenGL/Vulkan driver stalls on older iGPUs; `NO_AT_BRIDGE=1`, `GTK_A11Y=none`, and `WEBKIT_DISABLE_DMABUF_RENDERER=1` exported globally in `/etc/profile.d/mutara-perf.sh`).

---

## 4. Approaches Considered

### Approach 1: Automated Modular Chroot Remaster on HDD + QEMU/KVM SSH & Framebuffer QA Pipeline - **Selected**
- **How it works:** Unpacks `ubuntu-22.04.5-desktop-amd64.iso` and `casper/filesystem.squashfs` directly on `/mnt/hdd`; compiles centralized design tokens first; builds & validates native representative apps inside the Ubuntu 22.04 chroot; executes deterministic modular provisioning scripts (`debloat`, `design-system`, `desktop-xfce`, `boot-login`, `apps-dev`); repacks hybrid BIOS+UEFI ISO via `mksquashfs` + `xorriso` replaying Ubuntu 22.04.5's exact El Torito/GPT boot intervals; and boots the ISO in QEMU/KVM with SSH port-forwarding (`127.0.0.1:2222 -> :22`) and QMP `screendump` / X11 screenshot inspection.
- **Tradeoffs:** Requires careful scripting of bind-mount cleanup, initramfs regeneration, and `xorriso` hybrid boot flags, all of which we can automate and verify deterministically.
- **Why selected:** Chosen by the operator (`"pendekatan 1"`). Zero manual GUI steps in Cubic, 100% reproducible in Git, keeps SSD usage at zero, and gives direct SSH + pixel-accurate screenshot verification of GRUB, Plymouth boot/shutdown, Login Greeter, and Desktop apps.

### Approach 2: Interactive Cubic GUI Remastering - **Rejected**
- **How it works:** Launches Cubic's graphical wizard over X11 to manually run chroot commands and click through ISO generation.
- **Tradeoffs:** Fragile manual UI workflow, hard to version-control or iterate automatically when fixing visual QA findings, and requires interactive human clicking on every rebuild.

### Approach 3: `debootstrap` Minimal Rootfs from Scratch - **Rejected**
- **How it works:** Bootstraps an empty Ubuntu Jammy rootfs via `debootstrap` instead of remastering the local `4.5 GB` `ubuntu-22.04.5-desktop-amd64.iso`.
- **Tradeoffs:** Re-downloads ~1.5+ GB over USB tethering on first build and requires manually reconstructing Ubuntu's signed Secure Boot EFI shim, Casper live-boot hooks, and hardware firmware bundles already present in the operator's downloaded ISO.

---

## 5. Centralized Mutara Design System Architecture

All OS shell styling and newly built MutaraOS system applications originate from `/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/tokens.json` and are compiled by `design-system/build-tokens.py` into target stylesheets and vector assets before any OS image build.

**Scope Rule (Confirmed by Operator):**
- **Governed by Centralized Tokens:** All OS desktop surfaces (`Mutara-Dark` GTK3/GTK4/XFWM4, XFCE panel/menus/notifications, terminal palette, GRUB, Plymouth, Calamares) and **new/refactored MutaraOS system applications** (`mutara-greeter`, `mutara-files`). None of these define independent color hexes, radii, or font stacks.
- **Pre-Existing Standalone Applications Left Untouched:** Already-completed standalone applications such as **`RustGravity v0.1.3`** (which intentionally replicates Google Antigravity 2.0's pure-black interior UI) and third-party apps (e.g. Firefox) keep their upstream interior styles unmodified, unifying with the desktop via `Mutara-Dark` XFWM4 window decorations and `Mutara-Icons` SVG launchers.

### 5.1 Canonical Design Tokens (`tokens.json`)

#### Color Tokens (Dark-First Primary Identity)
| Semantic Token | Value | Purpose & Contrast Guarantee |
|---|---|---|
| `color.bg.primary` | `#0B0F19` | Deep Slate / Dark Navy primary window, terminal, GRUB & Plymouth canvas |
| `color.bg.surface` | `#111827` | Slightly lighter Slate sidebar, headerbar, toolbar, card & inactive titlebar |
| `color.bg.elevated` | `#182235` | Soft Navy elevated cards, input containers, secondary buttons, dialog sheets |
| `color.bg.hover` | `#1E293B` | Subtle hover state for rows, menu items, and ghost controls |
| `color.bg.active` | `#243247` | Pressed/active surface and selected unfocused list rows |
| `color.glass.panel` | `rgba(11, 15, 25, 0.90)` | Top desktop panel translucent surface (no real-time blur) |
| `color.glass.floating` | `rgba(17, 24, 39, 0.94)` | Floating menus, popovers, notifications, and Login Greeter card (no GPU blur) |
| `color.accent.primary` | `#2563EB` | Electric Blue primary buttons, active selection fill (`4.68:1` with `#F8FAFC`) |
| `color.accent.primary_hover` | `#3B82F6` | Electric Blue brighter hover & `2px` focus ring border |
| `color.accent.primary_active` | `#1D4ED8` | Electric Blue pressed state |
| `color.accent.primary_subtle` | `rgba(37, 99, 235, 0.18)` | File grid selection tint, active sidebar pill background, focus halo |
| `color.accent.secondary` | `#06B6D4` | Cyan secondary accent (terminal prompt path, progress highlights, active badges) |
| `color.text.primary` | `#F1F5F9` | Soft White primary body/title text (`16.8:1` on `#0B0F19`, `15.1:1` on `#111827`) |
| `color.text.secondary` | `#94A3B8` | Muted Gray secondary labels, timestamps, status bar text (`6.3:1` on `#111827`) |
| `color.text.disabled` | `#64748B` | Disabled controls and placeholder text |
| `color.border.subtle` | `#1E293B` | `1px` structural dividers, card borders, sidebar/toolbar separators |
| `color.border.glass` | `rgba(148, 163, 184, 0.16)` | Thin `1px` crisp edge on floating glass-accent surfaces |
| `color.border.control` | `#334155` | Resting `1px` border on inputs and secondary buttons |
| `color.semantic.danger` | `#DC2626` | Destructive buttons & error validation border (`#EF4444` hover) |
| `color.semantic.success` | `#10B981` | Connected/mounted/verified indicator |
| `color.semantic.warning` | `#D97706` | Low-battery / caution state |

#### Spacing, Sizing & Radius Tokens (`4px` / `8px` Strict Grid)
- **Spacing Scale:** `4px` (`space-1`), `8px` (`space-2`), `12px` (`space-3`), `16px` (`space-4`), `24px` (`space-6`), `32px` (`space-8`). Every padding, margin, and flex/box gap in GTK CSS and custom UI layouts must be a multiple of `4px` (preferring `8px` increments for structural layout).
- **Corner Radii (4 Strict Tiers Only):**
  - `4px` (`radius-sm`): checkboxes, progress tracks, scrollbars, inline badges.
  - `6px` (`radius-md`): **all** buttons, **all** text inputs, search fields, toolbar controls, tabs, and sidebar/menu items.
  - `10px` (`radius-lg`): cards, floating menus, popovers, notifications, and file-grid tiles.
  - `12px` (`radius-xl`): modal dialogs and the centered Login Greeter card.
  - `0px`: docked top panel and maximized windows.

#### Typography Hierarchy
- **UI Font:** `Inter` (`fonts-inter`, crisp hinting enabled via `/etc/fonts/conf.d/70-mutara-rendering.conf`).
- **Monospace Font:** `JetBrains Mono` (`fonts-jetbrains-mono`, `10pt` terminal default).
- **6-Tier Scale (Restricted to Regular `400`, Medium `500`, SemiBold `600`):**
  1. **Page Title:** `20px` (`600` SemiBold, `#F1F5F9`)
  2. **Section Title:** `16px` (`600` SemiBold, `#F1F5F9`)
  3. **Subsection Title:** `14px` (`600` SemiBold, `#F1F5F9`)
  4. **Body & Control Text:** `13px` / `9.75pt` (`400` Regular for prose, `500` Medium for buttons/tabs, `#F1F5F9`)
  5. **Secondary Text:** `12px` (`400` Regular, `#94A3B8`)
  6. **Metadata:** `11px` (`400` Regular, `#94A3B8`)

#### Reusable Component Standards
1. **Buttons:**
   - *Toolbar / Compact:* exact `32px` height (`32px × 32px` for icon-only buttons, `0 12px` padding for labeled buttons, `8px` icon-text gap, `16px` SVG icon).
   - *Form / Dialog:* exact `36px` height (`0 16px` padding).
   - *Variants:* `Primary` (`#2563EB`), `Secondary` (`#182235` + `1px #334155`), `Tertiary/Ghost` (transparent, hover `#1E293B`), `Destructive` (`#DC2626`).
   - *States:* hover (`120ms ease-out`), active, `2px` `#3B82F6` focus ring, and `45%` opacity disabled state.
2. **Input Fields:**
   - *Standard Input:* exact `36px` height (`32px` in compact toolbars), `#0B0F19` fill, `1px solid #334155` border, `0 12px` internal padding, `6px` radius, `#64748B` placeholder, `2px` Electric Blue focus ring, and `#EF4444` error validation state with `12px` helper caption `4px` below.
3. **Cards & Panels:**
   - `16px` standard padding (`24px` dialog/greeter cards), `10px` radius, `1px solid #1E293B` border, zero heavy multi-layer drop shadows, zero deep container nesting.
4. **Performance-Safe Glassmorphism:**
   - Applied **only** to the top desktop panel, Whisker launcher popover, context menus, `xfce4-notifyd` notification cards, and the `mutara-greeter` login card using high-contrast translucent RGBA fills (`0.90–0.94` alpha) + `1px` `rgba(148, 163, 184, 0.16)` crisp border. **Zero real-time blur shaders anywhere in the OS.**
5. **Unified SVG Icon System (`Mutara-Icons`):**
   - Inherits `Papirus-Dark` vector SVGs for complete third-party app coverage, overlaid with custom **Mutara SVG** assets:
     - Mutara geometric brand mark SVG (`mutara-logo.svg` - sharp interlocking `M` prism in Electric Blue `#3B82F6` & Cyan `#06B6D4`).
     - Custom Mutara folder & place SVGs (`64px` / `48px` / `24px` / `16px` in Deep Slate + Electric Blue/Cyan tab accent) so every directory view has uniform visual bounding dimensions.
     - Uniform `1.75px`-stroke monochrome symbolic SVGs (`16px`, `20px`, `24px`) for all toolbar, window, panel, and greeter actions.
   - **Zero emojis and zero mixed raster/3D icon styles anywhere.**

### 5.2 Compiled Design System Outputs
`design-system/build-tokens.py` deterministically emits:
1. `/usr/share/mutara/design-system/tokens.css` (shared `@define-color` token layer)
2. `/usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css` (complete system GTK3 theme)
3. `/usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css` + `/etc/skel/.config/gtk-4.0/gtk.css` (complete system GTK4 stylesheet imported by GTK4 apps)
4. `/usr/share/themes/Mutara-Dark/xfwm4/*` (`30px` clean window titlebar assets + `themerc`, uniform `28px` hit-target SVG window buttons)
5. `/usr/share/icons/Mutara-Icons/*` (index.theme + custom Mutara SVG emblems, folders, mimetypes, and symbolic icons)
6. `/boot/grub/themes/mutara/*` (GRUB `theme.txt`, `.pf2` Inter/JetBrains Mono fonts, selection box PNGs sliced from token SVGs)
7. `/usr/share/plymouth/themes/mutara-os/*` (vector-rendered Plymouth sprites & background script constants matching `#0B0F19`, `#2563EB`, `#06B6D4`)
8. `/etc/calamares/branding/mutara/*` (Calamares QSS stylesheet & branding slides)
9. `/etc/skel/.config/xfce4/terminal/terminalrc` (16-color ANSI palette derived from Mutara tokens)

---

## 6. Component Specifications (Operator Decisions & Builder Proposals)

### 6.1 Boot-to-Shutdown Visual Pipeline

```
[Power On]
   │
   ▼
1. GRUB 2 (`mutara-grub`)
   Deep Slate #0B0F19 canvas, centered Soft Navy #111827 framed boot card (1px #1E293B border),
   Mutara SVG->PNG wordmark, Electric Blue #2563EB active entry highlight, clean 13px Inter font.
   │  (quiet splash loglevel=0 systemd.show_status=false vt.global_cursor_default=0)
   ▼
2. Plymouth Boot Animation (`mutara-plymouth`, Mode: boot /initramfs -> LightDM handoff)
   #0B0F19 solid background -> 400ms smooth fade-in of centered Mutara geometric emblem +
   "MutaraOS" lockup -> minimal 180px × 4px rounded progress track (#1E293B) with smooth
   interpolated Electric Blue -> Cyan (#2563EB -> #06B6D4) progress fill (no noisy particles).
   │
   ▼
3. Custom Login Screen (`mutara-greeter`, Native Rust/C + GTK3 + liblightdm-gobject-1-0)
   Mutara Deep Slate geometric vector wallpaper -> Top-center crisp clock (48px SemiBold) &
   date (14px Muted Gray) -> Centered 380px Soft Navy glass-accent card (rgba(17,24,39,0.94),
   12px radius, 1px border, 32px padding):
     - User avatar circle (56px monochrome SVG user glyph) + user selector combo (36px)
     - Password input (36px height, Electric Blue focus ring, inline show/hide SVG toggle,
       #EF4444 inline validation message on failed auth without layout jump)
     - Primary "Sign In" button (36px full-width #2563EB)
     - Bottom bar: Session selector pill ("XFCE Desktop") + aligned 32px SVG Power / Reboot /
       Sleep buttons with confirmation popover.
   *Live ISO UX (Builder Call):* On Live ISO boot, `mutara` live user is pre-selected with
   `nopasswdlogin` enabled so the operator sees and tests the real custom login screen on boot
   and enters the desktop with a single `Enter` key / `Sign In` click (plus an optional GRUB
   entry `MutaraOS Live (Auto-Login)` for hands-free boot). Installed OS removes passwordless
   login and enforces the user's Calamares password.
   │
   ▼
4. Mutara XFCE Desktop Session (`1366×768` & `1920×1080` Responsive)
   │
   ▼
5. Plymouth Shutdown / Reboot Animation (`mutara-plymouth`, Mode: shutdown / reboot)
   Clean X11 teardown -> #0B0F19 canvas with Mutara emblem + "Shutting down..." / "Restarting..."
   Pango caption (`label-pango.so` embedded in initramfs) + smooth reverse progress sweep &
   fade-out to power-off with zero console text flash.
```

### 6.2 Desktop Environment & Kali-Inspired XFCE Panel

```
┌──────────────────────────────────────────────────────────────────────────────────────────┐
│ [M] Applications │ [Files] [Terminal] [RustGravity] ...      │ [1][2][3][4] │  tray 14:30│ 32px
├──────────────────────────────────────────────────────────────────────────────────────────┤
│                                                                                          │
│                        Clean Deep Slate / Geometric Vector Wallpaper                     │
│                       (Minimal clutter - optional "Install MutaraOS"                     │
│                            launcher only during Live ISO session)                        │
│                                                                                          │
└──────────────────────────────────────────────────────────────────────────────────────────┘
```

- **Top Panel (`32px` height, docked top, `rgba(11, 15, 25, 0.90)` + `1px` bottom border `#1E293B`):**
  - **Left Zone (`8px` outer padding, `4px` item spacing):**
    - Whisker Application Launcher button (`[M]` Mutara geometric SVG icon, `16px` icon inside `28px` hit target; opens `440px × 500px` glass-accent launcher popover with `36px` search bar at top, uniform `20px` SVG category icons on left, `36px` app rows on right).
    - `1px` subtle vertical divider (`#1E293B`).
    - Running Application Tasklist (`show-labels=true` with fixed `160px` max button width, `16px` app SVG icon + clean elided title, `2px` bottom Electric Blue `#3B82F6` underline on active window, `#182235` active pill background).
  - **Center-Right Flexible Spacer**
  - **Right Zone (`8px` consistent spacing, all icons strictly `16px` monochrome SVGs):**
    - Workspace Switcher (`[1] [2] [3] [4]` compact `22px × 22px` flat pills; active workspace `#2563EB` fill, inactive `#182235`).
    - System Tray (`square-icons=true`, `16px` icon size) + NetworkManager (`nm-applet`), PulseAudio/PipeWire (`xfce4-pulseaudio-plugin`), Power/Battery (`xfce4-power-manager-plugin`, auto-hidden on desktop VMs without battery, crisp SVG gauge on laptops).
    - Clock & Calendar (`13px` Medium `#F1F5F9`, format `EEE, dd MMM  HH:mm`; click opens clean GTK3 calendar popover).
- **Window Manager (`xfwm4`):**
  - Default mode: **Lightweight unblurred Xfwm4** (compositor OFF by default on `< 4 GB` / iGPU Saver profile, or lightweight damage-only Xfwm4 compositor without shadows/blur so panel/menu RGBA alpha renders cleanly at `0%` idle GPU cost - verified via QEMU & CPU telemetry).
  - Keyboard shortcuts aligned with Kali XFCE muscle memory: `Super` opens Application Launcher, `Ctrl+Alt+T` opens Terminal, `Super+E` opens `mutara-files`, `Super+L` locks screen to `mutara-greeter` (`dm-tool lock`), `Print` captures screenshot (`xfce4-screenshooter`).

### 6.3 File Manager Showcase (`mutara-files`)

```
┌──────────────────────────────────────────────────────────────────────────────────────────┐
│ [←][→][↑][↻] │  Home  ›  Projects  ›  MutaraOS          │ [🔍 Search files...     ] │[≡] │ 40px
├──────────────────┬───────────────────────────────────────────────────────────────────────┤
│ Places           │ [📁 MutaraOS ×] [📁 RustGravity ×] [+]             [Icons|Compact|List]│ 36px
│  ⌂ Home          ├───────────────────────────────────────────────────────────────────────┤
│  ◰ Desktop       │   ┌──────────┐    ┌──────────┐    ┌──────────┐    ┌──────────┐        │
│  ▤ Documents     │   │  [64px]  │    │  [64px]  │    │  [64px]  │    │  [64px]  │        │
│  ↓ Downloads     │   │  Folder  │    │  Folder  │    │   SVG    │    │   SVG    │        │
│  ⌘ Projects      │   │ design   │    │ scripts  │    │ README   │    │ build.sh │        │
│  🗑 Trash         │   │  6 items │    │  7 items │    │  4.2 KiB │    │  2.1 KiB │        │
│                  │   └──────────┘    └──────────┘    └──────────┘    └──────────┘        │
│ Devices          │                                                                       │
│  ⛁ System 42 GB  │   (Uniform 112px × 116px grid cells, 12px gap, 16px canvas padding)   │
├──────────────────┴───────────────────────────────────────────────────────────────────────┤
│ 2 folders, 2 files (6.3 KiB)                                    [−] 100% [+] │ 381 GB free│ 28px
└──────────────────────────────────────────────────────────────────────────────────────────┘
```

Refactored directly from `/home/mukti/Projects/SO/banyux-file-manager` into `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-files` (`gtk4` feature `v4_6` for Ubuntu 22.04 compatibility):
1. **Centralized Stylesheet Loading:** Deletes independent `bx_*` hardcoded tokens in `theme.rs` and loads `/usr/share/mutara/design-system/mutara-gtk4.css`.
2. **Header & Navigation Toolbar (`40px` total height, `8px` horizontal padding, `4px`/`8px` control gaps):**
   - Removes the non-functional `BANYUX FILES` brand badge.
   - Left: `32px × 32px` SVG buttons (`Back`, `Forward`, `Up`, `Refresh`) + `32px × 32px` Sidebar toggle.
   - Center: Clean **Breadcrumb bar** (`32px` height, `#0B0F19` pill container with `1px #334155` border; double-click or edit icon toggles editable path input).
   - Right: Permanently aligned **Search field** (`240px` default width, `32px` height, `16px` leading search SVG, `Esc`/clear button) + `32px` Split-Pane (`F3`), Inspector toggle, Menu (`⋮`), and uniform `28px × 28px` window controls (when CSD) or native `Mutara-Dark` XFWM4 titlebar (SSD mode used so window controls are 100% identical to every GTK3/XFCE window on the desktop!).
3. **Sub-Header Tab & View Bar (`36px` height):**
   - Left: Clean folder tabs (`28px` height, `6px` radius, `16px` folder SVG + title + `16px` close button, `+` new tab button).
   - Right: Segmented `[Icons | Compact | Details]` view switcher (`28px` height, uniform segment padding).
4. **File & Folder Grid / List Canvas:**
   - Every icon and thumbnail renders inside an exact **`64px × 64px` centered frame** (`aspect-fit` with subtle `4px` rounded border on image thumbnails so wide banners never distort grid geometry).
   - Uniform `112px × 116px` grid cell dimensions, `12px` cell spacing, `16px` outer padding, crisp 2-line elided filename (`13px` `#F1F5F9`) + 1-line metadata (`11px` `#94A3B8`).
   - Selection state: `rgba(37, 99, 235, 0.18)` fill + `1px solid #3B82F6` border (`10px` radius).
5. **Inspector, Context Menus & Properties Dialog:**
   - Right inspector panel wrapped in a `gtk4::ScrolledWindow` with `16px` internal padding so bottom controls (`Save Metadata`) **never clip** at `1366×768` or smaller window heights.
   - Clean context menus (`8px` padding, `32px` item rows, `16px` leading monochrome SVGs, `1px #1E293B` group dividers) and clean modal Properties dialog (`420px` width, `36px` standard buttons).
6. **Status Bar (`28px` height):**
   - Left: Selection & item summary (`12px` `#94A3B8`).
   - Right: Compact `22px × 22px` `[−]` / `[+]` zoom buttons + `100px` subtle scale slider + free space label (eliminating the oversized protruding buttons from `banyux-files`).

### 6.4 Terminal, Developer Environment & Pre-Installed Apps
- **Terminal (`xfce4-terminal` + Zsh):**
  - Styled via `Mutara-Dark` GTK3 + Mutara 16-color palette (`#0B0F19` background, `#F1F5F9` foreground, Electric Blue `#3B82F6` & Cyan `#06B6D4` ANSI blues/cyans), hidden menubar by default (`F10`/right-click accessible) for distraction-free clean geometry, `JetBrains Mono 10pt`, ~18 MB RAM.
  - Default shell `/usr/bin/zsh` with Kali-style 2-line prompt in Mutara tokens, `zsh-autosuggestions`, `zsh-syntax-highlighting`, and `fastfetch` with custom Mutara geometric ASCII art.
- **Pre-Installed Core Applications:**
  - **`RustGravity v0.1.3`** (`/usr/bin/rustgravity`, compiled unmodified from `/mnt/hdd/home/mukti/Projects/RustGravity` inside the Ubuntu 22.04 chroot, preserving its authentic Antigravity 2.0 interior look while integrating with `Mutara-Dark` XFWM4 borders and `Mutara-Icons` SVG launcher).
  - **Hybrid Google Antigravity CLI (`agy`) Packaging (Confirmed by Operator):**
    - **Default Build (Clean & Public-Redistributable ISO):** Does **not** bundle Google's `337 MiB` proprietary `agy` binary inside `filesystem.squashfs`, keeping the base ISO ~150 MiB smaller and license-clean for public GitHub Releases; users can install it anytime via `mutara-profile install agy`.
    - **Personal Build Flag (`--with-agy`):** Passing `--with-agy` to the build pipeline stages the operator's local `agy` binary (`GLIBC_2.26`-compatible) directly into `/usr/bin/agy` inside the personal/VM ISO so `RustGravity` works offline out-of-the-box without re-downloading `337 MiB`.
  - **`Mutara File Manager`** (`/usr/bin/mutara-files`, primary `inode/directory` handler) + `thunar --daemon` (volume/trash/file-dialog support).
  - **Firefox ESR / Mozilla APT `.deb`** (native `.deb` from Mozilla signing key with APT pin `Priority: 1000`, zero Snap wrapper).
  - **Developer & Sysadmin Base:** `git`, `curl`, `wget`, `ca-certificates`, `openssh-server`, `openssh-client`, `build-essential`, `pkg-config`, `python3`, `python3-pip`, `python3-venv`, `ripgrep`, `fd-find`, `jq`, `unzip`, `p7zip-full`, `zstd`, `htop`, `fastfetch`, `network-manager-gnome`, `pavucontrol`, `xfce4-screenshooter`, `mousepad` (styled cleanly under `Mutara-Dark` GTK3).
  - **On-Demand Profile Helper (`/usr/local/bin/mutara-profile`):** Simple CLI script (`mutara-profile list | install agy | install dev-rust | install dev-node | install dev-flutter | install sec-core`) so the Live ISO stays `< 2.2 GiB` while enabling 1-command environment activation after install.
  - **Calamares Installer:** Installed & configured for Ubuntu 22.04 (`partition`, `mount`, `unpackfs`, `machineid`, `fstab`, `locale`, `keyboard`, `localecfg`, `users`, `displaymanager`, `networkcfg`, `hwclock`, `services-systemd`, `bootloader`, `umount`) with a cleanup module that removes live-only `casper` autologin/installer desktop icon on target disk.

---

## 7. Repository Layout & Automated Build / QA Pipeline (on `/mnt/hdd`)

```text
/mnt/hdd/home/mukti/Projects/MutaraOS/
├── docs/superpowers/specs/2026-12-16-mutara-os-design.md
├── design-system/
│   ├── tokens.json                  # Single source of truth for colors, spacing, radii, typography
│   ├── build-tokens.py              # Compiles GTK3, GTK4, XFWM4, Icons, GRUB, Plymouth, Calamares, Terminal
│   ├── icons-src/                   # Custom Mutara monochrome symbolic, emblem, and folder SVGs
│   └── qa-gallery/                  # Representative GTK3/GTK4 widget + alignment harness for Phase 1 QA
├── apps/
│   ├── mutara-greeter/              # Native GTK3 + liblightdm-gobject custom Login Form
│   └── mutara-files/                # Refactored native Rust + GTK4 (v4_6) Showcase File Manager
├── rootfs-overlay/
│   ├── etc/                         # skel/, lightdm/, xfce4/, zsh/, calamares/, apt/preferences.d/nosnap.pref
│   └── usr/                         # os-release, mutara-profile, plymouth hooks, wallpaper SVGs/PNGs
└── scripts/
    ├── 01-extract-iso.sh            # Unpacks ubuntu-22.04.5-desktop-amd64.iso + filesystem.squashfs on HDD
    ├── 02-debloat-and-base.sh       # Chroot purge of GNOME/Snapd/bloat + installs XFCE, LightDM, Zsh, zram, SSH
    ├── 03-build-apps-in-chroot.sh   # Compiles mutara-greeter, mutara-files & unmodified rustgravity v0.1.3 (plus optional --with-agy) against Jammy glibc 2.35
    ├── 04-apply-design-system.sh    # Installs compiled Mutara-Dark, Mutara-Icons, GRUB, Plymouth, Calamares & initramfs
    ├── 05-pack-iso.sh               # Rebuilds filesystem.squashfs, manifest, md5sum & hybrid BIOS+UEFI ISO via xorriso
    └── 06-vm-visual-and-perf-qa.sh  # Boots QEMU/KVM, connects via SSH, runs 12-point screenshot & RAM/CPU audit
```

*(Scratch build workdirs - `iso-extract/`, `squashfs-root/`, `cargo-cache/`, `apt-cache/`, `vm/` - live in `/mnt/hdd/home/mukti/.cache/mutara-build/` and are excluded via `.gitignore`.)*

### Mandatory 12-Point Visual & Performance QA Protocol
Before any UI component or ISO build is marked complete, we execute it in Xephyr/headless-X11 (Phase 1 app validation) and full **QEMU/KVM** (`2 vCPU`, `2048 MiB` & `4096 MiB` RAM tests, `virtio-vga`, forwarded SSH `127.0.0.1:2222`, QMP socket for `screendump`) at **`1366×768`** and **`1920×1080`**, inspecting actual PNG screenshots via `read_file` against all 12 checks:

1. **Horizontal alignment** (toolbar buttons, breadcrumbs, search box, panel zones, form inputs).
2. **Vertical alignment** (icon centers aligned to label baselines across buttons, menus, panel, and tabs).
3. **Consistent button dimensions** (`32px` compact/toolbar, `36px` form/dialog - zero random heights).
4. **Consistent icon dimensions** (`16px` controls/panel/menus, `20px` categories, `64px` file grid - 100% SVG, zero emojis).
5. **Spacing uniformity** (`4px`/`8px` grid verified across margins, paddings, and gaps).
6. **Typography hierarchy** (`Inter` + `JetBrains Mono`, 6-tier scale, max 3 weights).
7. **Color contrast** (`>= 4.5:1` on controls/secondary text, `>= 14:1` on primary text).
8. **Component consistency** (GTK3 apps, GTK4 `mutara-files`, `mutara-greeter`, XFCE panel, notifications, and Calamares share the exact centralized token system; standalone `RustGravity v0.1.3` keeps its upstream interior while sharing `Mutara-Dark` XFWM4 window borders and `Mutara-Icons`).
9. **Window resizing behavior** (no clipped buttons/labels when resizing `mutara-files` down to `900×600`).
10. **Multi-resolution adaptation** (clean layout at both `1366×768` laptop HD and `1920×1080` FHD).
11. **Zero visual rendering artifacts** (no torn borders, no white flash between Plymouth/LightDM/XFCE, no leaked console text on boot or shutdown).
12. **Performance impact** (`free -m` cold-boot desktop used RAM `<= 550 MiB`, idle CPU `< 0.5%`, zero background blur/polling processes).

---

## 8. Builder Calls Summary (Open to Operator Override)

The following technical choices were settled as Builder Calls to satisfy the operator's specifications and hardware constraints:

1. **OS Release Metadata Compatibility:** Set `NAME="MutaraOS"`, `PRETTY_NAME="MutaraOS 0.1.0"`, `ID=mutara`, `ID_LIKE="ubuntu debian"`, and `UBUNTU_CODENAME=jammy` in `/usr/lib/os-release` so system UI/fastfetch/GRUB display **MutaraOS** while third-party Ubuntu Jammy APT scripts remain compatible.
2. **Custom Native GTK3 LightDM Greeter (`mutara-greeter`):** Implement a dedicated lightweight GTK3 greeter (`< 30 MB` RAM) rather than styling Mint's `slick-greeter` or heavy WebKit `web-greeter`, so the login form obeys every pixel, input focus state, and `12px` card token of the Mutara Design System.
3. **Live Session Login Showcase Flow:** Present `mutara-greeter` on Live ISO boot with user `mutara` pre-selected and `nopasswdlogin` active (1-click / `Enter` to enter desktop) so the custom login screen is immediately visible during VM testing, while also adding a second GRUB entry `"MutaraOS Live (Auto-Login)"`.
4. **File Manager Architecture (`mutara-files` + `thunar --daemon`):** Refactor the operator's Rust + GTK4 file manager onto GTK `4.6` + centralized Mutara CSS tokens with server-side `Mutara-Dark` window decorations (for 100% consistent titlebars across GTK3 and GTK4 windows), backed by lightweight `thunar --daemon` for XFCE removable-drive and desktop integration.
5. **Terminal Choice (`xfce4-terminal` + Kali-style Zsh):** Use native GTK3 `xfce4-terminal` (`~18 MB` RAM, rock-solid VTE rendering, styled by `Mutara-Dark`) rather than the experimental `banyux-terminal` prototype so daily coding/SSH/TUI reliability is 100% production-grade.
6. **Installer Choice (`Calamares`):** Include Calamares in Ubuntu 22.04 `universe` themed via generated Mutara QSS tokens, replacing Ubuntu's Ubiquity/Subiquity GNOME installer.
