#!/usr/bin/env bash
# Hermetic TDD Test Suite for system/mutara-ptero-helper & org.mutara.Pterodactyl.policy
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HELPER="${REPO_ROOT}/system/mutara-ptero-helper"
POLICY="${REPO_ROOT}/system/org.mutara.Pterodactyl.policy"

fail() {
  echo "[FAIL] $*" >&2
  exit 1
}

[[ -x "${HELPER}" ]] || fail "Helper missing or not executable: ${HELPER}"
[[ -f "${POLICY}" ]] || fail "Polkit policy missing: ${POLICY}"

grep -Fq 'action id="org.mutara.pterodactyl.manage"' "${POLICY}" || fail "Missing action id in policy"
grep -Fq '<allow_active>auth_admin_keep</allow_active>' "${POLICY}" || fail "Missing auth_admin_keep in policy"
grep -Fq '/usr/libexec/mutara-ptero-helper' "${POLICY}" || fail "Missing exec.path in policy"

TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT

CALL_LOG="${TMP}/calls.log"
STATE_DIR="${TMP}/state"
mkdir -p "${STATE_DIR}"

MOCK_SYSTEMCTL="${TMP}/mock-systemctl"
cat > "${MOCK_SYSTEMCTL}" <<EOF
#!/usr/bin/env bash
set -euo pipefail
cmd="\${1:-}"
shift || true
case "\${cmd}" in
  is-active)
    if [[ "\${1:-}" == "--quiet" ]]; then
      shift
    fi
    for u in "\$@"; do
      if [[ ! -f "${STATE_DIR}/\${u}.active" ]]; then
        exit 3
      fi
    done
    exit 0
    ;;
  start)
    for u in "\$@"; do
      echo "start \${u}" >> "${CALL_LOG}"
      touch "${STATE_DIR}/\${u}.active"
    done
    ;;
  stop)
    for u in "\$@"; do
      echo "stop \${u}" >> "${CALL_LOG}"
      rm -f "${STATE_DIR}/\${u}.active"
    done
    ;;
  restart)
    for u in "\$@"; do
      echo "restart \${u}" >> "${CALL_LOG}"
      touch "${STATE_DIR}/\${u}.active"
    done
    ;;
  disable)
    for u in "\$@"; do
      [[ "\${u}" == "--now" ]] && continue
      echo "disable \${u}" >> "${CALL_LOG}"
    done
    ;;
esac
EOF
chmod +x "${MOCK_SYSTEMCTL}"

MOCK_CURL="${TMP}/mock-curl"
cat > "${MOCK_CURL}" <<EOF
#!/usr/bin/env bash
echo "curl \$*" >> "${CALL_LOG}"
if [[ "\$*" == *"127.0.0.1:8000"* ]]; then
  [[ -f "${STATE_DIR}/nginx.service.active" ]] && exit 0 || exit 7
fi
if [[ "\$*" == *"127.0.0.1:8080"* ]]; then
  [[ -f "${STATE_DIR}/wings.service.active" ]] && exit 0 || exit 7
fi
exit 0
EOF
chmod +x "${MOCK_CURL}"

run_h() {
  MUTARA_SYSTEMCTL_BIN="${MOCK_SYSTEMCTL}" \
  MUTARA_CURL_BIN="${MOCK_CURL}" \
  MUTARA_WAIT_TRIES=2 \
  "${HELPER}" "$@"
}

# 1. start-panel starts ONLY the 5 Panel units in order
: > "${CALL_LOG}"
run_h start-panel
EXPECTED_START_PANEL=$'start mariadb.service\nstart redis-server.service\nstart php8.3-fpm.service\nstart pteroq.service\nstart nginx.service'
ACTUAL_STARTS="$(grep '^start ' "${CALL_LOG}")"
[[ "${ACTUAL_STARTS}" == "${EXPECTED_START_PANEL}" ]] || fail "start-panel mismatch: got ${ACTUAL_STARTS}"
if grep -Eq 'docker|wings|containerd' "${CALL_LOG}"; then
  fail "start-panel must NEVER touch Docker or Wings!"
fi

# 2. stop-panel stops the 5 Panel units in exact reverse order
: > "${CALL_LOG}"
run_h stop-panel
EXPECTED_STOP_PANEL=$'stop nginx.service\nstop pteroq.service\nstop php8.3-fpm.service\nstop redis-server.service\nstop mariadb.service'
ACTUAL_STOPS="$(grep '^stop ' "${CALL_LOG}")"
[[ "${ACTUAL_STOPS}" == "${EXPECTED_STOP_PANEL}" ]] || fail "stop-panel mismatch: got ${ACTUAL_STOPS}"

# 3. Review Focus #3: start-wings while Panel is stopped auto-starts Panel first, then Docker + Wings
rm -rf "${STATE_DIR}"/*
: > "${CALL_LOG}"
run_h start-wings
ACTUAL_WINGS_STARTS="$(grep '^start ' "${CALL_LOG}")"
EXPECTED_AUTO_FULL=$'start mariadb.service\nstart redis-server.service\nstart php8.3-fpm.service\nstart pteroq.service\nstart nginx.service\nstart containerd.service\nstart docker.socket\nstart docker.service\nstart wings.service'
[[ "${ACTUAL_WINGS_STARTS}" == "${EXPECTED_AUTO_FULL}" ]] || fail "start-wings auto-panel mismatch: got ${ACTUAL_WINGS_STARTS}"

# 4. Review Focus #3: stop-wings stops ONLY Wings & Docker in reverse order, leaving Panel active!
: > "${CALL_LOG}"
run_h stop-wings
EXPECTED_STOP_WINGS=$'stop wings.service\nstop docker.service\nstop docker.socket\nstop containerd.service'
ACTUAL_WINGS_STOPS="$(grep '^stop ' "${CALL_LOG}")"
[[ "${ACTUAL_WINGS_STOPS}" == "${EXPECTED_STOP_WINGS}" ]] || fail "stop-wings mismatch: got ${ACTUAL_WINGS_STOPS}"
[[ -f "${STATE_DIR}/nginx.service.active" && -f "${STATE_DIR}/mariadb.service.active" ]] || fail "stop-wings must leave Panel running!"

# 5. Review Focus #4: enforce-no-autostart disables all 9 units
: > "${CALL_LOG}"
run_h enforce-no-autostart
for u in mariadb.service redis-server.service php8.3-fpm.service pteroq.service nginx.service containerd.service docker.socket docker.service wings.service; do
  grep -Fxq "disable ${u}" "${CALL_LOG}" || fail "enforce-no-autostart missed ${u}"
done

# 6. Reject unknown subcommands with exit code 2
set +e
run_h "rm -rf /" >/dev/null 2>&1
RC=$?
set -e
[[ "${RC}" -eq 2 ]] || fail "Expected exit code 2 on unknown subcommand, got ${RC}"

# 7. Important #2: restart-panel and restart-wings must stop in reverse order then start in forward order
rm -rf "${STATE_DIR}"/*
run_h start-all >/dev/null
: > "${CALL_LOG}"
run_h restart-wings
EXPECTED_RESTART_WINGS=$'stop wings.service\nstop docker.service\nstop docker.socket\nstop containerd.service\nstart containerd.service\nstart docker.socket\nstart docker.service\nstart wings.service'
ACTUAL_RW="$(grep -E '^(stop|start) ' "${CALL_LOG}")"
[[ "${ACTUAL_RW}" == "${EXPECTED_RESTART_WINGS}" ]] || fail "restart-wings order mismatch: got ${ACTUAL_RW}"

: > "${CALL_LOG}"
run_h restart-panel
EXPECTED_RESTART_PANEL=$'stop nginx.service\nstop pteroq.service\nstop php8.3-fpm.service\nstop redis-server.service\nstop mariadb.service\nstart mariadb.service\nstart redis-server.service\nstart php8.3-fpm.service\nstart pteroq.service\nstart nginx.service'
ACTUAL_RP="$(grep -E '^(stop|start) ' "${CALL_LOG}")"
[[ "${ACTUAL_RP}" == "${EXPECTED_RESTART_PANEL}" ]] || fail "restart-panel order mismatch: got ${ACTUAL_RP}"

# 8. Important #3a: is_panel_active must require pteroq.service (if pteroq is down, start-wings must start Panel)
rm -f "${STATE_DIR}/pteroq.service.active"
: > "${CALL_LOG}"
run_h start-wings
grep -Fxq "start pteroq.service" "${CALL_LOG}" || fail "start-wings failed to detect stopped pteroq.service!"

# 9. Important #3b: wait_http timeout must return non-zero so broken Panel startup is never masked
FAIL_CURL="${TMP}/fail-curl"
printf '#!/usr/bin/env bash\nexit 7\n' > "${FAIL_CURL}"
chmod +x "${FAIL_CURL}"
set +e
MUTARA_SYSTEMCTL_BIN="${MOCK_SYSTEMCTL}" MUTARA_CURL_BIN="${FAIL_CURL}" MUTARA_WAIT_TRIES=2 "${HELPER}" start-panel >/dev/null 2>&1
WAIT_RC=$?
set -e
[[ "${WAIT_RC}" -ne 0 ]] || fail "start-panel must exit non-zero when Panel HTTP endpoint fails readiness check!"

echo "ALL HELPER LIFECYCLE TESTS PASSED"
