#!/usr/bin/env bash
# Compiles mutara-greeter, mutara-control-center (+ mutara-tuner, mutara-tuner-helper, mutara-sysadmin-helper),
# and mutara-app-center (+ mutara-appcenter-helper) natively inside the Jammy (glibc 2.35) chroot.
# Optional apps (mutara-files, mutara-remote, mutara-pterodactyl, rust-gravity) are delivered on demand via Mutara App Center / APT repo.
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
HOST_RUSTUP_TOOLCHAIN="/home/mukti/.rustup/toolchains/stable-x86_64-unknown-linux-gnu"
HOST_AGY_BIN="/home/mukti/.gemini/bin/agy"

assert_on_hdd "${SQUASHFS_ROOT}"
mkdir -p "${JAMMY_CARGO_TARGET}"

[[ -d "${MUTARA_REPO_ROOT}/apps/mutara-app-center" ]] || { log_err "Missing mutara-app-center source at ${MUTARA_REPO_ROOT}/apps/mutara-app-center"; exit 1; }
[[ -d "${MUTARA_REPO_ROOT}/apps/mutara-osd" ]] || { log_err "Missing mutara-osd source at ${MUTARA_REPO_ROOT}/apps/mutara-osd"; exit 1; }
[[ -d "${MUTARA_REPO_ROOT}/apps/mutara-tinydroid-view" ]] || { log_err "Missing mutara-tinydroid-view source"; exit 1; }
[[ -d "${MUTARA_REPO_ROOT}/apps/mutara-dolphin-tip" ]] || { log_err "Missing mutara-dolphin-tip source"; exit 1; }
[[ -d "${HOST_RUSTUP_TOOLCHAIN}/bin" ]] || { log_err "Missing host rustup toolchain at ${HOST_RUSTUP_TOOLCHAIN}"; exit 1; }

cleanup_task7() {
  cleanup_chroot_mounts "${SQUASHFS_ROOT}"
  rmdir \
    "${SQUASHFS_ROOT}/mnt/rust-toolchain" \
    "${SQUASHFS_ROOT}/mnt/cargo-home" \
    "${SQUASHFS_ROOT}/mnt/cargo-target" \
    "${SQUASHFS_ROOT}/mnt/src-greeter" \
    "${SQUASHFS_ROOT}/mnt/src-osd" \
    "${SQUASHFS_ROOT}/mnt/src-tinydroid-view" \
    "${SQUASHFS_ROOT}/mnt/src-dolphin-tip" \
    "${SQUASHFS_ROOT}/mnt/src-app-center" \
    "${SQUASHFS_ROOT}/mnt/src-control-center" 2>/dev/null || true
}
trap cleanup_task7 EXIT INT TERM

if (( SKIP_COMPILE == 0 )); then
enter_chroot_mounts "${SQUASHFS_ROOT}"

mkdir -p \
  "${SQUASHFS_ROOT}/mnt/rust-toolchain" \
  "${SQUASHFS_ROOT}/mnt/cargo-home" \
  "${SQUASHFS_ROOT}/mnt/cargo-target" \
  "${SQUASHFS_ROOT}/mnt/src-greeter" \
  "${SQUASHFS_ROOT}/mnt/src-osd" \
  "${SQUASHFS_ROOT}/mnt/src-tinydroid-view" \
  "${SQUASHFS_ROOT}/mnt/src-dolphin-tip" \
  "${SQUASHFS_ROOT}/mnt/src-app-center" \
  "${SQUASHFS_ROOT}/mnt/src-control-center"

mount --bind -o ro "${HOST_RUSTUP_TOOLCHAIN}" "${SQUASHFS_ROOT}/mnt/rust-toolchain"
mount --bind "${CARGO_HOME}" "${SQUASHFS_ROOT}/mnt/cargo-home"
mount --bind "${JAMMY_CARGO_TARGET}" "${SQUASHFS_ROOT}/mnt/cargo-target"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-greeter" "${SQUASHFS_ROOT}/mnt/src-greeter"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-osd" "${SQUASHFS_ROOT}/mnt/src-osd"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-tinydroid-view" "${SQUASHFS_ROOT}/mnt/src-tinydroid-view"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-dolphin-tip" "${SQUASHFS_ROOT}/mnt/src-dolphin-tip"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-app-center" "${SQUASHFS_ROOT}/mnt/src-app-center"
mount --bind -o ro "${MUTARA_REPO_ROOT}/apps/mutara-control-center" "${SQUASHFS_ROOT}/mnt/src-control-center"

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

# Ensure v0.5.0 runtime helpers exist in cached squashfs-root
MISSING_RT_PKGS=()
for rt_pkg in bluez blueman rfkill pulseaudio-utils brightnessctl libnotify-bin xdg-desktop-portal xdg-desktop-portal-gtk ristretto dolphin kio-extras file-roller qt5ct libqt5svg5 kde-style-breeze konsole-kpart ffmpegthumbs kitty picom x11-utils mesa-utils zsh-autosuggestions zsh-syntax-highlighting; do
  if ! dpkg-query -W -f='${Status}' "${rt_pkg}" 2>/dev/null | grep -q "install ok installed"; then
    MISSING_RT_PKGS+=("${rt_pkg}")
  fi
done
if (( ${#MISSING_RT_PKGS[@]} > 0 )); then
  apt-get update
  apt-get install "${APT_OPTS[@]}" --no-install-recommends "${MISSING_RT_PKGS[@]}"
  apt-get purge -y breeze-icon-theme ark 2>/dev/null || true
fi
for auto_mask in /etc/xdg/autostart/baloo_file.desktop /etc/xdg/autostart/nm-applet.desktop /etc/xdg/autostart/geoclue-demo-agent.desktop /etc/xdg/autostart/picom.desktop /etc/xdg/autostart/plank.desktop; do
  if [[ -f "${auto_mask}" ]] && ! grep -q '^Hidden=true' "${auto_mask}"; then
    printf '\nHidden=true\n' >> "${auto_mask}"
  fi
done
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

# Pin runtime shared libraries and desktop essentials manually so bloat/dev purge never removes them
apt-mark manual \
  casper user-setup calamares firefox lightdm \
  xfce4-session xfwm4 xfce4-panel xfce4-settings xfdesktop4 xfconf xfce4-whiskermenu-plugin xfce4-notifyd \
  libgtk-3-0 libgtk-4-1 liblightdm-gobject-1-0 \
  librsvg2-2 librsvg2-common libx11-6 libxi6 libxcomposite1 libxrender1 libinput10 \
  bluez blueman rfkill pulseaudio-utils brightnessctl libnotify-bin xdg-desktop-portal xdg-desktop-portal-gtk ristretto kitty picom x11-utils mesa-utils \
  dolphin kio-extras file-roller qt5ct libqt5svg5 kde-style-breeze konsole-kpart ffmpegthumbs zsh-autosuggestions zsh-syntax-highlighting \
  build-essential pkg-config >/dev/null

# Trim cached squashfs-root bloat (purging xdg-desktop-portal-gnome, thunar, plank, and WebKit/LLVM bloat)
CACHED_BLOAT_PATTERNS=(
  xfce4-terminal plank bamfdaemon 'libplank*'
  'xdg-desktop-portal-gnome*' 'thunar*'
  libwebkit2gtk-4.0-37 libwebkit2gtk-4.1-0
  libjavascriptcoregtk-4.0-18 libjavascriptcoregtk-4.1-0
  yelp libyelp0 gnome-user-docs ubuntu-docs zenity zenity-common
  libllvm13
  ibus ibus-data 'ibus-*' libpinyin13 libpinyin-data mozc-server
  'mythes-*' 'hyphen-*' 'language-pack-gnome-*'
  'ubuntu-wallpapers*' fonts-arphic-uming fonts-arphic-ukai
  libicu-dev libharfbuzz-dev libpango1.0-dev libxklavier-dev libxml2-dev
)
CACHED_TO_PURGE=()
for pat in "${CACHED_BLOAT_PATTERNS[@]}"; do
  while IFS= read -r found; do
    [[ -n "${found}" ]] && CACHED_TO_PURGE+=("${found}")
  done < <(dpkg-query -W -f='${Package}\t${Status}\n' "${pat}" 2>/dev/null | awk -F'\t' '$2 == "install ok installed" {print $1}' || true)
done
if (( ${#CACHED_TO_PURGE[@]} > 0 )); then
  apt-get purge "${APT_OPTS[@]}" "${CACHED_TO_PURGE[@]}"
  apt-get autoremove --purge "${APT_OPTS[@]}"
fi
apt-get clean

# Track newly installed -dev packages so we purge ONLY build-time headers afterward
dpkg-query -W -f='${Package}\n' | sort > /tmp/.pkgs-before-dev

apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  libgtk-3-dev libgtk-4-dev liblightdm-gobject-1-dev \
  librsvg2-dev libssl-dev libx11-dev libxi-dev libxcomposite-dev libxrender-dev

rustc --version
cargo --version

# 1. Compile mutara-greeter (C11 + GTK3 + liblightdm-gobject-1-0)
mkdir -p /tmp/greeter-out
nice -n 10 make -j 1 -C /mnt/src-greeter BUILD_DIR=/tmp/greeter-out release
strip /tmp/greeter-out/mutara-greeter
install -D -m 0755 /tmp/greeter-out/mutara-greeter /usr/sbin/mutara-greeter
install -D -m 0644 /mnt/src-greeter/mutara-greeter.desktop /usr/share/xgreeters/mutara-greeter.desktop
rm -rf /tmp/greeter-out

# 1b. Compile mutara-osd (C11 + GTK3 + Cairo + X11 frosted-glass bottom-center OSD & brightness slider)
mkdir -p /tmp/osd-out
nice -n 10 make -j 1 -C /mnt/src-osd BUILD_DIR=/tmp/osd-out release
strip /tmp/osd-out/mutara-osd
install -D -m 0755 /tmp/osd-out/mutara-osd /usr/bin/mutara-osd
install -D -m 0644 /mnt/src-osd/mutara-osd.desktop /etc/xdg/autostart/mutara-osd.desktop
rm -rf /tmp/osd-out

# 1c. Compile mutara-tinydroid-view (native C11 + GTK3 + Cairo X11 window client for TinyDroid)
mkdir -p /tmp/tdview-out
nice -n 10 make -j 1 -C /mnt/src-tinydroid-view BUILD_DIR=/tmp/tdview-out release
strip /tmp/tdview-out/mutara-tinydroid-view
install -D -m 0755 /tmp/tdview-out/mutara-tinydroid-view /usr/bin/mutara-tinydroid-view
rm -rf /tmp/tdview-out

# 1d. Compile libmutara-dolphin-places-tip.so (KDE Dolphin mount free/total disk capacity tooltip hook)
mkdir -p /tmp/dtip-out
nice -n 10 make -j 1 -C /mnt/src-dolphin-tip BUILD_DIR=/tmp/dtip-out release
strip --strip-unneeded /tmp/dtip-out/libmutara-dolphin-places-tip.so
install -D -m 0755 /tmp/dtip-out/libmutara-dolphin-places-tip.so /usr/lib/mutara/libmutara-dolphin-places-tip.so
rm -rf /tmp/dtip-out

# 2. Compile mutara-app-center v0.3.0 + mutara-appcenter-helper (Pure Rust + GTK 4.6)
nice -n 10 cargo build -j 1 --offline --release --no-default-features --locked --manifest-path /mnt/src-app-center/Cargo.toml --bins || \
  nice -n 10 cargo build -j 1 --release --no-default-features --locked --manifest-path /mnt/src-app-center/Cargo.toml --bins
strip --strip-unneeded \
  /mnt/cargo-target/release/mutara-app-center \
  /mnt/cargo-target/release/mutara-appcenter-helper || true
install -D -m 0755 /mnt/cargo-target/release/mutara-app-center /usr/bin/mutara-app-center
install -D -m 0755 /mnt/cargo-target/release/mutara-appcenter-helper /usr/libexec/mutara-appcenter-helper
install -D -m 0644 /mnt/src-app-center/catalog/apps.json /usr/share/mutara-app-center/catalog/apps.json
install -D -m 0644 /mnt/src-app-center/packaging/polkit/org.mutara.AppCenter.policy \
  /usr/share/polkit-1/actions/org.mutara.AppCenter.policy
install -D -m 0644 /mnt/src-app-center/data/org.mutara.AppCenter.desktop \
  /usr/share/applications/org.mutara.AppCenter.desktop
cp -a --no-preserve=ownership /mnt/src-app-center/data/icons/hicolor/. /usr/share/icons/hicolor/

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

# Remove any leftover optional apps that should be delivered via Mutara App Center / APT repo
rm -f /usr/bin/mutara-files \
      /usr/bin/rustgravity \
      /usr/bin/mutara-remote-host \
      /usr/bin/mutara-remote \
      /usr/bin/mutara-remote-gtk \
      /usr/share/applications/org.mutara.FileManager.desktop \
      /usr/share/applications/rustgravity.desktop \
      /usr/share/applications/org.mutara.Remote.desktop \
      /usr/lib/systemd/user/mutara-remote-host.service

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
log_info "Native Jammy v0.5.0 compilation complete."
