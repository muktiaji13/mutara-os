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
install -D -m 0755 "${OSD_BIN}" /usr/bin/mutara-osd
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-osd.desktop" /etc/xdg/autostart/mutara-osd.desktop

for rel in \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-power-manager.xml; do
  install -D -m 0644 "${OVERLAY}/etc/skel/${rel}" "/etc/skel/${rel}"
done

echo "mutara-osd installed system-wide at /usr/bin/mutara-osd."
