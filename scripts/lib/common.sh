#!/usr/bin/env bash
# MutaraOS common HDD storage boundary guard & build environment exports.
set -euo pipefail

export MUTARA_REPO_ROOT="/mnt/hdd/home/mukti/Projects/MutaraOS"
export MUTARA_BUILD_ROOT="/mnt/hdd/home/mukti/.cache/mutara-build"
export SOURCE_ISO="/mnt/hdd/home/mukti/Projects/ubuntu-22.04.5-desktop-amd64.iso"

log_info() {
  printf '[mutara] %s\n' "$*"
}

log_err() {
  printf '[mutara][ERROR] %s\n' "$*" >&2
}

assert_on_hdd() {
  local raw_path="${1:?path argument required}"
  local resolved
  resolved="$(realpath -m "${raw_path}")"
  if [[ "${resolved}" != /mnt/hdd && "${resolved}" != /mnt/hdd/* ]]; then
    log_err "Refusing non-HDD path: ${raw_path} (resolved: ${resolved})"
    return 1
  fi
  local probe="${resolved}"
  while [[ ! -e "${probe}" && "${probe}" != "/" ]]; do
    probe="$(dirname "${probe}")"
  done
  local mp
  mp="$(df --output=target "${probe}" 2>/dev/null | tail -n 1 | tr -d '[:space:]')"
  if [[ "${mp}" != "/mnt/hdd" && "${mp}" != /mnt/hdd/* ]]; then
    log_err "Path ${resolved} is mounted on '${mp}', not /mnt/hdd!"
    return 1
  fi
  return 0
}

assert_hdd_free_gb() {
  local min_gb="${1:-40}"
  assert_on_hdd "/mnt/hdd"
  local avail_kb
  avail_kb="$(df -Pk /mnt/hdd | awk 'NR==2 {print $4}')"
  local avail_gb=$(( avail_kb / 1024 / 1024 ))
  if (( avail_gb < min_gb )); then
    log_err "Insufficient free space on /mnt/hdd: ${avail_gb} GiB < ${min_gb} GiB required"
    return 1
  fi
  return 0
}

ensure_hdd_build_dirs() {
  assert_on_hdd "${MUTARA_REPO_ROOT}"
  assert_on_hdd "${MUTARA_BUILD_ROOT}"
  mkdir -p \
    "${MUTARA_BUILD_ROOT}/iso-extract" \
    "${MUTARA_BUILD_ROOT}/boot-blobs" \
    "${MUTARA_BUILD_ROOT}/squashfs-root" \
    "${MUTARA_BUILD_ROOT}/design-out" \
    "${MUTARA_BUILD_ROOT}/apt-cache" \
    "${MUTARA_BUILD_ROOT}/cargo-home" \
    "${MUTARA_BUILD_ROOT}/cargo-target" \
    "${MUTARA_BUILD_ROOT}/tmp" \
    "${MUTARA_BUILD_ROOT}/vm" \
    "${MUTARA_BUILD_ROOT}/output" \
    "${MUTARA_BUILD_ROOT}/qa-screenshots/vm"
}

ensure_hdd_build_dirs

if [[ -d "/home/mukti/.cargo/bin" ]]; then
  export PATH="/home/mukti/.cargo/bin:${PATH}"
fi
export CARGO_HOME="${MUTARA_BUILD_ROOT}/cargo-home"
export CARGO_TARGET_DIR="${MUTARA_BUILD_ROOT}/cargo-target"
export TMPDIR="${MUTARA_BUILD_ROOT}/tmp"
export CARGO_HTTP_MULTIPLEXING="false"
