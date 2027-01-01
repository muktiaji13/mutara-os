#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# One-shot idempotent live upgrade to MutaraOS v0.5.0 for a running MutaraOS laptop:
# - Purges xdg-desktop-portal-gnome & thunar (fixes 1s vanishing file picker)
# - Installs kde-style-breeze, xdg-desktop-portal-gtk, libnotify-bin, zsh plugins, ffmpegthumbs
# - Installs v0.5.0 mutara-desktop, mutara-control-center, mutara-app-center (+ installed optional apps)
# - Stages local TinyDroid runtime from /home/mukti/Projects/TinyDroid if present
# - Cleans duplicate ~/.local/bin shadows and live-reloads xdg-desktop-portal, mutara-osd, and UI themes on :0
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run this script with sudo: sudo bash $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"

DEBS_DIR="${MUTARA_BUILD_ROOT}/debs-v050"
export DEBIAN_FRONTEND=noninteractive
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

echo "=== [1/5] Purging conflicting portals/bloat and installing v0.5.0 runtime dependencies ==="
PURGE_LIVE=()
for bad in xdg-desktop-portal-gnome thunar thunar-data; do
  if dpkg-query -W -f='${Status}' "${bad}" 2>/dev/null | grep -q "install ok installed"; then
    PURGE_LIVE+=("${bad}")
  fi
done
if (( ${#PURGE_LIVE[@]} > 0 )); then
  apt-get purge "${APT_OPTS[@]}" "${PURGE_LIVE[@]}"
fi

apt-get update || true
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  kde-style-breeze xdg-desktop-portal xdg-desktop-portal-gtk libnotify-bin \
  zsh-autosuggestions zsh-syntax-highlighting ffmpegthumbs kitty picom x11-utils mesa-utils

echo "=== [2/5] Installing MutaraOS v0.5.0 .deb packages ==="
DESKTOP_DEB_PATH="$(ls -1 "${DEBS_DIR}"/mutara-desktop_0.5.0*_amd64.deb 2>/dev/null | sort -V | tail -n 1 || true)"
if [[ -z "${DESKTOP_DEB_PATH}" ]]; then
  su - "${SUDO_USER:-mukti}" -c "bash '${SCRIPT_DIR}/build-mutara-desktop-deb.sh' --version 0.5.0-2"
  DESKTOP_DEB_PATH="${DEBS_DIR}/mutara-desktop_0.5.0-2_amd64.deb"
fi

INSTALL_DEBS=(
  "${DESKTOP_DEB_PATH}"
  "${DEBS_DIR}/mutara-control-center_0.5.0_amd64.deb"
  "${DEBS_DIR}/mutara-app-center_0.5.0_amd64.deb"
)
for opt_pkg in mutara-remote mutara-files mutara-pterodactyl; do
  if dpkg-query -W -f='${Status}' "${opt_pkg}" 2>/dev/null | grep -q "install ok installed"; then
    if [[ -f "${DEBS_DIR}/${opt_pkg}_0.5.0_amd64.deb" ]]; then
      INSTALL_DEBS+=("${DEBS_DIR}/${opt_pkg}_0.5.0_amd64.deb")
    fi
  fi
done

dpkg -i "${INSTALL_DEBS[@]}" || apt-get install -f "${APT_OPTS[@]}"

if [[ -f /usr/share/xdg-desktop-portal/portals/gtk.portal ]]; then
  sed -i 's|^UseIn=.*|UseIn=gnome;xfce;|' /usr/share/xdg-desktop-portal/portals/gtk.portal
fi
install -D -m 0644 "${REPO_ROOT}/rootfs-overlay/usr/share/xdg-desktop-portal/xfce-portals.conf" \
  /usr/share/xdg-desktop-portal/xfce-portals.conf
install -D -m 0644 "${REPO_ROOT}/rootfs-overlay/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf" \
  /etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf
install -D -m 0755 "${REPO_ROOT}/rootfs-overlay/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off" \
  /etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off
for wdir in /sys/class/net/*/wireless; do
  if [[ -d "${wdir}" ]]; then
    iw dev "$(basename "$(dirname "${wdir}")")" set power_save off >/dev/null 2>&1 || true
  fi
done

echo "=== [3/5] Provisioning TinyDroid runtime (if local archive exists) ==="
TARGET_USER="${SUDO_USER:-mukti}"
USER_HOME="$(getent passwd "${TARGET_USER}" | cut -d: -f6)"
LOCAL_TD_TAR="${USER_HOME}/Projects/TinyDroid/tinydroid-v0.11.5-linux-x86_64.tar.xz"
if [[ -f "${LOCAL_TD_TAR}" && ! -x /opt/tinydroid/tinydroid ]]; then
  install -d -m 0755 /opt/tinydroid
  tar -xJf "${LOCAL_TD_TAR}" --strip-components=1 -C /opt/tinydroid
  chmod 0755 /opt/tinydroid/tinydroid
  ln -sfn /opt/tinydroid/tinydroid /usr/local/bin/tinydroid
  echo "    Installed local TinyDroid v0.11.5 runtime -> /opt/tinydroid/tinydroid"
fi

if [[ -f /etc/pterodactyl/config.yml || -f /etc/systemd/system/pteroq.service ]]; then
  install -D -m 0644 "${REPO_ROOT}/apps/mutara-pterodactyl/system/pteroq.service" /etc/systemd/system/pteroq.service
  install -D -m 0644 "${REPO_ROOT}/apps/mutara-pterodactyl/system/wings.service" /etc/systemd/system/wings.service
  install -D -m 0755 "${REPO_ROOT}/apps/mutara-pterodactyl/system/mutara-ptero-helper" /usr/libexec/mutara-ptero-helper
  systemctl daemon-reload || true
fi

echo "=== [4/5] Syncing active user desktop configs and removing stale ~/.local/bin shadows ==="
if [[ -n "${TARGET_USER}" && "${TARGET_USER}" != "root" && -d "${USER_HOME}" ]]; then
  USER_UID="$(id -u "${TARGET_USER}")"
  USER_GID="$(id -g "${TARGET_USER}")"

  rm -f \
    "${USER_HOME}/.local/bin/dolphin" \
    "${USER_HOME}/.local/bin/mutara-osd" \
    "${USER_HOME}/.local/bin/mutara-profile" \
    "${USER_HOME}/.local/bin/mutara-control-center" \
    "${USER_HOME}/.local/bin/mutara-app-center" \
    "${USER_HOME}/.local/bin/mutara-tuner" \
    "${USER_HOME}/.local/share/applications/org.kde.dolphin.desktop"
  if [[ -f "${USER_HOME}/.config/autostart/mutara-osd.desktop" && ! -L "${USER_HOME}/.config/autostart/mutara-osd.desktop" ]] && \
     grep -Fq '/.local/bin/mutara-osd' "${USER_HOME}/.config/autostart/mutara-osd.desktop" 2>/dev/null; then
    rm -f "${USER_HOME}/.config/autostart/mutara-osd.desktop"
  fi
  rm -rf \
    "${USER_HOME}/.local/share/mutara/design-system" \
    "${USER_HOME}/.local/share/mutara/branding" \
    "${USER_HOME}/.local/share/icons/Mutara-Icons" \
    "${USER_HOME}/.config/qt5ct/colors" \
    "${USER_HOME}/.config/qt5ct/qss" \
    "${USER_HOME}/.cache/icon-cache.kcache" \
    "${USER_HOME}/.cache/ksycoca5"*

  for cfg_rel in \
    .config/dolphinrc \
    .config/kdeglobals \
    .config/mimeapps.list \
    .config/qt5ct/qt5ct.conf \
    .config/kitty/kitty.conf \
    .config/fastfetch/config.jsonc \
    .config/gtk-3.0/gtk.css \
    .config/gtk-4.0/gtk.css \
    .config/xfce4/helpers.rc \
    .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml \
    .local/share/xfce4/helpers/kitty.desktop; do
    if [[ -f "/etc/skel/${cfg_rel}" ]]; then
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "/etc/skel/${cfg_rel}" "${USER_HOME}/${cfg_rel}"
    fi
  done

  if [[ -f "${USER_HOME}/.zshrc" ]] && ! cmp -s "/etc/skel/.zshrc" "${USER_HOME}/.zshrc"; then
    cp -a "${USER_HOME}/.zshrc" "${USER_HOME}/.zshrc.bak-pre-v050"
  fi
  install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 /etc/skel/.zshrc "${USER_HOME}/.zshrc"

  echo "=== [5/5] Reloading xdg-desktop-portal, mutara-osd, kitty, and live UI session on :0 ==="
  pkill -USR1 -u "${USER_UID}" -x kitty 2>/dev/null || true
  BUS_SOCK="/run/user/${USER_UID}/bus"
  if [[ -S "${BUS_SOCK}" ]]; then
    su - "${TARGET_USER}" -c "XDG_RUNTIME_DIR=/run/user/${USER_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} systemctl --user stop xdg-desktop-portal-gnome.service 2>/dev/null || true"
    pkill -u "${USER_UID}" -f xdg-desktop-portal-gnome 2>/dev/null || true
    su - "${TARGET_USER}" -c "XDG_RUNTIME_DIR=/run/user/${USER_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} systemctl --user daemon-reload 2>/dev/null || true"
    su - "${TARGET_USER}" -c "XDG_RUNTIME_DIR=/run/user/${USER_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} systemctl --user restart xdg-desktop-portal-gtk.service xdg-desktop-portal.service 2>/dev/null || true"
    su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>e' -s 'env QT_QPA_PLATFORMTHEME=qt5ct dolphin' 2>/dev/null || true"
    su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>d' -s 'mutara-osd --toggle-desktop' 2>/dev/null || true"
    su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/XF86MonBrightnessUp' -s 'mutara-osd --brightness-up' 2>/dev/null || true"
    su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/XF86MonBrightnessDown' -s 'mutara-osd --brightness-down' 2>/dev/null || true"
    pkill -u "${USER_UID}" -x mutara-osd 2>/dev/null || true
    su - "${TARGET_USER}" -c "DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/${USER_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} /usr/local/bin/mutara-profile sync-ui" || true
    if ! pgrep -u "${USER_UID}" -x mutara-osd >/dev/null 2>&1; then
      su - "${TARGET_USER}" -c "DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/${USER_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} setsid nohup /usr/bin/mutara-osd --daemon >/dev/null 2>&1 < /dev/null &" || true
    fi
  fi
fi

if command -v udevadm >/dev/null 2>&1; then
  udevadm control --reload-rules || true
  udevadm trigger --subsystem-match=input --action=change || true
fi

echo "MutaraOS v0.5.0 live upgrade complete."
