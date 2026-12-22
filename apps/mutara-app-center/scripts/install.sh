#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 MutaraOS Contributors
set -euo pipefail
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

PREFIX="/usr"
GUI_BIN=""
HELPER_BIN=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --prefix) PREFIX="$2"; shift 2 ;;
        --prefix=*) PREFIX="${1#*=}"; shift ;;
        --user) PREFIX="${HOME}/.local"; shift ;;
        --binary) GUI_BIN="$2"; shift 2 ;;
        --helper-binary) HELPER_BIN="$2"; shift 2 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

if [[ -z "${GUI_BIN}" ]]; then
    if [[ -f "${REPO_ROOT}/mutara-app-center" ]]; then
        GUI_BIN="${REPO_ROOT}/mutara-app-center"
    else
        GUI_BIN="${REPO_ROOT}/target/release/mutara-app-center"
    fi
fi

if [[ -z "${HELPER_BIN}" ]]; then
    if [[ -f "${REPO_ROOT}/mutara-appcenter-helper" ]]; then
        HELPER_BIN="${REPO_ROOT}/mutara-appcenter-helper"
    else
        HELPER_BIN="${REPO_ROOT}/target/release/mutara-appcenter-helper"
    fi
fi

[[ -f "${GUI_BIN}" ]] || { echo "Error: GUI binary not found at ${GUI_BIN}" >&2; exit 1; }
[[ -f "${HELPER_BIN}" ]] || { echo "Error: Helper binary not found at ${HELPER_BIN}" >&2; exit 1; }

install -Dm0755 "${GUI_BIN}" "${PREFIX}/bin/mutara-app-center"
install -Dm0755 "${HELPER_BIN}" "${PREFIX}/libexec/mutara-appcenter-helper"
install -Dm0644 "${REPO_ROOT}/catalog/apps.json" "${PREFIX}/share/mutara-app-center/catalog/apps.json"
install -Dm0644 "${REPO_ROOT}/packaging/polkit/org.mutara.AppCenter.policy" "${PREFIX}/share/polkit-1/actions/org.mutara.AppCenter.policy"
install -Dm0644 "${REPO_ROOT}/data/org.mutara.AppCenter.desktop" "${PREFIX}/share/applications/org.mutara.AppCenter.desktop"

if [[ "${PREFIX}" != "/usr" && "${PREFIX}" != */usr ]]; then
    sed -i "s|^Exec=/usr/bin/mutara-app-center|Exec=${PREFIX}/bin/mutara-app-center|g" \
        "${PREFIX}/share/applications/org.mutara.AppCenter.desktop"
    sed -i "s|^TryExec=/usr/bin/mutara-app-center|TryExec=${PREFIX}/bin/mutara-app-center|g" \
        "${PREFIX}/share/applications/org.mutara.AppCenter.desktop"
fi

install -Dm0644 "${REPO_ROOT}/data/icons/hicolor/scalable/apps/org.mutara.AppCenter.svg" \
    "${PREFIX}/share/icons/hicolor/scalable/apps/org.mutara.AppCenter.svg"

for sz in 16 24 32 48 64 128 256 512; do
    src_png="${REPO_ROOT}/data/icons/hicolor/${sz}x${sz}/apps/org.mutara.AppCenter.png"
    if [[ -f "${src_png}" ]]; then
        install -Dm0644 "${src_png}" "${PREFIX}/share/icons/hicolor/${sz}x${sz}/apps/org.mutara.AppCenter.png"
    fi
done

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${PREFIX}/share/applications" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${PREFIX}/share/icons/hicolor" >/dev/null 2>&1 || true
fi

echo "[Mutara App Center] Installed cleanly under ${PREFIX}."
