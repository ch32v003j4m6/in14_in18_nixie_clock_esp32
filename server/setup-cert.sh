#!/usr/bin/env bash
# Сертификат сервера, подписанный вашим УЦ (на машине, где хранится ca.key; ключ УЦ на сервер не копируется).
#   CA_DIR=~/.nixie-cloud-ca ./setup-cert.sh clocks.example.com   -> certs/server.crt, certs/server.key
# Нет УЦ в CA_DIR — создаётся новый; его сертификат (ca.crt) — в прошивку: src/cloud_ca.h.
set -euo pipefail
HOST="${1:?usage: ./setup-cert.sh <server-domain-or-ip>}"
CA_DIR="${CA_DIR:-$HOME/.nixie-cloud-ca}"
mkdir -p certs "$CA_DIR"
if [[ ! -f "$CA_DIR/ca.key" ]]; then
  openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 7300 \
    -keyout "$CA_DIR/ca.key" -out "$CA_DIR/ca.crt" -subj "/CN=Nixie Clock Service CA" 2>/dev/null
  chmod 600 "$CA_DIR/ca.key"
  echo "новый УЦ: $CA_DIR (ca.crt — в прошивку)"
fi
if [[ "$HOST" =~ ^[0-9.]+$ ]]; then SAN="subjectAltName=IP:$HOST,DNS:$HOST"; else SAN="subjectAltName=DNS:$HOST"; fi
openssl req -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes \
  -keyout certs/server.key -out certs/server.csr -subj "/CN=$HOST" 2>/dev/null
openssl x509 -req -in certs/server.csr -CA "$CA_DIR/ca.crt" -CAkey "$CA_DIR/ca.key" -CAcreateserial \
  -days 3650 -out certs/server.crt -extfile <(printf "%s\nextendedKeyUsage=serverAuth\nkeyUsage=digitalSignature" "$SAN") 2>/dev/null
rm -f certs/server.csr
cp "$CA_DIR/ca.crt" certs/ca.crt
openssl verify -CAfile "$CA_DIR/ca.crt" certs/server.crt
