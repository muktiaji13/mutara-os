#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 MutaraOS Contributors
set -euo pipefail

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

rm -f \
  "${PREFIX}/bin/mutara-remote-host" \
  "${PREFIX}/bin/mutara-remote" \
  "${PREFIX}/bin/mutara-remote-gtk" \
  "${PREFIX}/lib/systemd/user/mutara-remote-host.service" \
  "${PREFIX}/share/applications/org.mutara.Remote.desktop" \
  "${PREFIX}/share/icons/hicolor/scalable/apps/org.mutara.Remote.svg"

for sz in 16x16 24x24 32x32 48x48 64x64 128x128 256x256 512x512; do
  rm -f "${PREFIX}/share/icons/hicolor/${sz}/apps/org.mutara.Remote.png"
done

echo "Uninstalled Mutara Remote from ${PREFIX}."
