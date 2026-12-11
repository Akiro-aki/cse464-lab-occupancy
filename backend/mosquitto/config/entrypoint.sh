#!/bin/sh
# Container start script for Mosquitto: build the password file from environment variables (which
# docker-compose.yml takes from backend/.env), then start the broker as usual.
# Doing it here means the hashed password file is never written into the repo folder, and changing a
# password is just: edit .env, then `docker compose up -d mosquitto`.
set -eu

PASSWD=/tmp/mosquitto_passwd
ACL=/tmp/mosquitto_acl
# umask 077: every file made from here on is private to its owner from the start (Mosquitto warns about,
# and future versions refuse, password/ACL files that others can read).
umask 077
rm -f "$PASSWD"
touch "$PASSWD"
# mosquitto_passwd stores a salted hash, never the plain password. -b takes the password as an argument
# (fine here: it only exists inside this container's start-up).
mosquitto_passwd -b "$PASSWD" lab301-node "$MQTT_PASS_NODE"
mosquitto_passwd -b "$PASSWD" sim-node    "$MQTT_PASS_SIM"
mosquitto_passwd -b "$PASSWD" nodered     "$MQTT_PASS_NODERED"
mosquitto_passwd -b "$PASSWD" student     "$MQTT_PASS_STUDENT"
# The ACL in the repo is mounted read-only and owned by your user, so use a private copy.
cp /mosquitto/config/acl "$ACL"
# The broker drops root and runs as user 'mosquitto', which must own both files (and nobody else read them).
chown mosquitto:mosquitto "$PASSWD" "$ACL"
chmod 0700 "$PASSWD" "$ACL"

exec mosquitto -c /mosquitto/config/mosquitto.conf
