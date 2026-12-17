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

PATH="${MOCK_BIN}:${PATH}" DISPLAY=":0" MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  "${PROF_SCRIPT}" apply ram-saver --user-only

[[ "$(cat "${ACTIVE_PROF}")" == "ram-saver" ]] || fail "Expected active-profile=ram-saver"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s false"
assert_contains "${MOCK_LOG}" "waydroid session stop"
if grep -Fq "bluetooth" "${MOCK_LOG}"; then
  fail "mutara-profile --user-only must never touch or start bluetooth directly"
fi

: > "${MOCK_LOG}"
PATH="${MOCK_BIN}:${PATH}" DISPLAY=":0" MUTARA_ACTIVE_PROFILE_FILE="${ACTIVE_PROF}" \
  "${PROF_SCRIPT}" apply daily --user-only

[[ "$(cat "${ACTIVE_PROF}")" == "daily" ]] || fail "Expected active-profile=daily"
assert_contains "${MOCK_LOG}" "xfconf-query -c xfwm4 -p /general/use_compositing -s true"
if grep -Fq "waydroid" "${MOCK_LOG}" || grep -Fq "bluetooth" "${MOCK_LOG}"; then
  fail "Switching to daily mode must NEVER auto-start Waydroid or Bluetooth"
fi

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

echo "[5/5] Checking VivoBook touchpad, backlight udev, Bluetooth zero-autostart, shortcuts, MIME .apk & 0.3.0 metadata..."
TOUCHPAD_CONF="${OVERLAY}/etc/X11/xorg.conf.d/40-mutara-touchpad.conf"
BACKLIGHT_RULES="${OVERLAY}/etc/udev/rules.d/90-mutara-backlight.rules"
BT_MAIN_CONF="${OVERLAY}/etc/bluetooth/main.conf"
BLUEMAN_AUTO="${OVERLAY}/etc/skel/.config/autostart/blueman.desktop"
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

assert_file "${BACKLIGHT_RULES}"
assert_contains "${BACKLIGHT_RULES}" 'SUBSYSTEM=="backlight"'
assert_contains "${BACKLIGHT_RULES}" 'video'

assert_file "${BT_MAIN_CONF}"
assert_contains "${BT_MAIN_CONF}" 'AutoEnable=false'

assert_file "${BLUEMAN_AUTO}"
assert_contains "${BLUEMAN_AUTO}" 'Hidden=true'

assert_file "${SHORTCUTS_XML}"
assert_contains "${SHORTCUTS_XML}" '&lt;Primary&gt;&lt;Shift&gt;Escape'
assert_contains "${SHORTCUTS_XML}" 'mutara-control-center --page task-manager'
assert_contains "${SHORTCUTS_XML}" 'mutara-control-center --page software-updates'
assert_contains "${SHORTCUTS_XML}" 'XF86MonBrightnessUp'
assert_contains "${SHORTCUTS_XML}" 'XF86MonBrightnessDown'

assert_file "${MIMEAPPS}"
assert_contains "${MIMEAPPS}" 'application/vnd.android.package-archive=mutara-apk-installer.desktop;'
assert_file "${APK_DESKTOP}"
assert_contains "${APK_DESKTOP}" '/usr/local/bin/mutara-android install-apk %f'

assert_file "${PERF_SH}"
assert_contains "${PERF_SH}" '.cargo/bin'
assert_contains "${PERF_SH}" '.local/bin'

assert_contains "${OS_REL}" 'VERSION_ID="0.3.0"'
assert_contains "${OS_REL}" 'PRETTY_NAME="MutaraOS 0.3.0"'
assert_contains "${LSB_REL}" 'DISTRIB_RELEASE=0.3.0'

echo "ALL v0.3.0 OVERLAY & SCRIPT TESTS PASSED."
