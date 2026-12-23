#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../scripts/lib/common.sh"

ISO_PATH="${1:-${MUTARA_BUILD_ROOT}/output/mutara-os-0.4.0-amd64.iso}"
MAX_BYTES="${2:-2136997888}" # 2,038 MiB default ceiling (< 2,147,483,648 GitHub Release limit; 2,457 MiB = 2576351232 for --with-agy)

assert_on_hdd "${ISO_PATH}"
[[ -f "${ISO_PATH}" ]] || { log_err "FAIL: ISO does not exist: ${ISO_PATH}"; exit 1; }

SIZE_BYTES="$(stat -c '%s' "${ISO_PATH}")"
if (( SIZE_BYTES > MAX_BYTES )); then
  log_err "FAIL: ISO size ${SIZE_BYTES} bytes exceeds budget ${MAX_BYTES} bytes!"
  exit 1
fi

EL_REPORT="$(xorriso -indev "${ISO_PATH}" -report_el_torito plain 2>&1)"
printf '%s\n' "${EL_REPORT}" | grep -q "eltorito.img" || {
  log_err "FAIL: BIOS El Torito boot image missing from ISO!"
  exit 1
}
printf '%s\n' "${EL_REPORT}" | grep -qi "EFI" || {
  log_err "FAIL: UEFI El Torito alt-boot image missing from ISO!"
  exit 1
}

ISO_FILES="$(xorriso -osirrox on -indev "${ISO_PATH}" -find / -maxdepth 6 2>/dev/null)"
for req_path in \
  "'/boot/grub/themes/mutara/theme.txt'" \
  "'/boot/grub/grub.cfg'" \
  "'/casper/filesystem.squashfs'" \
  "'/casper/vmlinuz'" \
  "'/casper/initrd'"; do
  grep -Fq "${req_path}" <<< "${ISO_FILES}" || {
    log_err "FAIL: Required path ${req_path} missing inside ISO!"
    exit 1
  }
done

SIZE_MIB=$(( SIZE_BYTES / 1024 / 1024 ))
log_info "PASS: Hybrid BIOS+UEFI ISO verified (${ISO_PATH}, ${SIZE_MIB} MiB <= $(( MAX_BYTES / 1024 / 1024 )) MiB)"
