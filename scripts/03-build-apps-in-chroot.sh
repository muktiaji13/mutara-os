#!/usr/bin/env bash
# Compiles mutara-greeter, mutara-files, mutara-control-center (+ mutara-tuner & mutara-tuner-helper),
# and unmodified RustGravity v0.1.3 natively inside the Jammy (glibc 2.35) chroot.
# Thermal-safe single-core mode (CARGO_BUILD_JOBS=1, nice -n 10) for Celeron N4020.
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
SKIP_COMPILE=0
for arg in "$@"; do
  case "${arg}" in
    --with-agy) WITH_AGY=1 ;;
    --skip-compile) SKIP_COMPILE=1 ;;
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
    "${SQUASHFS_ROOT}/mnt/src-control-center" \
    "${SQUASHFS_ROOT}/mnt/src-remote" \
    "${SQUASHFS_ROOT}/mnt/src-rustgravity" 2>/dev/null || true
}
trap cleanup_task7 EXIT INT TERM

if (( SKIP_COMPILE == 0 )); then
enter_chroot_mounts "${SQUASHFS_ROOT}"

mkdir -p \
  "${SQUASHFS_ROOT}/mnt/rust-toolchain" \
  "${SQUASHFS_ROOT}/mnt/cargo-home" \
  "${SQUASHFS_ROOT}/mnt/cargo-target" \
  "${SQUASHFS_ROOT}/mnt/src-greeter" \
  "${SQUASHFS_ROOT}/mnt/src-files" \
  "${SQUASHFS_ROOT}/mnt/src-control-center" \
  "${SQUASHFS_ROOT}/mnt/src-remote" \
  "${SQUASHFS_ROOT}/mnt/src-rustgravity"

mount --bind -o ro "${HOST_RUSTUP_TOOLCHAIN}" "${SQUASHFS_ROOT}/mnt/rust-toolchain"
mount --bind "${CARGO_HOME}" "${SQUASHFS_ROOT}/mnt/cargo-home"
mount --bind "${JAMMY_CARGO_TARGET}" "${SQUASHFS_ROOT}/mnt/cargo-target"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-greeter" "${SQUASHFS_ROOT}/mnt/src-greeter"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-files" "${SQUASHFS_ROOT}/mnt/src-files"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-control-center" "${SQUASHFS_ROOT}/mnt/src-control-center"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-remote" "${SQUASHFS_ROOT}/mnt/src-remote"
mount --bind -o ro "${RUSTGRAVITY_SRC}" "${SQUASHFS_ROOT}/mnt/src-rustgravity"

log_info "1/3 Installing temporary -dev headers & compiling native Jammy (glibc 2.35) binaries (thermal-safe -j 1)..."
chroot "${SQUASHFS_ROOT}" /bin/bash -euxo pipefail <<'CHROOT_BUILD_EOF'
export DEBIAN_FRONTEND=noninteractive
export HOME=/root
export TMPDIR=/tmp
export LC_ALL=C.UTF-8
export PATH="/mnt/rust-toolchain/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
export CARGO_HOME="/mnt/cargo-home"
export CARGO_TARGET_DIR="/mnt/cargo-target"
export CARGO_HTTP_MULTIPLEXING="false"
export CARGO_BUILD_JOBS="1"
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

# Ensure v0.3.0 zero-autostart Bluetooth & rfkill packages exist in cached squashfs-root
MISSING_BT_PKGS=()
for bt_pkg in bluez blueman rfkill; do
  if ! dpkg-query -W -f='${Status}' "${bt_pkg}" 2>/dev/null | grep -q "install ok installed"; then
    MISSING_BT_PKGS+=("${bt_pkg}")
  fi
done
if (( ${#MISSING_BT_PKGS[@]} > 0 )); then
  apt-get update
  apt-get install "${APT_OPTS[@]}" --no-install-recommends "${MISSING_BT_PKGS[@]}"
fi
systemctl disable bluetooth.service 2>/dev/null || true
rm -f /etc/systemd/system/dbus-org.bluez.service \
      /etc/systemd/system/bluetooth.target.wants/bluetooth.service \
      /etc/systemd/system/multi-user.target.wants/bluetooth.service
if [[ -f /usr/share/applications/blueman-manager.desktop ]]; then
  sed -i 's|^Exec=.*|Exec=/usr/local/bin/mutara-bluetooth manager|' /usr/share/applications/blueman-manager.desktop || true
fi
if [[ -f /usr/share/applications/blueman-adapters.desktop ]]; then
  sed -i 's|^Exec=.*|Exec=/usr/local/bin/mutara-bluetooth adapters|' /usr/share/applications/blueman-adapters.desktop || true
fi

# Ensure Mutara Remote runtime libraries exist before snapshot & -dev cleanup
MISSING_REMOTE_RUNTIME=()
for rt_pkg in libopenh264-6 libturbojpeg libzstd1 libsecret-1-0 libsecret-tools libx11-6 libxext6 libxdamage1 libxfixes3 libxrandr2 libxtst6; do
  if ! dpkg-query -W -f='${Status}' "${rt_pkg}" 2>/dev/null | grep -q "install ok installed"; then
    MISSING_REMOTE_RUNTIME+=("${rt_pkg}")
  fi
done
if (( ${#MISSING_REMOTE_RUNTIME[@]} > 0 )); then
  apt-get update
  apt-get install "${APT_OPTS[@]}" --no-install-recommends "${MISSING_REMOTE_RUNTIME[@]}"
fi

# Pin runtime shared libraries manually so purging -dev headers later never removes them
apt-mark manual \
  libgtk-3-0 libgtk-4-1 liblightdm-gobject-1-0 \
  libwebkit2gtk-4.1-0 libjavascriptcoregtk-4.1-0 libsoup-3.0-0 librsvg2-2 librsvg2-common \
  libopenh264-6 libturbojpeg libzstd1 libsecret-1-0 libsecret-tools \
  libx11-6 libxext6 libxdamage1 libxfixes3 libxrandr2 libxtst6 \
  bluez blueman rfkill \
  build-essential pkg-config >/dev/null

# Track newly installed -dev packages so we purge ONLY build-time headers afterward
dpkg-query -W -f='${Package}\n' | sort > /tmp/.pkgs-before-dev

apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  libgtk-3-dev libgtk-4-dev liblightdm-gobject-1-dev \
  libwebkit2gtk-4.1-dev libjavascriptcoregtk-4.1-dev libsoup-3.0-dev \
  librsvg2-dev libssl-dev \
  libopenh264-dev libturbojpeg0-dev libzstd-dev libsecret-1-dev \
  libx11-dev libxext-dev libxdamage-dev libxfixes-dev libxrandr-dev libxtst-dev

rustc --version
cargo --version

# 1. Compile mutara-greeter (C11 + GTK3 + liblightdm-gobject-1-0)
mkdir -p /tmp/greeter-out
nice -n 10 make -j 1 -C /mnt/src-greeter BUILD_DIR=/tmp/greeter-out release
strip /tmp/greeter-out/mutara-greeter
install -D -m 0755 /tmp/greeter-out/mutara-greeter /usr/sbin/mutara-greeter
install -D -m 0644 /mnt/src-greeter/mutara-greeter.desktop /usr/share/xgreeters/mutara-greeter.desktop
rm -rf /tmp/greeter-out

# 2. Compile mutara-files v0.2.0 (Rust + GTK 4.6)
nice -n 10 cargo build -j 1 --offline --release --manifest-path /mnt/src-files/Cargo.toml --bin mutara-files || \
  nice -n 10 cargo build -j 1 --release --manifest-path /mnt/src-files/Cargo.toml --bin mutara-files
strip /mnt/cargo-target/release/mutara-files || true
install -D -m 0755 /mnt/cargo-target/release/mutara-files /usr/bin/mutara-files
install -D -m 0644 /mnt/src-files/packaging/org.mutara.FileManager.desktop /usr/share/applications/org.mutara.FileManager.desktop

# 3. Compile mutara-control-center v0.3.0 + mutara-tuner + mutara-tuner-helper + mutara-sysadmin-helper (Rust + GTK 4.6)
nice -n 10 cargo build -j 1 --offline --release --manifest-path /mnt/src-control-center/Cargo.toml --bin mutara-control-center || \
  nice -n 10 cargo build -j 1 --release --manifest-path /mnt/src-control-center/Cargo.toml --bin mutara-control-center
nice -n 10 cargo build -j 1 --offline --release --manifest-path /mnt/src-control-center/crates/mutara-tuner/Cargo.toml --bin mutara-tuner --bin mutara-tuner-helper --bin mutara-sysadmin-helper || \
  nice -n 10 cargo build -j 1 --release --manifest-path /mnt/src-control-center/crates/mutara-tuner/Cargo.toml --bin mutara-tuner --bin mutara-tuner-helper --bin mutara-sysadmin-helper

strip /mnt/cargo-target/release/mutara-control-center \
      /mnt/cargo-target/release/mutara-tuner \
      /mnt/cargo-target/release/mutara-tuner-helper \
      /mnt/cargo-target/release/mutara-sysadmin-helper || true

install -D -m 0755 /mnt/cargo-target/release/mutara-control-center /usr/bin/mutara-control-center
install -D -m 0755 /mnt/cargo-target/release/mutara-tuner /usr/bin/mutara-tuner
install -D -m 0755 /mnt/cargo-target/release/mutara-tuner-helper /usr/libexec/mutara-tuner-helper
install -D -m 0755 /mnt/cargo-target/release/mutara-sysadmin-helper /usr/libexec/mutara-sysadmin-helper
install -D -m 0644 /mnt/src-control-center/resources/desktop/org.mutara.ControlCenter.desktop \
  /usr/share/applications/org.mutara.ControlCenter.desktop
sed -i \
  -e 's|^Exec=.*|Exec=/usr/bin/mutara-control-center|' \
  -e 's|^TryExec=.*|TryExec=/usr/bin/mutara-control-center|' \
  /usr/share/applications/org.mutara.ControlCenter.desktop
install -D -m 0644 /mnt/src-control-center/packaging/polkit/org.mutara.SystemTuner.policy \
  /usr/share/polkit-1/actions/org.mutara.SystemTuner.policy
install -D -m 0644 /mnt/src-control-center/packaging/polkit/org.mutara.SysAdmin.policy \
  /usr/share/polkit-1/actions/org.mutara.SysAdmin.policy
cp -a --no-preserve=ownership /mnt/src-control-center/resources/icons/hicolor/. /usr/share/icons/hicolor/

# 4. Compile unmodified RustGravity v0.1.3 (Rust + Tauri v2 + custom-protocol)
nice -n 10 cargo build -j 1 --offline --release --features custom-protocol --manifest-path /mnt/src-rustgravity/src-tauri/Cargo.toml || \
  nice -n 10 cargo build -j 1 --release --features custom-protocol --manifest-path /mnt/src-rustgravity/src-tauri/Cargo.toml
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

# 5. Compile Mutara Remote v0.3.0 (Host service + CLI + Pure-Rust GTK 4.6 client)
nice -n 10 cargo build -j 1 --offline --release --locked --manifest-path /mnt/src-remote/Cargo.toml -p mutara-remote-host --bins || \
  nice -n 10 cargo build -j 1 --release --locked --manifest-path /mnt/src-remote/Cargo.toml -p mutara-remote-host --bins
nice -n 10 cargo build -j 1 --offline --release --locked --manifest-path /mnt/src-remote/Cargo.toml -p mutara-remote-client --bins --features gtk-ui || \
  nice -n 10 cargo build -j 1 --release --locked --manifest-path /mnt/src-remote/Cargo.toml -p mutara-remote-client --bins --features gtk-ui

strip --strip-unneeded \
  /mnt/cargo-target/release/mutara-remote-host \
  /mnt/cargo-target/release/mutara-remote \
  /mnt/cargo-target/release/mutara-remote-gtk || true

install -D -m 0755 /mnt/cargo-target/release/mutara-remote-host /usr/bin/mutara-remote-host
install -D -m 0755 /mnt/cargo-target/release/mutara-remote /usr/bin/mutara-remote
install -D -m 0755 /mnt/cargo-target/release/mutara-remote-gtk /usr/bin/mutara-remote-gtk
install -D -m 0644 /mnt/src-remote/packaging/systemd/mutara-remote-host.service /usr/lib/systemd/user/mutara-remote-host.service
install -D -m 0644 /mnt/src-remote/apps/desktop-client/resources/org.mutara.Remote.desktop /usr/share/applications/org.mutara.Remote.desktop
sed -i \
  -e 's|^Exec=.*|Exec=/usr/bin/mutara-remote-gtk|' \
  -e 's|^TryExec=.*|TryExec=/usr/bin/mutara-remote-gtk|' \
  /usr/share/applications/org.mutara.Remote.desktop
cp -a --no-preserve=ownership /mnt/src-remote/apps/desktop-client/resources/icons/hicolor/. /usr/share/icons/hicolor/

# Purge temporary -dev header packages added in this step
dpkg-query -W -f='${Package}\n' | sort > /tmp/.pkgs-after-dev
mapfile -t DEV_ADDED < <(comm -13 /tmp/.pkgs-before-dev /tmp/.pkgs-after-dev)
rm -f /tmp/.pkgs-before-dev /tmp/.pkgs-after-dev
if (( ${#DEV_ADDED[@]} > 0 )); then
  apt-get purge "${APT_OPTS[@]}" "${DEV_ADDED[@]}"
  apt-get autoremove --purge "${APT_OPTS[@]}"
fi
gtk-update-icon-cache -f -t /usr/share/icons/hicolor 2>/dev/null || true
update-desktop-database /usr/share/applications 2>/dev/null || true
: > /etc/machine-id
rm -f /var/lib/dbus/machine-id
CHROOT_BUILD_EOF
fi

log_info "2/3 Applying hybrid Google Antigravity CLI (agy) rule (WITH_AGY=${WITH_AGY})..."
if (( WITH_AGY == 1 )); then
  [[ -x "${HOST_AGY_BIN}" ]] || { log_err "--with-agy requested, but ${HOST_AGY_BIN} not found!"; exit 1; }
  install -D -o root -g root -m 0755 "${HOST_AGY_BIN}" "${SQUASHFS_ROOT}/usr/bin/agy"
  log_info "    Bundled /usr/bin/agy for personal ISO."
else
  rm -f "${SQUASHFS_ROOT}/usr/bin/agy"
  log_info "    Clean redistributable mode: /usr/bin/agy omitted (available via mutara-profile install agy)."
fi

log_info "3/3 Cleaning chroot bind mounts..."
cleanup_task7
trap - EXIT INT TERM
assert_no_active_mounts "${SQUASHFS_ROOT}"
log_info "Native Jammy v0.3.0 compilation complete."
