#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 MutaraOS Contributors
set -euo pipefail
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

OUT_DIR=""
FORCE_BUILD=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --out-dir) OUT_DIR="$2"; shift 2 ;;
        --out-dir=*) OUT_DIR="${1#*=}"; shift ;;
        --build) FORCE_BUILD=1; shift ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

VERSION="$(awk -F'"' '/^version = / { print $2; exit }' "${REPO_ROOT}/Cargo.toml")"
TARGET_BASE="${CARGO_TARGET_DIR:-${REPO_ROOT}/target}"
if [[ -z "${OUT_DIR}" ]]; then
    OUT_DIR="${TARGET_BASE}/release-assets/v${VERSION}"
fi
mkdir -p "${OUT_DIR}"
OUT_DIR="$(cd "${OUT_DIR}" && pwd)"

build_clean_binaries() {
    local home_dir="${HOME:-/nonexistent}"
    local cargo_home="${CARGO_HOME:-${home_dir}/.cargo}"
    local rustup_home="${RUSTUP_HOME:-${home_dir}/.rustup}"
    export CARGO_BUILD_JOBS="${CARGO_BUILD_JOBS:-2}"
    unset CARGO_ENCODED_RUSTFLAGS
    local remap="--remap-path-prefix=${home_dir}=~ --remap-path-prefix=${cargo_home}=~/.cargo --remap-path-prefix=${rustup_home}=~/.rustup --remap-path-prefix=${REPO_ROOT}=."
    if [[ -n "${CARGO_TARGET_DIR:-}" ]]; then
        remap="${remap} --remap-path-prefix=${CARGO_TARGET_DIR}=~/.target"
    fi

    RUSTFLAGS="${RUSTFLAGS:-} ${remap}" \
        cargo build --manifest-path "${REPO_ROOT}/Cargo.toml" --release --locked --no-default-features --bin mutara-appcenter-helper

    RUSTFLAGS="${RUSTFLAGS:-} ${remap}" \
        cargo build --manifest-path "${REPO_ROOT}/Cargo.toml" --release --locked --bin mutara-app-center
}

is_clean_elf() {
    local f="$1"
    [[ -f "${f}" ]] || return 1
    if { strings "${f}" 2>/dev/null || true; } | grep -Fq "/home/"; then
        return 1
    fi
    return 0
}

sources_newer_than() {
    local bin="$1"
    [[ -f "${bin}" ]] || return 0
    if { find "${REPO_ROOT}/src" "${REPO_ROOT}/catalog" "${REPO_ROOT}/resources" "${REPO_ROOT}/Cargo.toml" -newer "${bin}" 2>/dev/null || true; } | grep -q .; then
        return 0
    fi
    return 1
}

GUI_BIN="${TARGET_BASE}/release/mutara-app-center"
HELPER_BIN="${TARGET_BASE}/release/mutara-appcenter-helper"

if [[ "${FORCE_BUILD}" -eq 1 ]] \
    || ! is_clean_elf "${GUI_BIN}" \
    || ! is_clean_elf "${HELPER_BIN}" \
    || sources_newer_than "${GUI_BIN}" \
    || sources_newer_than "${HELPER_BIN}" \
    || { readelf -d "${HELPER_BIN}" 2>/dev/null || true; } | grep -qE "libgtk-4|libadwaita"; then
    build_clean_binaries
fi

DEB_NAME="mutara-app-center_${VERSION}_amd64.deb"
TAR_NAME="mutara-app-center-linux-amd64.tar.gz"

bash "${SCRIPT_DIR}/build-deb.sh" \
    --out-dir "${OUT_DIR}" \
    --binary "${GUI_BIN}" \
    --helper-binary "${HELPER_BIN}" \
    --version "${VERSION}"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/mutara-ac-tar.XXXXXX")"
trap 'rm -rf "${WORK}"' EXIT
BUNDLE_NAME="mutara-app-center-${VERSION}-linux-amd64"
BUNDLE="${WORK}/${BUNDLE_NAME}"
mkdir -p "${BUNDLE}/scripts" "${BUNDLE}/catalog" "${BUNDLE}/packaging/polkit" "${BUNDLE}/data"

install -m 0755 "${GUI_BIN}" "${BUNDLE}/mutara-app-center"
install -m 0755 "${HELPER_BIN}" "${BUNDLE}/mutara-appcenter-helper"
strip --strip-unneeded "${BUNDLE}/mutara-app-center" "${BUNDLE}/mutara-appcenter-helper" || true

install -m 0755 "${REPO_ROOT}/scripts/install.sh" "${BUNDLE}/scripts/install.sh"
install -m 0755 "${REPO_ROOT}/scripts/uninstall.sh" "${BUNDLE}/scripts/uninstall.sh"
cat > "${BUNDLE}/install.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
BUNDLE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec bash "${BUNDLE_DIR}/scripts/install.sh" "$@"
EOF
cat > "${BUNDLE}/uninstall.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
BUNDLE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec bash "${BUNDLE_DIR}/scripts/uninstall.sh" "$@"
EOF
chmod 0755 "${BUNDLE}/install.sh" "${BUNDLE}/uninstall.sh"

install -m 0644 "${REPO_ROOT}/catalog/apps.json" "${BUNDLE}/catalog/apps.json"
install -m 0644 "${REPO_ROOT}/packaging/polkit/org.mutara.AppCenter.policy" "${BUNDLE}/packaging/polkit/org.mutara.AppCenter.policy"
install -m 0644 "${REPO_ROOT}/data/org.mutara.AppCenter.desktop" "${BUNDLE}/data/org.mutara.AppCenter.desktop"
cp -R "${REPO_ROOT}/data/icons" "${BUNDLE}/data/icons"
find "${BUNDLE}/data/icons" -type f -exec chmod 0644 {} +
install -m 0644 "${REPO_ROOT}/packaging/release/INSTALL.md" "${BUNDLE}/INSTALL.md"
install -m 0644 "${REPO_ROOT}/README.md" "${BUNDLE}/README.md"
install -m 0644 "${REPO_ROOT}/LICENSE" "${BUNDLE}/LICENSE"
find "${BUNDLE}" -type d -exec chmod 0755 {} +

GZIP=-n tar --format=gnu --owner=root:0 --group=root:0 --sort=name \
    -C "${WORK}" -czf "${OUT_DIR}/${TAR_NAME}" "${BUNDLE_NAME}"
chmod 0644 "${OUT_DIR}/${TAR_NAME}"

install -m 0644 "${REPO_ROOT}/packaging/release/INSTALL.md" "${OUT_DIR}/INSTALL.md"

cat > "${OUT_DIR}/install.sh" <<EOF
#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Standalone & Local Hybrid Installer for Mutara App Center v${VERSION}
set -euo pipefail
umask 022

SELF_DIR="\$(cd "\$(dirname "\${BASH_SOURCE[0]}")" && pwd)"
if [[ -f "\${SELF_DIR}/scripts/install.sh" && ( -f "\${SELF_DIR}/mutara-app-center" || -d "\${SELF_DIR}/target/release" ) ]]; then
  exec bash "\${SELF_DIR}/scripts/install.sh" "\$@"
fi

REPO_SLUG="muktiaji13/mutara-app-center"
VER="${VERSION}"
TAG="v\${VER}"
DEB_NAME="mutara-app-center_\${VER}_amd64.deb"
TAR_NAME="mutara-app-center-linux-amd64.tar.gz"
BASE_URL="https://github.com/\${REPO_SLUG}/releases/download/\${TAG}"

fetch_file() {
  local url="\$1" dst="\$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fL --retry 3 -o "\${dst}" "\${url}"
  elif command -v wget >/dev/null 2>&1; then
    wget -O "\${dst}" "\${url}"
  else
    echo "Error: curl or wget is required." >&2
    exit 1
  fi
}

WORK_TMP="\$(mktemp -d "\${TMPDIR:-/tmp}/mutara-ac-install.XXXXXX")"
trap 'rm -rf "\${WORK_TMP}"' EXIT

fetch_file "\${BASE_URL}/SHA256SUMS" "\${WORK_TMP}/SHA256SUMS"

if [[ \$# -eq 0 && "\${EUID:-\$(id -u)}" -eq 0 ]] && command -v apt-get >/dev/null 2>&1; then
  if [[ -f "\${SELF_DIR}/\${DEB_NAME}" ]]; then
    cp "\${SELF_DIR}/\${DEB_NAME}" "\${WORK_TMP}/\${DEB_NAME}"
  else
    fetch_file "\${BASE_URL}/\${DEB_NAME}" "\${WORK_TMP}/\${DEB_NAME}"
  fi
  (cd "\${WORK_TMP}" && grep "  \${DEB_NAME}\$" SHA256SUMS | sha256sum -c -)
  apt-get update -y || true
  apt-get install -y "\${WORK_TMP}/\${DEB_NAME}"
  exit 0
fi

if [[ -f "\${SELF_DIR}/\${TAR_NAME}" ]]; then
  cp "\${SELF_DIR}/\${TAR_NAME}" "\${WORK_TMP}/\${TAR_NAME}"
else
  fetch_file "\${BASE_URL}/\${TAR_NAME}" "\${WORK_TMP}/\${TAR_NAME}"
fi
(cd "\${WORK_TMP}" && grep "  \${TAR_NAME}\$" SHA256SUMS | sha256sum -c -)
tar -xzf "\${WORK_TMP}/\${TAR_NAME}" -C "\${WORK_TMP}"
exec bash "\${WORK_TMP}/${BUNDLE_NAME}/install.sh" "\$@"
EOF
chmod 0755 "${OUT_DIR}/install.sh"

(
    cd "${OUT_DIR}"
    sha256sum "${DEB_NAME}" "${TAR_NAME}" "install.sh" "INSTALL.md" > SHA256SUMS
    chmod 0644 SHA256SUMS
    sha256sum -c SHA256SUMS
)
echo "[Mutara App Center Release] Prepared verified release assets in ${OUT_DIR}"
