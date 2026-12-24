# MutaraOS On-Demand Windows (`.exe`) Native Wine Subsystem - Short Design

## Intent & Why
Add lightweight, on-demand Windows `.exe` execution support to **MutaraOS** and live-update **Mutara Control Center** on the user's running laptop so Windows desktop utilities and `.exe` installers/apps run smoothly on low-power hardware (Intel Celeron N4020, 8 GB RAM) with **`0 MB` pre-installed bloat** and **`0 MB` idle RAM/CPU** when no Windows app is open.

## Goals, Non-Goals & Anti-Goals
- **Goals:**
  1. 1-click on-demand installation of modern 64-bit + 32-bit Wine (`PackId::WindowsWine`, slug `windows-wine`) via **Mutara Control Center -> Software & Updates -> Windows (`.exe`)** and `mutara-profile install windows-wine`.
  2. Lightweight `/usr/local/bin/mutara-wine` wrapper + `mutara-exe-launcher.desktop` MIME association (`application/x-ms-dos-executable`, `application/x-msdownload`, `application/vnd.microsoft.portable-executable`) so double-clicking any `.exe` in **Mutara Files** launches it directly (or prompts/opens `Software & Updates -> Windows (.exe)` if Wine is not installed yet).
  3. Zero-overhead runtime protection: `WINEDEBUG=-all` by default (preventing CPU-heavy console debug spam on dual-core CPUs), live `wineserver` active-process indicator in Control Center, 1-click **Run `.exe` File…**, **Wine Config (`winecfg`)**, and **Stop Wine Processes (`0 MB` RAM)** (`wineserver -k`), plus automatic `wineserver -k` termination when switching to **RAM Saver** mode.
  4. Live deployment onto the user's running MutaraOS laptop (`/usr/bin/mutara-control-center`, `/usr/libexec/mutara-sysadmin-helper`, `/usr/local/bin/mutara-profile`, `/usr/local/bin/mutara-wine`, `.desktop` & MIME defaults) and full synchronization to `mutara-os.git` and `mutara-system.git`.
- **Non-Goals:** Pre-installing Wine into the base MutaraOS ISO (`0 MB` until requested), multi-prefix gaming launcher management, or Proton/Steam integration.
- **Anti-Goals:** Heavy wrapper frameworks (Flatpak runtimes, Bottles, Lutris, background launcher daemons), using `add-apt-repository` (breaks under custom `ID=mutara`), or leaving `wineserver` running after **RAM Saver** is activated.

## Constraints
- Target host: MutaraOS 0.3.0 LTS (Ubuntu 22.04 Jammy base, `ID=mutara`), X11 (`1366x768`), Intel Celeron N4020 (2C/2T, 8 GB RAM).
- All 5 sub-tabs in **Software & Updates** must fit cleanly within `min_w = 860px` (`220px` sidebar + `640px` content pane) without horizontal clipping or window enlargement.
- Repo builds must pass `cargo fmt --all -- --check`, `cargo clippy --workspace --locked --all-targets -- -D warnings`, and Xvfb GTK4 lifecycle tests.

## Approaches Considered
1. **Approach A (Selected by User - WineHQ Official Stable `winehq-stable` 64-bit + 32-bit):**
   `mutara-sysadmin-helper` enables `i386` multiarch (`dpkg --add-architecture i386`), installs `https://dl.winehq.org/wine-builds/winehq.key` into `/etc/apt/keyrings/winehq-archive.key`, writes explicit Jammy source `/etc/apt/sources.list.d/winehq-jammy.sources` (bypassing `add-apt-repository`), runs `apt-get update`, and installs `winehq-stable` (`--install-recommends` for WineHQ's own 32/64-bit audio/font libraries so modern `.exe` apps work out of the box, with zero background systemd daemons).
   - *Trade-off:* Larger initial download on disk (accepted explicitly by user: *"gapapa ngabisin penyimpanan, yang penting ram sama cpu aman dan wine bisa jalan"*), in exchange for Wine 10/11+ modern Windows 10/11 `.exe` compatibility.
2. **Approach B (Rejected - Ubuntu Jammy Built-in Wine 6.0.3):**
   Smaller download from `jammy/universe`, but stuck on 2021 Wine `6.0.3` which fails on many modern `.exe` binaries.

## User-Decided Design Details
- Use **Approach A** (`WineHQ Official Stable` for Jammy, prioritizing modern `.exe` compatibility and `0` idle RAM/CPU over disk space).
- Keep installation strictly separate / on-demand (identical UX pattern to Waydroid).
- Deploy the updated `Mutara Control Center` + helpers directly to the live MutaraOS laptop and push clean commits to GitHub (`mutara-system.git` & `mutara-os.git`).

## Builder Decisions
- **Compact 5-Tab Segmented Bar in `Software & Updates`:** Use concise labels (`Updates (APT)`, `Toolchains`, `Kali-Sec`, `Android (.apk)`, `Windows (.exe)`) so all 5 buttons fit comfortably inside `min_w = 860px` on `1366x768` screens.
- **`mutara-wine` CLI Contract:** `mutara-wine [status | run <file.exe> [args...] | cfg | stop]` - sets `WINEDEBUG=-all`, `cd`s to the `.exe`'s parent directory before launching (preventing relative-path asset lookup failures common in portable `.exe` apps), detects running Wine processes via `pgrep -u "$(id -u)" -x wineserver`, and calls `wineserver -k` on `stop` and during `mutara-profile apply ram-saver`.
