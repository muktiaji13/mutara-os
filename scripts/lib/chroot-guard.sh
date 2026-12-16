#!/usr/bin/env bash
# Idempotent chroot bind-mount manager & pre-squashfs active-mount safety guard.
set -euo pipefail

SCRIPT_GUARD_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_GUARD_DIR}/common.sh"

list_submounts_reverse() {
  local rootfs
  rootfs="$(realpath -m "${1:?rootfs path required}")"
  # Extract mount targets from /proc/self/mountinfo (handles spaces via \040)
  awk -v root="${rootfs}" '
    {
      mp = $5
      gsub(/\\040/, " ", mp)
      if (mp == root || substr(mp, 1, length(root) + 1) == root "/") {
        print length(mp) "\t" mp
      }
    }
  ' /proc/self/mountinfo | sort -rn | cut -f2-
}

assert_no_active_mounts() {
  local rootfs="${1:?rootfs path required}"
  assert_on_hdd "${rootfs}"
  local active
  active="$(list_submounts_reverse "${rootfs}")"
  if [[ -n "${active}" ]]; then
    log_err "Active mounts still exist inside ${rootfs}:"
    printf '%s\n' "${active}" >&2
    return 1
  fi
  return 0
}

cleanup_chroot_mounts() {
  local rootfs="${1:?rootfs path required}"
  assert_on_hdd "${rootfs}"
  local mp
  while IFS= read -r mp; do
    [[ -z "${mp}" ]] && continue
    umount "${mp}" 2>/dev/null || umount -lf "${mp}" 2>/dev/null || true
  done < <(list_submounts_reverse "${rootfs}")

  rm -f "${rootfs}/usr/sbin/policy-rc.d"
  if [[ -f "${rootfs}/tmp/.mutara-resolv-link" ]]; then
    local orig_target
    orig_target="$(cat "${rootfs}/tmp/.mutara-resolv-link")"
    rm -f "${rootfs}/etc/resolv.conf" "${rootfs}/tmp/.mutara-resolv-link"
    ln -s "${orig_target}" "${rootfs}/etc/resolv.conf"
  elif [[ -f "${rootfs}/tmp/.mutara-resolv.orig" ]]; then
    mv -f "${rootfs}/tmp/.mutara-resolv.orig" "${rootfs}/etc/resolv.conf"
  fi
}

enter_chroot_mounts() {
  local rootfs="${1:?rootfs path required}"
  assert_on_hdd "${rootfs}"
  cleanup_chroot_mounts "${rootfs}"

  mkdir -p "${rootfs}/dev" "${rootfs}/dev/pts" "${rootfs}/proc" "${rootfs}/sys" "${rootfs}/tmp" "${rootfs}/var/cache/apt/archives"

  if [[ -L "${rootfs}/etc/resolv.conf" ]]; then
    readlink "${rootfs}/etc/resolv.conf" > "${rootfs}/tmp/.mutara-resolv-link"
    rm -f "${rootfs}/etc/resolv.conf"
  elif [[ -f "${rootfs}/etc/resolv.conf" ]]; then
    cp -a "${rootfs}/etc/resolv.conf" "${rootfs}/tmp/.mutara-resolv.orig"
  fi
  cat > "${rootfs}/etc/resolv.conf" <<'EOF'
nameserver 1.1.1.1
nameserver 8.8.8.8
EOF

  cat > "${rootfs}/usr/sbin/policy-rc.d" <<'EOF'
#!/bin/sh
exit 101
EOF
  chmod 0755 "${rootfs}/usr/sbin/policy-rc.d"

  mount --bind /dev "${rootfs}/dev"
  mount --bind /dev/pts "${rootfs}/dev/pts"
  mount -t proc proc "${rootfs}/proc"
  mount -t sysfs sysfs "${rootfs}/sys"
  mount --bind "${MUTARA_BUILD_ROOT}/apt-cache" "${rootfs}/var/cache/apt/archives"
}
