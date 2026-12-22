# Mutara App Center (`org.mutara.AppCenter`)

Native Rust + GTK 4.6 application store, package updater, and local `.deb` installer built for **MutaraOS**.

> **Design System Note:** Mutara App Center uses the centralized MutaraOS Slate Dark design system (`/usr/share/mutara/design-system/tokens.css`, overridable via `MUTARA_TOKENS_CSS`) paired with an embedded fallback copy of Slate tokens (`#0B0F19`, `#111827`, `#182235`, `#2563EB`, `#06B6D4`, `#F1F5F9`, `#94A3B8`) so its dark appearance renders identically on MutaraOS and standard Debian/Ubuntu environments.

## Core Capabilities

- **Official Mutara Repository & Ubuntu APT:** Streams local `dpkg` & APT repository indices directly with `mtime+size` caching, highlights Snap-transitional packages, and includes one-click Polkit setup for the signed Mutara APT Repository (`https://muktiaji13.github.io/mutara-apt-repo`).
- **One-Click Local `.deb` Installer:** Open or pass any `.deb` archive to verify its Debian archive header and install it cleanly with automatic dependency resolution via `mutara-appcenter-helper`.
- **Responsive Pure GTK 4.6 Layout:** Native window decorations, working maximize & `F11` fullscreen support, non-expanding horizontal scroll policies (`PolicyType::Never`), and strict `4px`/`8px` Slate controls.
- **Privilege Separation:** The GTK4 UI refuses root execution; privileged package transactions run exclusively through the GTK-free PolicyKit helper `/usr/libexec/mutara-appcenter-helper`.

## Build & Verify (Ubuntu 22.04+)

```bash
sudo apt-get install -y build-essential pkg-config libgtk-4-dev librsvg2-common \
  pkexec policykit-1 desktop-file-utils xvfb xauth dbus-x11
cargo test --locked
dbus-run-session -- xvfb-run -a -s "-noreset -screen 0 1280x800x24" \
  cargo test --locked --test gtk_ui_lifecycle_tests
bash scripts/build-release-assets.sh --build
```
