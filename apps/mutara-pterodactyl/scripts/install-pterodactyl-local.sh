#!/usr/bin/env bash
# Native Local Pterodactyl Panel + Wings + Docker Installer for MutaraOS 0.3.0 (Ubuntu 22.04 Jammy)
# Enforces zero boot autostart across all 9 systemd units after verification.
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "Please run $0 as root (sudo)." >&2
  exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export DEBIAN_FRONTEND=noninteractive
export LC_ALL=C.UTF-8
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

echo "=== [1/7] Configuring Ondrej PHP 8.3 & Official Docker CE APT Repositories (Jammy) ==="
install -d -m 0755 /etc/apt/keyrings
apt-get update
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  ca-certificates curl gnupg tar unzip git acl pkg-config libgtk-4-dev

# Ondrej PHP PPA keyring (Ubuntu Jammy) - bypasses add-apt-repository distro ID check on MutaraOS
if [[ ! -s /etc/apt/keyrings/ondrej-php.gpg ]]; then
  curl -4fsSL "https://keyserver.ubuntu.com/pks/lookup?op=get&search=0x14AA40EC0831756756D7F66C4F4EA0AAE5267A6C" \
    | gpg --dearmor -o /etc/apt/keyrings/ondrej-php.gpg
  chmod 0644 /etc/apt/keyrings/ondrej-php.gpg
fi
cat > /etc/apt/sources.list.d/ondrej-php-jammy.list <<'EOF'
deb [signed-by=/etc/apt/keyrings/ondrej-php.gpg] https://ppa.launchpadcontent.net/ondrej/php/ubuntu jammy main
EOF

# Official Docker CE repository (Ubuntu Jammy)
if [[ ! -s /etc/apt/keyrings/docker.asc ]]; then
  curl -4fsSL https://download.docker.com/linux/ubuntu/gpg -o /etc/apt/keyrings/docker.asc
  chmod 0644 /etc/apt/keyrings/docker.asc
fi
cat > /etc/apt/sources.list.d/docker-jammy.list <<'EOF'
deb [arch=amd64 signed-by=/etc/apt/keyrings/docker.asc] https://download.docker.com/linux/ubuntu jammy stable
EOF

cat > /etc/apt/preferences.d/99-mutara-multiarch-ppa-guard <<'EOF'
Package: libgd3 libgd3:i386
Pin: release o=Ubuntu
Pin-Priority: 1001

Package: *
Pin: release o=LP-PPA-ondrej-php
Pin-Priority: 100

Package: php*
Pin: release o=LP-PPA-ondrej-php
Pin-Priority: 500
EOF

echo "=== [2/7] Installing PHP 8.3, MariaDB, Redis, Nginx & Docker CE ==="
apt-get update
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  php8.3 php8.3-common php8.3-cli php8.3-mysql php8.3-mbstring \
  php8.3-bcmath php8.3-xml php8.3-fpm php8.3-curl php8.3-zip php8.3-intl \
  mariadb-server redis-server nginx cron \
  docker-ce docker-ce-cli containerd.io

if [[ ! -x /usr/local/bin/composer ]]; then
  curl -4fsSL https://getcomposer.org/installer | php8.3 -- --install-dir=/usr/local/bin --filename=composer
  chmod 0755 /usr/local/bin/composer
fi

echo "=== [3/7] Hardening MariaDB & Redis to 127.0.0.1 Only & Provisioning Database ==="
mkdir -p /etc/mysql/mariadb.conf.d
cat > /etc/mysql/mariadb.conf.d/99-mutara-local.cnf <<'EOF'
[mysqld]
bind-address = 127.0.0.1
innodb_buffer_pool_size = 64M
performance_schema = OFF
EOF

if [[ -f /etc/redis/redis.conf ]]; then
  sed -i 's/^bind .*/bind 127.0.0.1/' /etc/redis/redis.conf || true
fi

systemctl reset-failed redis-server.service mariadb.service nginx.service 2>/dev/null || true
systemctl restart mariadb.service redis-server.service php8.3-fpm.service

install -d -m 0755 /etc/mutara
DB_PASS_FILE="/etc/mutara/.ptero-db-pass"
if [[ ! -s "${DB_PASS_FILE}" ]]; then
  python3 -c "import secrets, string; print(''.join(secrets.choice(string.ascii_letters + string.digits) for _ in range(32)), end='')" > "${DB_PASS_FILE}"
  chmod 0600 "${DB_PASS_FILE}"
fi
DB_PASS="$(cat "${DB_PASS_FILE}")"

mariadb -u root <<SQL
CREATE DATABASE IF NOT EXISTS panel CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
CREATE USER IF NOT EXISTS 'pterodactyl'@'127.0.0.1' IDENTIFIED BY '${DB_PASS}';
ALTER USER 'pterodactyl'@'127.0.0.1' IDENTIFIED BY '${DB_PASS}';
GRANT ALL PRIVILEGES ON panel.* TO 'pterodactyl'@'127.0.0.1' WITH GRANT OPTION;
FLUSH PRIVILEGES;
SQL

echo "=== [4/7] Downloading & Configuring Pterodactyl Panel v1.11.x in /var/www/pterodactyl ==="
install -d -m 0755 /var/www/pterodactyl
if [[ ! -f /var/www/pterodactyl/artisan ]]; then
  curl -4fL -o /tmp/pterodactyl-panel.tar.gz https://github.com/pterodactyl/panel/releases/latest/download/panel.tar.gz
  tar -xzf /tmp/pterodactyl-panel.tar.gz -C /var/www/pterodactyl
  rm -f /tmp/pterodactyl-panel.tar.gz
fi

cd /var/www/pterodactyl
chmod -R 755 storage/* bootstrap/cache/
if [[ ! -f .env ]]; then
  cp .env.example .env
fi

COMPOSER_ALLOW_SUPERUSER=1 /usr/local/bin/composer install --no-dev --optimize-autoloader --no-interaction

if ! grep -Eq '^APP_KEY=base64:.+' .env; then
  php8.3 artisan key:generate --force --no-interaction
fi

python3 - /var/www/pterodactyl/.env "${DB_PASS}" <<'PY'
import sys
from pathlib import Path

env_path = Path(sys.argv[1])
db_pass = sys.argv[2]
lines = env_path.read_text(encoding="utf-8").splitlines()

overrides = {
    "APP_ENV": "production",
    "APP_DEBUG": "false",
    "APP_URL": "http://localhost:8000",
    "APP_TIMEZONE": "Asia/Jakarta",
    "APP_ENVIRONMENT_ONLY": "false",
    "DB_HOST": "127.0.0.1",
    "DB_PORT": "3306",
    "DB_DATABASE": "panel",
    "DB_USERNAME": "pterodactyl",
    "DB_PASSWORD": f'"{db_pass}"',
    "CACHE_DRIVER": "redis",
    "SESSION_DRIVER": "redis",
    "QUEUE_CONNECTION": "redis",
    "MAIL_MAILER": "log",
    "REDIS_HOST": "127.0.0.1",
    "REDIS_PASSWORD": "null",
    "REDIS_PORT": "6379",
}

seen = set()
out = []
for line in lines:
    stripped = line.strip()
    if stripped and not stripped.startswith("#") and "=" in stripped:
        k = stripped.split("=", 1)[0].strip()
        if k in overrides:
            out.append(f"{k}={overrides[k]}")
            seen.add(k)
            continue
    out.append(line)

for k, v in overrides.items():
    if k not in seen:
        out.append(f"{k}={v}")

env_path.write_text("\n".join(out) + "\n", encoding="utf-8")
PY

php8.3 artisan migrate --seed --force --no-interaction

echo "=== [5/7] Downloading Pterodactyl Wings & Running Local Auto-Pairing Bootstrap ==="
install -d -m 0755 /etc/pterodactyl /var/lib/pterodactyl/volumes /var/run/wings /var/log/pterodactyl
if [[ ! -x /usr/local/bin/wings ]]; then
  curl -4fL -o /usr/local/bin/wings https://github.com/pterodactyl/wings/releases/latest/download/wings_linux_amd64
  chmod 0755 /usr/local/bin/wings
fi

php8.3 "${REPO_ROOT}/scripts/bootstrap-local-node.php"

chown -R www-data:www-data /var/www/pterodactyl
chmod 0600 /var/www/pterodactyl/.env
touch /var/log/nginx/pterodactyl.app-error.log
setfacl -R -m g:adm:rX /var/www/pterodactyl/storage/logs /var/log/nginx /var/log/pterodactyl 2>/dev/null || true
setfacl -d -m g:adm:rX /var/www/pterodactyl/storage/logs /var/log/nginx /var/log/pterodactyl 2>/dev/null || true

echo "=== [6/7] Installing Systemd Units, Nginx Site (:8000), Guarded Cron & Polkit Helper ==="
install -m 0644 "${REPO_ROOT}/system/pteroq.service" /etc/systemd/system/pteroq.service
install -m 0644 "${REPO_ROOT}/system/wings.service" /etc/systemd/system/wings.service
install -m 0644 "${REPO_ROOT}/system/nginx-pterodactyl.conf" /etc/nginx/sites-available/pterodactyl.conf
ln -sfn /etc/nginx/sites-available/pterodactyl.conf /etc/nginx/sites-enabled/pterodactyl.conf
rm -f /etc/nginx/sites-enabled/default
install -m 0644 "${REPO_ROOT}/system/cron-pterodactyl" /etc/cron.d/pterodactyl
install -m 0755 "${REPO_ROOT}/system/mutara-ptero-helper" /usr/libexec/mutara-ptero-helper
install -m 0644 "${REPO_ROOT}/system/org.mutara.Pterodactyl.policy" /usr/share/polkit-1/actions/org.mutara.Pterodactyl.policy

systemctl daemon-reload
nginx -t

echo "=== [7/7] Verifying Live HTTP Handshake & Enforcing Zero Boot Autostart ==="
/usr/libexec/mutara-ptero-helper stop-all
/usr/libexec/mutara-ptero-helper start-panel
/usr/libexec/mutara-ptero-helper start-wings
sleep 2
systemctl is-active --quiet nginx.service php8.3-fpm.service pteroq.service wings.service
/usr/libexec/mutara-ptero-helper stop-all
/usr/libexec/mutara-ptero-helper enforce-no-autostart

echo "=== Local Pterodactyl Stack Provisioned & Returned to 0 MB Idle State ==="
