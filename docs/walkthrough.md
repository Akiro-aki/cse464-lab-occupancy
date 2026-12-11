# Code walkthrough: what every file does, and why

The handout says every member must be able to **explain every line** they submit, and Q&A is 10% of the grade. This page is the study guide. Each section names the **owner** (roles from plan §12), but everyone should read all of it. "Likely questions" are what an examiner would ask, with short answers to practise.

This page grows with each phase. Sections marked _(Phase N)_ are filled in when that code lands.

---

## 0. Big picture (everyone)

```
sense (ToF, BME280, MQ-135, PIR) → think (on node: counting + FULL rule; on server: ventilation rule)
→ act (LED ring, buzzer, fan relay), with data over Wi-Fi → MQTT/TLS → Node-RED → InfluxDB → dashboards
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
| `TOF_FLOOR_MM` | distance to the floor in the empty doorway | `tof_single`: mean of 100 samples |
| `TOF_THRESHOLD_MM` | margin: a zone is occupied when `d < floor − threshold` | plan §6.6: ~600 mm |
| `TOF_OFFSET_MM` | ST's built-in offset correction | `tof_single`, type `o`, target at 140 mm |
| `TOF_CENTER_A/B`, `TOF_ROI_*` | which half of the 16×16 SPAD array each zone uses | ST people-counting reference (cited in CITATIONS.md) |
| `TOF_SWAP_ZONES` | flips A/B if the sensor is mounted rotated | `tof_two_zone`: does walking in hit A first? |
| `MQ_RL_KOHM` | load resistor soldered on the MQ-135 module | read the SMD code: 102 = 1 kΩ, 103 = 10 kΩ |
| `MQ_R0_KOHM` | sensor resistance in fresh air | `mq135` after hours of preheat, outdoors |
| `LED_BRIGHTNESS` | 77/255 ≈ 30% | keeps the ring under ~300 mA (plan §5) |
| `RELAY_ACTIVE_LOW` | relay board polarity | `relay` sketch |

**Likely questions**
- *Why `constexpr` and not `#define`?* It has a type, the compiler checks it, and it obeys scope. It still costs no RAM.
- *Why GPIO34 for the MQ-135?* ADC2 pins stop working while Wi-Fi is on. GPIO34 is on ADC1 (and input-only, which is fine for a sensor).
- *Why GPIO27 for the PIR?* It is an RTC GPIO, so it can wake the chip from deep sleep (ext0).

---

## 2. `lib/core/AirQuality.*`: owner **Hardware lead**

Pure maths, unit-testable on the laptop:

1. `sensorResistanceKohm`: the sensor (Rs) and the module's load resistor (RL) form a voltage divider across 5 V, so `V = 5·RL/(Rs+RL)` and therefore `Rs = RL·(5 − V)/V`.
2. `correctionFactor`: Rs also depends on temperature and humidity. The MQ135 library fitted the datasheet curves, and we divide Rs by that factor.
3. `ppmFromRs`: datasheet power law `ppm = a·(Rs/R0)^b`, with a and b from the MQ135 library.
4. `r0FromRs`: the same formula solved for R0 when we know the air is ~420 ppm (fresh outdoor air).

**Likely questions**
- *Is this real CO₂ ppm?* No. The MQ-135 is a metal-oxide sensor that reacts to many gases. We call it an approximate CO₂-equivalent index and say so in the report (plan §4.6).
- *Why multiply the pin voltage by 1.5?* The 10 k/20 k divider scales 0–5 V down to 0–3.33 V, and 30/20 = 1.5 undoes it.
- *Why `analogReadMilliVolts()` and not `analogRead()`?* It applies the factory eFuse calibration of the ADC. Raw counts are non-linear and differ from chip to chip.

---

## 3. `firmware/bringup/`: owner **Hardware lead**

One PlatformIO env per part: `build_src_filter = +<name/>` compiles only that folder. Each sketch is deliberately short and standalone.

| Sketch | Key idea to explain |
|---|---|
| `i2c_scan` | Sends an empty write to every address; a device that ACKs exists. Run it first. |
| `tof_single` | Long distance mode (floor ~2.1 m > short mode's 1.3 m); only `status == 0` readings are used; computes mean and standard deviation for floor calibration. |
| `tof_two_zone` | Moves the ROI between two halves of the SPAD array, so one sensor gives two "virtual" sensors. Single-shot per zone so a reading can't belong to the previous ROI. Prints the real Hz per zone. **Gotcha:** SparkFun's `setROI()` resets the centre to 199 for any ROI larger than 10 SPADs, so `setRoiCenter()` writes register 0x007F itself (as ST's reference code does). |
| `bme280` | Reads the chip-ID register (0x60 = BME280, 0x58 = BMP280 fake). Forced mode, so the sensor sleeps between reads and doesn't self-heat. |
| `mq135` | Averages 32 ADC samples (the ESP32 ADC is noisy), runs the AirQuality chain, prints a running R0 suggestion. |
| `pir` | `INPUT_PULLDOWN` so a loose wire reads "no motion"; prints edges and pulse length. |
| `ws2812` | Status colours at 30% brightness, plus a current estimate (≈ 20 mA per colour channel per LED at full brightness). |
| `buzzer` | NPN low-side switch: the 3.3 V GPIO can't drive a 5 V buzzer directly. Plays the 3-beep "full" pattern. |
| `relay` | Polarity flag; explains why some 5 V relay boards don't release with a 3.3 V HIGH. |
| `lab_demo` | **Simulation only.** Buttons and a slider stand in for the counting and `cmd/capacity`, so the sign, buzzer and fan rules can be tried before Phase 2. Key ideas: button debounce (a press counts only after the pin is stable for 30 ms), the 3 beeps come on an entry when the lab was *already* full, and the fan rule is temperature + occupancy only: on when above 28 °C **and** over 80% full, off below 27 °C **or** at 80% or less. `updateFan()` runs after every reading and every count change, so people leaving stops the fan at once. The MQ-135 is still read and shown (it is the analog sensor Figure 1 requires) but doesn't drive the fan. PIR auto-reset: any motion (or door press) restarts a timer; if it runs out with people still counted, the count goes to 0 (30 s in the demo, 10 min for real). Serial output is one timestamped line per event, a live bottom line (count, sign, fan, air, PIR countdown) redrawn in place with `\r` every second and wiped before each event line, plus a `status` panel whose rows are padded with `%-45s` so the border lines up. |

**Likely questions**
- *How does the two-zone ToF tell direction?* Zone A is the outside half, B the inside half. Entering covers A, then A+B, then B, and exiting is the reverse. The order of zones gives direction. (Full state machine in section 5.)
- *Why do the sketches print `\r\n`, not just `\n`?* `\n` only moves the cursor down a row; `\r` moves it back to the left edge. Arduino's `println()` sends both, but a `printf("...\n")` sends only `\n`, and the Wokwi terminal in VS Code then draws a staircase.
- *When does the fan run?* Only when the lab is both hot (> 28 °C) and crowded (> 80% of capacity). It stops when it cools below 27 °C or people leave. The 1 °C gap (hysteresis) stops the relay clicking on and off while the room sits at 28 °C.
- *Why keep the MQ-135 if the fan ignores it?* Handout Figure 1 requires an analog (ADC) sensor block, and the MQ-135 is our only one. It still feeds the dashboard and the air-quality history.
- *What limits the sampling rate?* The 33 ms timing budget per measurement in long mode × 2 zones ≈ 14 Hz per zone. A walker takes ~200 ms to cross a zone, so we get ~3 samples, enough for the 2-sample debounce.

---

## 4. `secrets.h.example` and `.gitignore`: owner **Network & security**
- Real credentials go in `secrets.h`, which is git-ignored, so the public repo never contains passwords (plan §9, "no default credentials").
- Primary and backup Wi-Fi/broker: on demo day the lab Wi-Fi may block port 8883 or have a login page, so the phone hotspot is the fallback.
- The **CA certificate** is public. The node uses it to check the broker's certificate, which stops a fake broker on the lab network. The CA **key** never leaves the security owner's laptop.

---

## 4b. Wokwi simulation (`sim/wokwi/`): owner **Firmware lead** + **Hardware lead**
- `diagram.json` is the plan §5 wiring in Wokwi. Pin names were checked against Wokwi's board definition.
- Wokwi has no VL53L1X, BME280 or MQ-135, so `chips/*.chip.c` are small C programs (compiled to WebAssembly) that answer the **same I2C registers** the real chips do. The libraries can't tell the difference, which is why the bring-up sketches run unchanged.
- VL53L1X model: the distance depends on the ROI centre register, so the two-zone logic can be exercised with two sliders. The BME280 model searches for the raw ADC values that Bosch's formulas turn back into the slider values. The MQ-135 model runs our ppm formula backwards.
- `wokwi_tool.py` switches which firmware runs (`select`), exports a browser copy (`export-web`), and builds and tests the chips. `test_chips.mjs` replays the drivers' I2C traffic against the compiled chips.

**Likely questions**
- *Is the simulation evidence for the report?* No. Handout §5.9 asks for measurements on the real system. Simulation is for catching bugs early (it already caught the `setROI` centre bug).
- *How does a custom chip talk I2C?* Wokwi calls our `onConnect` / `onWrite` / `onRead` functions for every byte. We keep a register array and a pointer, just as the real silicon does.

## 5. Door-node firmware _(Phase 2)_: owner **Firmware lead**
- **`lib/core/DoorCounter.*` (done early, used by `lab_demo`).** The plan §6.3 state machine as a plain class: `update(rawA, rawB, nowMs)` once per zone pair returns `ENTER`, `EXIT` or `NONE`. It debounces each zone (2 occupied samples in a row), follows A → A+B → B → clear (or the mirror), allows stepping back, and gives up into `WAIT_CLEAR` after 3 s in one state. It has no Arduino code, so `test/test_core/test_door_counter.cpp` runs it on the laptop (`pio test -e native`) with scripted walks: in, out, two in a row, turning back, stepping back halfway, hesitating, one noisy sample, standing in the doorway, both zones at once.
- *Likely question: why is time passed in instead of calling `millis()`?* So the tests can fake time and check the 3 s timeout in microseconds, and so the class stays Arduino-free.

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
| `nodered/flows.json` | Tab **1 Ingest**: `cse464/#` → *check message* (contract, ranges, `ts` in ms, duplicate `seq` within 60 s) → *to InfluxDB point* (measurement + `[fields, tags]`, adds `occupied` 0/1 so history works with any sensor) → InfluxDB. Tab **2 Rules**: *ventilation rule* (on > 28 °C AND busy, off < 27 °C OR not busy; `isBusy()` is the only "busy" definition; Auto/On/Off mode; the node's fan reports correct the rule's belief but never trigger a command, and reports within 5 s of our own command are ignored as out of date) and *offline alert* (2 min). Tab **3 Staff dashboard**: live values, gauges, fan mode, capacity, reset, alert pop-up. |
| `tests/test_flows.js` | Runs the real function-node code from `flows.json` with a fake `node`/`flow`/`env`: `node backend/tests/test_flows.js`. |
| `grafana/` | Provisioned datasource (token from env) and the "Lab occupancy: history" dashboard (occupancy, temperature + people + fan, air vs. people, busy hours). |
| `student-app/` | See below. |
| `tools/fake_node.py` | A simulated node (SYNTHETIC data, topics `cse464/sim/sim01/…`): random walk in/out, env drift, LWT, obeys `cmd/*`, acts out the node's buzzer rule (BEEP + `"buzzer": true` for ~0.9 s when someone enters an already-full lab). `--manual` lets you type `i`/`o`/a count instead of the random walk (keyboard read in a thread, so env readings keep flowing; works on Windows too), `--presence-only` acts like a PIR-only node, `--hot` triggers the fan rule, `--dry-run` needs no broker. |

**Student web app (`backend/student-app/`, plan §8.5).** `index.html` loads `vendor/mqtt.min.js` (the mqtt.js browser build, vendored so it works without internet), then `config.js`, then `app.js`. `app.js` connects to `ws://<host>:9001` as `student`, subscribes with `+` wildcards, and keeps a `labs` object keyed by `building/lab`. Each message updates that object and re-draws the lab's card. `describeOccupancy()` turns the occupancy message into words (it handles both count and presence-only payloads), and `describeAir()` turns the index into Good/Fair/Poor. `warningFor()` explains stale data (node offline, asleep, or no env for 60 s). Cards are built with `createElement` + `textContent`, never `innerHTML`.

**Likely questions**
- *Why is the student password in the page's JavaScript? Isn't that a leak?* It is public on purpose. The broker's ACL lets `student` only read three public topic patterns, so knowing the password lets you see what the page shows anyway, and nothing more. Security comes from the ACL, not from hiding the password.
- *Why plain `ws://` and not `wss://`?* Phones reject a certificate signed by our own CA unless each student installs it. The data is public and read-only; the hop that carries real control traffic (the node, 8883) is TLS, which is what R9 asks for. `wss://` with a public certificate is future work.
- *Why does the page talk MQTT directly instead of asking Node-RED?* It gets live pushes (no polling), retained messages give the current state instantly, and it is one less moving part. The trade-off is that history would need extra topics; students only need "now".
- *What happens if the counting sensor becomes a PIR?* The node sends `{"status":"occupied"}` with no count. Ingest accepts it, `isBusy()` treats "occupied" as busy, the student card says "In use / Someone is in the lab", and the staff dashboard says "no count". Try it: `tools/fake_node.py --presence-only`.
- *How are duplicates handled?* QoS 1 can deliver a door event twice. The ingest node drops a `seq` it already saw for that lab in the last 60 s (not longer, because `seq` restarts when the node reboots).
- *Why is `env` retained now?* So a student page opened between readings shows comfort data straight away. It is still QoS 0: losing one reading doesn't matter.
- *Why does the rule ignore fan reports for 5 s after a command?* The node may send a report (fan off) just before our "on" command reaches it. Believing that stale report made the rule send "on" a second time; the live test showed every command doubled.
- *Why both a Node-RED dashboard and Grafana?* Node-RED can send commands (capacity, reset, fan), and Grafana is better at history queries. Staff use both; students use the student app.

## 7. Certificates, TLS proof, deep sleep, power meter _(Phase 4)_: owners **Network & security**, **Energy**
## 8. Evaluation tools and figures _(Phase 5)_: owner **Energy, evaluation, integration**
