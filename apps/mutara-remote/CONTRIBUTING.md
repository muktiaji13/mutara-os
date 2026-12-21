# Contributing to Mutara Remote

Thank you for contributing to **Mutara Remote** (`org.mutara.Remote`). All contributions are licensed under **GPL-3.0-or-later**.

## Engineering Guidelines

1. **Zero Security Regressions**:
   - All network protocol parsing, cryptographic verification, and file-path traversal safety belong in `crates/remote-core`.
   - Never log pairing codes, private keys, or clipboard text into terminal output or audit logs.
   - All file transfers must strictly pass through `TransferSandbox` (`O_NOFOLLOW` directory walking + atomic rename).
2. **Performance & Footprint Discipline**:
   - Keep `mutara-remote-host` free of GTK dependencies so headless/idle footprint remains tiny (~4-8 MiB RSS).
   - Never introduce periodic idle polling timers in `mutara-remote-gtk` or `mutara-remote-host`.
   - Destroy System V MIT-SHM segments via `IPC_RMID` immediately after attaching in `x11_capture_shim.c`.
   - Keep GTK UI compliant with MutaraOS centralized `tokens.css` (Slate dark palette, consistent spacing, zero emojis).
3. **Required Verification Before Pull Request**:
   - Run `cargo fmt --all -- --check`
   - Run `cargo clippy --workspace --all-features --locked --all-targets -- -D warnings`
   - Run `dbus-run-session -- xvfb-run -a -s "-noreset -screen 0 1280x800x24" cargo test --workspace --all-features --locked`
   - Verify no developer `/home/` paths leak into stripped release binaries (`stage8_packaging_integration_tests`).
