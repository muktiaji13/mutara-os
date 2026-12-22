#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs the signed Mutara APT Repository, KDE Dolphin (Slate Dark via qt5ct),
# and Mutara App Center onto a running MutaraOS host.
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run this script with sudo: sudo bash $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OVERLAY="${REPO_ROOT}/rootfs-overlay"
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

echo "[1/5] Configuring signed Mutara Official APT Repository..."
install -D -m 0644 "${OVERLAY}/usr/share/keyrings/mutara-archive-keyring.gpg" \
  /usr/share/keyrings/mutara-archive-keyring.gpg
install -D -m 0644 "${OVERLAY}/etc/apt/sources.list.d/mutara.list" \
  /etc/apt/sources.list.d/mutara.list

echo "[2/5] Refreshing APT & installing Dolphin + Mutara App Center..."
apt-get update
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  dolphin kio-extras ark breeze-icon-theme qt5ct libqt5svg5 \
  mutara-app-center
apt-get purge -y baloo-kf5 2>/dev/null || true

echo "[3/5] Applying system-wide Mutara Slate Dark Qt & icon theme defaults..."
if [[ -f /usr/share/icons/Mutara-Icons/index.theme ]]; then
  sed -i 's|^Inherits=.*|Inherits=breeze-dark,Papirus-Dark,Adwaita,hicolor|' \
    /usr/share/icons/Mutara-Icons/index.theme
  gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true
fi

install -D -m 0644 "${OVERLAY}/etc/xdg/kdeglobals" /etc/xdg/kdeglobals
install -D -m 0644 "${OVERLAY}/usr/share/qt5ct/colors/Mutara-Slate-Dark.conf" \
  /usr/share/qt5ct/colors/Mutara-Slate-Dark.conf

if ! grep -q "QT_QPA_PLATFORMTHEME=qt5ct" /etc/profile.d/mutara-perf.sh 2>/dev/null; then
  printf 'export QT_QPA_PLATFORMTHEME=qt5ct\n' >> /etc/profile.d/mutara-perf.sh
  chmod 0644 /etc/profile.d/mutara-perf.sh
fi

TARGET_USER="${SUDO_USER:-}"
if [[ -n "${TARGET_USER}" && "${TARGET_USER}" != "root" ]]; then
  USER_HOME="$(getent passwd "${TARGET_USER}" | cut -d: -f6)"
  USER_UID="$(id -u "${TARGET_USER}")"
  USER_GID="$(id -g "${TARGET_USER}")"
  if [[ -n "${USER_HOME}" && -d "${USER_HOME}" ]]; then
    echo "[4/5] Applying Dolphin Slate Dark, MIME & XFCE settings for ${TARGET_USER}..."
    install -d -o "${USER_UID}" -g "${USER_GID}" -m 0755 \
      "${USER_HOME}/.config/qt5ct" \
      "${USER_HOME}/.config/xfce4/panel" \
      "${USER_HOME}/.local/share/xfce4/helpers"

    for rel in \
      .config/kdeglobals \
      .config/qt5ct/qt5ct.conf \
      .config/dolphinrc \
      .config/baloofilerc \
      .config/mimeapps.list \
      .config/xfce4/helpers.rc \
      .config/xfce4/panel/whiskermenu-1.rc \
      .local/share/xfce4/helpers/custom-FileManager.desktop; do
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "${OVERLAY}/etc/skel/${rel}" "${USER_HOME}/${rel}"
    done

    su - "${TARGET_USER}" -c 'xdg-mime default org.kde.dolphin.desktop inode/directory' 2>/dev/null || true

    # Update live XFCE shortcuts when user D-Bus session is reachable
    BUS_SOCK="/run/user/${USER_UID}/bus"
    if [[ -S "${BUS_SOCK}" ]] && command -v xfconf-query >/dev/null 2>&1; then
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>e' -n -t string -s dolphin" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>a' -n -t string -s mutara-app-center" 2>/dev/null || true
    fi
  fi
fi

echo "[5/5] Live verification summary:"
apt-cache policy mutara-app-center mutara-remote mutara-files mutara-pterodactyl rust-gravity
echo "Setup complete: Dolphin + Mutara App Center + Mutara APT Repository are active."
