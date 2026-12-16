#!/usr/bin/env bash
# Task 5: Unpacks Ubuntu 22.04.5 LTS ISO, hybrid BIOS/EFI boot blobs, and filesystem.squashfs on /mnt/hdd.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"
source "${SCRIPT_DIR}/lib/chroot-guard.sh"

if [[ "${EUID}" -ne 0 ]]; then
  log_err "Please run $0 with sudo."
  exit 1
fi

assert_on_hdd "${MUTARA_BUILD_ROOT}"
assert_hdd_free_gb 35
[[ -f "${SOURCE_ISO}" ]] || { log_err "Missing source ISO: ${SOURCE_ISO}"; exit 1; }

ISO_EXTRACT="${MUTARA_BUILD_ROOT}/iso-extract"
BOOT_BLOBS="${MUTARA_BUILD_ROOT}/boot-blobs"
SQUASHFS_ROOT="${MUTARA_BUILD_ROOT}/squashfs-root"
ISO_MNT="${MUTARA_BUILD_ROOT}/tmp/iso-loop-mnt"

assert_no_active_mounts "${SQUASHFS_ROOT}"

log_info "1/4 Extracting hybrid MBR and EFI partition blobs from ${SOURCE_ISO}..."
mkdir -p "${BOOT_BLOBS}" "${ISO_EXTRACT}" "${ISO_MNT}"
dd if="${SOURCE_ISO}" bs=1 count=32768 of="${BOOT_BLOBS}/mbr.img" status=none

REPORT="$(xorriso -indev "${SOURCE_ISO}" -report_el_torito as_mkisofs 2>/dev/null)"
EFI_INTERVAL="$(printf '%s\n' "${REPORT}" | grep -oE 'local_fs:[0-9]+d-[0-9]+d' | head -n 1 || true)"
if [[ -z "${EFI_INTERVAL}" ]]; then
  log_err "Could not parse EFI partition interval from xorriso report!"
  exit 1
fi
START_D="$(printf '%s' "${EFI_INTERVAL}" | sed -E 's/local_fs:([0-9]+)d-([0-9]+)d/\1/')"
END_D="$(printf '%s' "${EFI_INTERVAL}" | sed -E 's/local_fs:([0-9]+)d-([0-9]+)d/\2/')"
COUNT_D=$(( END_D - START_D + 1 ))
log_info "    Parsed EFI interval: start=${START_D} (512B blocks), count=${COUNT_D}"
dd if="${SOURCE_ISO}" bs=512 skip="${START_D}" count="${COUNT_D}" of="${BOOT_BLOBS}/efi.img" status=none

cleanup_loop() {
  if mountpoint -q "${ISO_MNT}" 2>/dev/null; then
    umount -lf "${ISO_MNT}" || true
  fi
}
trap cleanup_loop EXIT

log_info "2/4 Mounting source ISO read-only to copy outer ISO skeleton (excluding 4.2 GiB squashfs)..."
mount -o loop,ro "${SOURCE_ISO}" "${ISO_MNT}"
rsync -a --delete \
  --exclude='/casper/filesystem.squashfs' \
  --exclude='/casper/filesystem.squashfs.gpg' \
  --exclude='/pool' \
  --exclude='/dists' \
  "${ISO_MNT}/" "${ISO_EXTRACT}/"
chmod -R u+w "${ISO_EXTRACT}"

log_info "3/4 Unpacking casper/filesystem.squashfs into ${SQUASHFS_ROOT} on HDD..."
rm -rf "${SQUASHFS_ROOT}"
unsquashfs -f -d "${SQUASHFS_ROOT}" "${ISO_MNT}/casper/filesystem.squashfs"

log_info "4/4 Unmounting loop ISO and verifying extracted rootfs..."
cleanup_loop
trap - EXIT
[[ -f "${SQUASHFS_ROOT}/etc/os-release" ]] || { log_err "squashfs-root/etc/os-release missing!"; exit 1; }
[[ -s "${BOOT_BLOBS}/efi.img" ]] || { log_err "boot-blobs/efi.img empty!"; exit 1; }
log_info "ISO extraction complete on HDD. SSD '/' untouched."
