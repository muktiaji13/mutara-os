#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../scripts/lib/common.sh"

# Must reject SSD root and RAM /tmp paths
if (assert_on_hdd "/tmp/forbidden-build" 2>/dev/null); then
  echo "FAIL: /tmp was erroneously accepted" >&2
  exit 1
fi
if (assert_on_hdd "/home/mukti/forbidden-ssd" 2>/dev/null); then
  echo "FAIL: SSD /home/mukti was erroneously accepted" >&2
  exit 1
fi

# Must accept HDD build root & export HDD TMPDIR/CARGO_TARGET_DIR/CARGO_HOME
assert_on_hdd "${MUTARA_BUILD_ROOT}"
assert_on_hdd "${MUTARA_REPO_ROOT}"
assert_hdd_free_gb 40
[[ "${TMPDIR}" == /mnt/hdd/* ]] || { echo "FAIL: TMPDIR=${TMPDIR} not on /mnt/hdd" >&2; exit 1; }
[[ "${CARGO_TARGET_DIR}" == /mnt/hdd/* ]] || { echo "FAIL: CARGO_TARGET_DIR=${CARGO_TARGET_DIR} not on /mnt/hdd" >&2; exit 1; }
[[ "${CARGO_HOME}" == /mnt/hdd/* ]] || { echo "FAIL: CARGO_HOME=${CARGO_HOME} not on /mnt/hdd" >&2; exit 1; }
[[ -f "${SOURCE_ISO}" ]] || { echo "FAIL: SOURCE_ISO=${SOURCE_ISO} missing" >&2; exit 1; }
echo "PASS: storage guard verified"
