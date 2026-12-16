#!/usr/bin/env bash
# Task 7: Compiles mutara-greeter, mutara-files, and unmodified RustGravity v0.1.3 natively inside the Jammy (glibc 2.35) chroot.
# Usage: sudo bash scripts/03-build-apps-in-chroot.sh [--with-agy]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"
source "${SCRIPT_DIR}/lib/chroot-guard.sh"

if [[ "${EUID}" -ne 0 ]]; then
  log_err "Please run $0 with sudo."
  exit 1
fi

WITH_AGY=0
for arg in "$@"; do
  case "${arg}" in
    --with-agy) WITH_AGY=1 ;;
    *) log_err "Unknown flag: ${arg}"; exit 2 ;;
  esac
done

SQUASHFS_ROOT="${MUTARA_BUILD_ROOT}/squashfs-root"
JAMMY_CARGO_TARGET="${MUTARA_BUILD_ROOT}/cargo-target-jammy"
RUSTGRAVITY_SRC="/mnt/hdd/home/mukti/Projects/RustGravity"
HOST_RUSTUP_TOOLCHAIN="/home/mukti/.rustup/toolchains/stable-x86_64-unknown-linux-gnu"
HOST_AGY_BIN="/home/mukti/.gemini/bin/agy"

assert_on_hdd "${SQUASHFS_ROOT}"
mkdir -p "${JAMMY_CARGO_TARGET}"

[[ -d "${RUSTGRAVITY_SRC}/dist" ]] || { log_err "Missing prebuilt RustGravity dist/ at ${RUSTGRAVITY_SRC}/dist"; exit 1; }
[[ -d "${HOST_RUSTUP_TOOLCHAIN}/bin" ]] || { log_err "Missing host rustup toolchain at ${HOST_RUSTUP_TOOLCHAIN}"; exit 1; }

cleanup_task7() {
  cleanup_chroot_mounts "${SQUASHFS_ROOT}"
  rmdir \
    "${SQUASHFS_ROOT}/mnt/rust-toolchain" \
    "${SQUASHFS_ROOT}/mnt/cargo-home" \
    "${SQUASHFS_ROOT}/mnt/cargo-target" \
    "${SQUASHFS_ROOT}/mnt/src-greeter" \
    "${SQUASHFS_ROOT}/mnt/src-files" \
    "${SQUASHFS_ROOT}/mnt/src-rustgravity" 2>/dev/null || true
}
trap cleanup_task7 EXIT INT TERM

enter_chroot_mounts "${SQUASHFS_ROOT}"

mkdir -p \
  "${SQUASHFS_ROOT}/mnt/rust-toolchain" \
  "${SQUASHFS_ROOT}/mnt/cargo-home" \
  "${SQUASHFS_ROOT}/mnt/cargo-target" \
  "${SQUASHFS_ROOT}/mnt/src-greeter" \
  "${SQUASHFS_ROOT}/mnt/src-files" \
  "${SQUASHFS_ROOT}/mnt/src-rustgravity"

mount --bind -o ro "${HOST_RUSTUP_TOOLCHAIN}" "${SQUASHFS_ROOT}/mnt/rust-toolchain"
mount --bind "${CARGO_HOME}" "${SQUASHFS_ROOT}/mnt/cargo-home"
mount --bind "${JAMMY_CARGO_TARGET}" "${SQUASHFS_ROOT}/mnt/cargo-target"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-greeter" "${SQUASHFS_ROOT}/mnt/src-greeter"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-files" "${SQUASHFS_ROOT}/mnt/src-files"
mount --bind -o ro "${RUSTGRAVITY_SRC}" "${SQUASHFS_ROOT}/mnt/src-rustgravity"

log_info "1/3 Installing temporary -dev headers & compiling native Jammy (glibc 2.35) binaries..."
chroot "${SQUASHFS_ROOT}" /bin/bash -euxo pipefail <<'CHROOT_BUILD_EOF'
export DEBIAN_FRONTEND=noninteractive
export HOME=/root
export TMPDIR=/tmp
export LC_ALL=C.UTF-8
export PATH="/mnt/rust-toolchain/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
export CARGO_HOME="/mnt/cargo-home"
export CARGO_TARGET_DIR="/mnt/cargo-target"
export CARGO_HTTP_MULTIPLEXING="false"
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

# Pin runtime shared libraries manually so purging -dev headers later never removes them
apt-mark manual \
  libgtk-3-0 libgtk-4-1 liblightdm-gobject-1-0 \
  libwebkit2gtk-4.1-0 libjavascriptcoregtk-4.1-0 libsoup-3.0-0 librsvg2-2 \
  build-essential pkg-config >/dev/null

# Track newly installed -dev packages so we purge ONLY build-time headers afterward
dpkg-query -W -f='${Package}\n' | sort > /tmp/.pkgs-before-dev

apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  libgtk-3-dev libgtk-4-dev liblightdm-gobject-1-dev \
  libwebkit2gtk-4.1-dev libjavascriptcoregtk-4.1-dev libsoup-3.0-dev \
  librsvg2-dev libssl-dev

rustc --version
cargo --version

# 1. Compile mutara-greeter (C11 + GTK3 + liblightdm-gobject-1-0)
mkdir -p /tmp/greeter-out
make -C /mnt/src-greeter BUILD_DIR=/tmp/greeter-out release
strip /tmp/greeter-out/mutara-greeter
install -D -m 0755 /tmp/greeter-out/mutara-greeter /usr/sbin/mutara-greeter
install -D -m 0644 /mnt/src-greeter/mutara-greeter.desktop /usr/share/xgreeters/mutara-greeter.desktop
rm -rf /tmp/greeter-out

# 2. Compile mutara-files (Rust + GTK 4.6)
cargo build --offline --release --manifest-path /mnt/src-files/Cargo.toml --bin mutara-files || \
  cargo build --release --manifest-path /mnt/src-files/Cargo.toml --bin mutara-files
install -D -m 0755 /mnt/cargo-target/release/mutara-files /usr/bin/mutara-files
install -D -m 0644 /mnt/src-files/packaging/org.mutara.FileManager.desktop /usr/share/applications/org.mutara.FileManager.desktop

# 3. Compile unmodified RustGravity v0.1.3 (Rust + Tauri v2 + custom-protocol)
cargo build --offline --release --features custom-protocol --manifest-path /mnt/src-rustgravity/src-tauri/Cargo.toml || \
  cargo build --release --features custom-protocol --manifest-path /mnt/src-rustgravity/src-tauri/Cargo.toml
install -D -m 0755 /mnt/cargo-target/release/rustgravity /usr/bin/rustgravity
install -D -m 0644 /mnt/src-rustgravity/src-tauri/icons/icon.png /usr/share/pixmaps/rustgravity.png

cat > /usr/share/applications/rustgravity.desktop <<'DESK_EOF'
[Desktop Entry]
Type=Application
Name=RustGravity
Comment=Lightweight Desktop UI for Google Antigravity CLI
Exec=env WEBKIT_DISABLE_COMPOSITING_MODE=1 WEBKIT_DISABLE_DMABUF_RENDERER=1 /usr/bin/rustgravity
Icon=rustgravity
Terminal=false
StartupNotify=true
Categories=Development;Utility;
DESK_EOF
chmod 0644 /usr/share/applications/rustgravity.desktop

# Purge temporary -dev header packages added in this step
dpkg-query -W -f='${Package}\n' | sort > /tmp/.pkgs-after-dev
mapfile -t DEV_ADDED < <(comm -13 /tmp/.pkgs-before-dev /tmp/.pkgs-after-dev)
rm -f /tmp/.pkgs-before-dev /tmp/.pkgs-after-dev
if (( ${#DEV_ADDED[@]} > 0 )); then
  apt-get purge "${APT_OPTS[@]}" "${DEV_ADDED[@]}"
  apt-get autoremove --purge "${APT_OPTS[@]}"
fi
update-desktop-database /usr/share/applications 2>/dev/null || true
CHROOT_BUILD_EOF

log_info "2/3 Applying hybrid Google Antigravity CLI (agy) rule (WITH_AGY=${WITH_AGY})..."
if (( WITH_AGY == 1 )); then
  [[ -x "${HOST_AGY_BIN}" ]] || { log_err "--with-agy requested, but ${HOST_AGY_BIN} not found!"; exit 1; }
  install -D -m 0755 "${HOST_AGY_BIN}" "${SQUASHFS_ROOT}/usr/bin/agy"
  log_info "    Bundled /usr/bin/agy for personal ISO."
else
  rm -f "${SQUASHFS_ROOT}/usr/bin/agy"
  log_info "    Clean redistributable mode: /usr/bin/agy omitted (available via mutara-profile install agy)."
fi

log_info "3/3 Cleaning chroot bind mounts..."
cleanup_task7
trap - EXIT INT TERM
assert_no_active_mounts "${SQUASHFS_ROOT}"
log_info "Task 7 native Jammy compilation complete."
