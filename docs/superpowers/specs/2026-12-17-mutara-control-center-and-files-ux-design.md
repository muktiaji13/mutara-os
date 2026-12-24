# MutaraOS v0.2.0 - Mutara Control Center, System Tuner & Dolphin-Grade File Manager UX Design Specification

- **Status:** Draft (Pending Operator Approval)
- **Author:** Mukti & Antigravity
- **Date:** 2026-12-17
- **Project Name:** **MutaraOS** (`v0.2.0 LTS`, codename `Slate`)
- **Workspace:** `/mnt/hdd/home/mukti/Projects/MutaraOS` (mirrored spec at `/home/mukti/Projects/MuktOS/docs/superpowers/specs/2026-12-17-mutara-control-center-and-files-ux-design.md`)

---

## 1. Intent and Why

`MutaraOS v0.1.0` established the centralized `Mutara Master Design System`, full boot-to-shutdown branding (`mutara-grub`, `mutara-plymouth`, `mutara-greeter`), Kali-inspired XFCE 4.16 desktop (`~290–450 MiB` cold-boot RAM), `Mutara Files`, and `RustGravity v0.1.3`.

From hands-on daily-driver evaluation against polished Linux desktop benchmarks (**KDE Dolphin**, **Mozilla Firefox**, **Kitty**), the operator identified two high-priority areas to elevate `MutaraOS` to `v0.2.0`:

1. **Mutara Control Center & System Tuner (`mutara-control-center` + `mutara-tuner`):**
   - The operator's prototype `banyux-control-center` (`v0.2.3`, `/home/mukti/Projects/SO/banyux-control-center`) already provides a strong, daemon-free system optimization and maintenance engine (`Dashboard`, `Device Health`, `Task Manager`, `Storage Analyzer`, `Network Monitor`, `Startup Manager`, `System Care`, `Backup & Recovery`, `System Tuner`, `Settings`), **but suffers from two flaws**:
     - **Inconsistent UI:** Mixes arbitrary fonts (`Red Hat Display`, `Instrument Sans`), non-standard button heights/paddings, decorative sidebar brand boxes, and boxed `x` close/clear buttons instead of obeying the centralized `Mutara Master Design System`.
     - **Task Manager RAM & CPU Spike:** Opening the **Task Manager** tab triggers an immediate CPU and RAM spike and leaves the process memory footprint elevated even after switching tabs. Root-cause audit confirmed three compounding triggers: (a) defaulting to `All System` (`250+` processes including `100+` kernel threads) with a `250 ms` double-sample burst, (b) instantiating `9–11` GTK4 widgets per visible row (including per-row `gtk4::ProgressBar` and multi-widget `StatusBadge` containers), and (c) running without `GSK_RENDERER=cairo` / `libc::malloc_trim(0)` arena reclamation on tab exit.
2. **Dolphin-Grade UX Polish in `Mutara Files` & Flat Hover-Only `x` Controls:**
   - **Flat `x` Buttons System-Wide:** Close/clear `x` buttons (tab close `x`, search clear `x`, bar dismiss `x`) must have **zero border box at rest**, showing only a subtle rounded hover highlight when hovered.
   - **Separated Multi-Select Cards:** Selecting 2+ adjacent items in `Mutara Files` must render distinct, cleanly separated blue selection tiles (`>= 8px` visual separation between adjacent selection borders) with zero touching or double-ring borders.
   - **Auto-Select & Reveal on Paste:** Pasting (`Ctrl+V` or context menu Paste) copied or cut items must automatically select (highlight in blue) and scroll to the newly pasted destination item(s) so the user immediately sees where pasted items landed.
   - **Dimmed Hidden Files & Cut-Pending Items:** Hidden dotfiles (`.hidden`, `is_hidden == true`) must render visibly dimmed (`opacity: 0.58`), and items currently in a `Cut` (`Ctrl+X`) pending clipboard operation must render dimmed (`opacity: 0.42`) until pasted, cancelled, or replaced.

---

## 2. Goals, Non-Goals, and Anti-Goals

### Goals (`v0.2.0`)
1. **Port & Rebrand `Mutara Control Center` + `Mutara Tuner` onto Ubuntu 22.04 GTK `4.6` & Centralized `tokens.css`:**
   - Vendor & refactor `/home/mukti/Projects/SO/banyux-control-center` into `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center` producing three native Jammy (`glibc 2.35`) binaries:
     - `/usr/bin/mutara-control-center` (`org.mutara.ControlCenter.desktop`)
     - `/usr/bin/mutara-tuner` (CLI diagnostics & profile analyzer)
     - `/usr/libexec/mutara-tuner-helper` (privileged one-shot Polkit helper governed by `/usr/share/polkit-1/actions/org.mutara.SystemTuner.policy`)
   - Replace GTK `4.10`-only `gtk4::FileDialog` calls (`backup_recovery.rs`) with GTK `4.6`-compatible `gtk4::FileChooserNative`.
   - Strip independent `style.css` / `style_light.css` color/font inventions (`Red Hat Display`, `Instrument Sans`, `#0B1220`, `#F9FAFB`); consume `/usr/share/mutara/design-system/tokens.css` at runtime (`STYLE_PROVIDER_PRIORITY_USER + 1`) enforcing `Inter` + `JetBrains Mono`, strict `4px`/`8px` spacing, `4/6/10/12px` radii, `32px` compact / `36px` standard buttons & inputs, `176px` monochrome-SVG navigation sidebar (zero decorative brand badge box), and `--screenshot-out <png>` native Cairo QA capture.
2. **Eliminate Task Manager CPU/RAM Spike (`<= 38 MiB` Peak RSS, `< 32 MiB` Post-Leave RSS):**
   - Default `Task Manager` scope to **`User Processes`** (`~35–55` user processes; `All System` remains 1 click away).
   - Replace heavyweight 11-widget process rows (removing per-row `gtk4::ProgressBar` and nested `StatusBadge` boxes) with **lightweight 6-label tabular rows** (`Process`, `PID`, `User`, `CPU %`, `Memory`, `State` text pill), cutting per-row widget count and CSS layout work by `>55%`.
   - Increase initial CPU calibration warmup from `250 ms` burst to `600 ms` gentle single follow-up tick, and invoke **`libc::malloc_trim(0)`** whenever navigating away from `Task Manager`, `Storage Analyzer`, or `System Care` so glibc heap arenas return immediately to the kernel.
3. **Dolphin-Grade `Mutara Files` & Global `x`-Button Polish:**
   - Remove resting borders/backgrounds from all `x` close/clear controls (`.bx-tab-close`, `searchentry image.right`, `.mutara-close-icon-btn`), rendering a clean flat glyph at rest and `@bg_hover` rounded highlight on `:hover`.
   - Fix `GtkGridView` multi-select separation in `apps/mutara-files`: give `gridview > child` explicit `margin: 4px` + `padding: 0` and style selection exclusively on `gridview > child:selected` (removing redundant inner `.selected-card` border when inside `gridview` or unifying to a single border with `8px` gap between adjacent selected tiles).
   - Auto-select and scroll to newly created destination paths upon completion of `paste_clipboard_into` and `paste_clipboard_image_into`.
   - Apply `.is-hidden-entry` (`opacity: 0.58`) to dotfiles/hidden items and `.is-cut-pending` (`opacity: 0.42`) to items matching active `ClipboardOp::Cut` paths across Icon, Compact, and Details views; refresh cut-dimming immediately on `Ctrl+X`, `Ctrl+C`, `Escape`, and `Paste` completion.
4. **Full Live ISO Rebuild & QEMU/KVM Visual + Telemetry Verification:**
   - Integrate `mutara-control-center`, `mutara-tuner`, `mutara-tuner-helper`, and `org.mutara.SystemTuner.policy` into `scripts/03-build-apps-in-chroot.sh`, Whisker Favorites, and `tests/test_rootfs_audit.sh`.
   - Verify live in QEMU/KVM (`scripts/06-vm-visual-and-perf-qa.sh`) at `1366×768`, `1920×1080`, and resized `900×600`, asserting `mutara-control-center` RSS `<= 42 MiB` during Task Manager active inspection, desktop cold-boot effective RAM `<= 550 MiB`, and ISO sizes within budget (`<= 2.20 GiB` base / `<= 2.40 GiB` `--with-agy`).

### Non-Goals (`v0.2.0`)
- **No Custom Browser or Custom Terminal Port:** `Firefox .deb` and `xfce4-terminal` remain the official daily-driver web browser and terminal (`banyux-browser`, `banyux-rust-browser`, and `banyux-terminal` are retired).
- **No Background Daemons:** `mutara-control-center` and `mutara-tuner` run strictly on-demand with zero systemd services or autostart daemons; cold-boot OS RAM stays `~290–455 MiB`.
- **Other Former BANYUX Utilities (`App Hub`, `Quick Action`, `Flow`, `Desktop Remote`):** Deferred beyond `v0.2.0` unless requested in a later milestone.

### Anti-Goals
- Any resting border box around `x` close/clear icons.
- Adjacent selected files in `Mutara Files` whose blue selection boxes touch or render double nested blue frames.
- `mutara-control-center` exceeding `45 MiB` RSS when opening Task Manager under `GSK_RENDERER=cairo` or failing to release heap pages after switching tabs.
- Using any emoji character anywhere in UI labels, icons, tooltips, or configs, or consuming host SSD `/` space during builds.

---

## 3. Constraints

1. **HDD-Only Build Workspace (`scripts/lib/common.sh`):** 100% of source trees, Cargo targets (`cargo-target`, `cargo-target-jammy`), unpacked `squashfs-root`, QA screenshots, and output ISOs remain on `/mnt/hdd`.
2. **Ubuntu 22.04.5 LTS ABI (`glibc 2.35`, `libgtk-4-1` `4.6.9`):** `apps/mutara-control-center/Cargo.toml` pins `gtk4 = { version = "0.9", features = ["v4_6"] }`. All binaries shipped in `squashfs-root` compile inside the Jammy chroot.
3. **Centralized Design System Compliance:** `apps/mutara-control-center` must load `/usr/share/mutara/design-system/tokens.css` (with compile-time fallback matching `tokens.json`) and emit zero hardcoded off-palette colors or off-grid fonts.

---

## 4. Approaches Considered

### Approach A: Native GTK `4.6` Port + Lightweight Tabular Task Manager + Centralized `tokens.css` - **Selected**
- **How it works:** Ports `banyux-control-center` & `banyux-tuner` natively to GTK `4.6` under `apps/mutara-control-center`, replaces standalone BANYUX stylesheets with centralized `tokens.css` rules, slims Task Manager rows from 11 widgets (`GtkProgressBar` + nested badges) down to 6 flat tabular labels defaulting to `User Processes` + `libc::malloc_trim(0)` on tab leave, and upgrades `Mutara Files` selection/paste/hidden/cut/close-button UX in parallel.
- **Tradeoffs:** Requires refactoring GTK `4.10` `FileDialog` calls, updating component CSS classes across 10 Control Center pages, and reworking `TaskManagerPage` row factories & `Mutara Files` grid/clipboard state.
- **Why selected:** Chosen by operator (`"gas pendekatan A"`). Preserves native `< 35–40 MiB` RAM efficiency and instant startup on Celeron N4020 while achieving 100% visual cohesion with `Mutara Files`.

### Approach B: Tauri / WebKit2GTK Frontend Over `mutara-tuner` CLI - **Rejected**
- **How it works:** Wraps `mutara-tuner` JSON subcommands in a Tauri HTML/CSS WebView app.
- **Tradeoffs:** Consumes `~160–220 MiB` RAM for `WebKitWebProcess` and adds multi-second WebView cold-start latency, directly contradicting the goal of a lightweight system monitor & RAM optimizer.

---

## 5. Detailed Design

### 5.1 `Mutara Control Center` & `Mutara Tuner` (`apps/mutara-control-center`)

1. **Rebranding & File Paths (Builder Call):**
   - App ID & Desktop Entry: `org.mutara.ControlCenter` (`/usr/share/applications/org.mutara.ControlCenter.desktop`, Name: `Mutara Control Center`, Icon: `mutara-control-center` pure vector SVG added to `design-system/svg_catalog.py` & `Mutara-Icons`).
   - Binaries: `/usr/bin/mutara-control-center`, `/usr/bin/mutara-tuner`, `/usr/libexec/mutara-tuner-helper`.
   - Polkit Policy: `/usr/share/polkit-1/actions/org.mutara.SystemTuner.policy` (action ID `org.mutara.SystemTuner.apply` pointing to `/usr/libexec/mutara-tuner-helper`).
   - User Paths: `~/.config/mutara-control-center/settings.conf` and `~/.local/share/mutara-tuner` (env override `MUTARA_TUNER_STATE_DIR`).
2. **Centralized UI Layout & Component Geometry:**
   - **Window Geometry:** Default `1120×700`, minimum `860×560` (verified cleanly at `900×600`, `1366×768`, and `1920×1080`), standard XFWM4 server-side window decorations (`Mutara-Dark`).
   - **Navigation Sidebar (`176px` fixed width, `#111827` `@bg_surface`, `1px` `#1E293B` right border):**
     - Clean compact section header (`Mutara System` in `11px` SemiBold `@fg_secondary`, **removing** the oversized `34×34` boxed BANYUX brand badge).
     - `32px`-height navigation rows (`6px` radius, `8px` icon-label gap, `16px` monochrome SVG icon, `#2563EB` subtle active pill + `2px` `#3B82F6` left/bottom accent) for the 10 modules:
       `Dashboard`, `Device Health`, `Task Manager`, `Storage Analyzer`, `Network Monitor`, `Startup Manager`, `System Care`, `Backup & Recovery`, `System Tuner`, and `Settings`.
   - **Page Content Standard (`16px`–`24px` outer padding on `8px` grid):**
     - Page header: `20px` SemiBold Page Title + `12px` `@fg_secondary` subtitle on the left, standardized `32px` compact action/refresh button on the right.
     - Cards: `@bg_surface` (`#111827`) with `1px solid @border_subtle` (`#1E293B`), `10px` radius, `16px` padding, zero shadows.
     - Buttons & Inputs: Strict `32px` compact toolbar buttons (`0 12px` padding), `36px` form/action buttons (`Primary` `#2563EB`, `Secondary` `#182235`, `Destructive` `#DC2626`), and `32px`/`36px` inputs (`#0B0F19` fill, `1px solid #334155`).
     - Close / Clear `x` Buttons: `background: transparent; border: none; box-shadow: none;` at rest; `background-color: @bg_hover; border-radius: 6px;` on `:hover`.
3. **Task Manager Performance Architecture (`src/ui/pages/task_manager.rs` & `src/ui/window.rs`):**
   - **Default Scope:** Starts on `ProcessScope::UserProcesses` (`tab_user_btn` active by default) so opening Task Manager binds only `~35–55` user processes instead of `250+` kernel/root threads; clicking `All System` reveals all processes on demand.
   - **Lightweight 6-Column Tabular Row (`RowWidgets`):**
     - Eliminates `mem_bar: gtk4::ProgressBar` and nested `StatusBadge` (`GtkBox` + dot + `GtkLabel`) from every list row.
     - Each `GtkListView` row is a single flat horizontal `gtk4::Box` (`min-height: 32px`, `padding: 0 12px`) containing **6 flat `gtk4::Label` children** (`Process`, `PID`, `User`, `CPU %`, `Memory (MiB & %)`, `State` styled via lightweight CSS class `.state-running` / `.state-sleeping` / `.state-zombie`). Detailed progress bars exist **only once** inside the right-hand Selected Process Inspector card!
   - **Gentle Warmup & Memory Reclamation:**
     - `CPU_WARMUP_MS` increased from `250 ms` to `600 ms` so initial tab switch renders frame 1 calmly before computing calibrated CPU deltas.
     - Switching away from `PageId::TaskManager`, `PageId::StorageAnalyzer`, or `PageId::SystemCare` invokes `TaskManagerPage::release_inactive_buffers()` (shrinking `StringList` to `0` while hidden and shrinking collector hashmaps) followed by `unsafe { libc::malloc_trim(0); }` on Linux glibc so freed heap arenas return to the OS immediately.
4. **Dark-Only Centralized Theme & `Settings` Environment Card (Builder Call):**
   - Per Section 2 & 13 of the `Mutara Master Design System` (*"Use a dark-first interface... Light mode may be supported later, but dark mode must be the primary visual identity"*), `Mutara Control Center` in `v0.2.0` is strictly **Dark-only (`Mutara Dark - Slate`)** on `/usr/share/mutara/design-system/tokens.css`.
   - `style_light.css` and `ResolvedTheme::Light` are removed so `Mutara Control Center` never turns white against dark XFWM4 titlebars and `Mutara Files`.
   - In `Settings` (`src/ui/pages/settings.rs`), the legacy BANYUX 3-way `System / Dark / Light` card is replaced by a **`Design System & OS Environment`** card showing active centralized `Mutara Dark (Slate)` token status plus 1-click GUI buttons for `/usr/local/bin/mutara-profile` (`Daily`, `Developer`, `Security`, and `RAM Saver`).
   - Legacy `style_light.css` switching assertions in `tests/gtk_lifecycle.rs` are updated to verify centralized `tokens.css` dark-token loading and zero off-palette colors.
5. **Headless / Live QA Screenshot Flag:**
   - Add `--page <stack-name>` and `--screenshot-out <path.png>` CLI flags to `mutara-control-center` (using `gtk4::WidgetPaintable` + `gtk4::gsk::CairoRenderer`, identical to `mutara-files`) for deterministic Phase-1 & CI visual inspection across pages and resolutions.

### 5.2 Dolphin-Grade `Mutara Files` & Global `x`-Button Upgrades (`apps/mutara-files` & `design-system/build-tokens.py`)

1. **Flat Hover-Only `x` Buttons (`design-system/build-tokens.py` & `apps/mutara-files/crates/files-ui/src/theme.rs`):**
   - `.bx-tab-close`, `.mutara-flat-close`, `searchentry > image.right`, and `entry > image.right` have `background: transparent; border: 1px solid transparent; box-shadow: none; min-width: 20px; min-height: 20px; padding: 2px; border-radius: 6px;` at rest, transitioning to `background-color: @bg_hover; color: @fg_primary;` on `:hover` and `background-color: @bg_active;` on `:active`.
2. **Separated Multi-Select Blue Tiles (`theme.rs` & `pane_view.rs`):**
   - In `GtkGridView`, set `gridview > child { margin: 4px; padding: 0; border-radius: 10px; border: 1px solid transparent; }` so adjacent cells always have an **`8px` physical gap** (`4px + 4px`) between their outer boxes.
   - Remove the duplicate inner `.selected-card` border on `.bx-grid-card` (let `gridview > child:selected` own the single crisp `1px solid @accent_primary_hover` border and `@accent_subtle` fill, while `.bx-grid-card` remains transparent inside `gridview > child`), eliminating both the double-border ring and adjacent blue-box merging!
3. **Auto-Select & Scroll-To Newly Pasted Items (`window.rs` & `pane_view.rs`):**
   - In `paste_clipboard_into` and `paste_clipboard_image_into`, collect the exact destination `Vec<PathBuf>` written/moved by the transfer job.
   - Upon paste completion in the active directory, pass `pending_select_paths: Vec<PathBuf>` to the pane refresh callback so `PaneView::select_and_reveal_paths(&paths)` selects all newly pasted items in `MultiSelection` (highlighting them in Electric Blue) and scrolls the first pasted item into view!
4. **Dimmed Hidden Files (`.is-hidden-entry`) & Cut-Pending Items (`.is-cut-pending`):**
   - Track active `cut_pending_paths: HashSet<PathBuf>` in `WindowState` (populated on `Ctrl+X` / `Cut`, cleared on `Ctrl+C` / `Copy`, `Escape`, or `Paste` completion) and propagate `is_cut_pending: bool` alongside `is_hidden: bool` on `FileItemObject`.
   - Bind CSS classes on grid cards, compact tiles, and details table cells:
     - `.is-hidden-entry { opacity: 0.58; }`
     - `.is-cut-pending { opacity: 0.42; }` (takes precedence when both apply).

### 5.3 Summary of Builder Calls

1. **Rebranding & Binary Names:** `mutara-control-center` (`org.mutara.ControlCenter.desktop`), `mutara-tuner`, `mutara-tuner-helper`, and `/usr/share/polkit-1/actions/org.mutara.SystemTuner.policy`.
2. **Dark-Only `v0.2.0` Theme & `mutara-profile` GUI Integration:** Retire `style_light.css` in favor of centralized `/usr/share/mutara/design-system/tokens.css` (`Mutara Dark - Slate`) and repurpose the `Settings` appearance card into a `Design System & OS Environment` card with 1-click `Daily / Developer / Security` + `RAM Saver` profile controls.
3. **Task Manager Row & Memory Architecture:** Default scope = `User Processes` (`All System` 1 click away), flat 6-label tabular rows (`32px` height, no per-row `GtkProgressBar`), `600 ms` initial CPU delta warmup, and `libc::malloc_trim(0)` on tab exit.
4. **Dimming Opacity Values in `Mutara Files`:** `.is-hidden-entry` = `0.58` opacity; `.is-cut-pending` = `0.42` opacity; `8px` (`4px + 4px` outer cell margin) physical separation between adjacent selected `GtkGridView` cards.
5. **Git Branch & Release Versioning:** Create `feat/mutara-os-v0.2.0` on top of the verified `v0.1.0` commit (`320ea29`), bump `/etc/os-release` to `0.2.0`, and emit `mutara-os-0.2.0-amd64.iso` + `mutara-os-0.2.0-personal-agy-amd64.iso` on `/mnt/hdd`.

---

## 6. Verification & Acceptance Criteria

1. **Automated Unit & Widget Lifecycle Suites:**
   - `apps/mutara-control-center`: all `mutara-tuner` unit/transaction/rollback tests + GTK4 `gtk_lifecycle` (adapted to Dark-only centralized `tokens.css`) & `telemetry_integration` tests pass under `xvfb-run` with `GSK_RENDERER=cairo`.
   - `apps/mutara-files`: new integration tests in `gtk_ui_lifecycle_tests.rs` verifying:
     - Multi-select of 2 adjacent items sets separated `gridview > child` margins (`>= 4px` per side, zero touching selection bounds).
     - `Ctrl+X` marks items `.is-cut-pending`, hidden dotfiles carry `.is-hidden-entry`, and `Paste` auto-selects the newly pasted destination item(s) in `MultiSelection`.
2. **Task Manager Memory & CPU Gate:**
   - Opening `mutara-control-center` -> `Task Manager` under `GSK_RENDERER=cairo` keeps process RSS **`<= 42 MiB`**, defaults to `User Processes`, and switching back to `Dashboard` trims RSS via `malloc_trim(0)`.
3. **Mandatory 12-Point Live QEMU/KVM Visual & Telemetry QA (`scripts/06-vm-visual-and-perf-qa.sh`):**
   - Extended to capture & inspect live VM screenshots of:
     - **`Mutara Control Center`** (`Dashboard`, `Task Manager`, and `System Tuner` / `900×600` resize)
     - **`Mutara Files` v0.2.0 UX** (showing 2 adjacent selected items cleanly separated + dimmed hidden/cut file + flat hover-only tab `x` button)
   - Every screenshot inspected via `read_file` with zero clipped controls, zero resting `x` boxes, cold-boot OS effective RAM `<= 550 MiB`, and both hybrid ISOs (`mutara-os-0.2.0-amd64.iso` & `mutara-os-0.2.0-personal-agy-amd64.iso` - with backward-compatible symlinks or updated filenames) passing `test_iso_verify.sh`.
