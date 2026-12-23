#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs mutara-osd system-wide (/usr/bin/mutara-osd + /etc/xdg/autostart)
# and applies default skel XFCE keyboard/panel/power-manager configs on a running host.
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run this script with sudo: sudo bash $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OVERLAY="${REPO_ROOT}/rootfs-overlay"
OSD_BIN="/mnt/hdd/home/mukti/.cache/mutara-build/tmp/mutara-osd-build/mutara-osd"

if [[ ! -x "${OSD_BIN}" ]]; then
  make -C "${REPO_ROOT}/apps/mutara-osd" release
fi

strip --strip-unneeded "${OSD_BIN}" 2>/dev/null || true
rm -f /usr/bin/mutara-osd
install -D -m 0755 "${OSD_BIN}" /usr/bin/mutara-osd
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-osd.desktop" /etc/xdg/autostart/mutara-osd.desktop
install -D -m 0755 "${OVERLAY}/usr/local/bin/mutara-profile" /usr/local/bin/mutara-profile
install -D -m 0644 "${OVERLAY}/etc/udev/rules.d/70-mutara-touchpad-gesture.rules" \
  /etc/udev/rules.d/70-mutara-touchpad-gesture.rules

DESIGN_TMP="/mnt/hdd/home/mukti/.cache/mutara-build/tmp/design-live-sync"
rm -rf "${DESIGN_TMP}"
python3 "${REPO_ROOT}/design-system/build-tokens.py" --out-dir "${DESIGN_TMP}" >/dev/null
for css_file in tokens.css mutara-gtk4.css mutara-glass-gtk3.css mutara-glass-gtk4.css; do
  install -D -m 0644 "${DESIGN_TMP}/usr/share/mutara/design-system/${css_file}" \
    "/usr/share/mutara/design-system/${css_file}"
done
cp -a "${DESIGN_TMP}/usr/share/icons/Mutara-Icons/." /usr/share/icons/Mutara-Icons/
cp -a "${DESIGN_TMP}/usr/share/themes/Mutara-Dark/." /usr/share/themes/Mutara-Dark/
cp -a "${DESIGN_TMP}/usr/share/qt5ct/." /usr/share/qt5ct/
gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-3.0/gtk.css" /etc/skel/.config/gtk-3.0/gtk.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-3.0/mutara-glass-active.css" /etc/skel/.config/gtk-3.0/mutara-glass-active.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-4.0/gtk.css" /etc/skel/.config/gtk-4.0/gtk.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-4.0/mutara-glass-active.css" /etc/skel/.config/gtk-4.0/mutara-glass-active.css
rm -rf "${DESIGN_TMP}"

CARGO_REL="/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target/release"
if [[ -x "${CARGO_REL}/mutara-control-center" ]]; then
  strip --strip-unneeded "${CARGO_REL}/mutara-control-center" 2>/dev/null || true
  rm -f /usr/bin/mutara-control-center
  install -D -m 0755 "${CARGO_REL}/mutara-control-center" /usr/bin/mutara-control-center
fi
if [[ -x "${CARGO_REL}/mutara-app-center" ]]; then
  strip --strip-unneeded "${CARGO_REL}/mutara-app-center" 2>/dev/null || true
  rm -f /usr/bin/mutara-app-center
  install -D -m 0755 "${CARGO_REL}/mutara-app-center" /usr/bin/mutara-app-center
fi

for rel in \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-power-manager.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml; do
  install -D -m 0644 "${OVERLAY}/etc/skel/${rel}" "/etc/skel/${rel}"
done

if command -v udevadm >/dev/null 2>&1; then
  udevadm control --reload-rules || true
  udevadm trigger --subsystem-match=input --action=change || true
fi

echo "mutara-osd, touchpad udev ACL, and glass overlays installed system-wide."
