#!/usr/bin/env bash
# make_certs.sh: create our own certificate authority (CA) and a server certificate for Mosquitto.
#
# Usage:  certs/make_certs.sh <hostname-or-IP> [more hostnames or IPs ...]
# Example: certs/make_certs.sh localhost 192.168.10.5
#
# Why our own CA: the broker runs on a laptop in the lab, so no public CA will sign it. The ESP32 gets
# ca.crt embedded in secrets.h and refuses any broker whose certificate was not signed by this CA.
# The names you pass go into the certificate's Subject Alternative Name (SAN); the ESP32 checks the
# broker address it connects to against that list, so include the IP the node will use.
#
# Output goes to certs/out/ (git-ignored). The broker's files are also copied to backend/mosquitto/certs/.
# Re-running keeps the existing CA (so already-flashed nodes stay valid) and only re-issues the server cert.
set -euo pipefail

if [ "$#" -lt 1 ]; then
  echo "usage: $0 <hostname-or-IP> [more ...]" >&2
  exit 1
fi

here="$(cd "$(dirname "$0")" && pwd)"
out="$here/out"
broker_dir="$here/../backend/mosquitto/certs"
mkdir -p "$out" "$broker_dir"

# --- 1. The CA: made once, valid ~3 years. Keep ca.key private (never commit it). ---
if [ ! -f "$out/ca.key" ]; then
  echo "Creating a new CA in $out"
  openssl genrsa -out "$out/ca.key" 2048
  openssl req -x509 -new -key "$out/ca.key" -sha256 -days 1095 \
    -subj "/CN=CSE464 Lab Occupancy CA" -out "$out/ca.crt"
else
  echo "Keeping the existing CA in $out"
fi

# --- 2. The SAN list: IP addresses and DNS names go in different SAN fields. ---
san=""
for name in "$@"; do
  if [[ "$name" =~ ^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    entry="IP:$name"
  else
    entry="DNS:$name"
  fi
  if [ -z "$san" ]; then san="$entry"; else san="$san,$entry"; fi
done
echo "Server certificate names: $san"

# --- 3. The server key + certificate signed by the CA, valid ~1 year. ---
openssl genrsa -out "$out/server.key" 2048
openssl req -new -key "$out/server.key" -subj "/CN=$1" -out "$out/server.csr"
printf "subjectAltName=%s\nextendedKeyUsage=serverAuth\n" "$san" > "$out/server.ext"
openssl x509 -req -in "$out/server.csr" -CA "$out/ca.crt" -CAkey "$out/ca.key" -CAcreateserial \
  -days 365 -sha256 -extfile "$out/server.ext" -out "$out/server.crt"
rm -f "$out/server.csr" "$out/server.ext"

# --- 4. Hand the broker its files. Mosquitto runs as uid 1883 in the container, so it must be able to
#        read the key; 644 is acceptable on a single-user laptop and avoids a chown that needs root. ---
cp "$out/ca.crt" "$out/server.crt" "$out/server.key" "$broker_dir/"
chmod 644 "$broker_dir/server.key"

openssl verify -CAfile "$out/ca.crt" "$out/server.crt"
echo
echo "Done. Next:"
echo "  - paste $out/ca.crt into firmware/door-node/include/secrets.h (CA_CERT_PEM)"
echo "  - restart the broker:  cd backend && docker compose restart mosquitto"
