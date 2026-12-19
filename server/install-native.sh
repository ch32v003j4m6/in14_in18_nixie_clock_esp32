#!/usr/bin/env bash
# Установка без Docker (Ubuntu 22.04 / 24.04): Mosquitto из пакетов, бэкенд в venv, служба systemd.
# Запуск на сервере от root из папки, куда скопирован server/:
#   bash install-native.sh
# Перед этим в certs/ должны лежать server.crt и server.key (setup-cert.sh на машине с УЦ).
# Повторный запуск безопасен: обновляет код бэкенда, пароли и данные не трогает.
set -euo pipefail
SRC="$(cd "$(dirname "$0")" && pwd)"
DIR=/opt/nixie-clock-service
API_PORT="${API_PORT:-18443}"
# панель для браузера с обычным сертификатом: каталог с fullchain.pem и privkey.pem (например, Let's Encrypt).
# Пусто — панель только на API_PORT (сертификат своего УЦ, браузер предупредит)
PANEL_CERT_DIR="${PANEL_CERT_DIR:-}"
PANEL_PORT="${PANEL_PORT:-18444}"
PROXY_PORT="${PROXY_PORT:-18445}"   # веб-интерфейс часов через сервер (тоже с сертификатом панели)
USER_NAME=nixieclock

test -f "$SRC/certs/server.crt" -a -f "$SRC/certs/server.key" || { echo "нет certs/server.crt / server.key"; exit 1; }

echo "== пакеты"
DEBIAN_FRONTEND=noninteractive apt-get install -y -q mosquitto python3-venv >/dev/null
PLUGIN="$(dpkg -L mosquitto | grep mosquitto_dynamic_security.so | head -1)"
test -n "$PLUGIN" || { echo "в пакете mosquitto нет mosquitto_dynamic_security.so"; exit 1; }

echo "== пользователь и файлы"
id "$USER_NAME" >/dev/null 2>&1 || useradd --system --home "$DIR" --shell /usr/sbin/nologin "$USER_NAME"
mkdir -p "$DIR/data" "$DIR/certs"
rm -rf "$DIR/backend"
cp -r "$SRC/backend" "$DIR/backend"
chmod -R u=rwX,go=rX "$DIR/backend"   # код читает служба (не root)
install -m 644 "$SRC/certs/server.crt" "$DIR/certs/server.crt"
install -m 600 -o "$USER_NAME" "$SRC/certs/server.key" "$DIR/certs/server.key"
install -d -m 755 /etc/mosquitto/certs
install -m 644 "$SRC/certs/server.crt" /etc/mosquitto/certs/nixie-clock.crt
install -m 640 -g mosquitto "$SRC/certs/server.key" /etc/mosquitto/certs/nixie-clock.key

if [[ ! -f "$DIR/.env" ]]; then
  cat > "$DIR/.env" <<EOF
ADMIN_PASSWORD=$(openssl rand -hex 12)
MQTT_ADMIN_PASSWORD=$(openssl rand -hex 16)
REGISTRATION_KEY=$(openssl rand -hex 8)
EOF
fi
chown "$USER_NAME" "$DIR/.env"; chmod 600 "$DIR/.env"
chown -R "$USER_NAME" "$DIR/data"
set -a; . "$DIR/.env"; set +a

echo "== venv"
test -x "$DIR/venv/bin/python" || python3 -m venv "$DIR/venv"
"$DIR/venv/bin/pip" install -q --upgrade pip
"$DIR/venv/bin/pip" install -q -r "$DIR/backend/requirements.txt"

echo "== mosquitto"
cat > /etc/mosquitto/conf.d/nixie-clock.conf <<EOF
# Сервис часов (install-native.sh). Устройства — только TLS 8883 с учётными записями динамической безопасности.
allow_anonymous false
plugin $PLUGIN
plugin_opt_config_file /var/lib/mosquitto/dynamic-security.json
connection_messages true

# бэкенд — только локально
listener 1883 127.0.0.1

listener 8883
certfile /etc/mosquitto/certs/nixie-clock.crt
keyfile /etc/mosquitto/certs/nixie-clock.key
tls_version tlsv1.2
EOF
if [[ ! -f /var/lib/mosquitto/dynamic-security.json ]]; then
  mosquitto_ctrl dynsec init /var/lib/mosquitto/dynamic-security.json admin "$MQTT_ADMIN_PASSWORD" >/dev/null
  chown mosquitto:mosquitto /var/lib/mosquitto/dynamic-security.json
fi
systemctl enable -q mosquitto
systemctl restart mosquitto

PANEL_ENV=""
if [[ -n "$PANEL_CERT_DIR" ]]; then
  echo "== сертификат панели из $PANEL_CERT_DIR"
  # копия для службы (оригинал читает только root) и обновление копии при продлении сертификата
  cat > /usr/local/sbin/nixie-clock-panel-cert <<EOF
#!/bin/sh
install -m 644 "$PANEL_CERT_DIR/fullchain.pem" "$DIR/certs/panel.crt"
install -m 600 -o $USER_NAME "$PANEL_CERT_DIR/privkey.pem" "$DIR/certs/panel.key"
EOF
  chmod 755 /usr/local/sbin/nixie-clock-panel-cert
  /usr/local/sbin/nixie-clock-panel-cert
  cat > /etc/systemd/system/nixie-clock-panel-cert.service <<EOF
[Unit]
Description=Copy renewed panel certificate for nixie clock service
[Service]
Type=oneshot
ExecStart=/usr/local/sbin/nixie-clock-panel-cert
ExecStartPost=/bin/systemctl restart nixie-clock-backend
EOF
  cat > /etc/systemd/system/nixie-clock-panel-cert.path <<EOF
[Unit]
Description=Watch panel certificate renewal for nixie clock service
[Path]
PathChanged=$PANEL_CERT_DIR/fullchain.pem
[Install]
WantedBy=multi-user.target
EOF
  PANEL_ENV="PANEL_PORT=$PANEL_PORT PROXY_PORT=$PROXY_PORT PANEL_CERT=$DIR/certs/panel.crt PANEL_KEY=$DIR/certs/panel.key"
fi

echo "== служба бэкенда"
cat > /etc/systemd/system/nixie-clock-backend.service <<EOF
[Unit]
Description=Nixie clock service backend
After=network-online.target mosquitto.service
Wants=mosquitto.service

[Service]
User=$USER_NAME
EnvironmentFile=$DIR/.env
Environment=DB_PATH=$DIR/data/clocks.db MQTT_HOST=127.0.0.1 API_PORT=$API_PORT API_CERT=$DIR/certs/server.crt API_KEY=$DIR/certs/server.key $PANEL_ENV
WorkingDirectory=$DIR/backend
ExecStart=$DIR/venv/bin/python run.py
Restart=always
RestartSec=5
NoNewPrivileges=true
ProtectSystem=strict
ProtectHome=true
ReadWritePaths=$DIR/data
PrivateTmp=true
MemoryMax=200M

[Install]
WantedBy=multi-user.target
EOF
systemctl daemon-reload
systemctl enable -q nixie-clock-backend
systemctl restart nixie-clock-backend
if [[ -n "$PANEL_CERT_DIR" ]]; then systemctl enable -q --now nixie-clock-panel-cert.path; fi

echo "== файрвол"
if command -v ufw >/dev/null && ufw status | grep -q "Status: active"; then
  ufw allow 8883/tcp >/dev/null
  ufw allow "$API_PORT"/tcp >/dev/null
  if [[ -n "$PANEL_CERT_DIR" ]]; then ufw allow "$PANEL_PORT"/tcp >/dev/null; ufw allow "$PROXY_PORT"/tcp >/dev/null; fi
fi

sleep 3
systemctl is-active mosquitto nixie-clock-backend
if [[ -n "$PANEL_CERT_DIR" ]]; then
  echo "Панель: https://<адрес>:$PANEL_PORT/  логин admin, пароль — ADMIN_PASSWORD в $DIR/.env"
else
  echo "Панель: https://<адрес>:$API_PORT/  логин admin, пароль — ADMIN_PASSWORD в $DIR/.env"
fi
echo "Ключ регистрации для часов — REGISTRATION_KEY в $DIR/.env"
