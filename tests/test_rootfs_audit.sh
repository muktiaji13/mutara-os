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

# 1. Bloatware MUST be purged
for bad_pkg in snapd gnome-shell gdm3 ubuntu-desktop libreoffice-core; do
  if pkg_installed "${bad_pkg}"; then
    log_err "FAIL: Bloat package '${bad_pkg}' is still installed!"
    exit 1
  fi
done

# 2. Required XFCE, LightDM, GTK4, WebKit, Zsh, zram, SSH, Firefox, Calamares packages MUST exist
REQ_PKGS=(
  xfce4-session xfwm4 xfce4-panel xfce4-whiskermenu-plugin xfce4-terminal
  thunar thunar-volman gvfs-backends lightdm calamares firefox zsh zram-tools
  openssh-server libgtk-4-1 libwebkit2gtk-4.1-0
)
for req in "${REQ_PKGS[@]}"; do
  if ! pkg_installed "${req}"; then
    log_err "FAIL: Required package '${req}' is NOT installed!"
    exit 1
  fi
done

if grep -q "/snap/bin/firefox" "${ROOT}/usr/bin/firefox" 2>/dev/null; then
  log_err "FAIL: /usr/bin/firefox is still Ubuntu's Snap wrapper stub!"
  exit 1
fi

# 3. OS Identity & APT nosnap guard
[[ -f "${ROOT}/etc/apt/preferences.d/nosnap.pref" ]] || { log_err "FAIL: nosnap.pref missing!"; exit 1; }
grep -q '^NAME="MutaraOS"' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release NAME mismatch"; exit 1; }
grep -q '^ID=mutara' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release ID mismatch"; exit 1; }
grep -q '^ID_LIKE="ubuntu debian"' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release ID_LIKE mismatch"; exit 1; }
grep -q '^UBUNTU_CODENAME=jammy' "${ROOT}/usr/lib/os-release" || { log_err "FAIL: os-release UBUNTU_CODENAME mismatch"; exit 1; }

# 4. SSH host-key hygiene (Review Focus #5)
if compgen -G "${ROOT}/etc/ssh/ssh_host_*_key" >/dev/null; then
  log_err "FAIL: Static SSH host private keys found in squashfs-root!"
  exit 1
fi
[[ -f "${ROOT}/etc/systemd/system/mutara-ssh-keygen.service" ]] || { log_err "FAIL: mutara-ssh-keygen.service missing!"; exit 1; }

# 5. Zero emojis across rootfs-overlay
if [[ -d "${MUTARA_REPO_ROOT}/rootfs-overlay" ]]; then
  python3 - "${MUTARA_REPO_ROOT}/rootfs-overlay" <<'PY'
import re, sys
from pathlib import Path
pat = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF]")
for p in Path(sys.argv[1]).rglob("*"):
    if p.is_file():
        txt = p.read_text(encoding="utf-8", errors="ignore")
        if pat.search(txt):
            raise SystemExit(f"FAIL: Forbidden emoji in {p}")
PY
fi

log_info "PASS: rootfs base audit verified"
