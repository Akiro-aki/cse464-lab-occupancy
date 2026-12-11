#!/usr/bin/env python3
"""fake_node.py: a simulated door node for developing the back end without hardware.

It speaks exactly the MQTT contract of the real node (plan §7.2): door events, retained occupancy, retained
env readings every 10 s, node/status with a last will, and actuator/state. It also obeys cmd/capacity,
cmd/reset and cmd/fan like the firmware will, and acts out the node's own buzzer rule (plan §6.4): someone
entering an already-full lab makes it print BEEP BEEP BEEP and report "buzzer": true for ~0.9 s.

Everything it sends is SYNTHETIC. By default it publishes under cse464/sim/sim01/..., so it never mixes with
the real lab301 data, and the student app marks it "SIMULATED". Never use its data for report figures
(CLAUDE.md: report data must be measured on the real system).

Examples:
  python tools/fake_node.py --dry-run                      # print what it would send, no broker needed
  MQTT_PASS_SIM=... python tools/fake_node.py              # TLS to localhost:8883 with certs/out/ca.crt
  python tools/fake_node.py --presence-only                # act like a presence-only node: no count
  python tools/fake_node.py --hot --capacity 3             # warm and small, to trigger the fan rule
  python tools/fake_node.py --manual                       # YOU type who walks in/out (see MANUAL_HELP)

Stop with Ctrl+C. It then drops the connection WITHOUT a clean disconnect, like a node losing power, so
the broker publishes its last will ({"state":"offline"}) after the keep-alive runs out (~20 s).
"""
import argparse
import getpass
import json
import os
import queue
import random
import sys
import threading
import time

import paho.mqtt.client as mqtt

KEEPALIVE_S = 15            # short, so the last will fires quickly when the script is stopped
AMBER_FRACTION = 0.8        # same as SIGN_AMBER_FRACTION in config.h
BEEP_PATTERN_S = 0.9        # the "lab full" warning: 3 x (150 ms on + 150 ms off), as in the buzzer bring-up
FIRMWARE_VERSION = "sim-0.1"

MANUAL_HELP = """Manual mode: type a command and press Enter.
  i        someone walks IN        (i 3 = three people, one after the other)
  o        someone walks OUT       (o 3 = three people)
  <number> jump straight to that count, e.g. 12 (no door events: nobody actually walked)
  h        show this help
  q        quit (like a power cut: the broker publishes the last will)
With --presence-only: i = someone is there (occupied), o = nobody (vacant); numbers are not allowed."""


def now_ms():
    """Epoch milliseconds, like the node's NTP clock (plan §7.2)."""
    return int(time.time() * 1000)


class FakeNode:
    def __init__(self, args):
        self.args = args
        self.base = "cse464/%s/%s" % (args.building, args.lab)
        self.capacity = args.capacity
        self.count = 0
        self.occupied = False   # used in --presence-only mode
        self.seq = 0
        self.fan_on = False
        self.buzzer_on = False
        self.buzzer_off_at = 0.0  # when the current beep pattern ends
        self.temp_c = 29.0 if args.hot else 24.0
        self.client = None

    # ---------------------------------------------------------------- sending

    def publish(self, suffix, payload, qos, retain):
        topic = self.base + "/" + suffix
        text = json.dumps(payload)
        print("%s  %s%s  %s" % (time.strftime("%H:%M:%S"), topic, " (retained)" if retain else "", text))
        if self.client is not None:
            self.client.publish(topic, text, qos=qos, retain=retain)

    def status_text(self):
        """Same sign rule as the node (plan §6.4)."""
        if self.args.presence_only:
            return "occupied" if self.occupied else "vacant"
        if self.count >= self.capacity:
            return "full"
        if self.count >= AMBER_FRACTION * self.capacity:
            return "almost_full"
        return "available"

    def publish_occupancy(self):
        payload = {"status": self.status_text(), "ts": now_ms()}
        # A presence-only sensor can't count, so it leaves count/capacity out (plan §7.2).
        if not self.args.presence_only:
            payload["count"] = self.count
            payload["capacity"] = self.capacity
        self.publish("occupancy", payload, qos=1, retain=True)

    def publish_actuators(self):
        sign = {"available": "green", "vacant": "green", "occupied": "amber",
                "almost_full": "amber", "full": "red"}[self.status_text()]
        self.publish("actuator/state", {"fan": self.fan_on, "sign": sign, "buzzer": self.buzzer_on},
                     qos=1, retain=True)

    def publish_env(self):
        people = self.count if not self.args.presence_only else (5 if self.occupied else 0)
        # People warm the room and raise CO2; the fan cools it down. Plus a little noise.
        self.temp_c += 0.03 * people - (0.25 if self.fan_on else 0.02) + random.uniform(-0.05, 0.05)
        self.temp_c = max(20.0, min(35.0, self.temp_c))
        aq_ppm = 450 + 60 * people + random.uniform(-20, 20)
        self.publish("env", {
            "t": round(self.temp_c, 2),
            "rh": round(45 + random.uniform(-2, 2), 1),
            "p": round(1010 + random.uniform(-1, 1), 1),
            "aq_ppm": round(aq_ppm),
            "aq_raw": round(1200 + aq_ppm / 2),
            "ts": now_ms(),
        }, qos=0, retain=True)

    def crossing(self, direction):
        """One person walks "in" or "out": the same messages the firmware sends after a crossing.
        Returns False if nobody was inside to walk out."""
        if direction == "out" and self.count == 0:
            print("  nobody inside: can't walk out (the node never goes below 0, plan §6.3)")
            return False
        # Buzzer rule (plan §6.4, R8a): 3 beeps when someone walks into a lab that was ALREADY full.
        # Reaching capacity only turns the sign red; it is the next person in who gets the warning.
        entered_full_lab = direction == "in" and self.count >= self.capacity
        self.count += 1 if direction == "in" else -1
        self.seq += 1
        self.publish("door/event", {"seq": self.seq, "dir": direction, "count": self.count, "ts": now_ms()},
                     qos=1, retain=False)
        self.publish_occupancy()
        if entered_full_lab:
            print("  BEEP BEEP BEEP: someone entered a full lab (%d / %d)" % (self.count, self.capacity))
            self.buzzer_on = True
            self.buzzer_off_at = time.time() + BEEP_PATTERN_S
        self.publish_actuators()
        return True

    def update_buzzer(self):
        """Switch the buzzer off once its beep pattern is over (checked every loop, so nothing blocks)."""
        if self.buzzer_on and time.time() >= self.buzzer_off_at:
            self.buzzer_on = False
            self.publish_actuators()

    def set_presence(self, occupied):
        """Presence-only sensor: just "someone is there" or "nobody"."""
        self.occupied = occupied
        self.publish_occupancy()
        self.publish_actuators()

    def someone_walks(self):
        """One random crossing. More likely to enter when the lab is empty, to leave when it is full."""
        if self.args.presence_only:
            # A presence-only sensor only sees "someone / nobody"; flip between occupied and vacant now and then.
            if random.random() < 0.3:
                self.set_presence(not self.occupied)
            return
        enter_chance = 0.5 if self.count == 0 else 1.0 - min(1.0, self.count / (self.capacity + 2))
        if random.random() < enter_chance:
            self.crossing("in")
        elif self.count > 0:
            self.crossing("out")

    def manual_command(self, line):
        """Act on one typed line in --manual mode. Returns False when the user wants to quit."""
        words = line.strip().lower().split()
        if not words:
            return True
        word = words[0]
        if word == "q":
            return False
        if word == "h":
            print(MANUAL_HELP)
            return True

        if word in ("i", "o"):
            times = 1
            if len(words) > 1:
                if not words[1].isdigit() or int(words[1]) < 1:
                    print("  after i/o give a whole number of people, e.g. i 3")
                    return True
                times = int(words[1])
            if self.args.presence_only:
                self.set_presence(word == "i")
                return True
            for _ in range(times):
                if not self.crossing("in" if word == "i" else "out"):
                    break  # the lab is empty: stop instead of repeating the same message
            return True

        if word.isdigit():
            if self.args.presence_only:
                print("  a presence-only sensor can't count: use i (occupied) or o (vacant)")
                return True
            # Jumping to a count is not a crossing, so there is no door event, only new occupancy.
            self.count = int(word)
            self.publish_occupancy()
            self.publish_actuators()
            return True

        print("  unknown command %r (type h for help)" % line.strip())
        return True

    # ---------------------------------------------------------------- receiving commands

    def on_connect(self, client, userdata, flags, reason_code, properties):
        if reason_code.is_failure:
            print("Connection refused: %s (check the user/password and the ACL)" % reason_code, file=sys.stderr)
            return
        print("Connected. Subscribing to %s/cmd/#" % self.base)
        client.subscribe(self.base + "/cmd/#", qos=1)
        self.publish("node/status", {"state": "online", "fw": FIRMWARE_VERSION, "rssi": -60, "uptime": 0},
                     qos=1, retain=True)
        self.publish_occupancy()
        self.publish_actuators()

    def on_message(self, client, userdata, msg):
        print("%s  COMMAND %s  %s" % (time.strftime("%H:%M:%S"), msg.topic, msg.payload.decode(errors="replace")))
        try:
            data = json.loads(msg.payload)
        except ValueError:
            print("  ignored: not JSON")
            return
        command = msg.topic.rsplit("/", 1)[-1]
        if command == "capacity" and isinstance(data.get("capacity"), int) and data["capacity"] > 0:
            self.capacity = data["capacity"]
            self.publish_occupancy()
        elif command == "reset":
            self.count = 0
            self.publish_occupancy()
        elif command == "fan" and data.get("fan") in ("on", "off"):
            self.fan_on = data["fan"] == "on"
            self.publish_actuators()

    # ---------------------------------------------------------------- main loop

    def connect(self):
        password = os.environ.get("MQTT_PASS_SIM")
        if not password:
            password = getpass.getpass("MQTT password for %s (MQTT_PASS_SIM in backend/.env): " % self.args.user)
        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="fake-%s-%s" % (self.args.lab, os.getpid()))
        client.username_pw_set(self.args.user, password)
        client.tls_set(ca_certs=self.args.ca)  # checks the broker's certificate against OUR CA
        # The broker publishes this for us if we vanish without saying goodbye (plan §7.2).
        client.will_set(self.base + "/node/status", json.dumps({"state": "offline"}), qos=1, retain=True)
        client.on_connect = self.on_connect
        client.on_message = self.on_message
        client.connect(self.args.host, self.args.port, keepalive=KEEPALIVE_S)
        client.loop_start()  # network traffic runs in a background thread
        self.client = client

    def run(self):
        if self.args.dry_run:
            print("Dry run: printing payloads only, not connecting.")
            self.publish("node/status", {"state": "online", "fw": FIRMWARE_VERSION, "rssi": -60, "uptime": 0},
                         qos=1, retain=True)
        else:
            self.connect()
        typed = None
        if self.args.manual:
            print(MANUAL_HELP)
            typed = start_keyboard_reader()

        started = time.time()
        next_env = 0.0
        next_walk = time.time() + random.expovariate(1.0 / self.args.walk_every)
        while self.args.duration <= 0 or time.time() - started < self.args.duration:
            if time.time() >= next_env:
                self.publish_env()
                next_env = time.time() + self.args.env_every
            self.update_buzzer()
            if typed is not None:
                # Manual mode: handle whatever was typed since the last loop (never wait for the keyboard).
                while not typed.empty():
                    line = typed.get()
                    if line is None or not self.manual_command(line):
                        return  # q typed, or the keyboard input was closed
            elif time.time() >= next_walk:
                self.someone_walks()
                next_walk = time.time() + random.expovariate(1.0 / self.args.walk_every)
            time.sleep(0.2)


def start_keyboard_reader():
    """Read typed lines in a background thread and hand them over through a queue.

    input() blocks until Enter is pressed. Doing that in its own thread lets the main loop keep sending env
    readings every 10 s while it waits for you. (select() on the keyboard would not work on Windows.)
    """
    lines = queue.Queue()

    def read_forever():
        while True:
            try:
                lines.put(input())
            except EOFError:
                lines.put(None)  # input closed (Ctrl+D): tell the main loop to stop
                return

    # daemon=True: this thread doesn't keep the program alive after the main loop ends.
    threading.Thread(target=read_forever, daemon=True).start()
    return lines


def main():
    parser = argparse.ArgumentParser(description="Simulated door node (SYNTHETIC data) for testing the back end.")
    parser.add_argument("--host", default="localhost", help="broker address (must be in the server certificate)")
    parser.add_argument("--port", type=int, default=8883, help="broker TLS port (default 8883)")
    parser.add_argument("--ca", default="certs/out/ca.crt", help="our CA certificate (from certs/make_certs.sh)")
    parser.add_argument("--user", default="sim-node", help="MQTT user; password from $MQTT_PASS_SIM or a prompt")
    parser.add_argument("--building", default="sim", help="topic level 2 (default 'sim', kept apart from real labs)")
    parser.add_argument("--lab", default="sim01", help="topic level 3 (default 'sim01')")
    parser.add_argument("--capacity", type=int, default=25, help="starting capacity (default 25)")
    parser.add_argument("--presence-only", action="store_true",
                        help="behave like a presence-only node: occupied/vacant, no count, no door events")
    parser.add_argument("--hot", action="store_true", help="start at 29 °C so the fan rule can trigger")
    parser.add_argument("--env-every", type=float, default=10.0, help="seconds between env readings (default 10)")
    parser.add_argument("--walk-every", type=float, default=4.0, help="average seconds between crossings (default 4)")
    parser.add_argument("--duration", type=float, default=0, help="stop after this many seconds (0 = run until Ctrl+C)")
    parser.add_argument("--manual", action="store_true",
                        help="no random walking: type i / o / a number to move people yourself (h for help)")
    parser.add_argument("--dry-run", action="store_true", help="print the payloads without connecting")
    args = parser.parse_args()

    node = FakeNode(args)
    try:
        node.run()
    except KeyboardInterrupt:
        pass
    if node.client is not None:
        # Make sure everything already published leaves before we vanish.
        time.sleep(0.5)
        # No disconnect() on purpose: like a node losing power, so the broker sends the last will.
        node.client.loop_stop()
        print("\nStopped without a clean disconnect: the broker will publish the last will (offline) in ~%d s."
              % int(KEEPALIVE_S * 1.5))


if __name__ == "__main__":
    main()
