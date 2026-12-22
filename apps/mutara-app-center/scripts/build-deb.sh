#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 MutaraOS Contributors
set -euo pipefail
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

OUT_DIR=""
GUI_BIN=""
HELPER_BIN=""
VERSION=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --out-dir) OUT_DIR="$2"; shift 2 ;;
        --binary) GUI_BIN="$2"; shift 2 ;;
        --helper-binary) HELPER_BIN="$2"; shift 2 ;;
        --version) VERSION="$2"; shift 2 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

if [[ -z "${VERSION}" ]]; then
    VERSION="$(awk -F'"' '/^version = / { print $2; exit }' "${REPO_ROOT}/Cargo.toml")"
fi

TARGET_BASE="${CARGO_TARGET_DIR:-${REPO_ROOT}/target}"
if [[ -z "${OUT_DIR}" ]]; then
    OUT_DIR="${TARGET_BASE}/debian"
fi
if [[ -z "${GUI_BIN}" ]]; then
    GUI_BIN="${TARGET_BASE}/release/mutara-app-center"
fi
if [[ -z "${HELPER_BIN}" ]]; then
    HELPER_BIN="${TARGET_BASE}/release/mutara-appcenter-helper"
fi

mkdir -p "${OUT_DIR}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/mutara-ac-deb.XXXXXX")"
trap 'rm -rf "${WORK}"' EXIT

STAGE="${WORK}/pkg"
mkdir -p "${STAGE}/DEBIAN"
bash "${SCRIPT_DIR}/install.sh" \
    --prefix "${STAGE}/usr" \
    --binary "${GUI_BIN}" \
    --helper-binary "${HELPER_BIN}"

install -Dm0644 "${REPO_ROOT}/packaging/debian/copyright" "${STAGE}/usr/share/doc/mutara-app-center/copyright"
strip --strip-unneeded "${STAGE}/usr/bin/mutara-app-center" "${STAGE}/usr/libexec/mutara-appcenter-helper" || true

INSTALLED_KB="$(du -sk "${STAGE}/usr" | awk '{print $1}')"
cat > "${STAGE}/DEBIAN/control" <<EOF
Package: mutara-app-center
Version: ${VERSION}
Section: admin
Priority: optional
Architecture: amd64
Installed-Size: ${INSTALLED_KB}
Depends: libc6 (>= 2.34), libgtk-4-1 (>= 4.6), libcairo2, libglib2.0-0t64 (>= 2.72) | libglib2.0-0 (>= 2.72), pkexec | policykit-1, apt, curl, ca-certificates, librsvg2-common
Recommends: flatpak, desktop-file-utils
Maintainer: Mukti <mutara-os@users.noreply.github.com>
Homepage: https://github.com/muktiaji13/mutara-app-center
Description: Lightweight native GTK4 application store for MutaraOS
 Mutara App Center provides curated and full-repository package search,
 signed Mutara Official APT integration, verified local .deb installation,
 optional Flathub support, and PolicyKit privilege separation using the
 Mutara Slate Design System.
EOF

chmod 0755 "${STAGE}/DEBIAN"
chmod 0644 "${STAGE}/DEBIAN/control"
find "${STAGE}" -type d -exec chmod 0755 {} +

DEB_OUT="${OUT_DIR}/mutara-app-center_${VERSION}_amd64.deb"
rm -f "${DEB_OUT}"

if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb --build --root-owner-group "${STAGE}" "${DEB_OUT}"
else
    AR_WORK="${WORK}/ar"
    mkdir -p "${AR_WORK}"
    printf "2.0\n" > "${AR_WORK}/debian-binary"
    GZIP=-n tar --format=gnu --owner=root:0 --group=root:0 --sort=name -C "${STAGE}/DEBIAN" -czf "${AR_WORK}/control.tar.gz" .
    GZIP=-n tar --format=gnu --owner=root:0 --group=root:0 --sort=name -C "${STAGE}" --exclude='./DEBIAN' -czf "${AR_WORK}/data.tar.gz" ./usr
    (cd "${AR_WORK}" && ar rcs "${DEB_OUT}" debian-binary control.tar.gz data.tar.gz)
fi
chmod 0644 "${DEB_OUT}"
echo "[Mutara App Center .deb] Built ${DEB_OUT}"
