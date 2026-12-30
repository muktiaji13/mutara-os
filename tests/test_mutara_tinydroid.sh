#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Automated unit & sandbox integration tests for /usr/local/bin/mutara-tinydroid
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WRAPPER="${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-tinydroid"
DESKTOP_FILE="${REPO_ROOT}/rootfs-overlay/usr/share/applications/mutara-apk-launcher.desktop"
PROFILE_BIN="${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-profile"

[[ -x "${WRAPPER}" ]] || { echo "FAIL: ${WRAPPER} missing or not executable" >&2; exit 1; }
[[ -f "${DESKTOP_FILE}" ]] || { echo "FAIL: ${DESKTOP_FILE} missing" >&2; exit 1; }

TMP_BASE="/mnt/hdd/home/mukti/.cache/mutara-build/tmp"
mkdir -p "${TMP_BASE}"
SANDBOX="$(mktemp -d -p "${TMP_BASE}" mutara-td-test.XXXXXX)"
trap 'rm -rf "${SANDBOX}"' EXIT

export HOME="${SANDBOX}/home"
export XDG_DATA_HOME="${HOME}/.local/share"
export XDG_CONFIG_HOME="${HOME}/.config"
export XDG_RUNTIME_DIR="${SANDBOX}/run"
mkdir -p "${HOME}/Downloads" "${XDG_DATA_HOME}" "${XDG_CONFIG_HOME}" "${XDG_RUNTIME_DIR}" "${SANDBOX}/bin" "${SANDBOX}/archive"

# 1. Status when not installed must report not-installed
st0="$(MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" "${WRAPPER}" status)"
[[ "${st0}" == "not-installed" ]] || { echo "FAIL: expected not-installed, got '${st0}'" >&2; exit 1; }

# 2. Build a synthetic local .tar.xz archive and verify `mutara-tinydroid install` extracts it cleanly
mkdir -p "${SANDBOX}/pkg/tinydroid-linux-x86_64/image" "${SANDBOX}/pkg/tinydroid-linux-x86_64/storage"
cat > "${SANDBOX}/pkg/tinydroid-linux-x86_64/tinydroid" <<EOF
#!/usr/bin/env bash
printf '%s\n' "\$*" > "${SANDBOX}/tinydroid-args.log"
sleep 30
EOF
chmod 0755 "${SANDBOX}/pkg/tinydroid-linux-x86_64/tinydroid"
printf 'PolyForm Noncommercial 1.0.0\n' > "${SANDBOX}/pkg/tinydroid-linux-x86_64/LICENSE"
tar -cJf "${SANDBOX}/archive/tinydroid-v0.11.5-linux-x86_64.tar.xz" -C "${SANDBOX}/pkg" tinydroid-linux-x86_64
SYNTH_SHA="$(sha256sum "${SANDBOX}/archive/tinydroid-v0.11.5-linux-x86_64.tar.xz" | awk '{print $1}')"

# 2a. Wrong SHA-256 must be rejected before extraction
if MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" \
   MUTARA_TINYDROID_LOCAL_ARCHIVE="${SANDBOX}/archive/tinydroid-v0.11.5-linux-x86_64.tar.xz" \
   MUTARA_TINYDROID_SHA256="0000000000000000000000000000000000000000000000000000000000000000" \
   "${WRAPPER}" install >/dev/null 2>&1; then
  echo "FAIL: mutara-tinydroid install must reject archive failing SHA-256 check" >&2
  exit 1
fi
[[ ! -e "${XDG_DATA_HOME}/tinydroid/tinydroid" ]] || { echo "FAIL: tampered archive must not be installed" >&2; exit 1; }

MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" \
MUTARA_TINYDROID_LOCAL_ARCHIVE="${SANDBOX}/archive/tinydroid-v0.11.5-linux-x86_64.tar.xz" \
MUTARA_TINYDROID_SHA256="${SYNTH_SHA}" \
  "${WRAPPER}" install

[[ -x "${XDG_DATA_HOME}/tinydroid/tinydroid" ]] || { echo "FAIL: tinydroid binary not installed" >&2; exit 1; }
st1="$(MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" "${WRAPPER}" status)"
[[ "${st1}" == "stopped" ]] || { echo "FAIL: expected stopped after install, got '${st1}'" >&2; exit 1; }

# 3. Mock viewer binary and verify `run-apk` enforces --no-telemetry and --serve, then cleans up
cat > "${SANDBOX}/bin/mutara-tinydroid-view" <<EOF
#!/usr/bin/env bash
printf '%s\n' "\$*" > "${SANDBOX}/viewer-args.log"
for _ in \$(seq 1 50); do
  [[ -s "${SANDBOX}/tinydroid-args.log" ]] && break
  sleep 0.01
done
exit 0
EOF
chmod 0755 "${SANDBOX}/bin/mutara-tinydroid-view"
touch "${SANDBOX}/sample.apk"

MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" \
MUTARA_TINYDROID_VIEW_BIN="${SANDBOX}/bin/mutara-tinydroid-view" \
  "${WRAPPER}" run-apk "${SANDBOX}/sample.apk"

grep -Fq -- "--no-telemetry" "${SANDBOX}/tinydroid-args.log" || {
  echo "FAIL: mutara-tinydroid must ALWAYS pass --no-telemetry" >&2
  exit 1
}
grep -Fq -- "--serve" "${SANDBOX}/tinydroid-args.log" || {
  echo "FAIL: mutara-tinydroid must pass --serve <port>" >&2
  exit 1
}
grep -Fq -- "--port" "${SANDBOX}/viewer-args.log" || {
  echo "FAIL: viewer did not receive --port" >&2
  exit 1
}

# 4. Verify uninstall removes tinydroid runtime cleanly
MUTARA_TINYDROID_DIR="${XDG_DATA_HOME}/tinydroid" "${WRAPPER}" uninstall
[[ ! -e "${XDG_DATA_HOME}/tinydroid/tinydroid" ]] || { echo "FAIL: uninstall did not remove tinydroid" >&2; exit 1; }

# 5. Verify mutara-apk-launcher.desktop has both TinyDroid primary Exec and Waydroid secondary Desktop Action
grep -Fq "MimeType=application/vnd.android.package-archive;" "${DESKTOP_FILE}"
grep -Fq "Actions=Waydroid;" "${DESKTOP_FILE}"
grep -Fq "mutara-android install-apk" "${DESKTOP_FILE}"

# 6. Verify mutara-profile ram-saver stops tinydroid too
grep -Fq "mutara-tinydroid" "${PROFILE_BIN}"

echo "ALL MUTARA-TINYDROID WRAPPER TESTS PASSED."
