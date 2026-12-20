#!/usr/bin/env bash
# Hermetic TDD verification for MutaraOS Lightweight Windows (.exe) Wine Wrapper & MIME Integration
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WINE_WRAPPER="${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-wine"
PROFILE_BIN="${REPO_ROOT}/rootfs-overlay/usr/local/bin/mutara-profile"
DESKTOP_LAUNCHER="${REPO_ROOT}/rootfs-overlay/usr/share/applications/mutara-exe-launcher.desktop"
MIMEAPPS_FILE="${REPO_ROOT}/rootfs-overlay/etc/skel/.config/mimeapps.list"

SANDBOX="$(mktemp -d "${TMPDIR:-/tmp}/mutara-wine-test.XXXXXX")"
trap 'rm -rf "${SANDBOX}"' EXIT

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

[[ -x "${WINE_WRAPPER}" ]] || fail "Missing executable ${WINE_WRAPPER}"
[[ -x "${PROFILE_BIN}" ]] || fail "Missing executable ${PROFILE_BIN}"
[[ -f "${DESKTOP_LAUNCHER}" ]] || fail "Missing desktop launcher ${DESKTOP_LAUNCHER}"
[[ -f "${MIMEAPPS_FILE}" ]] || fail "Missing mimeapps.list ${MIMEAPPS_FILE}"

# 1. Missing Wine runtime -> guides user & launches mutara-control-center --page software-updates (exit 0)
FAKE_CC_LOG="${SANDBOX}/cc.log"
FAKE_CC="${SANDBOX}/fake-cc"
cat > "${FAKE_CC}" <<EOF
#!/usr/bin/env bash
printf 'TAB=%s ARGS=%s\n' "\${MUTARA_SOFTWARE_TAB:-}" "\$*" > "${FAKE_CC_LOG}"
EOF
chmod +x "${FAKE_CC}"

DISPLAY=":99" \
  MUTARA_WINE_BIN="${SANDBOX}/nonexistent-wine" \
  MUTARA_CONTROL_CENTER_BIN="${FAKE_CC}" \
  "${WINE_WRAPPER}" run "${SANDBOX}/any.exe" >/dev/null

for _ in $(seq 1 20); do
  [[ -s "${FAKE_CC_LOG}" ]] && break
  sleep 0.05
done
grep -Fq -- "TAB=windows-exe ARGS=--page software-updates" "${FAKE_CC_LOG}" || fail "Expected Control Center launch with MUTARA_SOFTWARE_TAB=windows-exe --page software-updates"

# 2. Installed Wine -> runs .exe inside parent directory (even with spaces), WINEDEBUG=-all, forwards args
FAKE_WINE_LOG="${SANDBOX}/wine-call.log"
FAKE_WINE="${SANDBOX}/fake-wine"
cat > "${FAKE_WINE}" <<EOF
#!/usr/bin/env bash
printf 'PWD=%s\nWINEDEBUG=%s\nARGS=%s\n' "\$(pwd)" "\${WINEDEBUG:-}" "\$*" > "${FAKE_WINE_LOG}"
EOF
chmod +x "${FAKE_WINE}"

PORTABLE_DIR="${SANDBOX}/dir with spaces"
mkdir -p "${PORTABLE_DIR}"
PORTABLE_EXE="${PORTABLE_DIR}/Portable App.exe"
printf 'MZ-dummy' > "${PORTABLE_EXE}"

(
  cd /
  MUTARA_WINE_BIN="${FAKE_WINE}" "${WINE_WRAPPER}" run "${PORTABLE_EXE}" --portable-flag
)
grep -Fq "PWD=${PORTABLE_DIR}" "${FAKE_WINE_LOG}" || fail "Expected working directory to change to .exe folder: $(cat "${FAKE_WINE_LOG}")"
grep -Fq "WINEDEBUG=-all" "${FAKE_WINE_LOG}" || fail "Expected WINEDEBUG=-all by default: $(cat "${FAKE_WINE_LOG}")"
grep -Fq "ARGS=${PORTABLE_EXE} --portable-flag" "${FAKE_WINE_LOG}" || fail "Expected absolute .exe path and forwarded args: $(cat "${FAKE_WINE_LOG}")"

# 2b. .msi installer -> routes through `wine msiexec /i <abs.msi> [args...]`
PORTABLE_MSI="${PORTABLE_DIR}/Setup Tool.MSI"
printf 'MSI-dummy' > "${PORTABLE_MSI}"
: > "${FAKE_WINE_LOG}"
(
  cd /
  MUTARA_WINE_BIN="${FAKE_WINE}" "${WINE_WRAPPER}" run "${PORTABLE_MSI}" /qn
)
grep -Fq "ARGS=msiexec /i ${PORTABLE_MSI} /qn" "${FAKE_WINE_LOG}" || fail "Expected .msi to route via msiexec /i: $(cat "${FAKE_WINE_LOG}")"

# 3. Missing .exe file when Wine IS installed -> exits 1 with stderr message
if MUTARA_WINE_BIN="${FAKE_WINE}" "${WINE_WRAPPER}" run "${SANDBOX}/missing-file.exe" 2>"${SANDBOX}/missing.err"; then
  fail "Expected non-zero exit when .exe file does not exist"
fi
grep -Fiq "not found" "${SANDBOX}/missing.err" || fail "Expected clear 'not found' message on stderr"

# 4. mutara-wine stop waits for async wineserver shutdown (and escalates if needed), and ram-saver calls wineserver -k
FAKE_WS_LOG="${SANDBOX}/wineserver.log"
FAKE_BIN_DIR="${SANDBOX}/bin"
mkdir -p "${FAKE_BIN_DIR}"

# Spawn a short-lived dummy process named 'wineserver' that ignores initial signal briefly for 180ms
cat > "${FAKE_BIN_DIR}/dummy-daemon.py" <<'PY'
import ctypes, signal, time
libc = ctypes.CDLL("libc.so.6")
libc.prctl(15, b"wineserver\x00", 0, 0, 0)
def delayed_exit(signum, frame):
    time.sleep(0.18)
    raise SystemExit(0)
signal.signal(signal.SIGTERM, delayed_exit)
time.sleep(3.0)
PY
python3 "${FAKE_BIN_DIR}/dummy-daemon.py" &
DUMMY_WS_PID=$!
sleep 0.08

cat > "${FAKE_BIN_DIR}/wineserver" <<EOF
#!/usr/bin/env bash
printf 'wineserver %s\n' "\$*" >> "${FAKE_WS_LOG}"
kill -TERM "${DUMMY_WS_PID}" 2>/dev/null || true
EOF
chmod +x "${FAKE_BIN_DIR}/wineserver"

MUTARA_WINESERVER_BIN="${FAKE_BIN_DIR}/wineserver" "${WINE_WRAPPER}" stop >/dev/null
grep -Fq "wineserver -k" "${FAKE_WS_LOG}" || fail "Expected mutara-wine stop to invoke wineserver -k"
if kill -0 "${DUMMY_WS_PID}" 2>/dev/null; then
  kill -9 "${DUMMY_WS_PID}" 2>/dev/null || true
  fail "Expected mutara-wine stop to wait until wineserver process has completely exited"
fi

: > "${FAKE_WS_LOG}"
PATH="${FAKE_BIN_DIR}:${PATH}" \
  MUTARA_ACTIVE_PROFILE_FILE="${SANDBOX}/active-profile" \
  "${PROFILE_BIN}" apply ram-saver --user-only >/dev/null
grep -Fq "wineserver -k" "${FAKE_WS_LOG}" || fail "Expected mutara-profile apply ram-saver to invoke wineserver -k"

# 5. mutara-profile install windows-wine dispatches install-pack windows-wine + MIME/Desktop validation
FAKE_HELPER_LOG="${SANDBOX}/helper.log"
FAKE_HELPER="${SANDBOX}/fake-helper"
cat > "${FAKE_HELPER}" <<EOF
#!/usr/bin/env bash
printf '%s\n' "\$*" > "${FAKE_HELPER_LOG}"
EOF
chmod +x "${FAKE_HELPER}"

MUTARA_SYSADMIN_HELPER_BIN="${FAKE_HELPER}" "${PROFILE_BIN}" install windows-wine >/dev/null
grep -Fq "install-pack windows-wine" "${FAKE_HELPER_LOG}" || fail "Expected mutara-profile install windows-wine to dispatch install-pack windows-wine"

for mime in "application/x-ms-dos-executable" "application/x-msdownload" "application/vnd.microsoft.portable-executable"; do
  grep -Fq "${mime}=mutara-exe-launcher.desktop;" "${MIMEAPPS_FILE}" || fail "Missing ${mime} mapping in mimeapps.list"
done

if command -v desktop-file-validate >/dev/null 2>&1; then
  desktop-file-validate "${DESKTOP_LAUNCHER}" || fail "desktop-file-validate failed on mutara-exe-launcher.desktop"
fi

echo "ALL MUTARA-WINE TESTS PASSED"
