#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds mutara-desktop_0.5.0_amd64.deb (and optional --all-apps ecosystem .debs)
# on /mnt/hdd/home/mukti/.cache/mutara-build/debs-v050 with path-prefix remapping,
# zero /home/ developer path leaks, Jammy glibc <= 2.35 verification, and zero
# proprietary tinydroid binary bundling.
set -euo pipefail
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"

VERSION="0.5.0"
BUILD_ALL_APPS=0
OUT_DIR="${MUTARA_BUILD_ROOT}/debs-v050"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --out-dir)
      OUT_DIR="${2:?directory required after --out-dir}"
      shift 2
      ;;
    --version)
      VERSION="${2:?version required after --version}"
      shift 2
      ;;
    --all-apps)
      BUILD_ALL_APPS=1
      shift
      ;;
    *)
      log_err "Unknown option: $1"
      exit 2
      ;;
  esac
done

assert_on_hdd "${OUT_DIR}"
mkdir -p "${OUT_DIR}" "${MUTARA_BUILD_ROOT}/tmp"

WORK_ROOT="$(mktemp -d -p "${MUTARA_BUILD_ROOT}/tmp" mutara-desktop-deb.XXXXXX)"
trap 'rm -rf "${WORK_ROOT}"' EXIT

STAGE="${WORK_ROOT}/mutara-desktop_${VERSION}_amd64"
DESIGN_STAGE="${WORK_ROOT}/design-out"
mkdir -p "${STAGE}/DEBIAN" "${DESIGN_STAGE}"

COMMON_PREFIX_MAPS="-ffile-prefix-map=${REPO_ROOT}=/build/mutara-os -ffile-prefix-map=${WORK_ROOT}=/build/work -ffile-prefix-map=${MUTARA_BUILD_ROOT}=/build/cache -ffile-prefix-map=${HOME}=/user"

log_info "[1/5] Compiling native C/C++ desktop components (mutara-osd, mutara-tinydroid-view, libmutara-dolphin-places-tip.so)..."
make -j 1 -C "${REPO_ROOT}/apps/mutara-osd" \
  BUILD_DIR="${WORK_ROOT}/osd-build" \
  EXTRA_CFLAGS="${COMMON_PREFIX_MAPS}" \
  release
make -j 1 -C "${REPO_ROOT}/apps/mutara-tinydroid-view" \
  BUILD_DIR="${WORK_ROOT}/tdview-build" \
  CFLAGS="-std=c11 -O2 -Wall -Wextra -Werror ${COMMON_PREFIX_MAPS}" \
  release
make -j 1 -C "${REPO_ROOT}/apps/mutara-dolphin-tip" \
  BUILD_DIR="${WORK_ROOT}/dtip-build" \
  CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -Werror -fPIC ${COMMON_PREFIX_MAPS}" \
  release

strip --strip-unneeded \
  "${WORK_ROOT}/osd-build/mutara-osd" \
  "${WORK_ROOT}/tdview-build/mutara-tinydroid-view" \
  "${WORK_ROOT}/dtip-build/libmutara-dolphin-places-tip.so"

install -D -m 0755 "${WORK_ROOT}/osd-build/mutara-osd" "${STAGE}/usr/bin/mutara-osd"
install -D -m 0755 "${WORK_ROOT}/tdview-build/mutara-tinydroid-view" "${STAGE}/usr/bin/mutara-tinydroid-view"
install -D -m 0755 "${WORK_ROOT}/dtip-build/libmutara-dolphin-places-tip.so" "${STAGE}/usr/lib/mutara/libmutara-dolphin-places-tip.so"

log_info "[2/5] Compiling centralized Mutara v${VERSION} Design System tokens, themes, QSS, and SVG icons..."
python3 "${REPO_ROOT}/design-system/build-tokens.py" --out-dir "${DESIGN_STAGE}"

mkdir -p \
  "${STAGE}/usr/share/mutara/design-system" \
  "${STAGE}/usr/share/mutara/branding" \
  "${STAGE}/usr/share/icons/Mutara-Icons" \
  "${STAGE}/usr/share/themes/Mutara-Dark" \
  "${STAGE}/usr/share/themes/Mutara-Glass" \
  "${STAGE}/usr/share/plank/themes" \
  "${STAGE}/usr/share/qt5ct" \
  "${STAGE}/etc/xdg/mutara" \
  "${STAGE}/etc/skel"

cp -a "${DESIGN_STAGE}/usr/share/mutara/design-system/." "${STAGE}/usr/share/mutara/design-system/"
if [[ -d "${DESIGN_STAGE}/usr/share/mutara/branding" ]]; then
  cp -a "${DESIGN_STAGE}/usr/share/mutara/branding/." "${STAGE}/usr/share/mutara/branding/"
fi
cp -a "${DESIGN_STAGE}/usr/share/icons/Mutara-Icons/." "${STAGE}/usr/share/icons/Mutara-Icons/"
cp -a "${DESIGN_STAGE}/usr/share/themes/Mutara-Dark/." "${STAGE}/usr/share/themes/Mutara-Dark/"
cp -a "${DESIGN_STAGE}/usr/share/themes/Mutara-Glass/." "${STAGE}/usr/share/themes/Mutara-Glass/"
cp -a "${DESIGN_STAGE}/usr/share/plank/themes/." "${STAGE}/usr/share/plank/themes/"
cp -a "${DESIGN_STAGE}/usr/share/qt5ct/." "${STAGE}/usr/share/qt5ct/"
cp -a "${DESIGN_STAGE}/etc/xdg/mutara/." "${STAGE}/etc/xdg/mutara/"
cp -a "${DESIGN_STAGE}/etc/skel/." "${STAGE}/etc/skel/"

OVERLAY="${REPO_ROOT}/rootfs-overlay"
for bin_name in dolphin mutara-profile mutara-tinydroid mutara-android mutara-bluetooth mutara-wine mutara-efi-postinstall; do
  install -D -m 0755 "${OVERLAY}/usr/local/bin/${bin_name}" "${STAGE}/usr/local/bin/${bin_name}"
done

install -D -m 0644 "${OVERLAY}/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf" "${STAGE}/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf"
install -D -m 0755 "${OVERLAY}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off" "${STAGE}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off"
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-osd.desktop" "${STAGE}/etc/xdg/autostart/mutara-osd.desktop"
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-ui-sync.desktop" "${STAGE}/etc/xdg/autostart/mutara-ui-sync.desktop"
install -D -m 0644 "${OVERLAY}/etc/xdg/kdeglobals" "${STAGE}/etc/xdg/kdeglobals"
install -D -m 0644 "${OVERLAY}/etc/udev/rules.d/70-mutara-touchpad-gesture.rules" "${STAGE}/etc/udev/rules.d/70-mutara-touchpad-gesture.rules"
install -D -m 0644 "${OVERLAY}/etc/apt/sources.list.d/mutara.list" "${STAGE}/etc/apt/sources.list.d/mutara.list"
install -D -m 0644 "${OVERLAY}/usr/share/keyrings/mutara-archive-keyring.gpg" "${STAGE}/usr/share/keyrings/mutara-archive-keyring.gpg"
install -D -m 0644 "${OVERLAY}/usr/share/xdg-desktop-portal/xfce-portals.conf" "${STAGE}/usr/share/xdg-desktop-portal/xfce-portals.conf"
install -D -m 0644 "${OVERLAY}/usr/share/xfce4/helpers/kitty.desktop" "${STAGE}/usr/share/xfce4/helpers/kitty.desktop"

for app_desk in mutara-launchpad.desktop mutara-apk-launcher.desktop mutara-apk-installer.desktop; do
  install -D -m 0644 "${OVERLAY}/usr/share/applications/${app_desk}" "${STAGE}/usr/share/applications/${app_desk}"
done

for skel_rel in \
  .zshrc \
  .config/dolphinrc \
  .config/kdeglobals \
  .config/mimeapps.list \
  .config/qt5ct/qt5ct.conf \
  .config/xfce4/helpers.rc \
  .config/xfce4/panel/whiskermenu-1.rc \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-power-manager.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml \
  .local/share/xfce4/helpers/kitty.desktop; do
  install -D -m 0644 "${OVERLAY}/etc/skel/${skel_rel}" "${STAGE}/etc/skel/${skel_rel}"
done

install -D -m 0644 "${REPO_ROOT}/LICENSE" "${STAGE}/usr/share/doc/mutara-desktop/copyright"

# Strict license guard: verify proprietary tinydroid binary is NEVER bundled inside mutara-desktop
if [[ -e "${STAGE}/usr/bin/tinydroid" || -e "${STAGE}/usr/local/bin/tinydroid" || -d "${STAGE}/opt/tinydroid" || -d "${STAGE}/opt/mutara-tinydroid" ]]; then
  log_err "License violation: proprietary tinydroid runtime must NEVER be bundled inside mutara-desktop .deb!"
  exit 1
fi

log_info "[3/5] Auditing ELF binaries for Jammy GLIBC <= 2.35 and zero /home/ developer path leaks..."
verify_clean_jammy_elf() {
  local elf_path="$1"
  if strings -a "${elf_path}" | grep -Eq '(/home/|/mnt/hdd/home/)'; then
    log_err "Path leak detected inside ${elf_path}!"
    strings -a "${elf_path}" | grep -E '(/home/|/mnt/hdd/home/)' | head -n 5 >&2
    exit 1
  fi
  local max_glibc
  max_glibc="$(objdump -T "${elf_path}" | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sort -uV | tail -n 1 || true)"
  if [[ -n "${max_glibc}" ]]; then
    python3 - "${elf_path}" "${max_glibc#GLIBC_}" <<'PY'
import sys
b, v = sys.argv[1], tuple(int(x) for x in sys.argv[2].split("."))
if v > (2, 35):
    raise SystemExit(f"ELF {b} requires GLIBC_{sys.argv[2]} > Ubuntu Jammy GLIBC_2.35")
PY
  fi
}

verify_clean_jammy_elf "${STAGE}/usr/bin/mutara-osd"
verify_clean_jammy_elf "${STAGE}/usr/bin/mutara-tinydroid-view"
verify_clean_jammy_elf "${STAGE}/usr/lib/mutara/libmutara-dolphin-places-tip.so"

INSTALLED_KB="$(du -sk "${STAGE}" | awk '{print $1}')"
cat > "${STAGE}/DEBIAN/control" <<EOF
Package: mutara-desktop
Version: ${VERSION}
Section: x11
Priority: optional
Architecture: amd64
Installed-Size: ${INSTALLED_KB}
Depends: libc6 (>= 2.34), libgtk-3-0, libx11-6, libxi6, libxcomposite1, libxrender1, python3, xdg-desktop-portal, xdg-desktop-portal-gtk, libnotify-bin, kitty, picom, kde-style-breeze, iw
Recommends: ffmpegthumbs, zsh-autosuggestions, zsh-syntax-highlighting
Replaces: mutara-control-center (<< 0.5.0)
Conflicts: xdg-desktop-portal-gnome
Maintainer: Mukti <mutara-os@users.noreply.github.com>
Homepage: https://github.com/muktiaji13/mutara-os
Description: MutaraOS Slate and Frosted Glass desktop environment, OSD, and TinyDroid X11 bridge
 Provides the centralized MutaraOS v${VERSION} Slate and Frosted Glass themes,
 mutara-osd multitasking and Wi-Fi flyout daemon, native TinyDroid X11 viewer
 (mutara-tinydroid-view and mutara-tinydroid wrapper), KDE Dolphin disk capacity
 tooltip hook (libmutara-dolphin-places-tip.so), and XFCE xdg-desktop-portal-gtk configuration.
EOF

cat > "${STAGE}/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if [ "${1:-}" = "configure" ]; then
  if [ -f /usr/share/xdg-desktop-portal/portals/gtk.portal ]; then
    sed -i 's|^UseIn=.*|UseIn=gnome;xfce;|' /usr/share/xdg-desktop-portal/portals/gtk.portal || true
  fi
  if [ -f /usr/lib/os-release ] && grep -q '^ID=mutara' /usr/lib/os-release; then
    sed -i \
      -e 's|^VERSION=.*|VERSION="0.5.0 LTS (Slate)"|' \
      -e 's|^VERSION_ID=.*|VERSION_ID="0.5.0"|' \
      -e 's|^PRETTY_NAME=.*|PRETTY_NAME="MutaraOS 0.5.0"|' \
      /usr/lib/os-release || true
  fi
  if [ -f /etc/lsb-release ] && grep -q '^DISTRIB_ID=MutaraOS' /etc/lsb-release; then
    sed -i \
      -e 's|^DISTRIB_RELEASE=.*|DISTRIB_RELEASE=0.5.0|' \
      -e 's|^DISTRIB_DESCRIPTION=.*|DISTRIB_DESCRIPTION="MutaraOS 0.5.0 LTS"|' \
      /etc/lsb-release || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true
  fi
  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database /usr/share/applications 2>/dev/null || true
  fi
  if command -v udevadm >/dev/null 2>&1; then
    udevadm control --reload-rules 2>/dev/null || true
  fi
  for auto_file in /home/*/.config/autostart/mutara-osd.desktop /root/.config/autostart/mutara-osd.desktop; do
    if [ -f "${auto_file}" ] && [ ! -L "${auto_file}" ] && grep -Fq '/.local/bin/mutara-osd' "${auto_file}" 2>/dev/null; then
      rm -f "${auto_file}" || true
    fi
  done
  for wdir in /sys/class/net/*/wireless; do
    if [ -d "${wdir}" ]; then
      iface="$(basename "$(dirname "${wdir}")")"
      iw dev "${iface}" set power_save off >/dev/null 2>&1 || true
    fi
  done
fi
exit 0
EOF

chmod 0755 "${STAGE}/DEBIAN" "${STAGE}/DEBIAN/postinst"
chmod 0644 "${STAGE}/DEBIAN/control"
find "${STAGE}" -type d -exec chmod 0755 {} +

DESKTOP_DEB="${OUT_DIR}/mutara-desktop_${VERSION}_amd64.deb"
rm -f "${DESKTOP_DEB}"
log_info "[4/5] Packing ${DESKTOP_DEB}..."
dpkg-deb --build --root-owner-group "${STAGE}" "${DESKTOP_DEB}"
chmod 0644 "${DESKTOP_DEB}"

if (( BUILD_ALL_APPS == 1 )); then
  log_info "[5/5] Building v${VERSION} ecosystem .deb packages (thermal-safe nice -n 10)..."
  CARGO_HOME_DIR="${CARGO_HOME:-${HOME}/.cargo}"
  RUSTUP_HOME_DIR="${RUSTUP_HOME:-${HOME}/.rustup}"
  export CARGO_BUILD_JOBS="${CARGO_BUILD_JOBS:-2}"

  build_rust_remap_flags() {
    local app_root="$1"
    local t_dir="$2"
    local pkg="$3"
    printf '%s' "--remap-path-prefix=${app_root}=/build/${pkg} --remap-path-prefix=${REPO_ROOT}=/build/mutara-os --remap-path-prefix=${t_dir}=/build/target --remap-path-prefix=${CARGO_HOME_DIR}=/cargo --remap-path-prefix=${RUSTUP_HOME_DIR}=/rustup --remap-path-prefix=/mnt/hdd/home/mukti=/user --remap-path-prefix=${HOME}=/user"
  }

  # 5a. mutara-control-center
  CC_ROOT="${REPO_ROOT}/apps/mutara-control-center"
  CC_TARGET="${MUTARA_BUILD_ROOT}/cargo-target"
  CFLAGS="${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${CC_ROOT}" "${CC_TARGET}" "mutara-control-center")" \
  CARGO_TARGET_DIR="${CC_TARGET}" \
    nice -n 10 cargo build --release --manifest-path "${CC_ROOT}/Cargo.toml" --bin mutara-control-center
  CFLAGS="${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${CC_ROOT}" "${CC_TARGET}" "mutara-control-center")" \
  CARGO_TARGET_DIR="${CC_TARGET}" \
    nice -n 10 cargo build --release --manifest-path "${CC_ROOT}/crates/mutara-tuner/Cargo.toml" --bins
  strip --strip-unneeded \
    "${CC_TARGET}/release/mutara-control-center" \
    "${CC_TARGET}/release/mutara-tuner" \
    "${CC_TARGET}/release/mutara-tuner-helper" \
    "${CC_TARGET}/release/mutara-sysadmin-helper"
  for b in mutara-control-center mutara-tuner mutara-tuner-helper mutara-sysadmin-helper; do
    verify_clean_jammy_elf "${CC_TARGET}/release/${b}"
  done
  MUTARA_SKIP_OTA_DESKTOP_BUNDLE=1 CARGO_TARGET_DIR="${CC_TARGET}" bash "${CC_ROOT}/scripts/build-deb.sh" \
    --out-dir "${OUT_DIR}" \
    --binary "${CC_TARGET}/release/mutara-control-center" \
    --version "${VERSION}"

  # 5b. mutara-app-center
  AC_ROOT="${REPO_ROOT}/apps/mutara-app-center"
  AC_TARGET="${MUTARA_BUILD_ROOT}/appcenter-target"
  CFLAGS="${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${AC_ROOT}" "${AC_TARGET}" "mutara-app-center")" \
  CARGO_TARGET_DIR="${AC_TARGET}" \
    nice -n 10 cargo build --release --no-default-features --manifest-path "${AC_ROOT}/Cargo.toml" --bins
  strip --strip-unneeded \
    "${AC_TARGET}/release/mutara-app-center" \
    "${AC_TARGET}/release/mutara-appcenter-helper"
  verify_clean_jammy_elf "${AC_TARGET}/release/mutara-app-center"
  verify_clean_jammy_elf "${AC_TARGET}/release/mutara-appcenter-helper"
  CARGO_TARGET_DIR="${AC_TARGET}" bash "${AC_ROOT}/scripts/build-deb.sh" \
    --out-dir "${OUT_DIR}" \
    --binary "${AC_TARGET}/release/mutara-app-center" \
    --helper-binary "${AC_TARGET}/release/mutara-appcenter-helper" \
    --version "${VERSION}"

  # 5c. mutara-remote
  MR_ROOT="${REPO_ROOT}/apps/mutara-remote"
  MR_TARGET="${MUTARA_BUILD_ROOT}/remote-target"
  (cd "${MR_ROOT}" && CARGO_TARGET_DIR="${MR_TARGET}" cargo check --offline >/dev/null 2>&1 || true)
  CFLAGS="-ffile-prefix-map=/mnt/hdd/home/mukti=/user ${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${MR_ROOT}" "${MR_TARGET}" "mutara-remote")" \
  CARGO_TARGET_DIR="${MR_TARGET}" \
    nice -n 10 bash "${MR_ROOT}/scripts/build-deb.sh"
  for b in mutara-remote-host mutara-remote mutara-remote-gtk; do
    verify_clean_jammy_elf "${MR_TARGET}/release/${b}"
  done
  cp -f "${MR_TARGET}/release-assets/v${VERSION}/mutara-remote_${VERSION}_amd64.deb" \
    "${OUT_DIR}/mutara-remote_${VERSION}_amd64.deb"

  # 5d. mutara-files
  MF_ROOT="${REPO_ROOT}/apps/mutara-files"
  MF_TARGET="${MUTARA_BUILD_ROOT}/files-target"
  CFLAGS="-ffile-prefix-map=/mnt/hdd/home/mukti=/user ${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${MF_ROOT}" "${MF_TARGET}" "mutara-files")" \
  CARGO_TARGET_DIR="${MF_TARGET}" \
    nice -n 10 cargo build --release --manifest-path "${MF_ROOT}/Cargo.toml" -p mutara-files --bin mutara-files
  strip --strip-unneeded "${MF_TARGET}/release/mutara-files"
  verify_clean_jammy_elf "${MF_TARGET}/release/mutara-files"
  MF_STAGE="${WORK_ROOT}/mutara-files_${VERSION}_amd64"
  mkdir -p "${MF_STAGE}/DEBIAN"
  sed \
    -e "s/^Architecture:.*/Architecture: amd64/" \
    -e "s/^Version:.*/Version: ${VERSION}/" \
    "${MF_ROOT}/packaging/debian/control" > "${MF_STAGE}/DEBIAN/control"
  chmod 0644 "${MF_STAGE}/DEBIAN/control"
  install -D -m 0755 "${MF_TARGET}/release/mutara-files" "${MF_STAGE}/usr/bin/mutara-files"
  install -D -m 0644 "${MF_ROOT}/packaging/org.mutara.FileManager.desktop" \
    "${MF_STAGE}/usr/share/applications/org.mutara.FileManager.desktop"
  sed -i 's|^Exec=.*|Exec=/usr/bin/mutara-files %U|' \
    "${MF_STAGE}/usr/share/applications/org.mutara.FileManager.desktop"
  if [[ -d "${MF_ROOT}/packaging/icons/hicolor" ]]; then
    mkdir -p "${MF_STAGE}/usr/share/icons/hicolor"
    cp -a "${MF_ROOT}/packaging/icons/hicolor/." "${MF_STAGE}/usr/share/icons/hicolor/"
  elif [[ -f "${MF_ROOT}/packaging/icons/org.mutara.FileManager.svg" ]]; then
    install -D -m 0644 "${MF_ROOT}/packaging/icons/org.mutara.FileManager.svg" \
      "${MF_STAGE}/usr/share/icons/hicolor/scalable/apps/org.mutara.FileManager.svg"
  fi
  install -D -m 0644 "${MF_ROOT}/LICENSE" "${MF_STAGE}/usr/share/doc/mutara-files/copyright"
  find "${MF_STAGE}" -type d -exec chmod 0755 {} +
  dpkg-deb --build --root-owner-group "${MF_STAGE}" "${OUT_DIR}/mutara-files_${VERSION}_amd64.deb"

  # 5e. mutara-pterodactyl
  MP_ROOT="${REPO_ROOT}/apps/mutara-pterodactyl"
  MP_TARGET="${MUTARA_BUILD_ROOT}/ptero-target"
  CFLAGS="${COMMON_PREFIX_MAPS}" \
  RUSTFLAGS="$(build_rust_remap_flags "${MP_ROOT}" "${MP_TARGET}" "mutara-pterodactyl")" \
  CARGO_TARGET_DIR="${MP_TARGET}" \
    nice -n 10 cargo build --release --manifest-path "${MP_ROOT}/Cargo.toml" --bin mutara-pterodactyl
  strip --strip-unneeded "${MP_TARGET}/release/mutara-pterodactyl"
  verify_clean_jammy_elf "${MP_TARGET}/release/mutara-pterodactyl"
  MP_STAGE="${WORK_ROOT}/mutara-pterodactyl_${VERSION}_amd64"
  mkdir -p "${MP_STAGE}/DEBIAN"
  install -D -m 0755 "${MP_TARGET}/release/mutara-pterodactyl" "${MP_STAGE}/usr/bin/mutara-pterodactyl"
  install -D -m 0755 "${MP_ROOT}/system/mutara-ptero-helper" "${MP_STAGE}/usr/libexec/mutara-ptero-helper"
  install -D -m 0644 "${MP_ROOT}/system/org.mutara.Pterodactyl.policy" \
    "${MP_STAGE}/usr/share/polkit-1/actions/org.mutara.Pterodactyl.policy"
  install -D -m 0644 "${MP_ROOT}/assets/org.mutara.Pterodactyl.desktop" \
    "${MP_STAGE}/usr/share/applications/org.mutara.Pterodactyl.desktop"
  install -D -m 0644 "${MP_ROOT}/assets/icons/org.mutara.Pterodactyl.svg" \
    "${MP_STAGE}/usr/share/icons/hicolor/scalable/apps/org.mutara.Pterodactyl.svg"
  mkdir -p "${MP_STAGE}/usr/share/mutara-pterodactyl/system" "${MP_STAGE}/usr/share/mutara-pterodactyl/scripts"
  cp -a "${MP_ROOT}/system/." "${MP_STAGE}/usr/share/mutara-pterodactyl/system/"
  cp -a "${MP_ROOT}/scripts/." "${MP_STAGE}/usr/share/mutara-pterodactyl/scripts/"
  MP_KB="$(du -sk "${MP_STAGE}/usr" | awk '{print $1}')"
  cat > "${MP_STAGE}/DEBIAN/control" <<MP_EOF
Package: mutara-pterodactyl
Version: ${VERSION}
Section: admin
Priority: optional
Architecture: amd64
Installed-Size: ${MP_KB}
Depends: libc6 (>= 2.34), libgtk-4-1 (>= 4.6), policykit-1, curl, systemd
Maintainer: Mukti <mutara-os@users.noreply.github.com>
Homepage: https://github.com/muktiaji13/mutara-os
Description: Mutara Pterodactyl native GTK4 Panel and Wings controller
 On-demand local Pterodactyl Web Panel and Wings/Docker lifecycle controller
 with zero boot RAM overhead and PolicyKit privilege separation.
MP_EOF
  chmod 0755 "${MP_STAGE}/DEBIAN"
  chmod 0644 "${MP_STAGE}/DEBIAN/control"
  find "${MP_STAGE}" -type d -exec chmod 0755 {} +
  dpkg-deb --build --root-owner-group "${MP_STAGE}" "${OUT_DIR}/mutara-pterodactyl_${VERSION}_amd64.deb"
else
  log_info "[5/5] Skipping --all-apps ecosystem .debs (mutara-desktop_${VERSION}_amd64.deb ready)."
fi

(
  cd "${OUT_DIR}"
  sha256sum ./*.deb > SHA256SUMS
  chmod 0644 SHA256SUMS
)

ls -lh "${OUT_DIR}"
log_info "Completed v${VERSION} Debian package build in ${OUT_DIR}"
