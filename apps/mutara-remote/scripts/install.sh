#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 MutaraOS Contributors
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PREFIX="/usr"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --prefix)
      if [[ $# -lt 2 ]]; then
        echo "--prefix requires a path argument" >&2
        exit 2
      fi
      PREFIX="$2"
      shift 2
      ;;
    *)
      echo "Unknown argument: $1" >&2
      exit 2
      ;;
  esac
done

TARGET_ROOT="${CARGO_TARGET_DIR:-${REPO_ROOT}/target}"
REL_DIR="${TARGET_ROOT}/release"
for bin in mutara-remote-host mutara-remote mutara-remote-gtk; do
  if [[ ! -f "${REL_DIR}/${bin}" ]]; then
    echo "Missing release binary '${REL_DIR}/${bin}'. Build --release --features gtk-ui first." >&2
    exit 1
  fi
done

install -Dm755 "${REL_DIR}/mutara-remote-host" "${PREFIX}/bin/mutara-remote-host"
install -Dm755 "${REL_DIR}/mutara-remote" "${PREFIX}/bin/mutara-remote"
install -Dm755 "${REL_DIR}/mutara-remote-gtk" "${PREFIX}/bin/mutara-remote-gtk"

install -Dm644 \
  "${REPO_ROOT}/packaging/systemd/mutara-remote-host.service" \
  "${PREFIX}/lib/systemd/user/mutara-remote-host.service"

install -Dm644 \
  "${REPO_ROOT}/apps/desktop-client/resources/org.mutara.Remote.desktop" \
  "${PREFIX}/share/applications/org.mutara.Remote.desktop"
if [[ "${PREFIX}" != "/usr" && "${PREFIX}" != */usr ]]; then
  sed -i "s|^Exec=mutara-remote-gtk|Exec=${PREFIX}/bin/mutara-remote-gtk|g" \
    "${PREFIX}/share/applications/org.mutara.Remote.desktop"
  sed -i "s|^TryExec=mutara-remote-gtk|TryExec=${PREFIX}/bin/mutara-remote-gtk|g" \
    "${PREFIX}/share/applications/org.mutara.Remote.desktop"
fi

ICON_SRC="${REPO_ROOT}/apps/desktop-client/resources/icons/hicolor"
install -Dm644 \
  "${ICON_SRC}/scalable/apps/org.mutara.Remote.svg" \
  "${PREFIX}/share/icons/hicolor/scalable/apps/org.mutara.Remote.svg"

for sz in 16x16 24x24 32x32 48x48 64x64 128x128 256x256 512x512; do
  install -Dm644 \
    "${ICON_SRC}/${sz}/apps/org.mutara.Remote.png" \
    "${PREFIX}/share/icons/hicolor/${sz}/apps/org.mutara.Remote.png"
done

echo "Installed Mutara Remote to ${PREFIX} (host service unit installed)."
