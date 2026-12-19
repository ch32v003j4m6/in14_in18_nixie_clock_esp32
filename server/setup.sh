#!/usr/bin/env bash
# Первичная настройка сервиса (на сервере, из папки server/).
#   ./setup.sh <адрес-сервера>     — домен (clocks.example.com) или IP, по которому часы будут подключаться
# Делает: сертификат сервера, подписанный вашим УЦ; .env со случайными паролями; учётную запись admin брокера.
# УЦ (ca.key / ca.crt) ищется в CA_DIR (по умолчанию ./certs). Сертификат УЦ зашит в прошивку
# (src/cloud_ca.h) — для всех серверов нужен один и тот же УЦ, ca.key храните в надёжном месте.
set -euo pipefail
HOST="${1:?usage: ./setup.sh <server-domain-or-ip>}"
CA_DIR="${CA_DIR:-./certs}"
mkdir -p certs "$CA_DIR"

if [[ ! -f "$CA_DIR/ca.key" ]]; then
  echo "== новый УЦ в $CA_DIR (сертификат УЦ — в прошивку: src/cloud_ca.h)"
  openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 7300 \
    -keyout "$CA_DIR/ca.key" -out "$CA_DIR/ca.crt" -subj "/CN=Nixie Clock Service CA" 2>/dev/null
  chmod 600 "$CA_DIR/ca.key"
fi

echo "== сертификат сервера для $HOST"
if [[ "$HOST" =~ ^[0-9.]+$ ]]; then
  # mbedTLS в часах сверяет адрес только с DNS-именами и CN, поэтому IP — и как DNS-имя
  SAN="subjectAltName=IP:$HOST,DNS:$HOST"
else
  SAN="subjectAltName=DNS:$HOST"
fi
openssl req -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes \
  -keyout certs/server.key -out certs/server.csr -subj "/CN=$HOST" 2>/dev/null
openssl x509 -req -in certs/server.csr -CA "$CA_DIR/ca.crt" -CAkey "$CA_DIR/ca.key" -CAcreateserial \
  -days 3650 -out certs/server.crt -extfile <(printf "%s\nextendedKeyUsage=serverAuth\nkeyUsage=digitalSignature" "$SAN") 2>/dev/null
rm -f certs/server.csr
cp "$CA_DIR/ca.crt" certs/ca.crt 2>/dev/null || true
chmod 644 certs/server.key   # читает брокер (пользователь mosquitto в контейнере)

if [[ ! -f .env ]]; then
  echo "== .env"
  cat > .env <<EOF
ADMIN_PASSWORD=$(openssl rand -hex 12)
MQTT_ADMIN_PASSWORD=$(openssl rand -hex 16)
REGISTRATION_KEY=$(openssl rand -hex 8)
EOF
  chmod 600 .env
fi
set -a; . ./.env; set +a

echo "== учётная запись admin брокера"
docker compose run --rm --no-deps --entrypoint sh mosquitto -c \
  "test -f /mosquitto/data/dynamic-security.json || mosquitto_ctrl dynsec init /mosquitto/data/dynamic-security.json admin '$MQTT_ADMIN_PASSWORD'"

echo
echo "Готово. Запуск: docker compose up -d --build"
echo "Панель: https://$HOST:18443/  (логин admin, пароль ADMIN_PASSWORD из .env)"
echo "В часах: адрес сервера $HOST, ключ REGISTRATION_KEY из .env"
echo "Открыть наружу порты 18443 и 8883 (TCP)."
