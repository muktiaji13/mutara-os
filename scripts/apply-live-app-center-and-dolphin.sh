#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs the signed Mutara APT Repository, KDE Dolphin file manager (dark palette
# while keeping native MutaraOS Papirus-Dark UI icons), and Mutara App Center onto
# a running MutaraOS host.
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run this script with sudo: sudo bash $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OVERLAY="${REPO_ROOT}/rootfs-overlay"
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

echo "[1/6] Configuring signed Mutara Official APT Repository..."
install -D -m 0644 "${OVERLAY}/usr/share/keyrings/mutara-archive-keyring.gpg" \
  /usr/share/keyrings/mutara-archive-keyring.gpg
install -D -m 0644 "${OVERLAY}/etc/apt/sources.list.d/mutara.list" \
  /etc/apt/sources.list.d/mutara.list

echo "[2/6] Refreshing APT, installing Dolphin + Mutara App Center, and removing KDE icon bloat..."
apt-get update
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  dolphin kio-extras file-roller ristretto qt5ct libqt5svg5 kde-style-breeze konsole-kpart \
  mutara-app-center
apt-get purge -y breeze-icon-theme ark 2>/dev/null || true
apt-get autoremove -y 2>/dev/null || true

[[ -x /usr/bin/dolphin && -f /usr/share/applications/org.kde.dolphin.desktop ]] || {
  echo "ERROR: Dolphin failed to stay installed at /usr/bin/dolphin!" >&2
  exit 1
}

echo "[3/6] Compiling & installing Mutara v0.4.0 icons, GTK3/4 themes, Dolphin QSS, and disabling Baloo..."
DESIGN_TMP="/mnt/hdd/home/mukti/.cache/mutara-build/tmp/design-dolphin-sync"
rm -rf "${DESIGN_TMP}"
python3 "${REPO_ROOT}/design-system/build-tokens.py" --out-dir "${DESIGN_TMP}" >/dev/null
cp -a "${DESIGN_TMP}/usr/share/icons/Mutara-Icons/." /usr/share/icons/Mutara-Icons/
cp -a "${DESIGN_TMP}/usr/share/themes/Mutara-Dark/." /usr/share/themes/Mutara-Dark/
cp -a "${DESIGN_TMP}/usr/share/qt5ct/." /usr/share/qt5ct/
rm -rf "${DESIGN_TMP}"
gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true

install -D -m 0644 "${OVERLAY}/etc/xdg/kdeglobals" /etc/xdg/kdeglobals
install -D -m 0644 "${OVERLAY}/etc/xdg/baloofilerc" /etc/xdg/baloofilerc
install -D -m 0755 "${OVERLAY}/usr/local/bin/dolphin" /usr/local/bin/dolphin
install -D -m 0755 "${OVERLAY}/usr/local/bin/mutara-profile" /usr/local/bin/mutara-profile
install -D -m 0644 "${OVERLAY}/etc/X11/Xsession.d/90mutara-qt" /etc/X11/Xsession.d/90mutara-qt

for auto_mask in /etc/xdg/autostart/baloo_file.desktop /etc/xdg/autostart/nm-applet.desktop /etc/xdg/autostart/geoclue-demo-agent.desktop; do
  if [[ -f "${auto_mask}" ]] && ! grep -q '^Hidden=true' "${auto_mask}"; then
    printf '\nHidden=true\n' >> "${auto_mask}"
  fi
done
if [[ -f /usr/share/applications/qt5ct.desktop ]] && ! grep -q '^NoDisplay=true' /usr/share/applications/qt5ct.desktop; then
  printf '\nNoDisplay=true\n' >> /usr/share/applications/qt5ct.desktop
fi

if ! grep -q "QT_QPA_PLATFORMTHEME=qt5ct" /etc/profile.d/mutara-perf.sh 2>/dev/null; then
  printf 'export QT_QPA_PLATFORMTHEME=qt5ct\n' >> /etc/profile.d/mutara-perf.sh
  chmod 0644 /etc/profile.d/mutara-perf.sh
fi

echo "[4/6] Removing pre-installed Mutara Files binary so Dolphin is the sole default file manager..."
rm -f /usr/bin/mutara-files /usr/share/applications/org.mutara.FileManager.desktop
update-desktop-database /usr/share/applications 2>/dev/null || true

TARGET_USER="${SUDO_USER:-}"
if [[ -n "${TARGET_USER}" && "${TARGET_USER}" != "root" ]]; then
  USER_HOME="$(getent passwd "${TARGET_USER}" | cut -d: -f6)"
  USER_UID="$(id -u "${TARGET_USER}")"
  USER_GID="$(id -g "${TARGET_USER}")"
  if [[ -n "${USER_HOME}" && -d "${USER_HOME}" ]]; then
    echo "[5/6] Applying Dolphin Slate Dark, MIME, and live XFCE icon reload for ${TARGET_USER}..."
    install -d -o "${USER_UID}" -g "${USER_GID}" -m 0755 \
      "${USER_HOME}/.config/qt5ct" \
      "${USER_HOME}/.config/autostart" \
      "${USER_HOME}/.config/xfce4/panel" \
      "${USER_HOME}/.local/share/xfce4/helpers"

    for rel in \
      .config/kdeglobals \
      .config/qt5ct/qt5ct.conf \
      .config/dolphinrc \
      .config/baloofilerc \
      .config/autostart/baloo_file.desktop \
      .config/autostart/nm-applet.desktop \
      .config/autostart/geoclue-demo-agent.desktop \
      .config/mimeapps.list \
      .config/xfce4/helpers.rc \
      .local/share/xfce4/helpers/custom-FileManager.desktop; do
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "${OVERLAY}/etc/skel/${rel}" "${USER_HOME}/${rel}"
    done

    if [[ -f /usr/lib/x86_64-linux-gnu/qt5/plugins/styles/breeze.so ]]; then
      sed -i 's|^style=.*|style=Breeze|' "${USER_HOME}/.config/qt5ct/qt5ct.conf"
    fi

    install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
      /usr/share/applications/org.kde.dolphin.desktop \
      "${USER_HOME}/.local/share/applications/org.kde.dolphin.desktop"
    sed -i 's|^Exec=.*|Exec=env QT_QPA_PLATFORMTHEME=qt5ct /usr/bin/dolphin %u|' \
      "${USER_HOME}/.local/share/applications/org.kde.dolphin.desktop"
    su - "${TARGET_USER}" -c 'update-desktop-database ~/.local/share/applications' 2>/dev/null || true

    WHISKER_RC="${USER_HOME}/.config/xfce4/panel/whiskermenu-1.rc"
    if [[ -f "${WHISKER_RC}" ]]; then
      if grep -q '^favorites=' "${WHISKER_RC}"; then
        sed -i 's|^favorites=.*|favorites=org.kde.dolphin.desktop,org.mutara.AppCenter.desktop,org.mutara.ControlCenter.desktop,xfce4-terminal.desktop,firefox.desktop|' "${WHISKER_RC}"
      else
        printf '\nfavorites=org.kde.dolphin.desktop,org.mutara.AppCenter.desktop,org.mutara.ControlCenter.desktop,xfce4-terminal.desktop,firefox.desktop\n' >> "${WHISKER_RC}"
      fi
      chown "${USER_UID}:${USER_GID}" "${WHISKER_RC}"
    else
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "${OVERLAY}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc" "${WHISKER_RC}"
    fi

    su - "${TARGET_USER}" -c 'balooctl disable >/dev/null 2>&1 || true'
    pkill -u "${USER_UID}" -x baloo_file 2>/dev/null || true
    su - "${TARGET_USER}" -c 'xdg-mime default org.kde.dolphin.desktop inode/directory' 2>/dev/null || true

    BUS_SOCK="/run/user/${USER_UID}/bus"
    if [[ -S "${BUS_SOCK}" ]]; then
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} dbus-update-activation-environment --systemd QT_QPA_PLATFORMTHEME=qt5ct" 2>/dev/null || true
    fi
    if [[ -S "${BUS_SOCK}" ]] && command -v xfconf-query >/dev/null 2>&1; then
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>e' -n -t string -s 'env QT_QPA_PLATFORMTHEME=qt5ct /usr/bin/dolphin'" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>a' -n -t string -s mutara-app-center" 2>/dev/null || true
      # Toggle icon theme once so live XFCE panel, Whisker Menu & GTK apps reload Papirus-Dark immediately
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xsettings -p '/Net/IconThemeName' -s Papirus-Dark" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xsettings -p '/Net/IconThemeName' -s Mutara-Icons" 2>/dev/null || true
    fi
  fi
fi

echo "[6/6] Live verification summary:"
which dolphin mutara-app-center
cat /usr/share/icons/Mutara-Icons/index.theme | grep '^Inherits='
apt-cache policy dolphin mutara-app-center mutara-remote mutara-files mutara-pterodactyl rust-gravity
echo "Setup complete: MutaraOS Papirus-Dark UI restored, Dolphin is default file manager, and Mutara App Center is active."
