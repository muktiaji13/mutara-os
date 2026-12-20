# MutaraOS On-Demand Windows (`.exe`) Native Wine Subsystem Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an on-demand, zero-idle-overhead WineHQ Official Stable Windows (`.exe`) subsystem to MutaraOS, deploy the updated `Mutara Control Center` live onto the running laptop, and synchronize clean commits to `mutara-system.git` and `mutara-os.git`.

**Architecture:** Extends `mutara-tuner::sysadmin` (`mutara-sysadmin-helper`) with `PackId::WindowsWine` (`windows-wine`) to enable `i386` multiarch, configure WineHQ's official Ubuntu Jammy repository via DEB822 `/etc/apt/sources.list.d/winehq-jammy.sources` + `/etc/apt/keyrings/winehq-archive.key` (avoiding `add-apt-repository` under `ID=mutara`), and install `winehq-stable` on demand. Adds `/usr/local/bin/mutara-wine` (`WINEDEBUG=-all`, working-directory normalization, missing-runtime desktop guidance, and `wineserver -k` teardown hooked into `RAM Saver`), `.exe` MIME desktop integration for `Mutara Files`, and a 5th `Windows (.exe)` sub-tab in `Mutara Control Center -> Software & Updates`.

**Tech Stack:** Rust 2021 (`gtk4-rs` `v4_6`, `mutara-tuner`), Polkit (`pkexec`), Bash (`set -euo pipefail`), APT / DEB822 (`WineHQ Jammy`), FreeDesktop MIME/Desktop specs.

**Spec:** `/mnt/hdd/home/mukti/Projects/MutaraOS/docs/superpowers/specs/2026-12-20-mutara-wine-exe-design.md`

## Global Constraints

- Base OS: MutaraOS 0.3.0+ LTS (`ID=mutara`, Ubuntu 22.04 Jammy base, X11 `1366x768`, Intel Celeron N4020 2C/2T, 8 GB RAM).
- Zero pre-installed Wine packages in base OS (`0 MB` disk/RAM overhead until explicitly installed) and zero background `systemd` daemons after installation (`0 MB` idle RAM when closed).
- Never invoke `add-apt-repository`; write explicit Jammy APT source `/etc/apt/sources.list.d/winehq-jammy.sources` and `/etc/apt/keyrings/winehq-archive.key`.
- Always launch `.exe` binaries and `winecfg` with `WINEDEBUG=-all` (unless explicitly overridden by user env) and `cd` into the `.exe` parent directory first.
- All 5 sub-tabs in `Software & Updates` must fit within `min_w = 860px` (`220px` sidebar + `640px` content pane) without horizontal clipping, and zero emojis may appear anywhere in UI labels, icons, or docs.
- Workspace must pass `cargo fmt --all -- --check`, `cargo clippy --workspace --locked --all-targets -- -D warnings`, unit tests, and Xvfb `gtk_lifecycle` tests; commits must never contain local `sudo` passwords or personal emails in commit subjects.

## Review Focus

1. **Custom `/etc/os-release` (`ID=mutara`) & world-writable `/tmp` GPG staging during WineHQ setup:** `InstallPack(PackId::WindowsWine)` must bypass `add-apt-repository`, stage `winehq-archive.key` directly inside `/etc/apt/keyrings` (`0755` dir), enable `i386` before `apt-get update`, and pass non-interactive `Dpkg::Options::=--force-confdef` / `--force-confold`. (Pinned in Task 1 `windows_wine_pack_enables_i386_and_configures_winehq_jammy_without_add_apt_repository`.)
2. **Portable `.exe` paths with spaces or relative sibling `.dll`/asset files:** Double-clicking `"/tmp/My Portable App/App Launcher.exe"` must `cd` to `"/tmp/My Portable App"` before executing `wine` with `WINEDEBUG=-all` so relative assets resolve properly. (Pinned in Task 2 `tests/test_mutara_wine.sh`.)
3. **Double-clicking an `.exe` in `Mutara Files` before Wine is installed:** `mutara-wine run <file.exe>` must gracefully notify the user and open `mutara-control-center --page software-updates` (exit `0`) rather than failing silently. (Pinned in Task 2 `tests/test_mutara_wine.sh`.)
4. **Residual `wineserver` processes holding RAM after `RAM Saver` or clicking Stop:** Both `mutara-wine stop` and `mutara-profile apply ram-saver` must invoke `wineserver -k` so idle RAM returns to `0 MB`. (Pinned in Task 2 `tests/test_mutara_wine.sh`.)
5. **5-tab segmented bar layout & non-blocking GUI `.exe` launch in `Software & Updates`:** Compact 5-tab labels must fit `min_w = 860px` without horizontal overflow, keep `WindowsSubsystem` strictly isolated from `DeveloperToolchain` / `KaliSecPack` / `AndroidSubsystem`, and spawn `.exe` / `winecfg` asynchronously without locking `SoftwareUpdatesWorker`. (Pinned in Task 3 `gtk_lifecycle.rs`.)

---

### Task 1: Add `PackCategory::WindowsSubsystem` & `PackId::WindowsWine` to `mutara-tuner::sysadmin`

**Files:**
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/crates/mutara-tuner/src/sysadmin.rs`
- Test: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/crates/mutara-tuner/tests/sysadmin_tests.rs`

**Interfaces:**
- Produces:
  - `PackCategory::WindowsSubsystem`
  - `PackId::WindowsWine` (`PackId::ALL: [PackId; 10]`, `slug() -> "windows-wine"`, `title() -> "WineHQ Stable Windows (.exe) Runtime"`, `category() -> PackCategory::WindowsSubsystem`, `requires_root_helper() -> true`, `probe_binaries() -> &["wine", "wineserver"]`, `apt_packages() -> &["winehq-stable"]`, `included_tools() -> &["wine", "wine64", "winecfg", "wineserver", "mutara-wine"]`)
  - `execute_sysadmin_command(&SysAdminCommand::InstallPack(PackId::WindowsWine), runner)`

- [ ] **Step 1: Write failing unit tests in `crates/mutara-tuner/tests/sysadmin_tests.rs`**

Add `windows_wine_pack_enables_i386_and_configures_winehq_jammy_without_add_apt_repository` and update `strictly_separates_developer_toolchains_kali_sec_packs_and_android_subsystem` to assert:
- `PackId::from_slug("windows-wine") == Some(PackId::WindowsWine)`
- `PackId::WindowsWine.category() == PackCategory::WindowsSubsystem`
- `parse_sysadmin_args(["install-pack", "windows-wine"]) == Ok(SysAdminCommand::InstallPack(PackId::WindowsWine))`
- Executing `InstallPack(PackId::WindowsWine)` runs `dpkg --add-architecture i386`, downloads `https://dl.winehq.org/wine-builds/winehq.key` to `/etc/apt/keyrings/winehq-archive.key`, writes `/etc/apt/sources.list.d/winehq-jammy.sources` containing `Suites: jammy` and `Architectures: amd64 i386`, runs `apt-get update -o Acquire::ForceIPv4=true`, and runs `apt-get install -y --install-recommends winehq-stable -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold`, with zero calls to `add-apt-repository` and zero `/tmp/` paths.

- [ ] **Step 2: Run `sysadmin_tests` to verify failure**

Run: `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target cargo test --manifest-path /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/Cargo.toml -p mutara-tuner --test sysadmin_tests`
Expected: FAIL (`PackId::WindowsWine` / `PackCategory::WindowsSubsystem` not found).

- [ ] **Step 3: Implement `PackCategory::WindowsSubsystem` & `PackId::WindowsWine` in `crates/mutara-tuner/src/sysadmin.rs`**

Update `PackCategory`, `PackId` (`ALL` length `9` -> `10`), `OsEnvMode::RamSaver::summary()`, and `SysAdminCommand::InstallPack(PackId::WindowsWine)` in `sysadmin.rs`. Note: when `/etc/apt/sources.list.d/winehq-jammy.sources` already exists, still run `dpkg --add-architecture i386` and `apt-get update -o Acquire::ForceIPv4=true` before `apt-get install -y --install-recommends winehq-stable` so a retry after an interrupted network call always succeeds.

- [ ] **Step 4: Run `mutara-tuner` tests to verify pass**

Run: `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target cargo test --manifest-path /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/Cargo.toml -p mutara-tuner`
Expected: PASS (all `mutara-tuner` test binaries green).

---

### Task 2: Create `mutara-wine` Wrapper, `.exe` MIME Launcher, and `mutara-profile` Hook

**Files:**
- Create: `/mnt/hdd/home/mukti/Projects/MutaraOS/rootfs-overlay/usr/local/bin/mutara-wine`
- Create: `/mnt/hdd/home/mukti/Projects/MutaraOS/rootfs-overlay/usr/share/applications/mutara-exe-launcher.desktop`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/rootfs-overlay/etc/skel/.config/mimeapps.list`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/rootfs-overlay/usr/local/bin/mutara-profile`
- Create: `/mnt/hdd/home/mukti/Projects/MutaraOS/tests/test_mutara_wine.sh`

**Interfaces:**
- Consumes: `mutara-sysadmin-helper install-pack windows-wine` from Task 1.
- Produces:
  - `/usr/local/bin/mutara-wine [status | run <path.exe> [args...] | cfg | stop]` (honoring `MUTARA_WINE_BIN`, `MUTARA_WINESERVER_BIN`, `MUTARA_WINECFG_BIN`, `MUTARA_CONTROL_CENTER_BIN` overrides for hermetic tests).
  - `/usr/share/applications/mutara-exe-launcher.desktop` (`Exec=/usr/local/bin/mutara-wine run %f`).

- [ ] **Step 1: Write failing shell test suite `/mnt/hdd/home/mukti/Projects/MutaraOS/tests/test_mutara_wine.sh`**

Test 5 concrete behaviors using isolated temp sandboxes:
1. When `wine` is absent, `mutara-wine run "/tmp/sample.exe"` invokes `MUTARA_CONTROL_CENTER_BIN --page software-updates` and exits `0`.
2. When `wine` is present, `mutara-wine run "/tmp/dir with spaces/Portable App.exe" --flag` changes `PWD` to `"/tmp/dir with spaces"`, sets `WINEDEBUG=-all`, and forwards the absolute `.exe` path + `--flag`.
3. `mutara-wine run "/tmp/missing.exe"` exits non-zero (`1`) with a clear file-not-found stderr message.
4. `mutara-wine stop` and `mutara-profile apply ram-saver --user-only` both invoke `wineserver -k`.
5. `mutara-profile install windows-wine` dispatches `install-pack windows-wine` to `MUTARA_SYSADMIN_HELPER_BIN`, and `desktop-file-validate` passes on `mutara-exe-launcher.desktop`.

- [ ] **Step 2: Run `tests/test_mutara_wine.sh` to verify failure**

Run: `bash /mnt/hdd/home/mukti/Projects/MutaraOS/tests/test_mutara_wine.sh`
Expected: FAIL (`mutara-wine` missing).

- [ ] **Step 3: Implement `mutara-wine`, `mutara-exe-launcher.desktop`, `mimeapps.list`, and `mutara-profile` updates**

Create `mutara-wine` (`chmod 0755`), `mutara-exe-launcher.desktop`, add `.exe` MIME mappings (`application/x-ms-dos-executable`, `application/x-msdownload`, `application/vnd.microsoft.portable-executable`, `application/x-exe`, `application/x-winexe`) to `mimeapps.list`, and update `mutara-profile` (`print_status`, `apply ram-saver` calling `wineserver -k`, and `install windows-wine|wine|windows`).

- [ ] **Step 4: Run `tests/test_mutara_wine.sh` to verify pass**

Run: `bash /mnt/hdd/home/mukti/Projects/MutaraOS/tests/test_mutara_wine.sh`
Expected: PASS (`ALL MUTARA-WINE TESTS PASSED`).

---

### Task 3: Add `Windows (.exe)` Tab & Non-Blocking Wine Controls to `Mutara Control Center` (`v0.3.1`)

**Files:**
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/src/system/software_updates.rs`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/src/ui/pages/software_updates.rs`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/Cargo.toml`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/crates/mutara-tuner/Cargo.toml`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/src/main.rs`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/README.md`
- Modify: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/packaging/release/INSTALL.md`
- Create: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/packaging/release/RELEASE_NOTES_v0.3.1.md`
- Test: `/mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/tests/gtk_lifecycle.rs`

**Interfaces:**
- Consumes: `PackCategory::WindowsSubsystem`, `PackId::WindowsWine` (Task 1), and `/usr/local/bin/mutara-wine` (Task 2).
- Produces:
  - `PackProbeState::wine_running: bool`
  - `SoftwareActionRequest::{RunExe(PathBuf), WineCfg, WineStop}`
  - `SoftwareSubTab::WindowsSubsystem` (`SoftwareSubTab::ALL: [SoftwareSubTab; 5]`, labels: `"Updates (APT)"`, `"Toolchains"`, `"Kali-Sec"`, `"Android (.apk)"`, `"Windows (.exe)"`)

- [ ] **Step 1: Extend `tests/gtk_lifecycle.rs` with 5-tab `Windows (.exe)` assertions**

Update `software_updates_page_enforces_tab_separation_mode_transitions_and_nonblocking_apt_scan` in `tests/gtk_lifecycle.rs` to assert:
- Selecting `SoftwareSubTab::WindowsSubsystem` exposes exactly `[PackId::WindowsWine]` (`len() == 1`) with zero cross-contamination into `DeveloperToolchains` (`5`), `KaliSecPacks` (`3`), or `AndroidSubsystem` (`1`).
- At `900x600` / `860x560`, the `SoftwareUpdatesPage` renders all 5 sub-tab buttons cleanly without GTK criticals.

- [ ] **Step 2: Run `gtk_lifecycle` software updates test to verify failure**

Run: `CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target xvfb-run -a cargo test --manifest-path /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center/Cargo.toml --test gtk_lifecycle software_updates`
Expected: FAIL (`SoftwareSubTab::WindowsSubsystem` missing).

- [ ] **Step 3: Implement `Windows (.exe)` worker actions, 5-tab UI, and `v0.3.1` version/docs update**

Implement `probe_wine_running()`, `RunExe(PathBuf)` (non-blocking `spawn`), `WineCfg` (non-blocking `spawn`), and `WineStop` (streaming `mutara-wine stop`) in `src/system/software_updates.rs`; add `SoftwareSubTab::WindowsSubsystem`, the `PackId::WindowsWine` card, and the `WINDOWS (.EXE) RUNTIME & PROCESS CONTROL` card (`Run .exe File…` chooser, `Wine Settings (winecfg)`, `Stop Wine Processes`) in `src/ui/pages/software_updates.rs`; bump workspace version to `0.3.1` (`Cargo.toml`, `crates/mutara-tuner/Cargo.toml`, `src/main.rs` version test, `README.md`, `packaging/release/INSTALL.md`, `RELEASE_NOTES_v0.3.1.md`).

- [ ] **Step 4: Run `cargo fmt`, strict `clippy`, unit tests, and full Xvfb `gtk_lifecycle` suite**

Run:
```bash
cd /mnt/hdd/home/mukti/Projects/MutaraOS/apps/mutara-control-center
cargo fmt --all -- --check
nice -n 10 env CARGO_BUILD_JOBS=2 CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target cargo clippy --workspace --locked --all-targets -- -D warnings
nice -n 10 env CARGO_BUILD_JOBS=2 CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target cargo test --locked --bins
nice -n 10 env CARGO_BUILD_JOBS=2 CARGO_TARGET_DIR=/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target dbus-run-session -- xvfb-run -a -s "-noreset -screen 0 1280x800x24" cargo test --locked --test gtk_lifecycle
```
Expected: PASS (`0` warnings, all tests green).

---

### Task 4: Live Laptop Deployment, Visual Screenshot QA, & Clean GitHub Sync (`v0.3.1`)

**Files:**
- Live system targets: `/usr/bin/mutara-control-center`, `/usr/bin/mutara-tuner`, `/usr/libexec/mutara-tuner-helper`, `/usr/libexec/mutara-sysadmin-helper`, `/usr/local/bin/mutara-wine`, `/usr/local/bin/mutara-profile`, `/usr/share/applications/mutara-exe-launcher.desktop`, `/home/mukti/.config/mimeapps.list`

- [ ] **Step 1: Build path-remapped release workspace binaries (`nice -n 10`, `CARGO_BUILD_JOBS=2`) & deploy live**

Compile release binaries into `/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target/release`, strip unneeded symbols, install binaries + `mutara-wine` + `mutara-profile` + `mutara-exe-launcher.desktop` onto the live laptop, update `~/.config/mimeapps.list` idempotently without removing existing associations, and run `update-desktop-database /usr/share/applications`.

- [ ] **Step 2: Run live visual screenshot QA on `Mutara Control Center -> Software & Updates -> Windows (.exe)`**

Render `mutara-control-center --page software-updates --window-size 900x600 --screenshot-out /tmp/mutara-cc-wine-qa.png --quit-after-ms 1200` (and verify the `Windows (.exe)` tab layout visually via `read_file`) against the 12-point Mutara Design System checklist.

- [ ] **Step 3: Commit cleanly, audit zero leaked strings/emails in commit messages, and push `mutara-system` (`v0.3.1`) + `mutara-os`**

Commit with clean conventional subjects (no personal emails or passwords), verify `git log --all -S "<redacted>"` is empty, split `apps/mutara-control-center` via `git subtree split`, and push `main` + `v0.3.1` to `git@github.com:muktiaji13/mutara-system.git` and `main` to `git@github.com:muktiaji13/mutara-os.git`.
