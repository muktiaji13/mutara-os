#!/usr/bin/env bash
# Task 8b: Packs casper/filesystem.squashfs and builds hybrid BIOS + UEFI MutaraOS Live/Installable ISO on HDD.
# Usage: sudo bash scripts/05-pack-iso.sh [--output-name mutara-os-0.1.0-amd64.iso]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"
source "${SCRIPT_DIR}/lib/chroot-guard.sh"

if [[ "${EUID}" -ne 0 ]]; then
  log_err "Please run $0 with sudo."
  exit 1
fi

OUT_NAME="mutara-os-0.4.0-amd64.iso"
SKIP_SQUASHFS=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --output-name)
      OUT_NAME="${2:?filename required after --output-name}"
      shift 2
      ;;
    --with-agy)
      OUT_NAME="mutara-os-0.4.0-personal-agy-amd64.iso"
      shift
      ;;
    --skip-squashfs)
      SKIP_SQUASHFS=1
      shift
      ;;
    *)
      log_err "Unknown argument: $1"
      exit 2
      ;;
  esac
done

SQUASHFS_ROOT="${MUTARA_BUILD_ROOT}/squashfs-root"
ISO_EXTRACT="${MUTARA_BUILD_ROOT}/iso-extract"
BOOT_BLOBS="${MUTARA_BUILD_ROOT}/boot-blobs"
OUT_ISO="${MUTARA_BUILD_ROOT}/output/${OUT_NAME}"

assert_on_hdd "${SQUASHFS_ROOT}"
assert_on_hdd "${ISO_EXTRACT}"
assert_on_hdd "${OUT_ISO}"
assert_hdd_free_gb 15

# CRITICAL SAFETY GATE (Review Focus #1): Refuse packing if ANY bind mount is still active!
assert_no_active_mounts "${SQUASHFS_ROOT}"

# CRITICAL HYGIENE GATE (Review Focus #5): Refuse packing on UID 1000 residue, non-empty machine-id, or static SSH keys!
bad_users="$(awk -F: '$3 >= 1000 && $3 < 60000 {print $1}' "${SQUASHFS_ROOT}/etc/passwd")"
[[ -z "${bad_users}" ]] || { log_err "Pre-pack audit failed: human UID 1000..59999 in /etc/passwd (${bad_users})"; exit 1; }
uid1000_files="$(find "${SQUASHFS_ROOT}" -xdev \( -uid 1000 -o -gid 1000 \) 2>/dev/null | head -n 5 || true)"
[[ -z "${uid1000_files}" ]] || { log_err "Pre-pack audit failed: leftover UID/GID 1000 files (${uid1000_files})"; exit 1; }
[[ ! -s "${SQUASHFS_ROOT}/etc/machine-id" ]] || { log_err "Pre-pack audit failed: /etc/machine-id must be 0 bytes!"; exit 1; }
if compgen -G "${SQUASHFS_ROOT}/etc/ssh/ssh_host_*_key" >/dev/null; then
  log_err "Pre-pack audit failed: static SSH host private keys found in squashfs-root!"
  exit 1
fi

log_info "1/4 Generating filesystem.manifest and filesystem.size..."
chroot "${SQUASHFS_ROOT}" dpkg-query -W --showformat='${Package} ${Version}\n' > "${ISO_EXTRACT}/casper/filesystem.manifest"
cp -f "${ISO_EXTRACT}/casper/filesystem.manifest" "${ISO_EXTRACT}/casper/filesystem.manifest-desktop"
for live_only in casper lupin-casper calamares; do
  sed -i "/^${live_only} /d" "${ISO_EXTRACT}/casper/filesystem.manifest-desktop" || true
done
du -sx --block-size=1 "${SQUASHFS_ROOT}" | cut -f1 > "${ISO_EXTRACT}/casper/filesystem.size"

# Strip unused Ubiquity offline pool/dists from outer ISO skeleton (Calamares unpacks casper/filesystem.squashfs directly)
rm -rf "${ISO_EXTRACT}/pool" "${ISO_EXTRACT}/dists"

if (( SKIP_SQUASHFS == 0 )); then
  ZSTD_LVL="${MUTARA_ZSTD_LEVEL:-15}"
  SQ_PROCS="${MUTARA_SQUASHFS_PROCESSORS:-1}"
  log_info "2/4 Compressing casper/filesystem.squashfs with Zstandard level ${ZSTD_LVL} (1 MiB blocks, ${SQ_PROCS} thermal-safe worker) on HDD..."
  rm -f "${ISO_EXTRACT}/casper/filesystem.squashfs" "${ISO_EXTRACT}/casper/filesystem.squashfs.gpg"
  nice -n 10 mksquashfs "${SQUASHFS_ROOT}" "${ISO_EXTRACT}/casper/filesystem.squashfs" \
    -processors "${SQ_PROCS}" -noappend -comp zstd -Xcompression-level "${ZSTD_LVL}" -b 1M

  SQ_BYTES="$(stat -c '%s' "${ISO_EXTRACT}/casper/filesystem.squashfs")"
  if (( SQ_BYTES > 1910000000 )) && [[ "${OUT_NAME}" == "mutara-os-0.4.0-amd64.iso" ]]; then
    log_info "    Zstd squashfs > 1.78 GiB; re-packing with XZ 1 MiB x86 BCJ blocks to stay strictly < 2.00 GiB GitHub Release limit..."
    rm -f "${ISO_EXTRACT}/casper/filesystem.squashfs"
    nice -n 10 mksquashfs "${SQUASHFS_ROOT}" "${ISO_EXTRACT}/casper/filesystem.squashfs" \
      -processors "${SQ_PROCS}" -noappend -comp xz -b 1M -Xbcj x86 -Xdict-size 100%
  fi
else
  [[ -s "${ISO_EXTRACT}/casper/filesystem.squashfs" ]] || { log_err "--skip-squashfs set, but filesystem.squashfs missing!"; exit 1; }
  log_info "2/4 Reusing existing casper/filesystem.squashfs (--skip-squashfs)..."
fi

log_info "3/4 Updating md5sum.txt inside ISO tree..."
(
  cd "${ISO_EXTRACT}"
  rm -f md5sum.txt
  find . -type f ! -path './md5sum.txt' ! -path './boot.catalog' -print0 | xargs -0 md5sum > md5sum.txt
)

log_info "4/4 Packing hybrid Legacy BIOS + UEFI GPT ISO -> ${OUT_ISO}..."
rm -f "${OUT_ISO}"
xorriso -as mkisofs \
  -r -J -joliet-long -l \
  -V "MutaraOS 0.4.0 LTS amd64" \
  --grub2-mbr --interval:local_fs:0s-15s:zero_mbrpt,zero_gpt:"${BOOT_BLOBS}/mbr.img" \
  --protective-msdos-label \
  -partition_cyl_align off \
  -partition_offset 16 \
  --mbr-force-bootable \
  -append_partition 2 28732ac11ff8d211ba4b00a0c93ec93b "${BOOT_BLOBS}/efi.img" \
  -appended_part_as_gpt \
  -iso_mbr_part_type a2a0d0ebe5b9334487c068b6b72699c7 \
  -c '/boot.catalog' \
  -b '/boot/grub/i386-pc/eltorito.img' \
  -no-emul-boot \
  -boot-load-size 4 \
  -boot-info-table \
  --grub2-boot-info \
  -eltorito-alt-boot \
  -e '--interval:appended_partition_2:all::' \
  -no-emul-boot \
  -o "${OUT_ISO}" \
  "${ISO_EXTRACT}"

chown mukti:mukti "${OUT_ISO}" || true
ls -lh "${OUT_ISO}"
log_info "Hybrid ISO successfully written to ${OUT_ISO}"
