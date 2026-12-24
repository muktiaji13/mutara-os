#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs mutara-osd, kitty + picom full-glass runtime, Mutara-Glass XFWM4, Plank themes,
# mutara-sysadmin-helper, Mutara Control Center, and default skel XFCE configs on a running host.
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run this script with sudo: sudo bash $0" >&2
  exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OVERLAY="${REPO_ROOT}/rootfs-overlay"
OSD_BIN="/mnt/hdd/home/mukti/.cache/mutara-build/tmp/mutara-osd-build/mutara-osd"

if ! command -v kitty >/dev/null 2>&1 || ! command -v picom >/dev/null 2>&1 || ! command -v glxinfo >/dev/null 2>&1 || ! command -v xprop >/dev/null 2>&1; then
  export DEBIAN_FRONTEND=noninteractive
  apt-get update
  apt-get install -y --no-install-recommends kitty picom x11-utils mesa-utils
fi

for auto_mask in /etc/xdg/autostart/picom.desktop /etc/xdg/autostart/plank.desktop; do
  if [[ -f "${auto_mask}" ]] && ! grep -q '^Hidden=true' "${auto_mask}"; then
    printf '\nHidden=true\n' >> "${auto_mask}"
  fi
done

if [[ ! -x "${OSD_BIN}" ]]; then
  make -C "${REPO_ROOT}/apps/mutara-osd" release
fi

strip --strip-unneeded "${OSD_BIN}" 2>/dev/null || true
rm -f /usr/bin/mutara-osd
install -D -m 0755 "${OSD_BIN}" /usr/bin/mutara-osd
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-osd.desktop" /etc/xdg/autostart/mutara-osd.desktop
install -D -m 0644 "${OVERLAY}/etc/xdg/autostart/mutara-ui-sync.desktop" /etc/xdg/autostart/mutara-ui-sync.desktop
install -D -m 0755 "${OVERLAY}/usr/local/bin/mutara-profile" /usr/local/bin/mutara-profile
install -D -m 0644 "${OVERLAY}/usr/share/applications/mutara-launchpad.desktop" \
  /usr/share/applications/mutara-launchpad.desktop
install -D -m 0644 "${OVERLAY}/usr/share/xfce4/helpers/kitty.desktop" \
  /usr/share/xfce4/helpers/kitty.desktop
install -D -m 0644 "${OVERLAY}/etc/xdg/kdeglobals" /etc/xdg/kdeglobals
install -D -m 0644 "${OVERLAY}/etc/udev/rules.d/70-mutara-touchpad-gesture.rules" \
  /etc/udev/rules.d/70-mutara-touchpad-gesture.rules

DESIGN_TMP="/mnt/hdd/home/mukti/.cache/mutara-build/tmp/design-live-sync"
rm -rf "${DESIGN_TMP}"
python3 "${REPO_ROOT}/design-system/build-tokens.py" --out-dir "${DESIGN_TMP}" >/dev/null
for css_file in tokens.css mutara-gtk4.css mutara-glass-gtk3.css mutara-glass-gtk4.css mutara-notify-dark.css mutara-notify-glass.css; do
  install -D -m 0644 "${DESIGN_TMP}/usr/share/mutara/design-system/${css_file}" \
    "/usr/share/mutara/design-system/${css_file}"
done
mkdir -p \
  /usr/share/icons/Mutara-Icons \
  /usr/share/themes/Mutara-Dark \
  /usr/share/themes/Mutara-Glass \
  /usr/share/plank/themes \
  /usr/share/qt5ct \
  /etc/xdg/mutara
cp -a "${DESIGN_TMP}/usr/share/icons/Mutara-Icons/." /usr/share/icons/Mutara-Icons/
cp -a "${DESIGN_TMP}/usr/share/themes/Mutara-Dark/." /usr/share/themes/Mutara-Dark/
cp -a "${DESIGN_TMP}/usr/share/themes/Mutara-Glass/." /usr/share/themes/Mutara-Glass/
cp -a "${DESIGN_TMP}/usr/share/plank/themes/." /usr/share/plank/themes/
cp -a "${DESIGN_TMP}/usr/share/qt5ct/." /usr/share/qt5ct/
cp -a "${DESIGN_TMP}/etc/xdg/mutara/." /etc/xdg/mutara/
gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true
update-desktop-database /usr/share/applications 2>/dev/null || true
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-3.0/gtk.css" /etc/skel/.config/gtk-3.0/gtk.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-3.0/mutara-glass-active.css" /etc/skel/.config/gtk-3.0/mutara-glass-active.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-4.0/gtk.css" /etc/skel/.config/gtk-4.0/gtk.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/gtk-4.0/mutara-glass-active.css" /etc/skel/.config/gtk-4.0/mutara-glass-active.css
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/kitty/kitty.conf" /etc/skel/.config/kitty/kitty.conf
install -D -m 0644 "${DESIGN_TMP}/etc/skel/.config/kitty/mutara-glass-active.conf" /etc/skel/.config/kitty/mutara-glass-active.conf

CARGO_REL="/mnt/hdd/home/mukti/.cache/mutara-build/cargo-target/release"
if [[ -x "${CARGO_REL}/mutara-control-center" ]]; then
  strip --strip-unneeded "${CARGO_REL}/mutara-control-center" 2>/dev/null || true
  rm -f /usr/bin/mutara-control-center
  install -D -m 0755 "${CARGO_REL}/mutara-control-center" /usr/bin/mutara-control-center
fi
for helper_bin in mutara-tuner mutara-tuner-helper mutara-sysadmin-helper; do
  if [[ -x "${CARGO_REL}/${helper_bin}" ]]; then
    strip --strip-unneeded "${CARGO_REL}/${helper_bin}" 2>/dev/null || true
    if [[ "${helper_bin}" == "mutara-tuner" ]]; then
      rm -f /usr/bin/mutara-tuner
      install -D -m 0755 "${CARGO_REL}/${helper_bin}" /usr/bin/mutara-tuner
    else
      rm -f "/usr/libexec/${helper_bin}"
      install -D -m 0755 "${CARGO_REL}/${helper_bin}" "/usr/libexec/${helper_bin}"
    fi
  fi
done
install -D -m 0644 "${REPO_ROOT}/apps/mutara-control-center/packaging/polkit/org.mutara.SysAdmin.policy" \
  /usr/share/polkit-1/actions/org.mutara.SysAdmin.policy
install -D -m 0644 "${REPO_ROOT}/apps/mutara-control-center/packaging/polkit/org.mutara.SystemTuner.policy" \
  /usr/share/polkit-1/actions/org.mutara.SystemTuner.policy

if [[ -x "${CARGO_REL}/mutara-app-center" ]]; then
  strip --strip-unneeded "${CARGO_REL}/mutara-app-center" 2>/dev/null || true
  rm -f /usr/bin/mutara-app-center
  install -D -m 0755 "${CARGO_REL}/mutara-app-center" /usr/bin/mutara-app-center
fi

for rel in \
  .config/autostart/picom.desktop \
  .config/kdeglobals \
  .config/xfce4/helpers.rc \
  .config/xfce4/panel/whiskermenu-1.rc \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-power-manager.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml \
  .config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml \
  .local/share/xfce4/helpers/kitty.desktop; do
  install -D -m 0644 "${OVERLAY}/etc/skel/${rel}" "/etc/skel/${rel}"
done

TARGET_USER="${SUDO_USER:-}"
if [[ -n "${TARGET_USER}" && "${TARGET_USER}" != "root" ]]; then
  USER_HOME="$(getent passwd "${TARGET_USER}" | cut -d: -f6)"
  USER_UID="$(id -u "${TARGET_USER}")"
  USER_GID="$(id -g "${TARGET_USER}")"
  if [[ -n "${USER_HOME}" && -d "${USER_HOME}" ]]; then
    install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
      "${DESIGN_TMP}/etc/skel/.config/kitty/kitty.conf" "${USER_HOME}/.config/kitty/kitty.conf"
    if [[ ! -f "${USER_HOME}/.config/kitty/mutara-glass-active.conf" ]]; then
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "${DESIGN_TMP}/etc/skel/.config/kitty/mutara-glass-active.conf" "${USER_HOME}/.config/kitty/mutara-glass-active.conf"
    fi
    for urel in \
      .config/autostart/picom.desktop \
      .config/kdeglobals \
      .config/xfce4/helpers.rc \
      .local/share/xfce4/helpers/kitty.desktop; do
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        "${OVERLAY}/etc/skel/${urel}" "${USER_HOME}/${urel}"
    done
    if [[ -f "${USER_HOME}/.local/bin/mutara-osd" ]]; then
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0755 \
        /usr/bin/mutara-osd "${USER_HOME}/.local/bin/mutara-osd"
    fi
    if [[ -f "${USER_HOME}/.local/bin/mutara-profile" ]]; then
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0755 \
        /usr/local/bin/mutara-profile "${USER_HOME}/.local/bin/mutara-profile"
    fi
    if [[ -d "${USER_HOME}/.local/share/mutara/design-system" ]]; then
      for css_f in tokens.css mutara-gtk4.css mutara-glass-gtk3.css mutara-glass-gtk4.css mutara-notify-dark.css mutara-notify-glass.css; do
        install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
          "/usr/share/mutara/design-system/${css_f}" "${USER_HOME}/.local/share/mutara/design-system/${css_f}"
      done
    fi
    if [[ -f "${USER_HOME}/.config/mutara/picom-glass-glx.conf" ]]; then
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        /etc/xdg/mutara/picom-glass-glx.conf "${USER_HOME}/.config/mutara/picom-glass-glx.conf"
      install -D -o "${USER_UID}" -g "${USER_GID}" -m 0644 \
        /etc/xdg/mutara/picom-glass-xrender.conf "${USER_HOME}/.config/mutara/picom-glass-xrender.conf"
    fi
    BUS_SOCK="/run/user/${USER_UID}/bus"
    if [[ -S "${BUS_SOCK}" ]] && command -v xfconf-query >/dev/null 2>&1; then
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfwm4 -p '/general/scroll_workspaces' -n -t bool -s false" 2>/dev/null || \
        su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfwm4 -p '/general/scroll_workspaces' -s false" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>Return' -n -t string -s kitty" 2>/dev/null || \
        su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Super>Return' -s kitty" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Primary><Alt>t' -n -t string -s kitty" 2>/dev/null || \
        su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Primary><Alt>t' -s kitty" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Alt>F1' -n -t string -s 'mutara-osd --app-menu'" 2>/dev/null || \
        su - "${TARGET_USER}" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/<Alt>F1' -s 'mutara-osd --app-menu'" 2>/dev/null || true
      su - "${TARGET_USER}" -c "DISPLAY=:0 DBUS_SESSION_BUS_ADDRESS=unix:path=${BUS_SOCK} /usr/local/bin/mutara-profile sync-ui" 2>/dev/null || true
    fi
  fi
fi

rm -rf "${DESIGN_TMP}"

if command -v udevadm >/dev/null 2>&1; then
  udevadm control --reload-rules || true
  udevadm trigger --subsystem-match=input --action=change || true
fi

echo "MutaraOS v0.4.0 full-glass picom, kitty, Mutara-Glass XFWM4, Plank themes, and OSD installed system-wide."
