#!/usr/bin/env bash
# Live TDD Integration Audit for Native Local Pterodactyl Panel + Wings + Docker Stack
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

fail() {
  echo "[FAIL] $*" >&2
  exit 1
}

echo "[1/7] Checking installed Pterodactyl Panel, Wings, helper & cron guard files..."
[[ -f /var/www/pterodactyl/artisan ]] || fail "Missing /var/www/pterodactyl/artisan"
[[ -x /usr/local/bin/wings ]] || fail "Missing executable /usr/local/bin/wings"
[[ -f /etc/pterodactyl/config.yml ]] || fail "Missing /etc/pterodactyl/config.yml"
[[ -f /etc/cron.d/pterodactyl ]] || fail "Missing /etc/cron.d/pterodactyl"
[[ -x /usr/libexec/mutara-ptero-helper ]] || fail "Missing /usr/libexec/mutara-ptero-helper"
[[ -f /etc/mutara/pterodactyl-local.json ]] || fail "Missing /etc/mutara/pterodactyl-local.json"
su - "${SUDO_USER:-mukti}" -c "test -r /etc/mutara/pterodactyl-local.json" \
  || fail "/etc/mutara/pterodactyl-local.json is not readable by unprivileged user!"
grep -Eq '^MAIL_MAILER=log$' /var/www/pterodactyl/.env \
  || fail "/var/www/pterodactyl/.env must set MAIL_MAILER=log for local non-SMTP operation!"

grep -Fq "systemctl is-active --quiet pteroq.service" /etc/cron.d/pterodactyl \
  || fail "/etc/cron.d/pterodactyl missing pteroq.service active guard!"

echo "[2/7] Testing start-panel (Panel online, Wings & Docker stay inactive)..."
/usr/libexec/mutara-ptero-helper stop-all >/dev/null
/usr/libexec/mutara-ptero-helper start-panel

HTTP_CODE="$(curl -sS -o /dev/null -w '%{http_code}' http://127.0.0.1:8000/auth/login)"
[[ "${HTTP_CODE}" == "200" ]] || fail "Expected HTTP 200 on http://127.0.0.1:8000/auth/login, got ${HTTP_CODE}"

if systemctl is-active --quiet docker.service || systemctl is-active --quiet wings.service; then
  fail "docker.service or wings.service became active during start-panel!"
fi

echo "[3/7] Testing Review Focus #5: idempotent re-run of bootstrap-local-node.php..."
php8.3 "${REPO_ROOT}/scripts/bootstrap-local-node.php"

echo "[4/7] Testing start-wings (Docker + Wings online and speaking HTTP on 127.0.0.1:8080)..."
/usr/libexec/mutara-ptero-helper start-wings
sleep 2
systemctl is-active --quiet wings.service || fail "wings.service failed to stay active!"
WINGS_CODE="$(curl -sS -o /dev/null -w '%{http_code}' http://127.0.0.1:8080/api/system || true)"
[[ "${WINGS_CODE}" == "401" || "${WINGS_CODE}" == "200" ]] \
  || fail "Expected HTTP 401/200 from Wings API on 127.0.0.1:8080, got '${WINGS_CODE}'"
LISTENERS="$(ss -tln)"
if grep -Eq '0\.0\.0\.0:(8080|2022)\b|\*:(8080|2022)\b|\[::\]:(8080|2022)\b' <<< "${LISTENERS}"; then
  fail "Non-SSL Wings API (:8080) or SFTP (:2022) bound to wildcard 0.0.0.0/:: instead of 127.0.0.1!"
fi
grep -Eq '127\.0\.0\.1:8080\b' <<< "${LISTENERS}" || fail "Wings API not listening on 127.0.0.1:8080"
grep -Eq '127\.0\.0\.1:2022\b' <<< "${LISTENERS}" || fail "Wings SFTP not listening on 127.0.0.1:2022"

echo "[5/7] Testing Review Focus #3: stop-wings stops Wings+Docker while Panel stays HTTP 200..."
/usr/libexec/mutara-ptero-helper stop-wings
for u in wings.service docker.service docker.socket containerd.service; do
  if systemctl is-active --quiet "${u}"; then
    fail "${u} remained active after stop-wings!"
  fi
done
HTTP_CODE_AFTER="$(curl -sS -o /dev/null -w '%{http_code}' http://127.0.0.1:8000/auth/login)"
[[ "${HTTP_CODE_AFTER}" == "200" ]] || fail "Panel stopped responding after stop-wings (got ${HTTP_CODE_AFTER})!"

echo "[6/7] Testing stop-all shuts down all 9 units cleanly..."
/usr/libexec/mutara-ptero-helper stop-all
ALL_UNITS=(
  mariadb.service redis-server.service php8.3-fpm.service pteroq.service nginx.service
  containerd.service docker.socket docker.service wings.service
)
for u in "${ALL_UNITS[@]}"; do
  if systemctl is-active --quiet "${u}"; then
    fail "${u} is still active after stop-all!"
  fi
done

echo "[7/7] Testing Review Focus #4: zero boot autostart across all 9 units..."
for u in "${ALL_UNITS[@]}"; do
  state="$(systemctl is-enabled "${u}" 2>/dev/null || true)"
  if [[ "${state}" == "enabled" ]]; then
    fail "Unit ${u} is still enabled at boot (${state})!"
  fi
done

echo "ALL PROVISIONED STACK TESTS PASSED"
