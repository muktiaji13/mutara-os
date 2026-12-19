#!/usr/bin/env bash
# Builds and installs Mutara Pterodactyl native GTK4 app, Polkit helper, icons & desktop launcher
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run $0 with sudo." >&2
  exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_USER="${SUDO_USER:-mukti}"
CARGO_BIN="/home/${BUILD_USER}/.cargo/bin/cargo"

su - "${BUILD_USER}" -c "cd '${REPO_ROOT}' && nice -n 10 env CARGO_BUILD_JOBS=2 '${CARGO_BIN}' build --release"

install -m 0755 "${REPO_ROOT}/target/release/mutara-pterodactyl" /usr/bin/mutara-pterodactyl
install -m 0755 "${REPO_ROOT}/system/mutara-ptero-helper" /usr/libexec/mutara-ptero-helper
install -m 0644 "${REPO_ROOT}/system/org.mutara.Pterodactyl.policy" /usr/share/polkit-1/actions/org.mutara.Pterodactyl.policy
install -m 0644 "${REPO_ROOT}/assets/org.mutara.Pterodactyl.desktop" /usr/share/applications/org.mutara.Pterodactyl.desktop

install -d -m 0755 /usr/share/icons/Mutara-Icons/scalable/apps /usr/share/icons/Mutara-Icons/scalable/actions
install -m 0644 "${REPO_ROOT}/assets/icons/org.mutara.Pterodactyl.svg" /usr/share/icons/Mutara-Icons/scalable/apps/org.mutara.Pterodactyl.svg
for svg in "${REPO_ROOT}"/assets/icons/actions/*-symbolic.svg; do
  install -m 0644 "${svg}" "/usr/share/icons/Mutara-Icons/scalable/actions/$(basename "${svg}")"
done

gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons 2>/dev/null || true
update-desktop-database /usr/share/applications 2>/dev/null || true
echo "[install-desktop-app] Installed /usr/bin/mutara-pterodactyl and desktop integration."
