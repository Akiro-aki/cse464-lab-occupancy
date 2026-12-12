# Code walkthrough: what every file does, and why

The handout says every member must be able to **explain every line** they submit, and Q&A is 10% of the grade. This page is the study guide. Each section names the **owner** (roles from plan §12), but everyone should read all of it. "Likely questions" are what an examiner would ask, with short answers to practise.

This page grows with each phase. Sections marked _(Phase N)_ are filled in when that code lands.

---

## 0. Big picture (everyone)

```
sense (2 door PIRs, BME280) → think (on node: counting + FULL rule; on server: ventilation rule)
→ act (RGB status LED, buzzer, fan: a stand-in LED for now), with data over Wi-Fi → MQTT/TLS → Node-RED → InfluxDB → dashboards
```

Each of the four handout layers lives in one part of the repo:

| Layer | Repo |
|---|---|
| Perception | `firmware/` |
| Network | Wi-Fi + MQTT/TLS in `firmware/door-node` and `backend/mosquitto` |
| Data | `backend/` (Mosquitto, Node-RED, InfluxDB) |
| Application | Node-RED staff dashboard + Grafana + student web app (`backend/student-app/`) |

**Likely questions**
- *Why does counting run on the node and not the server?* It must keep working when Wi-Fi drops, and the door sign must react within ~1 s. The server only sees the result.
- *Why does the ventilation rule run on the server?* It shows the full sense → cloud → act loop (R8 across all layers). The node keeps a local fallback if the broker is unreachable for more than 60 s.
- *Where do pins and thresholds live?* Only in `firmware/door-node/include/config.h`. The bring-up sketches include the same file, so the two can never disagree.

---

## 1. `config.h`: owner **Hardware lead** (calibration) + **Firmware lead**

A list of `constexpr` constants with no Arduino includes, so it also compiles in the laptop unit tests.

| Constant | Meaning | How you get the value |
|---|---|---|
| `PIN_PIR_A`, `PIN_PIR_B` | outside PIR on GPIO27, inside PIR on GPIO13 | plan §5 (both RTC-capable, neither a strapping pin) |
| `PIR_HOLD_MS` | how long a PIR's OUT stays HIGH after the last motion | `pir`: `was HIGH for … s` after a quick wave |
| `PIR_SWAP_AB` | swaps A and B in software if they are wired the wrong way round | `pir`: does walking in show A first? |
| `DOOR_SAMPLE_PERIOD_MS`, `DOOR_DEBOUNCE_SAMPLES` | read both pins every 20 ms; a zone counts after 2 HIGH readings in a row | short wire glitches are under 40 ms; people are seen for seconds |
| `DOOR_CROSSING_TIMEOUT_MS` | 8 s: a half-finished crossing is dropped after this long in one state | must be above `PIR_HOLD_MS` + walking time; a `static_assert` stops the build otherwise |
| `LED_AMBER_GREEN` | 60/255 | how much green is mixed into red to make amber on the RGB LED | `rgb_led`: tune by eye |
| `PIN_FAN`, `FAN_ACTIVE_LOW` | fan output on GPIO26 (a stand-in LED for now, later the relay IN) and its polarity | `fan` sketch; `false` for the LED, check again when the relay comes back |

**Likely questions**
- *Why `constexpr` and not `#define`?* It has a type, the compiler checks it, and it obeys scope. It still costs no RAM.
- *Why GPIO27 and GPIO13 for the PIRs?* Both are RTC GPIOs, so either one can wake the chip from deep sleep (ext1 "any high"). Neither is a strapping pin, so a PIR that happens to be HIGH at power-up can't change the boot mode.
- *What is `static_assert`?* A check the compiler does. If someone raises `PIR_HOLD_MS` and forgets the timeout, the build fails with our message instead of the node quietly dropping every crossing.

---

## 2. Fan output on GPIO 26: owner **Hardware lead**

For now the fan is a stand-in LED: GPIO 26 → 220 Ω → LED → GND (`PIN_FAN`, `FAN_ACTIVE_LOW = false`). Everything above the pin (the fan rule, `cmd/fan`, `actuator/state`) is the same as with the real fan, so swapping in the relay later is a wiring change only.

**Likely questions**
- *Why a 220 Ω resistor?* From 3.3 V, an LED dropping about 2 V leaves 1.3 V across 220 Ω, about 6 mA: bright enough, and well under what a GPIO pin can supply.
- *Why is there no air-quality sensor?* The MQ-135 was removed on 2026-12-12 (team decision). It was our only analog (ADC) sensor, which handout Figure 1 shows, so that gap is flagged in plan §4.6.

---

## 3. `firmware/bringup/`: owner **Hardware lead**

One PlatformIO env per part: `build_src_filter = +<name/>` compiles only that folder. Each sketch is deliberately short and standalone.

The shared `[env]` sets `board = esp32doit-devkit-v1`: our board is the 30-pin ESP32 DevKit V1 (CP2102, USB-C). It is the same ESP32-WROOM-32 chip and 4 MB flash as the generic `esp32dev`, so the code does not change; only the board name matches what is on the bench. The Wokwi diagram uses the matching 30-pin part, whose pins are called `D13`, `VIN` and so on, like the silkscreen.

| Sketch | Key idea to explain |
|---|---|
| `i2c_scan` | Sends an empty write to every address; a device that ACKs exists. Run it first. |
| `bme280` | Reads the chip-ID register (0x60 = BME280, 0x58 = BMP280 fake). Forced mode, so the sensor sleeps between reads and doesn't self-heat. |
| `pir` | Both door PIRs. One `struct Pir` per sensor, so the same `readPir()` code handles A and B. `INPUT_PULLDOWN` so a loose wire reads "no motion". Prints each edge with how long the pin was HIGH (the hold time) or LOW (shows the ~2.5 s blocking time), and feeds both into the real `DoorCounter`, so you can walk through the mounted door and see `ENTER` / `EXIT`. |
| `rgb_led` | One common-cathode RGB LED on three PWM pins (18 red, 19 green, 23 blue). `analogWrite()` sets each leg's brightness 0–255, which is how amber is mixed (full red + a little green). Lights each leg alone first, so swapped legs show at once. Why a resistor per leg: the red leg drops ~2 V and green/blue ~3 V, so from 3.3 V they need different resistors (220 Ω and 100 Ω) to stay at a few mA. |
| `buzzer` | NPN low-side switch: the 3.3 V GPIO can't drive a 5 V buzzer directly. Plays the 3-beep "full" pattern. |
| `fan` | Toggles the fan output every 3 s. For now it lights the stand-in LED; with the relay it also explains why some 5 V relay boards don't release with a 3.3 V HIGH (`FAN_ACTIVE_LOW`). |
| `lab_demo` | **Simulation only.** Two Wokwi PIRs drive the real `DoorCounter` (click A then B to walk in); buttons and a slider are shortcuts for the count and `cmd/capacity`, so the sign (RGB LED), buzzer and fan rules can be tried before Phase 2. Key ideas: button debounce (a press counts only after the pin is stable for 30 ms), the 3 beeps come on an entry when the lab was *already* full, and the fan rule is temperature + occupancy only: on when above 28 °C **and** over 80% full, off below 27 °C **or** at 80% or less. `updateFan()` runs after every reading and every count change, so people leaving stops the fan at once. The old PIR auto-reset was removed with R8(c); type `reset` instead. Serial output is one timestamped line per event, a live bottom line (count, sign, door PIRs, fan, temperature) redrawn in place with `\r` every second and wiped before each event line, plus a `status` panel whose rows are padded with `%-45s` so the border lines up. |

**Likely questions**
- *How do two PIRs tell direction?* PIR A watches the outside half of the doorway, PIR B the inside half. Walking in, A goes HIGH first, then B; because each stays HIGH for ~3 s after you pass, A also drops first. So the pins go A → A+B → B → nothing, and exiting is the reverse. The order gives direction. (Full state machine in section 5.)
- *Why two PIRs and not one?* One PIR only says "someone moved here". It can't tell in from out, so it could only report occupied/vacant, not a count.
- *What can't PIRs do?* They sense moving heat, not distance. Two people closer than ~6 s (hold ~3 s + ~2.5 s blocking) merge into one crossing; someone standing still may vanish; and the door PIRs can't see people sitting inside. That is why the count can drift, why the evaluation spaces walkers ≥ 6 s apart, and why R8(c) was replaced by a Reset button and a nightly reset (plan §4.6, §11, §15).
- *Why the tubes?* An HC-SR501 sees a wide cone. If A can still see you standing in B's half, A drops *after* B and the order looks like "stepped back", so nothing is counted (the unit test `test_pir_outside_sensor_sees_too_much_counts_nothing` shows exactly this).
- *Why do the sketches print `\r\n`, not just `\n`?* `\n` only moves the cursor down a row; `\r` moves it back to the left edge. Arduino's `println()` sends both, but a `printf("...\n")` sends only `\n`, and the Wokwi terminal in VS Code then draws a staircase.
- *When does the fan run?* Only when the lab is both hot (> 28 °C by default) and crowded (> 80% of capacity by default). It stops when it cools 1 °C below the threshold or people leave. Staff can change both numbers from the dashboard (`fanrule <C> <%>` in the simulation; 0 % = temperature only). The 1 °C gap (hysteresis) stops the fan switching on and off while the room sits at 28 °C.
- *What limits the counting rate?* Not the 50 Hz sampling: reading a pin takes microseconds. The PIR itself is the limit: it is HIGH for seconds after each person and then blind for ~2.5 s.

---

## 4. `secrets.h.example` and `.gitignore`: owner **Network & security**
- Real credentials go in `secrets.h`, which is git-ignored, so the public repo never contains passwords (plan §9, "no default credentials").
- Primary and backup Wi-Fi/broker: on demo day the lab Wi-Fi may block port 8883 or have a login page, so the phone hotspot is the fallback.
- The **CA certificate** is public. The node uses it to check the broker's certificate, which stops a fake broker on the lab network. The CA **key** never leaves the security owner's laptop.

---

## 4b. Wokwi simulation (`sim/wokwi/`): owner **Firmware lead** + **Hardware lead**
- `diagram.json` is the plan §5 wiring in Wokwi. Pin names were checked against Wokwi's board definition.
- Wokwi has a PIR part (two are used: `pirA` on GPIO27, `pirB` on GPIO13, each held HIGH for 3 s like the real one) but no BME280, so `chips/bme280.chip.c` is a small C program (compiled to WebAssembly) that answers the **same I2C registers** the real chip does. The libraries can't tell the difference, which is why the bring-up sketches run unchanged.
- The BME280 model searches for the raw ADC values that Bosch's formulas turn back into the slider values.
- `wokwi_tool.py` switches which firmware runs (`select`), exports a browser copy (`export-web`), and builds and tests the chips. `test_chips.mjs` replays the driver's I2C traffic against the compiled chip. `select` also writes `rfc2217ServerPort = 4000`, which serves the simulated serial port on TCP port 4000.
- **Real board → back end over USB (`lab_usb` env).** The same `lab_demo` sketch built with `-D REAL_BOARD`, which only switches off the capacity slider: on the real board GPIO35 is not wired, and a floating ADC pin reads noise. The bridge is run with `--serial /dev/ttyUSB0` instead of Wokwi's port, so the dashboard shows the real sensors before the Wi-Fi firmware exists. Its data still goes under `sim/` with a bridge-stamped `ts`, so it is for watching, not for the report.
- **Simulation → back end (`tools/wokwi_bridge.py`).** While the bridge is connected, `lab_demo` prints one line per MQTT message, e.g. `@mqtt occupancy {"count":3,"capacity":25,"status":"available"}`, built with `snprintf` (`addField()` leaves out NaN readings, because `printf` would write `nan`, which is not JSON). The bridge reads the port with pyserial, adds the topic prefix `cse464/sim/wokwi01/` and `ts`, and publishes with the plan §7.2 QoS/retain over TLS as `sim-node`. Commands come back as the sketch's own serial commands (`cap 30`, `reset`, `fan on|off|auto`). Every 10 s the bridge types `bridge on`, and the sketch counts the back end as gone after 30 s without one.

**Likely questions**
- *Is the simulation evidence for the report?* No. Handout §5.9 asks for measurements on the real system. Simulation is for catching bugs early (it already caught a ToF driver bug, back when the design used a ToF sensor).
- *How does a custom chip talk I2C?* Wokwi calls our `onConnect` / `onWrite` / `onRead` functions for every byte. We keep a register array and a pointer, just as the real silicon does.
- *Why does the simulation go through the serial port and not Wi-Fi?* On Wokwi's free plan the simulated ESP32 can only reach the public internet, not our laptop; reaching `host.wokwi.internal` needs the paid Private IoT Gateway. The serial port is free and needs no network code in the sketch. The price: the ESP32's own Wi-Fi/TLS/NTP is not simulated (the bridge does the TLS hop), and `ts` is stamped by the bridge, so latency from the simulation is meaningless.
- *Who controls the fan in the simulation?* With the bridge connected, Node-RED: the sketch's local rule is switched off and it obeys `cmd/fan`, exactly the arbitration of plan §7.2. `fan auto` hands the rule back to the node. If the bridge's heartbeat stops for 30 s, the node takes the rule back by itself, like the real node's 60 s broker fallback (plan §6.4).
- *Why does only the main loop write to the serial port?* paho delivers MQTT commands in its own thread. Two threads writing at once could mix their bytes into one garbled line, so commands go through a `queue.Queue` and the main loop writes them out.

## 5. Door-node firmware _(Phase 2)_: owner **Firmware lead**
- **`lib/core/DoorCounter.*` (done early, used by `lab_demo`).** The plan §6.3 state machine as a plain class: `update(rawA, rawB, nowMs)` once per zone pair returns `ENTER`, `EXIT` or `NONE`. It debounces each zone (2 occupied samples in a row), follows A → A+B → B → clear (or the mirror), allows stepping back, and gives up into `WAIT_CLEAR` after 8 s in one state. It only sees two "zone occupied" flags, so it did not change when the ToF was replaced by two PIRs. It has no Arduino code, so `test/test_core/test_door_counter.cpp` runs it on the laptop (`pio test -e native`) with scripted walks: in, out, two in a row, turning back, stepping back halfway, hesitating, one noisy sample, standing in the doorway, both zones at once. The `pir_` tests replay real PIR timings (each output held HIGH for `PIR_HOLD_MS`): a normal walk in and out, two walkers far apart (2 counts), two walkers 1 s apart (1 count: the known limitation, pinned down by a test), and an outside PIR that sees too much (0 counts).
- *Likely question: why is time passed in instead of calling `millis()`?* So the tests can fake time and check the 8 s timeout in microseconds, and so the class stays Arduino-free.

## 6. Back end (`backend/`, `certs/`, `tools/fake_node.py`): owner **Back end & dashboard** (+ **Network & security** for Mosquitto and certs)

The back end only sees the MQTT contract (plan §7.2), never the sensor, so it doesn't care which counting sensor wins. `count`/`capacity` are optional; `status` is always there.

| File | What it does, and why |
|---|---|
| `docker-compose.yml` | Starts Mosquitto, InfluxDB, Node-RED, Grafana and nginx with pinned image tags. Passwords come from `.env` via `${VAR}`; `:?` stops compose with "run ./setup.sh first" if one is missing. Named volumes hold runtime data, so there are no bind-mount permission problems. |
| `setup.sh`, `.env.example` | `setup.sh` copies the template and replaces each `CHANGE_ME_RUN_SETUP` with its own `openssl rand -hex 12` value (hex: no characters that need escaping anywhere). It never overwrites an existing `.env`, because the node's password is flashed into `secrets.h`. It also writes `student-app/config.js`. |
| `certs/make_certs.sh` | Makes our own CA once, then a server certificate whose SAN lists the laptop's hostnames/IPs. The ESP32 and `fake_node.py` check the broker against this CA and SAN. Re-running keeps the CA, so flashed nodes stay valid. |
| `mosquitto/config/mosquitto.conf` | Three listeners: 8883 TLS (door node, the R9 hop), 1883 plain (Node-RED only; not published by compose), 9001 WebSockets (student app). `allow_anonymous false`, `persistence true` (retained messages survive restarts). |
| `mosquitto/config/acl` | Least privilege: each node writes only its own lab's topics and reads only its own `cmd/#`; only `nodered` may write `cmd/#`; `student` may only read occupancy/env/status. |
| `mosquitto/config/entrypoint.sh` | Builds the hashed password file from `.env` at each start (`mosquitto_passwd`) and makes a private copy of the ACL (`umask 077`, owned by `mosquitto`, mode 0700; Mosquitto warns about, and future versions refuse, files others can read), then `exec`s the broker. |
| `nodered/Dockerfile` | Official Node-RED image + Dashboard 2.0 and the InfluxDB node at pinned versions. |
| `nodered/settings.js` | Editor login and staff-dashboard login, checked against env passwords with a constant-time compare. `dashboard.middleware` guards the dashboard pages and `dashboard.ioMiddleware` its socket.io channel (button presses). Node-RED's own `httpNodeMiddleware` only covers "http in" nodes, which a live test caught: with only that, the dashboard opened without a password. `credentialSecret: false` because `flows_cred.json` only holds `${ENV}` references. |
| `nodered/flows.json` | Tab **1 Ingest**: `cse464/#` → *check message* (contract, ranges, `ts` in ms, duplicate `seq` within 60 s) → *to InfluxDB point* (measurement + `[fields, tags]`, adds `occupied` 0/1 so history works with any sensor) → InfluxDB. Tab **2 Rules**: *ventilation rule* (on > 28 °C AND busy, off < 27 °C OR not busy; `isBusy()` is the only "busy" definition; Auto/On/Off mode; the node's fan reports correct the rule's belief but never trigger a command, and reports within 5 s of our own command are ignored as out of date) *fan rule settings* (`cse464/+/+/cmd/fan_rule` → *read fan rule* → ventilation rule and dashboard; *fan rule command* builds that retained message from the dashboard boxes or the editor's *set fan rule (admin)* inject node), *offline alert* (2 min), and *nightly reset* (an inject node fires at 23:00; every lab whose last count was above 0 gets `cmd/reset`, which replaced the dropped R8(c) PIR auto-reset). Tab **3 Staff dashboard**: live values, gauges, fan mode, capacity, reset, alert pop-up. |
| `tests/test_flows.js` | Runs the real function-node code from `flows.json` with a fake `node`/`flow`/`env`: `node backend/tests/test_flows.js`. |
| `grafana/` | Provisioned datasource (token from env) and the "Lab occupancy: history" dashboard (occupancy, temperature + people + fan, air vs. people, busy hours). |
| `student-app/` | See below. |
| `tools/fake_node.py` | A simulated node (SYNTHETIC data, topics `cse464/sim/sim01/…`): random walk in/out, env drift, LWT, obeys `cmd/*`, acts out the node's buzzer rule (BEEP + `"buzzer": true` for ~0.9 s when someone enters an already-full lab). `--manual` lets you type `i`/`o`/a count instead of the random walk (keyboard read in a thread, so env readings keep flowing; works on Windows too), `--presence-only` acts like a PIR-only node, `--hot` triggers the fan rule, `--dry-run` needs no broker. |

**Student web app (`backend/student-app/`, plan §8.5).** `index.html` loads `vendor/mqtt.min.js` (the mqtt.js browser build, vendored so it works without internet), then `config.js`, then `app.js`. `app.js` connects to `ws://<host>:9001` as `student`, subscribes with `+` wildcards, and keeps a `labs` object keyed by `building/lab`. Each message updates that object and re-draws the lab's card. `describeOccupancy()` turns the occupancy message into words (it handles both count and presence-only payloads). `warningFor()` explains stale data (node offline, asleep, or no env for 60 s). Cards are built with `createElement` + `textContent`, never `innerHTML`.

**Likely questions**
- *Why is the student password in the page's JavaScript? Isn't that a leak?* It is public on purpose. The broker's ACL lets `student` only read three public topic patterns, so knowing the password lets you see what the page shows anyway, and nothing more. Security comes from the ACL, not from hiding the password.
- *Why plain `ws://` and not `wss://`?* Phones reject a certificate signed by our own CA unless each student installs it. The data is public and read-only; the hop that carries real control traffic (the node, 8883) is TLS, which is what R9 asks for. `wss://` with a public certificate is future work.
- *Why does the page talk MQTT directly instead of asking Node-RED?* It gets live pushes (no polling), retained messages give the current state instantly, and it is one less moving part. The trade-off is that history would need extra topics; students only need "now".
- *How do staff change when the fan starts?* Two boxes on the staff dashboard: the temperature, and the occupancy percentage (0 = temperature only). The admin can do the same from the editor's inject node. Both send one **retained** MQTT message, `cmd/fan_rule {"on_c":28,"busy_pct":80}`. The ventilation rule only changes when the broker hands that message back, so the broker's copy is the single true setting: it survives a Node-RED restart, and the door node gets it too, for its offline fallback (the simulation shows `FAN RULE` in its log).
- *Why keep 1 °C between on and off when the threshold moves?* Hysteresis: off at `on_c − 1`. Without the gap, a room sitting right at the threshold would switch the fan on and off every reading.
- *Why a nightly reset?* The door PIRs can't see the room, so a missed or doubled crossing would stay in the count forever. At 23:00 the lab is closed, so any count left over must be drift. Labs already at 0 get nothing, and presence-only labs (no count) are skipped. Staff can still reset any time from the dashboard.
- *What if a lab used a presence-only sensor (say, one room PIR) instead of counting?* The node sends `{"status":"occupied"}` with no count. Ingest accepts it, `isBusy()` treats "occupied" as busy, the student card says "In use / Someone is in the lab", and the staff dashboard says "no count". Try it: `tools/fake_node.py --presence-only`.
- *How are duplicates handled?* QoS 1 can deliver a door event twice. The ingest node drops a `seq` it already saw for that lab in the last 60 s (not longer, because `seq` restarts when the node reboots).
- *Why is `env` retained now?* So a student page opened between readings shows comfort data straight away. It is still QoS 0: losing one reading doesn't matter.
- *Why does the rule ignore fan reports for 5 s after a command?* The node may send a report (fan off) just before our "on" command reaches it. Believing that stale report made the rule send "on" a second time; the live test showed every command doubled.
- *Why both a Node-RED dashboard and Grafana?* Node-RED can send commands (capacity, reset, fan), and Grafana is better at history queries. Staff use both; students use the student app.

## 7. Certificates, TLS proof, deep sleep, power meter _(Phase 4)_: owners **Network & security**, **Energy**
## 8. Evaluation tools and figures _(Phase 5)_: owner **Energy, evaluation, integration**
