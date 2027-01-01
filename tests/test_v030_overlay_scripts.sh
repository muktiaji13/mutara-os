#!/usr/bin/env bash
# TDD Verification Suite for MutaraOS v0.3.0 Overlay Configs, Hardware Ergonomics,
# Never-Auto-On Bluetooth, Waydroid + Cage .apk Handler, and UEFI Signed GRUB Fix.
set -euo pipefail

REPO_ROOT="/mnt/hdd/home/mukti/Projects/MutaraOS"
OVERLAY="${REPO_ROOT}/rootfs-overlay"
HDD_TMP_BASE="/mnt/hdd/home/mukti/.cache/mutara-build/tmp"
mkdir -p "${HDD_TMP_BASE}"
SANDBOX="$(mktemp -d -p "${HDD_TMP_BASE}" mutara-v030-overlay-test.XXXXXX)"
trap 'rm -rf "${SANDBOX}"' EXIT

fail() {
  echo "[FAIL] $*" >&2
  exit 1
}

assert_file() {
  [[ -f "$1" ]] || fail "Missing required file: $1"
}

assert_exec() {
  [[ -x "$1" ]] || fail "Expected executable file: $1"
}

assert_contains() {
  local file="$1"
  local pattern="$2"
  grep -Fq -- "${pattern}" "${file}" || fail "Expected '${pattern}' inside ${file}"
}

echo "[1/5] Checking mutara-efi-postinstall UEFI Signed GRUB & Legacy BIOS behavior..."
EFI_SCRIPT="${OVERLAY}/usr/local/bin/mutara-efi-postinstall"
assert_exec "${EFI_SCRIPT}"

# Case A: Legacy BIOS target root (no /boot/efi) -> must exit 0 cleanly as no-op
BIOS_ROOT="${SANDBOX}/bios-root"
mkdir -p "${BIOS_ROOT}/boot/grub"
"${EFI_SCRIPT}" "${BIOS_ROOT}"

# Case B: UEFI target root -> mirrors grub.cfg to /EFI/ubuntu and /EFI/BOOT + stages signed shim/grub
UEFI_ROOT="${SANDBOX}/uefi-root"
mkdir -p \
  "${UEFI_ROOT}/boot/efi/EFI/MutaraOS" \
  "${UEFI_ROOT}/usr/lib/shim" \
  "${UEFI_ROOT}/usr/lib/grub/x86_64-efi-signed"

cat > "${UEFI_ROOT}/boot/efi/EFI/MutaraOS/grub.cfg" <<'EOF'
search.fs_uuid 1111-2222-3333 root
set prefix=($root)'/boot/grub'
configfile $prefix/grub.cfg
EOF
printf 'SIGNED_SHIM_BIN' > "${UEFI_ROOT}/usr/lib/shim/shimx64.efi.signed"
printf 'SIGNED_MM_BIN'   > "${UEFI_ROOT}/usr/lib/shim/mmx64.efi"
printf 'SIGNED_GRUB_BIN' > "${UEFI_ROOT}/usr/lib/grub/x86_64-efi-signed/grubx64.efi.signed"

"${EFI_SCRIPT}" "${UEFI_ROOT}"

assert_file "${UEFI_ROOT}/boot/efi/EFI/ubuntu/grub.cfg"
assert_file "${UEFI_ROOT}/boot/efi/EFI/BOOT/grub.cfg"
cmp -s "${UEFI_ROOT}/boot/efi/EFI/MutaraOS/grub.cfg" "${UEFI_ROOT}/boot/efi/EFI/ubuntu/grub.cfg" \
  || fail "/EFI/ubuntu/grub.cfg does not match /EFI/MutaraOS/grub.cfg"
cmp -s "${UEFI_ROOT}/boot/efi/EFI/MutaraOS/grub.cfg" "${UEFI_ROOT}/boot/efi/EFI/BOOT/grub.cfg" \
  || fail "/EFI/BOOT/grub.cfg does not match /EFI/MutaraOS/grub.cfg"
assert_file "${UEFI_ROOT}/boot/efi/EFI/BOOT/BOOTX64.EFI"
assert_file "${UEFI_ROOT}/boot/efi/EFI/BOOT/grubx64.efi"
assert_file "${UEFI_ROOT}/boot/efi/EFI/ubuntu/grubx64.efi"

echo "[2/5] Checking Calamares settings.conf module sequence & users.conf hardware groups..."
CAL_SETTINGS="${OVERLAY}/etc/calamares/settings.conf"
CAL_EFI_MOD="${OVERLAY}/etc/calamares/modules/shellprocess-mutara-efi-fix.conf"
CAL_USERS="${OVERLAY}/etc/calamares/modules/users.conf"
CAL_MOUNT="${OVERLAY}/etc/calamares/modules/mount.conf"
CAL_FSTAB="${OVERLAY}/etc/calamares/modules/fstab.conf"
CAL_MACHID="${OVERLAY}/etc/calamares/modules/machineid.conf"
CAL_FINISH="${OVERLAY}/etc/calamares/modules/finished.conf"
assert_file "${CAL_SETTINGS}"
assert_file "${CAL_EFI_MOD}"
assert_file "${CAL_USERS}"
assert_file "${CAL_MOUNT}"
assert_file "${CAL_FSTAB}"
assert_file "${CAL_MACHID}"
assert_file "${CAL_FINISH}"
assert_contains "${CAL_MOUNT}" "extraMounts:"
assert_contains "${CAL_MOUNT}" "extraMountsEfi:"
assert_contains "${CAL_FSTAB}" "mountOptions:"
assert_contains "${CAL_FSTAB}" "tmpOptions:"
assert_contains "${CAL_MACHID}" "systemd: true"
assert_contains "${CAL_EFI_MOD}" "/usr/local/bin/mutara-efi-postinstall @@ROOT@@"

python3 - "${CAL_SETTINGS}" "${CAL_USERS}" <<'PY'
import sys
from pathlib import Path

settings_txt = Path(sys.argv[1]).read_text(encoding="utf-8")
users_txt = Path(sys.argv[2]).read_text(encoding="utf-8")

assert "id: mutara_efi_fix" in settings_txt, "Missing mutara_efi_fix instance in settings.conf"
assert "shellprocess-mutara-efi-fix.conf" in settings_txt, "Missing shellprocess-mutara-efi-fix.conf binding"

exec_block = settings_txt.split("- exec:", 1)[1].split("- show:", 1)[0]
lines = [ln.strip() for ln in exec_block.splitlines() if ln.strip().startswith("- ")]
idx_boot = lines.index("- bootloader")
idx_efi = lines.index("- shellprocess@mutara_efi_fix")
idx_umount = lines.index("- umount")
assert idx_boot < idx_efi < idx_umount, (
    f"Expected bootloader ({idx_boot}) < shellprocess@mutara_efi_fix ({idx_efi}) < umount ({idx_umount})"
)

for grp in ("video", "render", "audio", "netdev", "bluetooth"):
    assert f"- {grp}" in users_txt, f"Missing group '{grp}' in users.conf"
PY

echo "[3/5] Checking mutara-profile OS mode switching (ram-saver vs daily, zero Bluetooth auto-on)..."
PROF_SCRIPT="${OVERLAY}/usr/local/bin/mutara-profile"
assert_exec "${PROF_SCRIPT}"

MOCK_BIN="${SANDBOX}/mock-bin"
MOCK_LOG="${SANDBOX}/mock-calls.log"
ACTIVE_PROF="${SANDBOX}/active-profile"
mkdir -p "${MOCK_BIN}"
: > "${MOCK_LOG}"

cat > "${MOCK_BIN}/xfconf-query" <<EOF
#!/usr/bin/env bash
echo "xfconf-query \$*" >> "${MOCK_LOG}"
EOF
cat > "${MOCK_BIN}/waydroid" <<EOF
#!/usr/bin/env bash
echo "waydroid \$*" >> "${MOCK_LOG}"
EOF
cat > "${MOCK_BIN}/bluetoothctl" <<EOF
#!/usr/bin/env bash
echo "bluetoothctl \$*" >> "${MOCK_LOG}"
EOF
chmod +x "${MOCK_BIN}/xfconf-query" "${MOCK_BIN}/waydroid" "${MOCK_BIN}/bluetoothctl"

MOCK_DESIGN="${SANDBOX}/design-share"
MOCK_GTK3="${SANDBOX}/gtk-3.0"
MOCK_GTK4="${SANDBOX}/gtk-4.0"
MOCK_QSS="${SANDBOX}/qt5ct/qss"
MOCK_QT5CT_CONF="${SANDBOX}/qt5ct/qt5ct.conf"
MOCK_KITTY_DIR="${SANDBOX}/kitty"
MOCK_PICOM_DIR="${SANDBOX}/xdg-mutara"
MOCK_PLANK_CFG="${SANDBOX}/plank-cfg"
MOCK_USER_THEMES="${SANDBOX}/user-themes"
UI_CONF="${SANDBOX}/desktop-ui.conf"
mkdir -p "${MOCK_DESIGN}" "${MOCK_GTK3}" "${MOCK_GTK4}" "${MOCK_QSS}" "${MOCK_KITTY_DIR}" "${MOCK_PICOM_DIR}" "${MOCK_PLANK_CFG}" "${MOCK_USER_THEMES}"
printf '/* GTK3 Glass */\n.xfce4-panel { background-color: rgba(11, 15, 25, 0.58); }\n' > "${MOCK_DESIGN}/mutara-glass-gtk3.css"
printf '/* GTK4 Glass */\nwindow.mutara-window { background-color: transparent; }\n' > "${MOCK_DESIGN}/mutara-glass-gtk4.css"
printf '/* Notify Dark */\n#XfceNotifyWindow { background-color: #111827; }\n' > "${MOCK_DESIGN}/mutara-notify-dark.css"
printf '/* Notify Glass */\n#XfceNotifyWindow { background-color: rgba(24, 36, 58, 0.34); }\n' > "${MOCK_DESIGN}/mutara-notify-glass.css"
printf '/* Qt5 Solid */\n' > "${MOCK_QSS}/mutara-slate-dark.qss"
printf '/* Qt5 Glass */\n' > "${MOCK_QSS}/mutara-glass-dark.qss"
printf 'backend = "glx";\n' > "${MOCK_PICOM_DIR}/picom-glass-glx.conf"
printf 'backend = "xrender";\n' > "${MOCK_PICOM_DIR}/picom-glass-xrender.conf"
cat > "${MOCK_BIN}/mock-picom" <<EOF
#!/usr/bin/env bash
echo "picom \$*" >> "${MOCK_LOG}"
exit 0
EOF
cat > "${MOCK_BIN}/dconf" <<EOF
#!/usr/bin/env bash
echo "dconf \$*" >> "${MOCK_LOG}"
exit 0
EOF
chmod +x "${MOCK_BIN}/mock-picom" "${MOCK_BIN}/dconf"

cat > "${MOCK_QT5CT_CONF}" <<EOF
[Appearance]
icon_theme=Mutara-Icons

[Interface]
stylesheets=${MOCK_QSS}/mutara-slate-dark.qss
EOF

cat > "${UI_CONF}" <<'EOF'
visual_style=solid
switcher_mode=compact
touchpad_gestures=true
desktop_layout=mutara_top
EOF

run_prof() {
  PATH="${MOCK_BIN}:${PATH}" DISPLAY=":0" \
    MUTARA_TEST_SANDBOX="1" \
    MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
    MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
    MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
    MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
    MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
    MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
    MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" \
    MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
    MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
    MUTARA_PICOM_BIN="${MOCK_BIN}/mock-picom" \
    MUTARA_PICOM_FORCE_XRENDER="1" \
    MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
    MUTARA_USER_THEMES_DIR="${MOCK_USER_THEMES}" \
    MUTARA_USER_AUTOSTART_DIR="${MUTARA_USER_AUTOSTART_DIR:-${SANDBOX}/unused-autostart}" \
    MUTARA_PLANK_BIN="${MOCK_PLANK_OVERRIDE:-/nonexistent/plank}" \
    "${PROF_SCRIPT}" "$@"
}

MOCK_PLANK_OVERRIDE="/nonexistent/plank"
run_prof apply daily --user-only
[[ "$(cat "${ACTIVE_PROF}")" == "daily" ]] || fail "Expected active-profile=daily"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/scroll_workspaces -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/theme -s Mutara-Dark"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /theme -s Mutara-Dark"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /initial-opacity -s 1.0"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/background-style -s 1"
assert_file "${MOCK_USER_THEMES}/Mutara-Dark/xfce-notify-4.0/gtk.css"
assert_file "${MOCK_USER_THEMES}/Mutara-Glass/xfce-notify-4.0/gtk.css"
assert_contains "${MOCK_KITTY_DIR}/mutara-glass-active.conf" "background_opacity 1.0"
! grep -Fq ".xfce4-panel" "${MOCK_GTK3}/mutara-glass-active.css" || fail "Solid mode must keep gtk3 glass empty"
! grep -Fq "window.mutara-window" "${MOCK_GTK4}/mutara-glass-active.css" || fail "Solid mode must keep gtk4 glass empty"
assert_contains "${MOCK_QT5CT_CONF}" "stylesheets=${MOCK_QSS}/mutara-slate-dark.qss"

: > "${MOCK_LOG}"
cat > "${UI_CONF}" <<'EOF'
visual_style=glass
switcher_mode=compact
touchpad_gestures=true
desktop_layout=mutara_top
EOF
run_prof sync-ui
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/scroll_workspaces -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/theme -s Mutara-Glass"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /theme -s Mutara-Glass"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /initial-opacity -s 1.0"
if grep -Fq "/initial-opacity -s 0.88" "${MOCK_LOG}"; then
  fail "Glass notifications must keep initial-opacity=1.0 so text stays crisp over RGBA frosted glass"
fi
assert_contains "${MOCK_LOG}" "picom --config ${MOCK_PICOM_DIR}/picom-glass-xrender.conf"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/background-style -s 0"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/background-rgba -r"
assert_contains "${MOCK_LOG}" "-a -t double -s 0.0941 -t double -s 0.1412 -t double -s 0.2275 -t double -s 0.34"
assert_contains "${MOCK_KITTY_DIR}/mutara-glass-active.conf" "background_opacity 0.74"
assert_contains "${MOCK_GTK3}/mutara-glass-active.css" ".xfce4-panel"
assert_contains "${MOCK_GTK4}/mutara-glass-active.css" "window.mutara-window"
assert_contains "${MOCK_QT5CT_CONF}" "stylesheets=${MOCK_QSS}/mutara-glass-dark.qss"

# Review Focus #1: macos_dock without plank installed falls back to mutara_top (32px panel with tasklist plugin 3)
: > "${MOCK_LOG}"
cat > "${UI_CONF}" <<'EOF'
visual_style=glass
switcher_mode=compact
touchpad_gestures=true
desktop_layout=macos_dock
EOF
MOCK_PLANK_OVERRIDE="/nonexistent/plank"
run_prof sync-ui
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/size -s 32"
assert_contains "${MOCK_LOG}" "-t int -s 3"

# With macOS pack (plank gate) installed, macos_dock activates pure 28px status top bar [4..10]
# (ZERO Whisker plugin-1, ZERO Tasklist plugin-3, ZERO top-left app menu plugin-11),
# seeds dock launchers for native floating Mutara Dock, and does NOT launch external plank
cat > "${MOCK_BIN}/mock-plank" <<EOF
#!/usr/bin/env bash
echo "plank \$*" >> "${MOCK_LOG}"
exit 0
EOF
chmod +x "${MOCK_BIN}/mock-plank"
MOCK_PLANK_OVERRIDE="${MOCK_BIN}/mock-plank"
: > "${MOCK_LOG}"
run_prof sync-ui
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/size -s 28"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-panel -p /panels/panel-1/plugin-ids -n -a -t int -s 4 -t int -s 5 -t int -s 6 -t int -s 7 -t int -s 8 -t int -s 9 -t int -s 10"
if grep -Fq -- "-t int -s 1 " "${MOCK_LOG}" || grep -Fq -- "-t int -s 3 " "${MOCK_LOG}" || grep -Fq -- "-t int -s 11 " "${MOCK_LOG}"; then
  fail "macos_dock top bar must remove Whisker (1), Tasklist (3), and top-left menu (11)"
fi
if grep -Fq "plank " "${MOCK_LOG}" || grep -qx "plank" "${MOCK_LOG}"; then
  fail "macos_dock must use native floating Mutara Dock in mutara-osd without spawning external plank"
fi
assert_contains "${MOCK_LOG}" "dconf write /net/launchpad/plank/docks/dock1/theme 'Mutara-MacGlass'"
assert_contains "${MOCK_LOG}" "dconf write /net/launchpad/plank/docks/dock1/zoom-enabled true"
assert_file "${MOCK_PLANK_CFG}/dock1/launchers/mutara-launchpad.dockitem"
assert_file "${MOCK_PLANK_CFG}/dock1/launchers/org.kde.dolphin.dockitem"
assert_file "${MOCK_PLANK_CFG}/dock1/launchers/kitty.dockitem"

: > "${MOCK_LOG}"
cat > "${UI_CONF}" <<'EOF'
visual_style=solid
switcher_mode=live_preview
touchpad_gestures=true
desktop_layout=mutara_top
EOF
run_prof sync-ui
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s true"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/theme -s Mutara-Dark"
assert_contains "${MOCK_KITTY_DIR}/mutara-glass-active.conf" "background_opacity 1.0"
! grep -Fq ".xfce4-panel" "${MOCK_GTK3}/mutara-glass-active.css" || fail "Solid+LivePreview must keep GTK3 glass off"
assert_contains "${MOCK_QT5CT_CONF}" "stylesheets=${MOCK_QSS}/mutara-slate-dark.qss"

# Review Focus #3: ram-saver under glass + macos_dock stops picom, forces kitty 1.0 & Mutara-MacSolid (zoom-enabled=false), preserves desktop-ui.conf
: > "${MOCK_LOG}"
cat > "${UI_CONF}" <<'EOF'
visual_style=glass
switcher_mode=live_preview
touchpad_gestures=true
desktop_layout=macos_dock
EOF
run_prof apply ram-saver --user-only
[[ "$(cat "${ACTIVE_PROF}")" == "ram-saver" ]] || fail "Expected active-profile=ram-saver"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/theme -s Mutara-Dark"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /theme -s Mutara-Dark"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfce4-notifyd -p /initial-opacity -s 1.0"
assert_contains "${MOCK_LOG}" "dconf write /net/launchpad/plank/docks/dock1/theme 'Mutara-MacSolid'"
assert_contains "${MOCK_LOG}" "dconf write /net/launchpad/plank/docks/dock1/zoom-enabled false"
assert_contains "${MOCK_LOG}" "waydroid session stop"
assert_contains "${UI_CONF}" "visual_style=glass"
assert_contains "${UI_CONF}" "switcher_mode=live_preview"
assert_contains "${UI_CONF}" "desktop_layout=macos_dock"
assert_contains "${MOCK_KITTY_DIR}/mutara-glass-active.conf" "background_opacity 1.0"
! grep -Fq ".xfce4-panel" "${MOCK_GTK3}/mutara-glass-active.css" || fail "ram-saver must deactivate GTK3 glass CSS"
assert_contains "${MOCK_QT5CT_CONF}" "stylesheets=${MOCK_QSS}/mutara-slate-dark.qss"
if grep -Fq "bluetooth" "${MOCK_LOG}"; then
  fail "mutara-profile --user-only must never touch or start bluetooth directly"
fi

# Verify mutara-profile install theme-macos-glass calls sysadmin helper install-theme macos-glass
THEME_HELPER_LOG="${SANDBOX}/theme-helper.log"
cat > "${SANDBOX}/theme-helper" <<EOF
#!/usr/bin/env bash
echo "\$*" >> "${THEME_HELPER_LOG}"
EOF
chmod +x "${SANDBOX}/theme-helper"
MUTARA_SYSADMIN_HELPER_BIN="${SANDBOX}/theme-helper" "${PROF_SCRIPT}" install theme-macos-glass
assert_contains "${THEME_HELPER_LOG}" "install-theme macos-glass"

# Symlinked qt5ct.conf must never be overwritten by sync-ui
SYM_TARGET="${SANDBOX}/sym-victim.conf"
printf 'DO_NOT_TOUCH\n' > "${SYM_TARGET}"
ln -sf "${SYM_TARGET}" "${SANDBOX}/qt5ct-symlink.conf"
PATH="${MOCK_BIN}:${PATH}" DISPLAY=":0" \
  MUTARA_TEST_SANDBOX="1" \
  MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
  MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
  MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
  MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
  MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
  MUTARA_QT5CT_CONF="${SANDBOX}/qt5ct-symlink.conf" \
  MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
  MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
  MUTARA_PICOM_BIN="${MOCK_BIN}/mock-picom" \
  MUTARA_PICOM_FORCE_XRENDER="1" \
  MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
  MUTARA_PLANK_BIN="/nonexistent/plank" \
  "${PROF_SCRIPT}" sync-ui
[[ "$(cat "${SYM_TARGET}")" == "DO_NOT_TOUCH" ]] || fail "sync-ui overwrote symlink target!"

: > "${MOCK_LOG}"
run_prof apply daily --user-only
[[ "$(cat "${ACTIVE_PROF}")" == "daily" ]] || fail "Expected active-profile=daily"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s false"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/theme -s Mutara-Glass"
assert_contains "${MOCK_GTK3}/mutara-glass-active.css" ".xfce4-panel"
if grep -Fq "waydroid" "${MOCK_LOG}" || grep -Fq "bluetooth" "${MOCK_LOG}"; then
  fail "Switching to daily mode must NEVER auto-start Waydroid or Bluetooth"
fi

# Review Focus #5 + Compositor Handoff: test_glx_vs_xrender_detection_and_cm_handoff
GLX_BIN="${SANDBOX}/glx-bin"
mkdir -p "${GLX_BIN}"
cp -a "${MOCK_BIN}/." "${GLX_BIN}/"
for sys_tool in env bash sh dirname basename mkdir cat grep awk sed tr head cmp cp mv rm chmod mktemp nohup sleep seq id cut; do
  if command -v "${sys_tool}" >/dev/null 2>&1; then
    ln -sf "$(command -v "${sys_tool}")" "${GLX_BIN}/${sys_tool}"
  fi
done
cat > "${UI_CONF}" <<'EOF'
visual_style=glass
switcher_mode=compact
touchpad_gestures=true
desktop_layout=mutara_top
EOF

# Case A0: xdpyinfo has GLX (like Xvfb/QEMU llvmpipe) and glxinfo is NOT installed -> must fail closed to picom-glass-xrender.conf
cat > "${GLX_BIN}/xdpyinfo" <<'EOF'
#!/usr/bin/env bash
printf 'number of extensions: 3\n    GLX\n    MIT-SHM\n    XInputExtension\n'
EOF
rm -f "${GLX_BIN}/glxinfo"
chmod +x "${GLX_BIN}/xdpyinfo"
: > "${MOCK_LOG}"
PATH="${GLX_BIN}" DISPLAY=":0" \
  MUTARA_TEST_SANDBOX="1" \
  MUTARA_DRI_GLOB="/nonexistent/renderD*" \
  MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
  MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
  MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
  MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
  MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
  MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" \
  MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
  MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
  MUTARA_PICOM_BIN="${GLX_BIN}/mock-picom" \
  MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
  MUTARA_PLANK_BIN="/nonexistent/plank" \
  "${PROF_SCRIPT}" sync-ui
sleep 0.05
assert_contains "${MOCK_LOG}" "picom --config ${MOCK_PICOM_DIR}/picom-glass-xrender.conf"

# Case A: xdpyinfo reports NO GLX -> must select picom-glass-xrender.conf without MUTARA_PICOM_FORCE_XRENDER
cat > "${GLX_BIN}/xdpyinfo" <<'EOF'
#!/usr/bin/env bash
printf 'number of extensions: 2\n    MIT-SHM\n    XInputExtension\n'
EOF
rm -f "${GLX_BIN}/glxinfo"
chmod +x "${GLX_BIN}/xdpyinfo"
: > "${MOCK_LOG}"
PATH="${GLX_BIN}:${PATH}" DISPLAY=":0" \
  MUTARA_TEST_SANDBOX="1" \
  MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
  MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
  MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
  MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
  MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
  MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" \
  MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
  MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
  MUTARA_PICOM_BIN="${GLX_BIN}/mock-picom" \
  MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
  MUTARA_PLANK_BIN="/nonexistent/plank" \
  "${PROF_SCRIPT}" sync-ui
assert_contains "${MOCK_LOG}" "picom --config ${MOCK_PICOM_DIR}/picom-glass-xrender.conf"

# Case B: xdpyinfo has GLX, glxinfo reports software llvmpipe -> must select picom-glass-xrender.conf
cat > "${GLX_BIN}/xdpyinfo" <<'EOF'
#!/usr/bin/env bash
printf 'number of extensions: 3\n    GLX\n    MIT-SHM\n    XInputExtension\n'
EOF
cat > "${GLX_BIN}/glxinfo" <<'EOF'
#!/usr/bin/env bash
printf 'Extended renderer info:\nOpenGL renderer string: llvmpipe (LLVM 15.0.7, 256 bits)\n'
EOF
chmod +x "${GLX_BIN}/xdpyinfo" "${GLX_BIN}/glxinfo"
: > "${MOCK_LOG}"
PATH="${GLX_BIN}:${PATH}" DISPLAY=":0" \
  MUTARA_TEST_SANDBOX="1" \
  MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
  MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
  MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
  MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
  MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
  MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" \
  MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
  MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
  MUTARA_PICOM_BIN="${GLX_BIN}/mock-picom" \
  MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
  MUTARA_PLANK_BIN="/nonexistent/plank" \
  "${PROF_SCRIPT}" sync-ui
assert_contains "${MOCK_LOG}" "picom --config ${MOCK_PICOM_DIR}/picom-glass-xrender.conf"

# Case C: hardware GPU + >64KB xdpyinfo output (regression guard against SIGPIPE under set -o pipefail!)
# + _NET_WM_CM_S0 handoff wait -> polls xprop until _NET_WM_CM_S0 clears, then launches picom-glass-glx.conf
XPROP_CNT_FILE="${SANDBOX}/xprop-cnt"
printf '0\n' > "${XPROP_CNT_FILE}"
cat > "${GLX_BIN}/xdpyinfo" <<'EOF'
#!/usr/bin/env bash
printf 'number of extensions: 30\n    GLX  (opcode: 152)\n'
for i in $(seq 1 3500); do
  printf '    DUMMY_EXTENSION_PADDING_LINE_%04d_ABCDEFGHIJKLMNOPQRSTUVWXYZ\n' "${i}"
done
EOF
cat > "${GLX_BIN}/glxinfo" <<'EOF'
#!/usr/bin/env bash
printf 'Extended renderer info:\nOpenGL renderer string: Mesa Intel(R) UHD Graphics 600 (GLK 2)\n'
EOF
cat > "${GLX_BIN}/xprop" <<EOF
#!/usr/bin/env bash
c=\$(cat "${XPROP_CNT_FILE}")
c=\$((c + 1))
echo "\${c}" > "${XPROP_CNT_FILE}"
echo "xprop_poll_\${c}" >> "${MOCK_LOG}"
if [[ "\${c}" -lt 2 ]]; then
  echo "_NET_WM_CM_S0(WINDOW): window id # 0x1400003"
else
  echo "_NET_WM_CM_S0:  not found."
fi
EOF
chmod +x "${GLX_BIN}/glxinfo" "${GLX_BIN}/xprop"
: > "${MOCK_LOG}"
PATH="${GLX_BIN}:${PATH}" DISPLAY=":0" \
  MUTARA_TEST_SANDBOX="1" \
  MUTARA_TEST_CM_HANDOFF="1" \
  MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  MUTARA_DESKTOP_UI_CONF="${UI_CONF}" \
  MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" \
  MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" \
  MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" \
  MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" \
  MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" \
  MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" \
  MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" \
  MUTARA_PICOM_BIN="${GLX_BIN}/mock-picom" \
  MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" \
  MUTARA_PLANK_BIN="/nonexistent/plank" \
  "${PROF_SCRIPT}" sync-ui
sleep 0.1
assert_contains "${MOCK_LOG}" "xprop_poll_1"
assert_contains "${MOCK_LOG}" "xprop_poll_2"
assert_contains "${MOCK_LOG}" "picom --config ${MOCK_PICOM_DIR}/picom-glass-glx.conf"
python3 - "${MOCK_LOG}" <<'PY'
import sys
from pathlib import Path
txt = Path(sys.argv[1]).read_text(encoding="utf-8")
assert txt.index("xprop_poll_2") < txt.index("picom --config"), txt
PY

echo "[4/5] Checking mutara-android & mutara-bluetooth wrappers..."
ANDROID_SCRIPT="${OVERLAY}/usr/local/bin/mutara-android"
BT_SCRIPT="${OVERLAY}/usr/local/bin/mutara-bluetooth"
assert_exec "${ANDROID_SCRIPT}"
assert_exec "${BT_SCRIPT}"

# When waydroid is NOT installed in PATH, install-apk must guide user cleanly & open Software & Updates on X11
NO_WD_BIN="${SANDBOX}/no-wd-bin"
mkdir -p "${NO_WD_BIN}"
ln -sf /usr/bin/env "${NO_WD_BIN}/env"
ln -sf /bin/bash "${NO_WD_BIN}/bash"
for tool in dirname basename mkdir cat grep printf sleep nohup; do
  if command -v "${tool}" >/dev/null 2>&1; then
    ln -sf "$(command -v "${tool}")" "${NO_WD_BIN}/${tool}"
  fi
done
cat > "${NO_WD_BIN}/mutara-control-center" <<EOF
#!/usr/bin/env bash
echo "cc \$*" >> "${MOCK_LOG}"
EOF
chmod +x "${NO_WD_BIN}/mutara-control-center"
touch "${SANDBOX}/sample.apk"
: > "${MOCK_LOG}"

OUT_MSG="$(PATH="${NO_WD_BIN}" DISPLAY=":0" "${ANDROID_SCRIPT}" install-apk "${SANDBOX}/sample.apk" 2>&1)"
echo "${OUT_MSG}" | grep -Fqi "Software & Updates" || fail "Expected actionable Software & Updates notice when Waydroid absent, got: ${OUT_MSG}"
sleep 0.2
assert_contains "${MOCK_LOG}" "cc --page software-updates"

# Hermetic XFCE X11 + Cage + Waydroid lifecycle test (WAYLAND_DISPLAY unset on X11!):
# - Mock waydroid fails if WAYLAND_DISPLAY is unset on show-full-ui / session start
# - Mock waydroid exits immediately (0) if show-full-ui is called AFTER session is already RUNNING
# - Mock app install requires session RUNNING and generates waydroid.*.desktop
WD_X11_BIN="${SANDBOX}/wd-x11-bin"
WD_X11_HOME="${SANDBOX}/wd-home"
WD_X11_RUN="${SANDBOX}/wd-runtime"
WD_STATE="${SANDBOX}/wd-session-state"
WD_CALLS="${SANDBOX}/wd-calls.log"
FAKE_WD_CFG="${SANDBOX}/waydroid.cfg"
mkdir -p "${WD_X11_BIN}" "${WD_X11_HOME}/.local/share/applications" "${WD_X11_RUN}"
printf 'STOPPED\n' > "${WD_STATE}"
printf '[waydroid]\n' > "${FAKE_WD_CFG}"
: > "${WD_CALLS}"

cat > "${WD_X11_BIN}/mock-helper" <<EOF
#!/usr/bin/env bash
echo "helper \$*" >> "${WD_CALLS}"
exit 0
EOF
cat > "${WD_X11_BIN}/pkexec" <<EOF
#!/usr/bin/env bash
echo "pkexec \$*" >> "${WD_CALLS}"
exit 126
EOF
chmod +x "${WD_X11_BIN}/pkexec"
cat > "${WD_X11_BIN}/cage" <<EOF
#!/usr/bin/env bash
echo "cage \$*" >> "${WD_CALLS}"
while [[ "\$#" -gt 0 && "\$1" != "--" ]]; do shift; done
[[ "\${1:-}" == "--" ]] && shift
export WAYLAND_DISPLAY="wayland-mutara-0"
touch "${WD_X11_RUN}/wayland-mutara-0"
exec "\$@"
EOF
cat > "${WD_X11_BIN}/waydroid" <<EOF
#!/usr/bin/env bash
echo "waydroid \$* (WL=\${WAYLAND_DISPLAY:-})" >> "${WD_CALLS}"
case "\${1:-}" in
  status)
    echo "Session:\t\$(cat "${WD_STATE}")"
    ;;
  session)
    if [[ "\${2:-}" == "stop" ]]; then
      echo "STOPPED" > "${WD_STATE}"
      exit 0
    fi
    if [[ -z "\${WAYLAND_DISPLAY:-}" ]]; then
      echo "Wayland socket doesn't exist" >&2
      exit 1
    fi
    echo "RUNNING" > "${WD_STATE}"
    sleep 0.5
    ;;
  show-full-ui)
    if [[ -z "\${WAYLAND_DISPLAY:-}" ]]; then
      echo "Wayland socket doesn't exist" >&2
      exit 1
    fi
    if [[ "\$(cat "${WD_STATE}")" == "RUNNING" ]]; then
      # Reproduces upstream Waydroid: immediately returns 0 if session already RUNNING!
      echo "PREMATURE_SHOW_FULL_UI_EXIT" >> "${WD_CALLS}"
      exit 0
    fi
    echo "RUNNING" > "${WD_STATE}"
    echo "BLOCKING_FULL_UI_SESSION_OK" >> "${WD_CALLS}"
    sleep 0.5
    ;;
  app)
    if [[ "\${2:-}" == "install" ]]; then
      [[ "\$(cat "${WD_STATE}")" == "RUNNING" ]] || { echo "Session not running" >&2; exit 1; }
      cat > "${WD_X11_HOME}/.local/share/applications/waydroid.com.example.demo.desktop" <<'DESK'
[Desktop Entry]
Type=Application
Name=Demo Android App
Exec=waydroid app launch com.example.demo
DESK
      exit 0
    elif [[ "\${2:-}" == "launch" ]]; then
      [[ "\$(cat "${WD_STATE}")" == "RUNNING" ]] || exit 1
      exit 0
    fi
    ;;
esac
EOF
chmod +x "${WD_X11_BIN}/mock-helper" "${WD_X11_BIN}/cage" "${WD_X11_BIN}/waydroid"

# 4a. mutara-android launch on X11 (WAYLAND_DISPLAY unset, Cage fallback) must block via `cage -d -- waydroid show-full-ui` without premature exit or /tmp log
rm -f /tmp/mutara-waydroid-session.log
env -u WAYLAND_DISPLAY MUTARA_ANDROID_X11_BRIDGE=cage PATH="${WD_X11_BIN}:${PATH}" HOME="${WD_X11_HOME}" XDG_RUNTIME_DIR="${WD_X11_RUN}" \
  DISPLAY=":0" MUTARA_SYSADMIN_HELPER_BIN="${WD_X11_BIN}/mock-helper" MUTARA_WAYDROID_CFG_PATH="${FAKE_WD_CFG}" \
  "${ANDROID_SCRIPT}" launch
assert_contains "${WD_CALLS}" "BLOCKING_FULL_UI_SESSION_OK"
if grep -Fq "PREMATURE_SHOW_FULL_UI_EXIT" "${WD_CALLS}"; then
  fail "mutara-android launch triggered premature show-full-ui exit inside cage!"
fi
[[ ! -e /tmp/mutara-waydroid-session.log ]] || fail "mutara-android must not write predictable /tmp/mutara-waydroid-session.log"

# 4b. mutara-android install-apk on X11 (WAYLAND_DISPLAY unset, session initially STOPPED) must auto-start bridge + install APK + rewrite Whisker .desktop with Utility category
printf 'STOPPED\n' > "${WD_STATE}"
rm -f "${WD_X11_RUN}/wayland-mutara-0"
: > "${WD_CALLS}"
env -u WAYLAND_DISPLAY MUTARA_ANDROID_X11_BRIDGE=cage PATH="${WD_X11_BIN}:${PATH}" HOME="${WD_X11_HOME}" XDG_RUNTIME_DIR="${WD_X11_RUN}" \
  DISPLAY=":0" MUTARA_SYSADMIN_HELPER_BIN="${WD_X11_BIN}/mock-helper" MUTARA_WAYDROID_CFG_PATH="${FAKE_WD_CFG}" \
  "${ANDROID_SCRIPT}" install-apk "${SANDBOX}/sample.apk"
assert_contains "${WD_CALLS}" "waydroid app install ${SANDBOX}/sample.apk"
assert_contains "${WD_X11_HOME}/.local/share/applications/waydroid.com.example.demo.desktop" \
  "Exec=/usr/local/bin/mutara-android launch-app com.example.demo"
assert_contains "${WD_X11_HOME}/.local/share/applications/waydroid.com.example.demo.desktop" \
  "Utility;"

# 4c. mutara-profile Polkit exit 126 notice + offline pre-bundled agy check + mutara-bluetooth adapters
CAT_126="${SANDBOX}/helper-126"
cat > "${CAT_126}" <<'EOF'
#!/usr/bin/env bash
exit 126
EOF
chmod +x "${CAT_126}"
set +e
PROF_126_OUT="$(PATH="${MOCK_BIN}:${PATH}" DISPLAY=":0" MUTARA_TEST_SANDBOX="1" MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" MUTARA_DESKTOP_UI_CONF="${UI_CONF}" MUTARA_DESIGN_SHARE_DIR="${MOCK_DESIGN}" MUTARA_GTK3_CONFIG_DIR="${MOCK_GTK3}" MUTARA_GTK4_CONFIG_DIR="${MOCK_GTK4}" MUTARA_QT5CT_QSS_DIR="${MOCK_QSS}" MUTARA_QT5CT_CONF="${MOCK_QT5CT_CONF}" MUTARA_KITTY_CONFIG_DIR="${MOCK_KITTY_DIR}" MUTARA_PICOM_CONFIG_DIR="${MOCK_PICOM_DIR}" MUTARA_PICOM_BIN="${MOCK_BIN}/mock-picom" MUTARA_PLANK_CONFIG_DIR="${MOCK_PLANK_CFG}" MUTARA_PLANK_BIN="/nonexistent/plank" MUTARA_SYSADMIN_HELPER_BIN="${CAT_126}" "${PROF_SCRIPT}" apply ram-saver 2>&1)"
PROF_126_RC=$?
set -e
[[ "${PROF_126_RC}" -eq 126 ]] || fail "Expected mutara-profile to preserve exit 126 on Polkit dismissal (got ${PROF_126_RC})"
echo "${PROF_126_OUT}" | grep -Fqi "User-session" || fail "Expected User-session confirmation on Polkit exit 126, got: ${PROF_126_OUT}"

mkdir -p "${WD_X11_HOME}/.local/bin"
printf '#!/bin/sh\necho 2.0.0\n' > "${WD_X11_HOME}/.local/bin/agy"
chmod +x "${WD_X11_HOME}/.local/bin/agy"
HOME="${WD_X11_HOME}" "${PROF_SCRIPT}" install dev-agy | grep -Fqi "already installed" \
  || fail "mutara-profile install dev-agy must succeed offline when agy binary is already present"
grep -Fq "adapters)" "${BT_SCRIPT}" || fail "mutara-bluetooth must support 'adapters' subcommand for blueman-adapters.desktop"
grep -Fq "blueman-manager" "${BT_SCRIPT}" || fail "mutara-bluetooth off must also close blueman-manager"

echo "[5/5] Checking VivoBook touchpad, backlight udev, Bluetooth zero-autostart, shortcuts, MIME .apk & 0.3.0 metadata..."
TOUCHPAD_CONF="${OVERLAY}/etc/X11/xorg.conf.d/40-mutara-touchpad.conf"
TOUCHPAD_RULES="${OVERLAY}/etc/udev/rules.d/70-mutara-touchpad-gesture.rules"
BACKLIGHT_RULES="${OVERLAY}/etc/udev/rules.d/90-mutara-backlight.rules"
BT_MAIN_CONF="${OVERLAY}/etc/bluetooth/main.conf"
BLUEMAN_AUTO="${OVERLAY}/etc/skel/.config/autostart/blueman.desktop"
XFWM4_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfwm4.xml"
NOTIFYD_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-notifyd.xml"
SHORTCUTS_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml"
MIMEAPPS="${OVERLAY}/etc/skel/.config/mimeapps.list"
APK_DESKTOP="${OVERLAY}/usr/share/applications/mutara-apk-installer.desktop"
PERF_SH="${OVERLAY}/etc/profile.d/mutara-perf.sh"
OS_REL="${OVERLAY}/usr/lib/os-release"
LSB_REL="${OVERLAY}/etc/lsb-release"

assert_file "${TOUCHPAD_CONF}"
assert_contains "${TOUCHPAD_CONF}" 'Option "Tapping" "on"'
assert_contains "${TOUCHPAD_CONF}" 'Option "NaturalScrolling" "true"'
assert_contains "${TOUCHPAD_CONF}" 'Option "DisableWhileTyping" "true"'

assert_file "${TOUCHPAD_RULES}"
assert_contains "${TOUCHPAD_RULES}" 'ENV{ID_INPUT_TOUCHPAD}=="1"'
assert_contains "${TOUCHPAD_RULES}" 'TAG+="uaccess"'
! grep -Fq "ID_INPUT_KEYBOARD" "${TOUCHPAD_RULES}" || fail "Touchpad udev rule must never reference keyboard devices"

assert_file "${XFWM4_XML}"
assert_contains "${XFWM4_XML}" '<property name="use_compositing" type="bool" value="false"/>'
assert_contains "${XFWM4_XML}" '<property name="scroll_workspaces" type="bool" value="false"/>'
assert_file "${NOTIFYD_XML}"
assert_contains "${NOTIFYD_XML}" '<property name="initial-opacity" type="double" value="1.0"/>'

assert_file "${BACKLIGHT_RULES}"
assert_contains "${BACKLIGHT_RULES}" 'SUBSYSTEM=="backlight"'
assert_contains "${BACKLIGHT_RULES}" 'video'

assert_file "${BT_MAIN_CONF}"
assert_contains "${BT_MAIN_CONF}" 'AutoEnable=false'

assert_file "${BLUEMAN_AUTO}"
assert_contains "${BLUEMAN_AUTO}" 'Hidden=true'

assert_file "${SHORTCUTS_XML}"
python3 - "${SHORTCUTS_XML}" <<'PY'
import sys
import xml.etree.ElementTree as ET
tree = ET.parse(sys.argv[1])
root = tree.getroot()
cmds = {
    p.attrib.get("name"): p.attrib.get("value")
    for p in root.findall("./property[@name='commands']/property[@name='custom']/property")
}
xfwm = {
    p.attrib.get("name"): p.attrib.get("value")
    for p in root.findall("./property[@name='xfwm4']/property[@name='custom']/property")
}
assert "Super_L" not in cmds, cmds
assert cmds.get("<Super>d") == "mutara-osd --toggle-desktop", cmds
assert cmds.get("<Alt>F1") == "mutara-osd --app-menu", cmds
assert cmds.get("<Primary><Alt>t") == "kitty", cmds
assert cmds.get("<Super>Return") == "kitty", cmds
assert cmds.get("XF86MonBrightnessUp") == "mutara-osd --brightness-up", cmds
assert cmds.get("XF86MonBrightnessDown") == "mutara-osd --brightness-down", cmds
assert "<Super>d" not in xfwm, xfwm
assert "<Super>Tab" not in xfwm, xfwm
assert "<Alt>Tab" not in xfwm, xfwm
assert "<Alt><Shift>Tab" not in xfwm, xfwm
assert xfwm.get("<Primary><Alt>d") == "show_desktop_key", xfwm
assert xfwm.get("<Alt>F4") == "close_window_key", xfwm
assert xfwm.get("<Super>Left") == "tile_left_key", xfwm
assert xfwm.get("<Super>Right") == "tile_right_key", xfwm
assert xfwm.get("<Super>Up") == "maximize_window_key", xfwm
assert xfwm.get("<Super>Down") == "tile_down_key", xfwm
assert xfwm.get("<Super>KP_Up") == "tile_up_key", xfwm
assert xfwm.get("<Super>KP_Down") == "tile_down_key", xfwm
PY
assert_contains "${SHORTCUTS_XML}" '&lt;Primary&gt;&lt;Shift&gt;Escape'
assert_contains "${SHORTCUTS_XML}" 'mutara-control-center --page task-manager'
assert_contains "${SHORTCUTS_XML}" 'mutara-control-center --page software-updates'

NM_AUTO="${OVERLAY}/etc/skel/.config/autostart/nm-applet.desktop"
GEO_AUTO="${OVERLAY}/etc/skel/.config/autostart/geoclue-demo-agent.desktop"
KDE_ETC="${OVERLAY}/etc/xdg/kdeglobals"
KDE_SKEL="${OVERLAY}/etc/skel/.config/kdeglobals"
QT5CT_SKEL="${OVERLAY}/etc/skel/.config/qt5ct/qt5ct.conf"
assert_file "${NM_AUTO}"
assert_contains "${NM_AUTO}" 'Hidden=true'
assert_file "${GEO_AUTO}"
assert_contains "${GEO_AUTO}" 'Hidden=true'
assert_file "${KDE_ETC}"
assert_contains "${KDE_ETC}" 'Theme=Mutara-Icons'
assert_contains "${KDE_ETC}" 'widgetStyle=Breeze'
assert_contains "${KDE_ETC}" 'TerminalApplication=kitty'
assert_contains "${KDE_ETC}" 'TerminalService=kitty.desktop'
assert_file "${KDE_SKEL}"
assert_contains "${KDE_SKEL}" 'Theme=Mutara-Icons'
assert_contains "${KDE_SKEL}" 'widgetStyle=Breeze'
assert_contains "${KDE_SKEL}" 'BackgroundNormal=59,130,246'
assert_contains "${KDE_SKEL}" 'TerminalApplication=kitty'
assert_contains "${KDE_SKEL}" 'TerminalService=kitty.desktop'
assert_file "${QT5CT_SKEL}"
assert_contains "${QT5CT_SKEL}" 'icon_theme=Mutara-Icons'
assert_contains "${QT5CT_SKEL}" 'style=Breeze'
assert_contains "${QT5CT_SKEL}" 'stylesheets=/usr/share/qt5ct/qss/mutara-slate-dark.qss'

DOLPHIN_SKEL="${OVERLAY}/etc/skel/.config/dolphinrc"
DOLPHIN_WRAP="${OVERLAY}/usr/local/bin/dolphin"
PORTALS_CONF="${OVERLAY}/usr/share/xdg-desktop-portal/xfce-portals.conf"
MUTARA_APT_LIST="${OVERLAY}/etc/apt/sources.list.d/mutara.list"
ZSHRC_SKEL="${OVERLAY}/etc/skel/.zshrc"
assert_file "${DOLPHIN_SKEL}"
assert_contains "${DOLPHIN_SKEL}" 'ShowToolTips=true'
assert_contains "${DOLPHIN_SKEL}" 'ffmpegthumbs'
assert_exec "${DOLPHIN_WRAP}"
assert_contains "${DOLPHIN_WRAP}" 'libmutara-dolphin-places-tip.so'
assert_file "${PORTALS_CONF}"
assert_contains "${PORTALS_CONF}" 'default=gtk'
assert_file "${MUTARA_APT_LIST}"
assert_contains "${MUTARA_APT_LIST}" 'https://apt.mutaras.my.id'
assert_file "${ZSHRC_SKEL}"
assert_contains "${ZSHRC_SKEL}" 'menu select'
assert_contains "${ZSHRC_SKEL}" 'backward-kill-word'

LP_DESKTOP="${OVERLAY}/usr/share/applications/mutara-launchpad.desktop"
KITTY_HELPER="${OVERLAY}/usr/share/xfce4/helpers/kitty.desktop"
HELPERS_RC="${OVERLAY}/etc/skel/.config/xfce4/helpers.rc"
WHISKER_RC="${OVERLAY}/etc/skel/.config/xfce4/panel/whiskermenu-1.rc"
assert_file "${LP_DESKTOP}"
assert_contains "${LP_DESKTOP}" 'Exec=mutara-osd --launchpad'
assert_contains "${LP_DESKTOP}" 'NoDisplay=true'
assert_file "${KITTY_HELPER}"
assert_contains "${KITTY_HELPER}" 'X-XFCE-Binaries=kitty;'
assert_contains "${KITTY_HELPER}" 'X-XFCE-Category=TerminalEmulator'
assert_file "${HELPERS_RC}"
assert_contains "${HELPERS_RC}" 'FileManager=custom-FileManager'
assert_contains "${HELPERS_RC}" 'TerminalEmulator=kitty'
assert_file "${WHISKER_RC}"
assert_contains "${WHISKER_RC}" 'kitty.desktop'
! grep -Fq "xfce4-terminal" "${WHISKER_RC}" || fail "whiskermenu-1.rc must not reference xfce4-terminal"

assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'kitty'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'picom'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'mesa-utils'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'x11-utils'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'xdg-desktop-portal-gnome'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'thunar'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'kde-style-breeze'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'xdg-desktop-portal-gtk'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'libnotify-bin'
assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" 'ffmpegthumbs'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'mesa-utils'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'x11-utils'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'mutara-tinydroid-view'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'libmutara-dolphin-places-tip.so'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'xdg-desktop-portal-gnome'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'thunar'
assert_contains "${REPO_ROOT}/scripts/04-apply-design-system.sh" 'mutara-tinydroid'
assert_contains "${REPO_ROOT}/scripts/04-apply-design-system.sh" 'MutaraOS 0.5.0 LTS'
assert_contains "${REPO_ROOT}/scripts/04-apply-design-system.sh" 'UseIn=gnome;xfce;'
assert_contains "${REPO_ROOT}/tests/test_rootfs_audit.sh" 'mesa-utils'
assert_contains "${REPO_ROOT}/tests/test_rootfs_audit.sh" 'x11-utils'
assert_contains "${REPO_ROOT}/tests/test_rootfs_audit.sh" 'VERSION_ID="0.5.0"'
assert_contains "${REPO_ROOT}/tests/test_rootfs_audit.sh" 'mutara-tinydroid-view'
assert_contains "${REPO_ROOT}/tests/test_rootfs_audit.sh" 'libmutara-dolphin-places-tip.so'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'libwebkit2gtk-4.1-0'
assert_contains "${REPO_ROOT}/scripts/03-build-apps-in-chroot.sh" 'libllvm13'
assert_contains "${REPO_ROOT}/scripts/05-pack-iso.sh" 'mutara-os-0.5.0-amd64.iso'
assert_contains "${REPO_ROOT}/scripts/05-pack-iso.sh" '1910000000'
assert_contains "${REPO_ROOT}/tests/test_iso_verify.sh" 'mutara-os-0.5.0-amd64.iso'
assert_contains "${REPO_ROOT}/tests/test_iso_verify.sh" '2136997888'
assert_exec "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh"
assert_exec "${REPO_ROOT}/scripts/apply-live-v050.sh"
assert_contains "${REPO_ROOT}/scripts/apply-live-v050.sh" '/opt/tinydroid'
! grep -Fq "/opt/mutara-tinydroid" "${REPO_ROOT}/scripts/apply-live-v050.sh" \
  || fail "apply-live-v050.sh must install TinyDroid to /opt/tinydroid (no /opt/mutara-tinydroid split-brain)"
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" 'usr/share/mutara/branding'
assert_contains "${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-profile" 'gtk-3.0/gtk/gtk.h'
assert_contains "${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-profile" 'lzma.h'

PANEL_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml"
POWER_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-power-manager.xml"
OSD_AUTO="${OVERLAY}/etc/xdg/autostart/mutara-osd.desktop"
UI_SYNC_AUTO="${OVERLAY}/etc/xdg/autostart/mutara-ui-sync.desktop"
PICOM_SKEL_AUTO="${OVERLAY}/etc/skel/.config/autostart/picom.desktop"
assert_file "${PANEL_XML}"
assert_contains "${PANEL_XML}" '<property name="show-notifications" type="bool" value="false"/>'
assert_file "${POWER_XML}"
assert_contains "${POWER_XML}" '<property name="show-brightness-popup" type="bool" value="false"/>'
assert_contains "${POWER_XML}" '<property name="handle-brightness-keys" type="bool" value="false"/>'
assert_file "${OSD_AUTO}"
assert_contains "${OSD_AUTO}" 'Exec=mutara-osd --daemon'
assert_file "${UI_SYNC_AUTO}"
assert_contains "${UI_SYNC_AUTO}" 'Exec=/usr/local/bin/mutara-profile sync-ui'
assert_file "${PICOM_SKEL_AUTO}"
assert_contains "${PICOM_SKEL_AUTO}" 'Hidden=true'
make -C "${REPO_ROOT}/apps/mutara-osd" test

assert_file "${MIMEAPPS}"
assert_contains "${MIMEAPPS}" 'application/vnd.android.package-archive=mutara-apk-launcher.desktop;mutara-apk-installer.desktop;'
assert_contains "${MIMEAPPS}" 'application/vnd.debian.binary-package=org.mutara.AppCenter.desktop;'
assert_contains "${MIMEAPPS}" 'application/zip=org.gnome.FileRoller.desktop;'
assert_contains "${MIMEAPPS}" 'image/png=org.xfce.ristretto.desktop;'
assert_file "${APK_DESKTOP}"
assert_contains "${APK_DESKTOP}" '/usr/local/bin/mutara-android install-apk %f'

assert_file "${PERF_SH}"
assert_contains "${PERF_SH}" '.cargo/bin'
assert_contains "${PERF_SH}" '.local/bin'

assert_contains "${OS_REL}" 'VERSION_ID="0.5.0"'
assert_contains "${OS_REL}" 'PRETTY_NAME="MutaraOS 0.5.0"'
assert_contains "${LSB_REL}" 'DISTRIB_RELEASE=0.5.0'

RTW88_CONF="${OVERLAY}/etc/modprobe.d/70-mutara-rtw88.conf"
WIFI_PS_CONF="${OVERLAY}/etc/NetworkManager/conf.d/70-mutara-wifi-powersave.conf"
IWD_MAIN_CONF="${OVERLAY}/etc/iwd/main.conf"
RTW_FW_BIN="${OVERLAY}/usr/lib/firmware/rtw88/rtw8821c_fw.bin"
CAL_GRUB_CONF="${OVERLAY}/etc/calamares/modules/grubcfg.conf"

assert_file "${RTW88_CONF}"
assert_contains "${RTW88_CONF}" 'options rtw88_pci disable_aspm=y'
assert_contains "${RTW88_CONF}" 'options rtw88_core disable_lps_deep=y'

assert_file "${IWD_MAIN_CONF}"
assert_contains "${IWD_MAIN_CONF}" 'EnableNetworkConfiguration=false'
assert_contains "${IWD_MAIN_CONF}" 'AddressRandomization=disabled'
assert_contains "${IWD_MAIN_CONF}" '[DriverQuirks]'
assert_contains "${IWD_MAIN_CONF}" 'PowerSaveDisable=*'

assert_file "${WIFI_PS_CONF}"
assert_contains "${WIFI_PS_CONF}" 'wifi.backend=iwd'
assert_contains "${WIFI_PS_CONF}" 'wifi.scan-rand-mac-address=no'
assert_contains "${WIFI_PS_CONF}" 'wifi.powersave = 2'

assert_file "${RTW_FW_BIN}"
python3 - "${RTW_FW_BIN}" <<'PY'
import struct, sys
b = open(sys.argv[1], "rb").read()
sig, _cat, _fn, ver, sub = struct.unpack_from("<HBBHB", b, 0)
assert sig == 0x8821, f"Unexpected rtw8821c_fw.bin magic: 0x{sig:04x}"
assert (ver, sub) >= (24, 11), f"Expected rtw8821c_fw.bin >= 24.11, got {ver}.{sub}"
PY

assert_file "${CAL_GRUB_CONF}"
assert_contains "${CAL_GRUB_CONF}" 'intel_idle.max_cstate=1'
assert_contains "${CAL_GRUB_CONF}" 'i915.enable_psr=0'
assert_contains "${CAL_GRUB_CONF}" 'i915.enable_fbc=0'
assert_contains "${CAL_GRUB_CONF}" 'nvme_core.default_ps_max_latency_us=0'
assert_contains "${CAL_GRUB_CONF}" 'pcie_aspm.policy=performance'
if grep -Fq "pcie_aspm=off" "${CAL_GRUB_CONF}"; then
  fail "Calamares grubcfg.conf must use pcie_aspm.policy=performance instead of pcie_aspm=off (preserves ACPI _OSC PCIe control)"
fi

DCONF_PROFILE="${OVERLAY}/etc/dconf/profile/user"
DCONF_DARK="${OVERLAY}/etc/dconf/db/local.d/00-mutara-dark"
XSETTINGS_XML="${OVERLAY}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xsettings.xml"

assert_file "${DCONF_PROFILE}"
assert_contains "${DCONF_PROFILE}" 'system-db:local'
assert_file "${DCONF_DARK}"
assert_contains "${DCONF_DARK}" "color-scheme='prefer-dark'"
assert_contains "${DCONF_DARK}" "gtk-theme='Mutara-Dark'"
assert_file "${XSETTINGS_XML}"
assert_contains "${XSETTINGS_XML}" '<property name="ApplicationPreferDarkTheme" type="bool" value="true"/>'

SKEL_ZSHRC="${OVERLAY}/etc/skel/.zshrc"
APPLY_LIVE="${REPO_ROOT}/scripts/apply-live-v050.sh"
assert_file "${SKEL_ZSHRC}"
assert_contains "${SKEL_ZSHRC}" "--logo-type kitty-direct"
assert_contains "${SKEL_ZSHRC}" "--logo-width 20 --logo-height 10"
assert_contains "${SKEL_ZSHRC}" "╰─"
assert_contains "${APPLY_LIVE}" ".local/bin/dolphin"
assert_contains "${APPLY_LIVE}" "org.kde.dolphin.desktop"
assert_contains "${APPLY_LIVE}" "icon-cache.kcache"
assert_contains "${APPLY_LIVE}" ".config/fastfetch/config.jsonc"
assert_contains "${APPLY_LIVE}" ".config/autostart/mutara-osd.desktop"
assert_contains "${APPLY_LIVE}" "70-mutara-wifi-powersave-off"
assert_contains "${APPLY_LIVE}" "zz-mutara-wifi-powersave.conf"
assert_contains "${APPLY_LIVE}" "set power_save off"
assert_contains "${APPLY_LIVE}" "xfce4-keyboard-shortcuts"
assert_contains "${APPLY_LIVE}" "daemon-reload"

WIFI_DISPATCHER="${OVERLAY}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off"
WIFI_ZZ_CONF="${OVERLAY}/etc/NetworkManager/conf.d/zz-mutara-wifi-powersave.conf"
assert_exec "${WIFI_DISPATCHER}"
sh -n "${WIFI_DISPATCHER}"
assert_contains "${WIFI_DISPATCHER}" 'set power_save off'
assert_contains "${WIFI_DISPATCHER}" 'wireless'
assert_file "${WIFI_ZZ_CONF}"
assert_contains "${WIFI_ZZ_CONF}" 'wifi.powersave = 2'

# Behavioral test for NetworkManager wifi powersave dispatcher
DISP_MOCK_NET="${SANDBOX}/sys-net"
DISP_LOG="${SANDBOX}/dispatcher.log"
mkdir -p "${DISP_MOCK_NET}/wlan9/wireless" "${DISP_MOCK_NET}/eth0"
cat > "${MOCK_BIN}/mock-iw" <<EOF
#!/usr/bin/env bash
echo "iw \$*" >> "${DISP_LOG}"
EOF
chmod +x "${MOCK_BIN}/mock-iw"
: > "${DISP_LOG}"
MUTARA_SYS_NET_DIR="${DISP_MOCK_NET}" MUTARA_IW_BIN="${MOCK_BIN}/mock-iw" "${WIFI_DISPATCHER}" wlan9 up
MUTARA_SYS_NET_DIR="${DISP_MOCK_NET}" MUTARA_IW_BIN="${MOCK_BIN}/mock-iw" "${WIFI_DISPATCHER}" wlan9 dhcp4-change
MUTARA_SYS_NET_DIR="${DISP_MOCK_NET}" MUTARA_IW_BIN="${MOCK_BIN}/mock-iw" "${WIFI_DISPATCHER}" wlan9 down
MUTARA_SYS_NET_DIR="${DISP_MOCK_NET}" MUTARA_IW_BIN="${MOCK_BIN}/mock-iw" "${WIFI_DISPATCHER}" eth0 up
[[ "$(wc -l < "${DISP_LOG}")" -eq 2 ]] || fail "Dispatcher must trigger only on wireless up/dhcp4-change (got $(wc -l < "${DISP_LOG}") calls)"
assert_contains "${DISP_LOG}" "iw dev wlan9 set power_save off"

assert_contains "${REPO_ROOT}/scripts/02-debloat-and-base.sh" ' iw '
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" '70-mutara-wifi-powersave-off'
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" 'zz-mutara-wifi-powersave.conf'
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" ', iw'
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" 'mutara-osd.desktop'
assert_contains "${REPO_ROOT}/scripts/build-mutara-desktop-deb.sh" 'set power_save off'

cmp -s "${PROF_SCRIPT}" "${REPO_ROOT}/apps/mutara-control-center/packaging/ota-desktop/mutara-profile" \
  || fail "OTA mutara-profile copy drifted from rootfs-overlay/usr/local/bin/mutara-profile"

# Behavioral test: mutara-profile sync-ui purges stale ~/.config/autostart/mutara-osd.desktop & auto-heals missing daemon
MOCK_AUTOSTART="${SANDBOX}/user-autostart"
mkdir -p "${MOCK_AUTOSTART}"
cat > "${MOCK_AUTOSTART}/mutara-osd.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Exec=/home/mukti/.local/bin/mutara-osd --daemon
EOF
cat > "${MOCK_BIN}/mock-mutara-osd" <<EOF
#!/usr/bin/env bash
echo "mutara-osd \$*" >> "${MOCK_LOG}"
EOF
cat > "${MOCK_BIN}/pgrep" <<'EOF'
#!/usr/bin/env bash
if [[ "${MOCK_PGREP_ALIVE:-0}" == "1" ]]; then
  echo "9999"
  exit 0
fi
exit 1
EOF
chmod +x "${MOCK_BIN}/mock-mutara-osd" "${MOCK_BIN}/pgrep"

: > "${MOCK_LOG}"
MUTARA_USER_AUTOSTART_DIR="${MOCK_AUTOSTART}" \
  MUTARA_TEST_OSD_AUTOSTART="1" \
  MUTARA_OSD_BIN="${MOCK_BIN}/mock-mutara-osd" \
  MOCK_PGREP_ALIVE="0" \
  run_prof sync-ui
sleep 0.05
[[ ! -e "${MOCK_AUTOSTART}/mutara-osd.desktop" ]] || fail "sync-ui must purge stale autostart pointing to ~/.local/bin/mutara-osd"
assert_contains "${MOCK_LOG}" "mutara-osd --daemon"

: > "${MOCK_LOG}"
cat > "${MOCK_AUTOSTART}/mutara-osd.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Exec=/usr/local/bin/custom-osd --daemon
EOF
MUTARA_USER_AUTOSTART_DIR="${MOCK_AUTOSTART}" \
  MUTARA_TEST_OSD_AUTOSTART="1" \
  MUTARA_OSD_BIN="${MOCK_BIN}/mock-mutara-osd" \
  MOCK_PGREP_ALIVE="1" \
  run_prof sync-ui
sleep 0.05
assert_file "${MOCK_AUTOSTART}/mutara-osd.desktop"
assert_contains "${MOCK_LOG}" "mutara-osd --reload-config"

SYM_AUTO="${SANDBOX}/sym-autostart-target.desktop"
printf 'Exec=/home/mukti/.local/bin/mutara-osd --daemon\n' > "${SYM_AUTO}"
ln -sf "${SYM_AUTO}" "${MOCK_AUTOSTART}/mutara-osd.desktop"
MUTARA_USER_AUTOSTART_DIR="${MOCK_AUTOSTART}" run_prof sync-ui
assert_contains "${SYM_AUTO}" "mutara-osd --daemon"

echo "ALL v0.3.0 OVERLAY & SCRIPT TESTS PASSED."
