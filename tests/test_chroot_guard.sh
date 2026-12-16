#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../scripts/lib/common.sh"
source "${SCRIPT_DIR}/../scripts/lib/chroot-guard.sh"

SCRATCH_ROOT="${MUTARA_BUILD_ROOT}/tmp/test-chroot-guard-$$"
SRC_BIND="${MUTARA_BUILD_ROOT}/tmp/test-bind-src-$$"
mkdir -p "${SCRATCH_ROOT}/mnt/sub" "${SRC_BIND}"
touch "${SRC_BIND}/sentinel.txt"

cleanup() {
  umount -lf "${SCRATCH_ROOT}/mnt/sub" 2>/dev/null || true
  rm -rf "${SCRATCH_ROOT}" "${SRC_BIND}"
}
trap cleanup EXIT

# 1. Clean directory must pass assert_no_active_mounts
assert_no_active_mounts "${SCRATCH_ROOT}"

# 2. Active bind mount inside rootfs MUST cause assert_no_active_mounts to fail (Review Focus #1)
mount --bind "${SRC_BIND}" "${SCRATCH_ROOT}/mnt/sub"
if (assert_no_active_mounts "${SCRATCH_ROOT}" 2>/dev/null); then
  echo "FAIL: assert_no_active_mounts did not detect active bind submount!" >&2
  exit 1
fi

# 3. cleanup_chroot_mounts must safely unmount nested mounts without deleting bound source files
cleanup_chroot_mounts "${SCRATCH_ROOT}"
[[ -f "${SRC_BIND}/sentinel.txt" ]] || { echo "FAIL: bound source file missing!" >&2; exit 1; }
assert_no_active_mounts "${SCRATCH_ROOT}"

echo "PASS: chroot mount guard verified"
