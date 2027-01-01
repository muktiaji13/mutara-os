#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../scripts/lib/common.sh"

ROOT="${1:-${MUTARA_BUILD_ROOT}/squashfs-root}"
assert_on_hdd "${ROOT}"
[[ -d "${ROOT}/etc" ]] || { log_err "Invalid rootfs: ${ROOT}"; exit 1; }

pkg_installed() {
  local pkg="$1"
  local status
  status="$(chroot "${ROOT}" dpkg-query -W -f='${db:Status-Abbrev}' "${pkg}" 2>/dev/null || true)"
  [[ "${status}" == ii* ]]
}

# 1. Bloatware & on-demand optional packs MUST be purged from base rootfs
for bad_pkg in snapd gnome-shell gdm3 ubuntu-desktop libreoffice-core xfce4-terminal plank xdg-desktop-portal-gnome thunar libwebkit2gtk-4.1-0 libllvm13; do
  if pkg_installed "${bad_pkg}"; then
    log_err "FAIL: Bloat/on-demand package '${bad_pkg}' is still installed!"
    exit 1
  fi
done

# 2. Required XFCE, LightDM, GTK4, Kitty, Picom, Dolphin, qt5ct, Zsh, zram, SSH, Firefox, Calamares packages MUST exist
REQ_PKGS=(
  casper user-setup
  xfce4-session xfwm4 xfce4-panel xfce4-whiskermenu-plugin kitty picom x11-utils mesa-utils ristretto
  dolphin kio-extras file-roller qt5ct libqt5svg5 kde-style-breeze konsole-kpart ffmpegthumbs
  xdg-desktop-portal xdg-desktop-portal-gtk libnotify-bin
  gvfs-backends lightdm calamares firefox zsh zsh-autosuggestions zsh-syntax-highlighting zram-tools
  openssh-server libgtk-4-1
  bluez blueman rfkill iwd
)
for req in "${REQ_PKGS[@]}"; do
  if ! pkg_installed "${req}"; then
    log_err "FAIL: Required package '${req}' is NOT installed!"
    exit 1
  fi
done
if pkg_installed "breeze-icon-theme"; then
  log_err "FAIL: breeze-icon-theme must NOT be installed (keep native Mutara/Papirus-Dark UI)!"
  exit 1
fi
[[ -x "${ROOT}/usr/bin/dolphin" ]] || { log_err "FAIL: /usr/bin/dolphin binary missing!"; exit 1; }
[[ -x "${ROOT}/usr/local/bin/dolphin" ]] || { log_err "FAIL: /usr/local/bin/dolphin wrapper missing!"; exit 1; }
[[ -f "${ROOT}/etc/X11/Xsession.d/90mutara-qt" ]] || { log_err "FAIL: /etc/X11/Xsession.d/90mutara-qt missing!"; exit 1; }
[[ -f "${ROOT}/etc/xdg/baloofilerc" ]] || { log_err "FAIL: /etc/xdg/baloofilerc missing!"; exit 1; }
grep -q '^Theme=Mutara-Icons' "${ROOT}/etc/xdg/kdeglobals" || { log_err "FAIL: /etc/xdg/kdeglobals must use Mutara-Icons!"; exit 1; }
grep -q '^TerminalApplication=kitty' "${ROOT}/etc/xdg/kdeglobals" || { log_err "FAIL: /etc/xdg/kdeglobals missing TerminalApplication=kitty!"; exit 1; }
grep -q '^Indexing-Enabled=false' "${ROOT}/etc/xdg/baloofilerc" || { log_err "FAIL: Baloo indexing not disabled!"; exit 1; }
[[ -f "${ROOT}/etc/skel/.config/autostart/baloo_file.desktop" ]] || { log_err "FAIL: baloo_file.desktop autostart mask missing!"; exit 1; }
grep -q '^Hidden=true' "${ROOT}/etc/skel/.config/autostart/nm-applet.desktop" || { log_err "FAIL: nm-applet.desktop autostart mask missing!"; exit 1; }
grep -q '^Hidden=true' "${ROOT}/etc/skel/.config/autostart/geoclue-demo-agent.desktop" || { log_err "FAIL: geoclue-demo-agent.desktop autostart mask missing!"; exit 1; }
grep -q '^Hidden=true' "${ROOT}/etc/skel/.config/autostart/picom.desktop" || { log_err "FAIL: picom.desktop autostart mask missing!"; exit 1; }
[[ -f "${ROOT}/etc/xdg/autostart/mutara-ui-sync.desktop" ]] || { log_err "FAIL: mutara-ui-sync.desktop missing!"; exit 1; }
[[ -f "${ROOT}/usr/share/applications/mutara-launchpad.desktop" ]] || { log_err "FAIL: mutara-launchpad.desktop missing!"; exit 1; }
[[ -f "${ROOT}/usr/share/xfce4/helpers/kitty.desktop" ]] || { log_err "FAIL: /usr/share/xfce4/helpers/kitty.desktop missing!"; exit 1; }

if grep -q "/snap/bin/firefox" "${ROOT}/usr/bin/firefox" 2>/dev/null; then
  log_err "FAIL: /usr/bin/firefox is still Ubuntu's Snap wrapper stub!"
  exit 1
fi

# 3. OS Identity & APT nosnap guard
[[ -f "${ROOT}/etc/apt/preferences.d/nosnap.pref" ]] || { log_err "FAIL: nosnap.pref missing!"; exit 1; }
grep -q '^NAME="MutaraOS"' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release NAME mismatch"; exit 1; }
grep -q '^VERSION_ID="0.5.0"' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release VERSION_ID!=0.5.0"; exit 1; }
grep -q '^ID=mutara' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release ID mismatch"; exit 1; }
grep -q '^ID_LIKE="ubuntu debian"' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release ID_LIKE mismatch"; exit 1; }
grep -q '^UBUNTU_CODENAME=jammy' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release UBUNTU_CODENAME mismatch"; exit 1; }

# 4. SSH host-key hygiene (Review Focus #5)
if compgen -G "${ROOT}/etc/ssh/ssh_host_*_key" >/dev/null; then
  log_err "FAIL: Static SSH host private keys found in squashfs-root!"
  exit 1
fi
[[ -f "${ROOT}/etc/systemd/system/mutara-ssh-keygen.service" ]] || { log_err "FAIL: mutara-ssh-keygen.service missing!"; exit 1; }

# 5. Zero emojis across rootfs-overlay (skipping raw binary firmware .bin blobs)
if [[ -d "${MUTARA_REPO_ROOT}/rootfs-overlay" ]]; then
  python3 - "${MUTARA_REPO_ROOT}/rootfs-overlay" <<'PY'
import re, sys
from pathlib import Path
pat = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF]")
for p in Path(sys.argv[1]).rglob("*"):
    if p.is_file() and p.suffix != ".bin":
        txt = p.read_text(encoding="utf-8", errors="ignore")
        if pat.search(txt):
            raise SystemExit(f"FAIL: Forbidden emoji in {p}")
PY
fi

# 6. Native Jammy (glibc <= 2.35) application binaries & linkage check (minimal pre-installed base)
for bin_rel in \
  /usr/sbin/mutara-greeter \
  /usr/bin/mutara-osd \
  /usr/bin/mutara-tinydroid-view \
  /usr/lib/mutara/libmutara-dolphin-places-tip.so \
  /usr/bin/mutara-control-center \
  /usr/bin/mutara-tuner \
  /usr/libexec/mutara-tuner-helper \
  /usr/libexec/mutara-sysadmin-helper \
  /usr/bin/mutara-app-center \
  /usr/libexec/mutara-appcenter-helper; do
  if [[ ! -x "${ROOT}${bin_rel}" ]]; then
    log_err "FAIL: ${bin_rel} missing or not executable in rootfs!"
    exit 1
  fi
  ldd_out="$(chroot "${ROOT}" ldd "${bin_rel}" 2>&1 || true)"
  if printf '%s\n' "${ldd_out}" | grep -q "not found"; then
    log_err "FAIL: Missing shared library in ${bin_rel}:"
    printf '%s\n' "${ldd_out}" >&2
    exit 1
  fi
  max_glibc="$(chroot "${ROOT}" objdump -T "${bin_rel}" | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sort -uV | tail -n 1 || true)"
  if [[ -n "${max_glibc}" ]]; then
    ver="${max_glibc#GLIBC_}"
    python3 - "${bin_rel}" "${ver}" <<'PY'
import sys
b, v = sys.argv[1], tuple(int(x) for x in sys.argv[2].split("."))
if v > (2, 35):
    raise SystemExit(f"FAIL: {b} requires GLIBC_{sys.argv[2]} > Jammy GLIBC_2.35!")
PY
  fi
done

for opt_bin in /usr/bin/mutara-files /usr/bin/rustgravity /usr/bin/mutara-remote-gtk; do
  [[ ! -e "${ROOT}${opt_bin}" ]] || { log_err "FAIL: Optional app ${opt_bin} must NOT be pre-bundled in minimal base ISO!"; exit 1; }
done

[[ -f "${ROOT}/usr/share/xgreeters/mutara-greeter.desktop" ]] || { log_err "FAIL: mutara-greeter.desktop missing"; exit 1; }
[[ -f "${ROOT}/etc/xdg/autostart/mutara-osd.desktop" ]] || { log_err "FAIL: mutara-osd.desktop missing"; exit 1; }
[[ -f "${ROOT}/usr/share/applications/org.mutara.ControlCenter.desktop" ]] || { log_err "FAIL: org.mutara.ControlCenter.desktop missing"; exit 1; }
[[ -f "${ROOT}/usr/share/polkit-1/actions/org.mutara.SystemTuner.policy" ]] || { log_err "FAIL: org.mutara.SystemTuner.policy missing"; exit 1; }
[[ -f "${ROOT}/usr/share/polkit-1/actions/org.mutara.SysAdmin.policy" ]] || { log_err "FAIL: org.mutara.SysAdmin.policy missing"; exit 1; }
[[ -f "${ROOT}/usr/share/applications/org.mutara.AppCenter.desktop" ]] || { log_err "FAIL: org.mutara.AppCenter.desktop missing"; exit 1; }
[[ -f "${ROOT}/usr/share/polkit-1/actions/org.mutara.AppCenter.policy" ]] || { log_err "FAIL: org.mutara.AppCenter.policy missing"; exit 1; }
[[ -f "${ROOT}/usr/share/keyrings/mutara-archive-keyring.gpg" ]] || { log_err "FAIL: mutara-archive-keyring.gpg missing"; exit 1; }
[[ -f "${ROOT}/etc/apt/sources.list.d/mutara.list" ]] || { log_err "FAIL: mutara.list APT source missing"; exit 1; }
[[ -f "${ROOT}/etc/xdg/kdeglobals" ]] || { log_err "FAIL: /etc/xdg/kdeglobals missing"; exit 1; }
[[ -f "${ROOT}/usr/share/applications/mutara-apk-installer.desktop" ]] || { log_err "FAIL: mutara-apk-installer.desktop missing"; exit 1; }
[[ -x "${ROOT}/usr/local/bin/mutara-bluetooth" ]] || { log_err "FAIL: mutara-bluetooth missing"; exit 1; }
[[ -x "${ROOT}/usr/local/bin/mutara-android" ]] || { log_err "FAIL: mutara-android missing"; exit 1; }
[[ -x "${ROOT}/usr/local/bin/mutara-tinydroid" ]] || { log_err "FAIL: mutara-tinydroid missing"; exit 1; }
[[ -f "${ROOT}/usr/share/applications/mutara-apk-launcher.desktop" ]] || { log_err "FAIL: mutara-apk-launcher.desktop missing"; exit 1; }
[[ -f "${ROOT}/usr/share/xdg-desktop-portal/xfce-portals.conf" ]] || { log_err "FAIL: xfce-portals.conf missing"; exit 1; }
[[ -x "${ROOT}/usr/local/bin/mutara-efi-postinstall" ]] || { log_err "FAIL: mutara-efi-postinstall missing"; exit 1; }
[[ -f "${ROOT}/etc/X11/xorg.conf.d/40-mutara-touchpad.conf" ]] || { log_err "FAIL: 40-mutara-touchpad.conf missing"; exit 1; }
[[ -f "${ROOT}/etc/udev/rules.d/90-mutara-backlight.rules" ]] || { log_err "FAIL: 90-mutara-backlight.rules missing"; exit 1; }
[[ -f "${ROOT}/etc/modprobe.d/70-mutara-rtw88.conf" ]] || { log_err "FAIL: 70-mutara-rtw88.conf missing"; exit 1; }
grep -q '^options rtw88_pci disable_aspm=y' "${ROOT}/etc/modprobe.d/70-mutara-rtw88.conf" || { log_err "FAIL: rtw88_pci disable_aspm=y missing"; exit 1; }
grep -q '^options rtw88_core disable_lps_deep=y' "${ROOT}/etc/modprobe.d/70-mutara-rtw88.conf" || { log_err "FAIL: rtw88_core disable_lps_deep=y missing"; exit 1; }
[[ -f "${ROOT}/etc/iwd/main.conf" ]] || { log_err "FAIL: /etc/iwd/main.conf missing"; exit 1; }
grep -q '^PowerSaveDisable=\*' "${ROOT}/etc/iwd/main.conf" || { log_err "FAIL: /etc/iwd/main.conf missing PowerSaveDisable=*"; exit 1; }
grep -q '^AddressRandomization=disabled' "${ROOT}/etc/iwd/main.conf" || { log_err "FAIL: /etc/iwd/main.conf missing AddressRandomization=disabled"; exit 1; }
[[ -f "${ROOT}/etc/NetworkManager/conf.d/70-mutara-wifi-powersave.conf" ]] || { log_err "FAIL: 70-mutara-wifi-powersave.conf missing"; exit 1; }
grep -q '^wifi.backend=iwd' "${ROOT}/etc/NetworkManager/conf.d/70-mutara-wifi-powersave.conf" || { log_err "FAIL: wifi.backend=iwd missing"; exit 1; }
grep -q '^wifi.scan-rand-mac-address=no' "${ROOT}/etc/NetworkManager/conf.d/70-mutara-wifi-powersave.conf" || { log_err "FAIL: wifi.scan-rand-mac-address=no missing"; exit 1; }
grep -q 'wifi.powersave = 2' "${ROOT}/etc/NetworkManager/conf.d/70-mutara-wifi-powersave.conf" || { log_err "FAIL: wifi.powersave = 2 missing"; exit 1; }
[[ -f "${ROOT}/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf" ]] || { log_err "FAIL: zz-mutara-wifi-powersave.conf missing"; exit 1; }
grep -q 'wifi.powersave = 2' "${ROOT}/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf" || { log_err "FAIL: zz-mutara-wifi-powersave.conf missing wifi.powersave = 2"; exit 1; }
[[ -x "${ROOT}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off" ]] || { log_err "FAIL: 70-mutara-wifi-powersave-off missing or not executable"; exit 1; }
grep -q 'set power_save off' "${ROOT}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off" || { log_err "FAIL: 70-mutara-wifi-powersave-off missing set power_save off"; exit 1; }
[[ -L "${ROOT}/etc/systemd/system/multi-user.target.wants/iwd.service" ]] || { log_err "FAIL: iwd.service not enabled in multi-user.target.wants"; exit 1; }
[[ "$(readlink "${ROOT}/etc/systemd/system/wpa_supplicant.service" 2>/dev/null || true)" == "/dev/null" ]] || { log_err "FAIL: wpa_supplicant.service must be masked to /dev/null"; exit 1; }
if [[ -e "${ROOT}/etc/systemd/system/dbus-fi.w1.wpa_supplicant1.service" || -L "${ROOT}/etc/systemd/system/dbus-fi.w1.wpa_supplicant1.service" ]]; then
  [[ "$(readlink "${ROOT}/etc/systemd/system/dbus-fi.w1.wpa_supplicant1.service" 2>/dev/null || true)" == "/dev/null" ]] || { log_err "FAIL: dbus-fi.w1.wpa_supplicant1.service still points to wpa_supplicant!"; exit 1; }
fi
python3 - "${ROOT}/usr/lib/firmware/rtw88/rtw8821c_fw.bin" <<'PY'
import struct, sys
b = open(sys.argv[1], "rb").read()
sig, _cat, _fn, ver, sub = struct.unpack_from("<HBBHB", b, 0)
if sig != 0x8821 or (ver, sub) < (24, 11):
    raise SystemExit(f"FAIL: rtw8821c_fw.bin version {ver}.{sub} < 24.11")
PY
for kparam in intel_idle.max_cstate=1 i915.enable_psr=0 i915.enable_fbc=0 nvme_core.default_ps_max_latency_us=0 pcie_aspm.policy=performance; do
  grep -q "${kparam}" "${ROOT}/etc/calamares/modules/grubcfg.conf" || { log_err "FAIL: Calamares grubcfg.conf missing ${kparam}"; exit 1; }
  grep -q "${kparam}" "${ROOT}/etc/default/grub" || { log_err "FAIL: /etc/default/grub missing ${kparam}"; exit 1; }
done
if grep -q "pcie_aspm=off" "${ROOT}/etc/calamares/modules/grubcfg.conf" "${ROOT}/etc/default/grub"; then
  log_err "FAIL: pcie_aspm=off found (must use pcie_aspm.policy=performance)"
  exit 1
fi
grep -q '^AutoEnable=false' "${ROOT}/etc/bluetooth/main.conf" || { log_err "FAIL: /etc/bluetooth/main.conf missing AutoEnable=false"; exit 1; }
grep -q '^Hidden=true' "${ROOT}/etc/skel/.config/autostart/blueman.desktop" || { log_err "FAIL: blueman.desktop missing Hidden=true"; exit 1; }
[[ ! -e "${ROOT}/etc/systemd/system/dbus-org.bluez.service" ]] || { log_err "FAIL: dbus-org.bluez.service symlink still enabled!"; exit 1; }
[[ ! -e "${ROOT}/etc/systemd/system/bluetooth.target.wants/bluetooth.service" ]] || { log_err "FAIL: bluetooth.target.wants/bluetooth.service still enabled!"; exit 1; }
[[ ! -e "${ROOT}/etc/systemd/system/multi-user.target.wants/bluetooth.service" ]] || { log_err "FAIL: multi-user.target.wants/bluetooth.service still enabled!"; exit 1; }
[[ -f "${ROOT}/etc/calamares/modules/shellprocess-mutara-efi-fix.conf" ]] || { log_err "FAIL: shellprocess-mutara-efi-fix.conf missing"; exit 1; }
[[ -f "${ROOT}/etc/calamares/modules/mount.conf" ]] || { log_err "FAIL: calamares mount.conf missing"; exit 1; }
[[ -f "${ROOT}/etc/calamares/modules/fstab.conf" ]] || { log_err "FAIL: calamares fstab.conf missing"; exit 1; }
[[ -f "${ROOT}/etc/calamares/modules/machineid.conf" ]] || { log_err "FAIL: calamares machineid.conf missing"; exit 1; }
[[ -f "${ROOT}/etc/calamares/modules/finished.conf" ]] || { log_err "FAIL: calamares finished.conf missing"; exit 1; }
LOCALE_SUPP_LINES="$(cat "${ROOT}"/var/lib/locales/supported.d/* 2>/dev/null | grep -cvE '^(#|$)' || true)"
if (( LOCALE_SUPP_LINES > 5 )); then
  log_err "FAIL: /var/lib/locales/supported.d/ has ${LOCALE_SUPP_LINES} pre-seeded locales (>5 slows Calamares locale-gen by 8+ min on Celeron N4020)!"
  exit 1
fi

if grep -iq "banyux" \
  "${ROOT}/usr/share/applications/org.mutara.ControlCenter.desktop" \
  "${ROOT}/usr/share/polkit-1/actions/org.mutara.SystemTuner.policy"; then
  log_err "FAIL: Legacy banyux string found in ControlCenter.desktop or SystemTuner.policy!"
  exit 1
fi
grep -q "org.kde.dolphin.desktop" "${ROOT}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc" || {
  log_err "FAIL: whiskermenu-1.rc favorites missing org.kde.dolphin.desktop!"
  exit 1
}
grep -q "org.mutara.AppCenter.desktop" "${ROOT}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc" || {
  log_err "FAIL: whiskermenu-1.rc favorites missing org.mutara.AppCenter.desktop!"
  exit 1
}
grep -q "org.mutara.ControlCenter.desktop" "${ROOT}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc" || {
  log_err "FAIL: whiskermenu-1.rc favorites missing org.mutara.ControlCenter.desktop!"
  exit 1
}
grep -q "kitty.desktop" "${ROOT}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc" || {
  log_err "FAIL: whiskermenu-1.rc favorites missing kitty.desktop!"
  exit 1
}

if [[ "${EXPECT_AGY:-0}" == "1" ]]; then
  [[ -x "${ROOT}/usr/bin/agy" ]] || { log_err "FAIL: EXPECT_AGY=1 but /usr/bin/agy missing!"; exit 1; }
  chroot "${ROOT}" /usr/bin/agy --version >/dev/null
else
  [[ ! -e "${ROOT}/usr/bin/agy" ]] || { log_err "FAIL: Default clean build must NOT contain /usr/bin/agy!"; exit 1; }
fi

if [[ "${CHECK_DESIGN_ROLLOUT:-1}" == "1" ]]; then
  [[ -f "${ROOT}/usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css" ]] || { log_err "FAIL: Mutara-Dark GTK3 theme missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/themes/Mutara-Dark/gtk-4.0/gtk.css" ]] || { log_err "FAIL: Mutara-Dark GTK4 theme missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/themes/Mutara-Glass/xfwm4/themerc" ]] || { log_err "FAIL: Mutara-Glass XFWM4 theme missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/plank/themes/Mutara-MacGlass/dock.theme" ]] || { log_err "FAIL: Mutara-MacGlass Plank theme missing"; exit 1; }
  [[ -f "${ROOT}/etc/xdg/mutara/picom-glass-glx.conf" ]] || { log_err "FAIL: picom-glass-glx.conf missing"; exit 1; }
  [[ -f "${ROOT}/etc/skel/.config/kitty/kitty.conf" ]] || { log_err "FAIL: kitty.conf missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/icons/Mutara-Icons/index.theme" ]] || { log_err "FAIL: Mutara-Icons missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/qt5ct/qss/mutara-slate-dark.qss" ]] || { log_err "FAIL: Dolphin mutara-slate-dark.qss missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/qt5ct/qss/mutara-glass-dark.qss" ]] || { log_err "FAIL: Dolphin mutara-glass-dark.qss missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/plymouth/themes/mutara-os/splash.script" ]] || { log_err "FAIL: mutara-os plymouth missing"; exit 1; }
  [[ -f "${ROOT}/usr/share/initramfs-tools/scripts/casper" ]] || { log_err "FAIL: /usr/share/initramfs-tools/scripts/casper missing"; exit 1; }
  [[ -x "${ROOT}/usr/share/initramfs-tools/scripts/casper-bottom/99mutara_live" ]] || { log_err "FAIL: casper-bottom/99mutara_live missing"; exit 1; }
  grep -q '@@ROOT@@' "${ROOT}/etc/calamares/modules/shellprocess-mutara-cleanup.conf" || { log_err "FAIL: Calamares 3.2 cleanup conf must use @@ROOT@@ macro!"; exit 1; }
  grep -q 'gtk-theme-name=Mutara-Dark' "${ROOT}/etc/gtk-3.0/settings.ini" || { log_err "FAIL: /etc/gtk-3.0/settings.ini missing Mutara-Dark!"; exit 1; }
  [[ -f "${ROOT}/etc/skel/.config/gtk-4.0/gtk.css" ]] || { log_err "FAIL: /etc/skel/.config/gtk-4.0/gtk.css missing!"; exit 1; }

  bad_users="$(awk -F: '$3 >= 1000 && $3 < 60000 {print $1}' "${ROOT}/etc/passwd")"
  [[ -z "${bad_users}" ]] || { log_err "FAIL: Human UID 1000..59999 present in /etc/passwd: ${bad_users}"; exit 1; }

  uid1000_files="$(find "${ROOT}" -xdev \( -uid 1000 -o -gid 1000 \) 2>/dev/null | head -n 5 || true)"
  [[ -z "${uid1000_files}" ]] || { log_err "FAIL: Leftover UID/GID 1000 files found: ${uid1000_files}"; exit 1; }

  [[ ! -s "${ROOT}/etc/machine-id" ]] || { log_err "FAIL: /etc/machine-id must be empty (0 bytes)!"; exit 1; }
fi

log_info "PASS: rootfs base and Jammy native apps audit verified"
