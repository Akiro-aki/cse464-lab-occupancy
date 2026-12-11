#!/usr/bin/env bash
# setup.sh: one-time set-up of the back end on a new laptop.
#   1. creates backend/.env from .env.example, replacing every CHANGE_ME with a fresh random password
#   2. writes student-app/config.js (broker address + the read-only student login) for the web page
# Safe to re-run: an existing .env is kept (so passwords already flashed into the node stay valid);
# only config.js is rewritten, e.g. after the laptop's IP changed.
#
# Usage:  ./setup.sh [broker-address-for-the-student-page]
#   The address is what students' phones will use to reach this laptop, e.g. 192.168.10.5.
#   Leave it out to use the address the page itself was loaded from (works when nginx and Mosquitto run
#   on the same laptop, which is our set-up).
set -euo pipefail
cd "$(dirname "$0")"

# --- 1. .env with random passwords ---
if [ -f .env ]; then
  echo ".env already exists: keeping its passwords."
else
  # Each placeholder gets its own 24-character random value (awk asks openssl once per line). hex has no
  # characters that need escaping in .env, shell, URLs or MQTT. awk + openssl work the same on Linux,
  # macOS and Git Bash, unlike `sed -i`.
  awk '{
    if (index($0, "CHANGE_ME_RUN_SETUP") > 0) {
      cmd = "openssl rand -hex 12"; cmd | getline value; close(cmd)
      sub("CHANGE_ME_RUN_SETUP", value)
    }
    print
  }' .env.example > .env
  chmod 600 .env
  echo "Created .env with random passwords (chmod 600)."
fi

# Node-RED runs as uid 1000 in its container and writes into backend/nodered. On Linux a bind-mounted
# folder keeps your own uid, so if yours isn't 1000, run Node-RED as you. (Docker Desktop on macOS and
# Windows maps permissions itself, so 1000 is fine there.)
if ! grep -q '^NODERED_UID=' .env; then
  if [ "$(uname)" = "Linux" ]; then
    printf 'NODERED_UID=%s\nNODERED_GID=%s\n' "$(id -u)" "$(id -g)" >> .env
  else
    printf 'NODERED_UID=1000\nNODERED_GID=1000\n' >> .env
  fi
fi

# --- 2. student-app/config.js from the template ---
student_pass="$(grep '^MQTT_PASS_STUDENT=' .env | cut -d= -f2)"
broker_host="${1:-}"
sed -e "s|__STUDENT_PASSWORD__|$student_pass|" \
    -e "s|__BROKER_HOST__|$broker_host|" \
    student-app/config.example.js > student-app/config.js
echo "Wrote student-app/config.js (broker host: ${broker_host:-same as the page})."

echo
echo "Next:"
echo "  ../certs/make_certs.sh localhost <this laptop's IP>   # TLS certificate for the broker"
echo "  docker compose up -d --build"
echo "  Logins are in backend/.env (Node-RED :1880, staff dashboard :1880/dashboard, Grafana :3000)."
