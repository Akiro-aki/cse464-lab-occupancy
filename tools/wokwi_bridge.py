#!/usr/bin/env python3
"""wokwi_bridge.py: connects the Wokwi simulation (lab_demo) to the back end through its serial port.

On Wokwi's free plan the simulated ESP32 can only reach the public internet, not the broker on this laptop
(that needs the paid "Private IoT Gateway"). So the simulation talks over its SERIAL port instead:

  lab_demo (Wokwi) --serial--> Wokwi RFC2217 server :4000 --> this bridge --MQTT/TLS :8883--> Mosquitto
                   <--serial--                              <--  cmd/capacity, cmd/reset, cmd/fan  <--

- The sketch prints one line per MQTT message:   @mqtt occupancy {"count":3,"capacity":25,"status":"available"}
  The bridge adds the topic prefix (cse464/sim/wokwi01/...) and "ts" (the simulation has no NTP clock), and
  publishes with the QoS/retain of plan §7.2.
- Commands from the dashboard are typed into the sketch as ordinary serial commands: "cap 30", "reset",
  "fan on|off|auto", "fanrule 29.5 80" (the adjustable fan rule). Every 10 s the bridge types "bridge on", so the sketch knows the back end is there.
- The bridge owns node/status: online while both sides are connected, offline (last will, or published
  when the simulator stops).

Everything it forwards is SYNTHETIC (it comes from a simulator). It goes under building "sim", the student
app marks it "SIMULATED", and it must never be used for report figures (CLAUDE.md).

Needs: wokwi.toml with  rfc2217ServerPort = 4000  (python sim/wokwi/wokwi_tool.py select lab_demo writes it),
and the simulator tab visible in VS Code (Wokwi pauses a hidden simulation).

Examples:
  MQTT_PASS_SIM=... python tools/wokwi_bridge.py          # Wokwi on localhost:4000 -> broker localhost:8883
  python tools/wokwi_bridge.py --dry-run                  # only print what would be published
  python tools/wokwi_bridge.py --serial socket://localhost:5000 --dry-run   # any pyserial URL works
  python tools/wokwi_bridge.py --serial /dev/ttyUSB0 --echo serial.log      # real board (lab_usb env);
      then `tail -f serial.log` in another terminal is a serial monitor (only one program can open the port)
"""
import argparse
import getpass
import json
import os
import queue
import sys
import time

import paho.mqtt.client as mqtt
import serial  # pyserial

KEEPALIVE_S = 15         # short, so the last will fires quickly if the bridge dies
HEARTBEAT_S = 10         # "bridge on" every 10 s; the sketch gives up after 30 s without one
RETRY_S = 2              # how often to try opening the serial port while the simulator is stopped
SILENT_WARN_S = 10       # lab_demo redraws its live line every second, so 10 s of silence means "paused"
FIRMWARE_VERSION = "wokwi-lab_demo"

# QoS and retain for each kind of message the sketch may send (plan §7.2). Anything else is ignored.
TOPICS = {
    "door/event": (1, False),
    "occupancy": (1, True),
    "env": (0, True),
    "actuator/state": (1, True),
}


def now_ms():
    """Epoch milliseconds, the timestamp format of the MQTT contract (plan §7.2)."""
    return int(time.time() * 1000)


def parse_line(raw):
    """Turn one line from the sketch into (kind, payload dict), or None if it is not an @mqtt line.

    The sketch redraws a live status line with '\\r' (carriage return) and no newline, so text from it can
    end up in front of an @mqtt line. Only the part after the last '\\r' is what really starts the line.
    (The '\\r' of the line's own "\\r\\n" ending is removed first, or nothing would be left after it.)
    """
    line = raw.rstrip("\r\n").split("\r")[-1].strip()
    if not line.startswith("@mqtt "):
        return None
    parts = line.split(" ", 2)  # "@mqtt", kind, json
    if len(parts) != 3 or parts[1] not in TOPICS:
        print("  skipped (unknown kind): %s" % line)
        return None
    try:
        payload = json.loads(parts[2])
    except ValueError:
        print("  skipped (not JSON): %s" % line)
        return None
    if not isinstance(payload, dict):
        print("  skipped (not a JSON object): %s" % line)
        return None
    return parts[1], payload


def command_for(topic, text):
    """Translate an MQTT command into the serial command the sketch understands, or None.
    (The sketch checks the fanrule ranges itself, like the firmware will.)"""
    try:
        data = json.loads(text)
    except ValueError:
        return None
    if not isinstance(data, dict):
        return None
    command = topic.rsplit("/", 1)[-1]
    if command == "capacity" and isinstance(data.get("capacity"), int) and data["capacity"] > 0:
        return "cap %d" % data["capacity"]
    if command == "reset":
        return "reset"
    if command == "fan" and data.get("fan") in ("on", "off", "auto"):
        return "fan " + data["fan"]
    if command == "fan_rule" and isinstance(data.get("on_c"), (int, float)) and isinstance(data.get("busy_pct"), int):
        return "fanrule %.1f %d" % (data["on_c"], data["busy_pct"])
    return None


class Bridge:
    def __init__(self, args):
        self.args = args
        self.base = "cse464/%s/%s" % (args.building, args.lab)
        self.client = None
        self.port = None
        # paho runs its callbacks in its own thread. Commands are handed to the main loop through this
        # queue, so only ONE thread ever writes to the serial port.
        self.commands = queue.Queue()
        self.echo = None  # file that gets a copy of the raw serial output (--echo), or None

    # ---------------------------------------------------------------- MQTT side

    def publish(self, suffix, payload, qos, retain):
        topic = self.base + "/" + suffix
        text = json.dumps(payload)
        print("%s  %s%s  %s" % (time.strftime("%H:%M:%S"), topic, " (retained)" if retain else "", text))
        if self.client is not None:
            self.client.publish(topic, text, qos=qos, retain=retain)

    def publish_status(self, state):
        payload = {"state": state}
        if state == "online":
            payload["fw"] = FIRMWARE_VERSION
        self.publish("node/status", payload, qos=1, retain=True)

    def on_connect(self, client, userdata, flags, reason_code, properties):
        if reason_code.is_failure:
            print("Broker refused the connection: %s (check the user/password and the ACL)" % reason_code,
                  file=sys.stderr)
            return
        print("Connected to the broker. Subscribing to %s/cmd/#" % self.base)
        client.subscribe(self.base + "/cmd/#", qos=1)
        if self.port is not None:
            self.publish_status("online")

    def on_message(self, client, userdata, msg):
        text = msg.payload.decode(errors="replace")
        line = command_for(msg.topic, text)
        print("%s  COMMAND %s  %s  ->  %s" % (time.strftime("%H:%M:%S"), msg.topic, text,
                                              repr(line) if line else "ignored"))
        if line:
            self.commands.put(line)

    def connect_broker(self):
        password = os.environ.get("MQTT_PASS_SIM")
        if not password:
            password = getpass.getpass("MQTT password for %s (MQTT_PASS_SIM in backend/.env): " % self.args.user)
        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="wokwi-%s-%s" % (self.args.lab, os.getpid()))
        client.username_pw_set(self.args.user, password)
        client.tls_set(ca_certs=self.args.ca)  # checks the broker's certificate against OUR CA
        client.will_set(self.base + "/node/status", json.dumps({"state": "offline"}), qos=1, retain=True)
        client.on_connect = self.on_connect
        client.on_message = self.on_message
        client.connect(self.args.host, self.args.port, keepalive=KEEPALIVE_S)
        client.loop_start()  # network traffic runs in a background thread
        self.client = client

    # ---------------------------------------------------------------- serial side

    def write_serial(self, line):
        self.port.write((line + "\n").encode())

    def run_serial_session(self):
        """Forward lines until the simulator goes away. Returns normally when the port closes or fails."""
        print("Serial connected (%s). Typing 'bridge on' into the sketch." % self.args.serial)
        self.publish_status("online")
        # Commands that arrived while the simulator was stopped are out of date: drop them, except that
        # the retained cmd/capacity is resent by the broker whenever we resubscribe.
        while not self.commands.empty():
            self.commands.get()
        if self.client is not None:
            self.client.subscribe(self.base + "/cmd/#", qos=1)
        buffer = b""
        next_heartbeat = 0.0
        last_data_at = time.time()
        warned_silent = False
        while True:
            if time.time() >= next_heartbeat:
                self.write_serial("bridge on")
                next_heartbeat = time.time() + HEARTBEAT_S
            while not self.commands.empty():
                self.write_serial(self.commands.get())
            chunk = self.port.read(256)  # waits at most the port timeout (0.2 s)
            if chunk:
                last_data_at = time.time()
                if warned_silent:
                    print("The simulator is running again.")
                    warned_silent = False
            elif not warned_silent and time.time() - last_data_at > SILENT_WARN_S:
                # Connected but silent: Wokwi pauses the simulation while its tab is not visible.
                print("No output from the simulator for %d s: it is paused. Wokwi pauses a simulation whose tab "
                      "is hidden: keep the simulator tab visible (e.g. drag it into its own window), or press "
                      "its play button." % SILENT_WARN_S)
                warned_silent = True
            if chunk and self.echo is not None:
                # Raw bytes, so the sketch's live status line (redrawn with \r) also works in `tail -f`.
                self.echo.write(chunk)
                self.echo.flush()
            buffer += chunk
            while b"\n" in buffer:
                raw, buffer = buffer.split(b"\n", 1)
                parsed = parse_line(raw.decode(errors="replace"))
                if parsed is None:
                    continue
                kind, payload = parsed
                payload["ts"] = now_ms()
                qos, retain = TOPICS[kind]
                self.publish(kind, payload, qos, retain)

    def run(self):
        if self.args.dry_run:
            print("Dry run: printing what would be published, not connecting to the broker.")
        else:
            self.connect_broker()
        waiting_said = False
        while True:
            try:
                self.port = serial.serial_for_url(self.args.serial, baudrate=115200, timeout=0.2)
            except (serial.SerialException, OSError) as error:
                if not waiting_said:
                    print("Waiting for the simulator on %s (%s). Start it in VS Code and keep its tab visible."
                          % (self.args.serial, error))
                    waiting_said = True
                time.sleep(RETRY_S)
                continue
            waiting_said = False
            try:
                self.run_serial_session()
            except (serial.SerialException, OSError) as error:
                print("Serial connection lost (%s): the simulator stopped." % error)
            finally:
                self.port.close()
                self.port = None
            self.publish_status("offline")


def main():
    parser = argparse.ArgumentParser(description="Connect the Wokwi lab_demo simulation to the MQTT back end.")
    parser.add_argument("--serial", default="rfc2217://localhost:4000",
                        help="pyserial URL of the simulated serial port (default rfc2217://localhost:4000)")
    parser.add_argument("--host", default="localhost", help="broker address (must be in the server certificate)")
    parser.add_argument("--port", type=int, default=8883, help="broker TLS port (default 8883)")
    parser.add_argument("--ca", default="certs/out/ca.crt", help="our CA certificate (from certs/make_certs.sh)")
    parser.add_argument("--user", default="sim-node", help="MQTT user; password from $MQTT_PASS_SIM or a prompt")
    parser.add_argument("--building", default="sim", help="topic level 2 (default 'sim', kept apart from real labs)")
    parser.add_argument("--lab", default="wokwi01", help="topic level 3 (default 'wokwi01')")
    parser.add_argument("--dry-run", action="store_true", help="print what would be published, no broker needed")
    parser.add_argument("--echo", metavar="FILE",
                        help="also copy everything the sketch prints to FILE; watch it with `tail -f FILE`")
    args = parser.parse_args()

    bridge = Bridge(args)
    if args.echo:
        bridge.echo = open(args.echo, "ab")
    try:
        bridge.run()
    except KeyboardInterrupt:
        print("\nStopping.")
    if bridge.client is not None:
        # A clean goodbye: say "offline" ourselves (a clean disconnect does not fire the last will).
        bridge.publish_status("offline")
        time.sleep(0.5)  # let it leave before we disconnect
        bridge.client.disconnect()
        bridge.client.loop_stop()


if __name__ == "__main__":
    main()
