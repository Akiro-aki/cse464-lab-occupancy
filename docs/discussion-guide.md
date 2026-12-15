# Discussion guide: preparing for the Week 13 demo and Q&A

The project is graded live in Week 13. Q&A is 10% of the grade, and the handout says **every member must be able to explain every line** of what we submit. Examiners usually pick one member and ask about a part that member does *not* own, so everyone prepares for everything.

This guide is for the **discussion**: what to say, the numbers to know, the questions examiners are likely to ask, and how to answer them honestly. For the file-by-file code explanation, see **[walkthrough.md](walkthrough.md)**. For the design itself, see the **[project plan](../Lab_Occupancy_IoT_Project_Plan.md)**. If anything here disagrees with the plan, the plan wins (and the handout wins over both).

---

## 1. How to use this guide

1. Everyone learns the **60-second pitch** (§2) and the **numbers to know** (§4) by heart.
2. Each owner reads their R-section in §5 first, then all the others.
3. Twice before demo day, run a **mock Q&A** (§10): one member asks questions from this page at random, another answers without notes, and the asker times them.
4. When the code or the plan changes, update the matching answer here in the same change.

### Rules for answering

- **Answer the question first, then give the reason.** "Wi-Fi, because the lab already has an access point and the sign must update within about 2 s." Then stop. The examiner will ask for more if they want it.
- **Say "we measured" only for things we measured.** Everything else is "the datasheet says" or "we expect". Examiners check this, and handout §5.9 requires evaluation data from the real system.
- **Name the trade-off before they do.** Each design choice cost something (Wi-Fi costs power, PIRs merge close walkers). Saying it first shows you understand the design.
- **Don't know? Say where the answer is.** "I'm not sure of the exact value; it's `DOOR_CROSSING_TIMEOUT_MS` in `config.h`, and it has to be longer than the PIR hold time." Never guess a number.
- **Point at the thing.** Have the repo, the dashboard and the serial monitor open. Showing the line of code is better than describing it.

---

## 2. The 60-second pitch

> Students walk to labs that turn out to be full, and crowded labs get stuffy. Our node sits at the lab door. Two PIR sensors, one on each half of the doorway, tell us the direction someone walked, so we count people in and out without a camera. A BME280 measures temperature and humidity. At the door an RGB LED shows green, amber or red, and a buzzer warns when the lab is full. Everything goes over Wi-Fi with MQTT over TLS to a Mosquitto broker. Node-RED checks every message, stores it in InfluxDB and runs the ventilation rule: when the lab is hot **and** crowded, it sends the fan an "on" command. Staff get a dashboard with controls and history in Grafana. Students get a phone page that shows whether the lab is free. Counting and the FULL sign run on the node, so they keep working when the network is down.

**Architecture in one line** (draw it if there is a whiteboard):

```
2 PIRs + BME280 → ESP32 (count, sign, buzzer, fan) → Wi-Fi → MQTT/TLS :8883 → Mosquitto
  → Node-RED (check, store, rules) → InfluxDB → Grafana / staff dashboard;   Mosquitto → student app (WebSockets, read-only)
  ← commands (capacity, reset, fan, fan rule) back down the same path
```

---

## 3. Know what is built and what is planned

Examiners can tell when someone describes a feature that doesn't exist. Before demo day, update this table so it matches reality, and describe planned parts as planned.

| Part | Status (update before demo day) | Where |
|---|---|---|
| Counting state machine (`DoorCounter`) + unit tests | Done, tested on the laptop | `firmware/door-node/lib/core/`, `pio test -e native` |
| Bring-up sketches (PIR, BME280, RGB LED, buzzer, fan) | Done, run on the real board | `firmware/bringup/` |
| Real board → back end over **USB** (`lab_usb` + serial bridge) | Done (bench monitoring only, not report data) | `lab_demo`, `tools/wokwi_bridge.py` |
| Back end: Mosquitto TLS + ACLs, Node-RED rules, InfluxDB, Grafana, student app | Done, tested live | `backend/` |
| Door-node firmware over **Wi-Fi** (FreeRTOS tasks, esp-mqtt/TLS, offline buffer) | Phase 2: planned | `firmware/door-node/` |
| Deep sleep + PIR wake, INA219 power meter | Phase 4: planned | plan §10 |
| Evaluation runs (accuracy, latency, packet loss, energy) | Phase 5: planned | plan §11 |

---

## 4. Numbers to know by heart

| What | Value | Why this value |
|---|---|---|
| PIR pins | A (outside) GPIO 27, B (inside) GPIO 13 | Both RTC-capable (can wake from deep sleep), neither a strapping pin |
| PIR hold time | **1.1 s measured** on our two HC-SR501s (1.08–1.14 s); datasheet blocking time ~2.5 s after | Measured with the `pir` bring-up env, stored as `PIR_HOLD_MS` |
| Door sampling | every 20 ms (50 Hz), debounce = 2 samples in a row | Filters wire glitches under 40 ms; people are seen for seconds |
| Crossing timeout | 8 s in any non-IDLE state | Must be longer than hold time + walking time; a `static_assert` enforces it |
| Sign thresholds | green < 80% of capacity ≤ amber < 100% ≤ red | `SIGN_AMBER_FRACTION` = 0.8 |
| Default capacity | 25 | Until the dashboard sends `cmd/capacity` |
| Fan rule (defaults) | ON if t > 28 °C **and** count > 80% of capacity; OFF if t < 27 °C **or** count ≤ 80% | 1 °C hysteresis; staff can change both per lab |
| Env reading | every 10 s | `ENV_PERIOD_MS` |
| Node fallback | runs the fan rule itself if the broker is unreachable > 60 s | plan §6.4 |
| Offline alert | node offline > 2 min | Node-RED rule |
| Nightly reset | 23:00, only labs with count > 0 | Replaces the dropped R8(c) |
| Offline buffer | 50 events in RAM | plan §6.5 |
| Ports | 8883 MQTT/TLS (node), 9001 WebSockets (student app), 1883 plain (inside Docker only), 1880 Node-RED, 3000 Grafana, 8090 student page, 8086 InfluxDB (localhost only) | |
| Timestamps | Unix epoch **milliseconds**, NTP-synced | Seconds are too coarse for a < 500 ms latency target |
| Latency target | median < 500 ms (report median and 95th percentile) | plan §11 |
| Accuracy target | ≥ 95% for single walkers ≥ 6 s apart, 50+ crossings | plan §11 |
| Platform | `espressif32@6.9.0` = Arduino core 2.0.17 / ESP-IDF 4.4 | esp-mqtt and watchdog APIs change in IDF 5 |
| Cost | ≈ 1,388 EGP full build | plan §4.5 |

---

## 5. Likely questions by requirement

Owners follow plan §12. Short model answers follow each question; say them in your own words.

### R1 Sensing (owner: Hardware lead)

- **Which sensors, and which interfaces?** Two HC-SR501 PIRs on digital GPIO, and a BME280 on I2C (temperature, humidity, pressure).
- **How did you calibrate them?** PIRs: no unit conversion (they output one bit), but we measured the hold time (1.1 s), set the jumper to H (repeat trigger), turned the time pot fully anticlockwise, narrowed each PIR's view with a tube, and walk-tested the A-then-B order. BME280: compared against a reference thermometer/hygrometer and recorded the offset.
- **How do two PIRs give direction?** A watches the outside half of the doorway and B the inside half. Walking in, A goes HIGH first, then both, then A drops before B. So the order A → A+B → B → nothing means "in", and the reverse means "out".
- **What can't a PIR do?** It senses *moving* heat, not distance. Two people less than a few seconds apart merge into one crossing; someone standing still may vanish; and door PIRs can't see people sitting inside the room.
- **Why the BME280 and not a DHT22?** It's on a digital bus (I2C, which R1 and Figure 1 want), it's more accurate, and forced mode lets it sleep between readings, so it doesn't heat itself.
- **Where is the analog sensor from Figure 1?** We had an MQ-135 on the ADC, but the team removed it on 2026-12-12. This is a known gap, flagged in plan §4.6. The planned fix is an LDR with a 10 kΩ divider on GPIO 34. *Confirm with the instructor before demo day and update this answer.*

### R2 Actuation (owner: Hardware lead)

- **What does the node drive?** An RGB LED sign (green/amber/red), an active buzzer, and the fan output on GPIO 26 (a stand-in LED for now, later a relay and a 5 V fan).
- **How do you make amber with an RGB LED?** PWM: full red plus a little green (`LED_AMBER_GREEN` = 60/255), tuned by eye.
- **Why different resistors on the LED legs?** Red drops about 2 V and green/blue about 3 V. From 3.3 V that needs 220 Ω on red and 100 Ω on green/blue to keep each at a few mA.
- **Why a transistor for the buzzer?** It runs on 5 V and draws more current than a GPIO pin should supply. The NPN switches its low side, and the 3.3 V pin only drives the base through 1 kΩ.
- **Why is the fan an LED?** The relay and fan aren't fitted yet. Everything above the pin (the rule, `cmd/fan`, `actuator/state`) is the same, so swapping in the relay is only a wiring change. Watch out: many cheap 5 V relay modules don't release with a 3.3 V HIGH, which is why `FAN_ACTIVE_LOW` exists and why we'd pick the RM1V.

### R3 Firmware (owner: Firmware lead)

- **Draw the counting state machine.** IDLE → A_FIRST → AB_IN → B_ONLY_IN → IDLE counts ENTER; the mirror (B_FIRST → AB_OUT → A_ONLY_OUT) counts EXIT. Turning back returns to IDLE without counting. Every non-IDLE state times out after 8 s into WAIT_CLEAR, which waits until both zones are free (plan §6.3).
- **Why does WAIT_CLEAR exist?** So someone standing in the doorway can't produce events. After a timeout the machine re-arms only once both zones read free.
- **What if both zones turn on at the same instant?** The direction is unknown, so it stays in IDLE until one clears.
- **How did you test it without hardware?** `DoorCounter` is plain C++ with no Arduino calls, so it runs on the laptop with Unity (`pio test -e native`). The tests script walks: in, out, turning back, stepping back, noise, standing still, and PIR timings, including the known limitation (two walkers 1 s apart count as one).
- **Why pass the time in instead of calling `millis()`?** So the tests can fake time and check an 8 s timeout instantly, and the class stays Arduino-free.
- **What are the FreeRTOS tasks?** `countTask` (high priority, 50 Hz), `netTask` (Wi-Fi/MQTT, event-driven), `uiTask` (sign, buzzer, fan), `envTask` (BME280 every 10 s), `powerTask` (deep-sleep decision). Events go through a queue, so a slow network never blocks counting; the shared state is protected by a mutex. *This is the Phase 2 design: say so if it isn't built yet.*
- **What happens when the BME280 stops answering?** Retry 3 times, then publish `{"error":"bme_timeout"}` and blink the LED purple. Out-of-range readings are discarded.
- **What if a PIR wire comes loose?** The pins use pull-downs, so a loose wire reads "nobody". The counter can then only *miss* people, never invent them. A PIR stuck HIGH for 60 s publishes `pir_stuck`.
- **Why `constexpr` and not `#define`?** It has a type, the compiler checks it, it obeys scope, and it still costs no RAM.

### R4 Wireless (owner: Network & security)

- **Why Wi-Fi?** The node is a few metres from the lab's access point, the sign must update in about 2 s, and Wi-Fi gives direct IP and end-to-end TLS with no gateway and no extra hardware.
- **Why not BLE or LoRa?** BLE needs a gateway (phone or Pi) and doesn't speak IP to the broker. LoRa has seconds of latency, duty-cycle limits and needs extra radios; it would only make sense for many buildings without Wi-Fi (future work).
- **What does Wi-Fi cost you?** Power: 150–250 mA transmit peaks. That's why the node deep-sleeps when the lab is empty and wakes on a PIR (R10).
- **What if the lab Wi-Fi blocks port 8883 or has a login page?** A phone hotspot is configured as the backup network; the broker could also listen on 443.

### R5 Protocol (owner: Network & security)

- **Explain your topic tree.** `cse464/<building>/<lab>/…`, for example `cse464/eng2/lab301/occupancy`. Uplink: `door/event`, `occupancy`, `env`, `node/status`, `actuator/state`. Downlink: `cmd/capacity`, `cmd/reset`, `cmd/fan`, `cmd/fan_rule`.
- **Which QoS where, and why?** QoS 1 (at least once) for door events and commands, because losing one is a wrong count or a missed command. QoS 0 for `env`, because the next reading is 10 s away.
- **QoS 1 can deliver twice. How do you handle duplicates?** Every event carries `seq`. Node-RED drops a `seq` it has already seen for that lab in the last 60 s (not longer, because `seq` restarts when the node reboots).
- **Why are some messages retained?** `occupancy`, `env`, `node/status` and `cmd/fan_rule` are retained, so a dashboard or a phone that just connected shows the current state immediately, and a rebooted node gets its fan-rule settings back.
- **What is the last will?** The broker publishes `{"state":"offline"}` on `node/status` if the node disappears without disconnecting. Before deep sleep the node publishes `{"state":"sleep"}` itself, because a clean disconnect doesn't trigger the last will.
- **Why `ts` in milliseconds?** We want to measure latency below 500 ms; whole seconds would be too coarse. The node syncs NTP first, which TLS needs anyway to check certificate dates.
- **Why esp-mqtt and not PubSubClient?** PubSubClient can only publish at QoS 0, which breaks the QoS 1 design.
- **Who controls the fan if both the dashboard and the rule want to?** Node-RED owns the mode (Auto / On / Off). In Auto the rule sends on/off; in manual the dashboard does and the rule stays quiet. The node obeys the last `cmd/fan`, and runs the rule itself if the broker is gone for more than 60 s.

### R6 Back end (owner: Back end & dashboard)

- **What runs where?** Docker Compose on a laptop: Mosquitto, Node-RED, InfluxDB 2, Grafana and nginx (student page). Image tags are pinned, so demo day runs exactly what we rehearsed.
- **What does Node-RED do?** Tab 1 checks each message against the contract (required fields, ranges, `ts` in ms, duplicate `seq`) and writes valid ones to InfluxDB. Tab 2 runs the rules (ventilation, offline alert, nightly reset). Tab 3 is the staff dashboard.
- **Figure 1 shows the logic reading from storage. Yours doesn't. Why?** Node-RED evaluates rules on the live MQTT stream and writes to InfluxDB in parallel. That's lower latency and keeps working if the database is slow. Every Figure 1 block still exists; the handout allows designs that differ in detail.
- **Why InfluxDB and not MySQL?** All our data is time series (readings with timestamps). InfluxDB is built for "per hour over 7 days" queries, and Grafana reads it directly.
- **How are the passwords set?** `setup.sh` generates random ones into `backend/.env`, which is git-ignored. There are no default passwords anywhere.
- **How do you test the rules?** `node backend/tests/test_flows.js` runs the real function-node code from `flows.json` with a fake Node-RED environment.

### R7 Dashboard (owner: Back end & dashboard)

- **What's on the dashboards?** Staff dashboard (Node-RED, login): live count / capacity coloured by status, node online, temperature and humidity gauges, fan mode, fan-rule settings, capacity box and reset button. Grafana: occupancy today, busy hours over 7 days, temperature and people with the fan state overlaid. Student page: Free / Almost full / Full, people inside, comfort.
- **Why two dashboards?** Node-RED can send commands; Grafana is better at history queries.
- **Why does the student app talk MQTT directly?** Live updates without polling, retained messages fill the page instantly, and there's one less moving part. It only needs "now", not history.
- **How is busy hours computed?** From the stored `occupied` field (0/1): the share of time in use for each hour of the day over the last 7 days. It works with any counting sensor.

### R8 Closed loop (owner: Firmware lead for the edge rule, Back end for the cloud rule)

- **Show both loops.** (a) On the node: count ≥ capacity → red sign, and the buzzer beeps 3 times on each further entry. (b) Through the back end: hot **and** crowded → Node-RED publishes `cmd/fan {"fan":"on"}` → the node switches the fan and reports `actuator/state`.
- **Why is the FULL rule on the node and the fan rule on the server?** The door sign must react instantly and work offline. The fan rule shows the full sense → cloud → act path across all four layers, and staff can change it from the dashboard.
- **What is hysteresis and why do you need it?** On above 28 °C, off below 27 °C. Without the gap, a room sitting at 28 °C would switch the fan on and off every reading.
- **Why does the rule ignore fan reports for 5 s after a command?** The node may send an old "fan off" report just before our "on" arrives. Believing it made the rule send every command twice; the live test caught this.
- **What happened to R8(c), the auto-reset?** "No motion for 10 min → count = 0" was dropped on 2026-12-11, because the door PIRs can't see people sitting inside; it would have zeroed a full lab. It was replaced by the dashboard Reset button and a nightly reset at 23:00.

### R9 Security (owner: Network & security)

- **How is the traffic protected?** MQTT over TLS 1.2 on port 8883. We made our own CA; the node has the CA certificate built in and checks the broker's certificate, so a fake broker on the lab network is rejected.
- **How do you stop a fake device?** Every device has its own username and password, and the Mosquitto ACL lets the node write only its own lab's topics and read only its own `cmd/#`. Only the `nodered` user may publish commands. In the demo, a client with wrong credentials or writing to someone else's topic is rejected.
- **The student password is in the page's JavaScript. Isn't that a leak?** It's public on purpose. The ACL lets `student` only *read* three public topic patterns, so the password only gives you what the page already shows. The security comes from the ACL, not from hiding the password.
- **Why plain `ws://` for the student app?** Phones reject a certificate from our own CA. The data is public and read-only; the hop that carries control traffic (node ↔ broker, 8883) is TLS, which is what R9 asks for. `wss://` with a public certificate is future work.
- **How do you prove it's encrypted?** A Wireshark capture: port 8883 shows only TLS application data, while a separate plain 1883 test shows readable JSON.
- **Where are the secrets?** `secrets.h`, `backend/.env`, the password file and `certs/out/` are git-ignored; only `*.example` templates are in the repo. The CA key never leaves the security owner's laptop.
- **Privacy?** No camera, no identities. A PIR gives one bit (motion or not), so the data is anonymous by design.

### R10 Energy (owner: Energy, evaluation, integration)

- **How do you measure current?** An INA219 between the 5 V supply and the node, read by a *second* board that logs to CSV at ≥ 10 Hz. The node can't measure itself while it's in deep sleep.
- **Which modes?** **Active** (counting + transmitting) and **idle** (awake, Wi-Fi in modem-sleep) are both required by R10; deep sleep is extra. Report average and peak for each.
- **How do you estimate battery life?** I_avg = (t_active·I_active + t_idle·I_idle + t_sleep·I_sleep) / 24 h, then life = capacity × 0.8 / I_avg. The 0.8 covers converter losses and ageing. Use **our measured currents**; the plan's 3-day example uses placeholder numbers.
- **Your deep-sleep current is in mA, but the datasheet says 10 µA. Why?** The dev board has a USB-serial chip, a power LED and a linear regulator that stay on. We report the measured value, and quote ~10 µA as what a custom PCB would reach.
- **Is waking up worth it?** Reconnecting Wi-Fi + TLS after deep sleep costs ~1–3 s at high current. We compare that with staying connected in modem-sleep.
- **When does the node sleep?** Only when count = 0 and both PIRs have been quiet for a while; either PIR wakes it (ext1, any-high).

---

## 6. Design decisions and changes (examiners love "why did you change it?")

| Decision | Why | What it cost |
|---|---|---|
| VL53L1X time-of-flight → **two PIRs** (2026-12-11) | The bare VL53L1X was out of stock at both stores | Lower counting rate and merged close walkers; no "nobody inside" detection, so R8(c) was dropped |
| **MQ-135 removed** (2026-12-12) | Team decision | The only analog (ADC) sensor is gone: gap against Figure 1 (§5 R1) |
| WS2812 ring → plain **RGB LED** (2026-12-12) | Simpler, cheaper, no timing-critical protocol | Single-colour sign instead of animations |
| PubSubClient → **esp-mqtt** | PubSubClient publishes only at QoS 0 | Slightly less beginner-friendly API |
| R8(c) auto-reset → **Reset button + nightly reset** | Door PIRs can't see people sitting inside | Count can drift during the day until someone resets it |
| Fan rule adjustable by staff (`cmd/fan_rule`, retained) | Different labs, different comfort levels | One more topic and validation path |
| Laptop instead of Raspberry Pi | A Pi 4 costs 10,500 EGP; the handout says expensive parts aren't needed | The laptop must be on and on the same network during the demo |
| Ultrasonic HC-SR04 pair as an **alternative** door sensor (plan §5.1) | Fixes the PIR limits: a reading every 60 ms, sees people standing still | Voltage divider per ECHO, threshold to calibrate per door, no wake-from-sleep on the door pins |

---

## 7. Limitations to raise yourselves

Saying these before the examiner does turns a weakness into evidence of understanding. Back each one with the measurement from the evaluation.

1. **Close walkers merge.** Two people within a few seconds (hold time + ~2.5 s blocking) count as one. A unit test pins this behaviour down, and the accuracy test reports it as a separate set.
2. **Side by side counts as one.** Two PIRs can't separate people next to each other.
3. **Count drift.** Misses stay in the count until a reset (dashboard button or 23:00).
4. **No in-room sensing.** Someone standing still in the doorway, or sitting inside, is invisible to the door PIRs.
5. **No analog sensor** after the MQ-135 removal (unless it's added back).
6. **Dev-board energy figures** are much higher than a bare ESP32 module would give.
7. **Student app uses plain WebSockets** (public read-only data; the node hop is TLS).
8. **Single node, single broker.** The laptop is a single point of failure; the node keeps counting offline and buffers 50 events.

**Future work:** a "find a free lab" map for many labs; an NDIR CO₂ sensor; LoRaWAN for buildings without Wi-Fi; a custom low-power PCB; predicting busy hours from history; mmWave radar or ToF inside the room as a cross-check (which would bring back "nobody inside → count = 0").

---

## 8. Curveball questions

- **"Walk me through what happens, byte by byte, when I step through the door."** PIR A goes HIGH → after 2 samples (40 ms) zone A is occupied → state A_FIRST → B goes HIGH → AB_IN → A drops → B_ONLY_IN → B drops → ENTER, count + 1 → sign colour updated on the node → `door/event` (QoS 1, with `seq` and `ts`) and retained `occupancy` published over TLS → Mosquitto → Node-RED checks the contract and `seq` → InfluxDB, and the ventilation rule re-checks → staff dashboard and student page update from the retained `occupancy`.
- **"Why 20 ms sampling if the PIR stays HIGH for a second?"** Sampling isn't the bottleneck; reading a pin takes microseconds. 20 ms gives quick, debounced edges. The PIR's hold and blocking times limit the counting rate.
- **"What if the clock is wrong?"** TLS fails, because certificate dates can't be checked; that's why NTP sync comes before connecting. Wrong `ts` would also break the latency numbers, so Node-RED rejects `ts` values that aren't in milliseconds or are out of range.
- **"Can someone replay an old 'reset' command?"** The ACL lets only `nodered` publish to `cmd/#`, and TLS stops sniffing on the node's link. Commands aren't signed or timestamped, which is a fair limitation to mention.
- **"What if two labs use the same broker?"** The topic tree has building and lab levels, the ACL scopes each node to its own lab, and the student app and Grafana pick up new labs automatically.
- **"Why not count in Node-RED from raw PIR events?"** Counting must work when the network is down, and the door sign must react at once. The server only sees the result.
- **"Which line of code would you change to switch to the ultrasonic sensors?"** None: it's a different build env (`lab_usb_ultrasonic`, flag `-D DOOR_ULTRASONIC`). Only `readDoorZones()` changes; `DoorCounter` still sees two "zone occupied" flags.
- **"Did you use AI?"** Yes, and it's cited: [CITATIONS.md](CITATIONS.md) §5 logs each AI-drafted file. Each member reviewed and tested the files they own and can explain them. (Only say this if the sign-off column is actually filled in.)

---

## 9. If something breaks during the demo

| Problem | What to do | What to say |
|---|---|---|
| Lab Wi-Fi blocks 8883 / has a login page | Switch the node and laptop to the phone hotspot | "This is why we keep a backup network; it's in our risk table." |
| Node drops off | Show the offline indicator and alert, then power-cycle it | "That's the last will working: the broker announced we went offline." |
| A crossing isn't counted | Walk again more slowly, one person at a time | Explain the hold-time limitation honestly; it's in the evaluation |
| Count drifts | Reset from the dashboard | "That's exactly what the Reset button and the nightly reset are for." |
| Brownout resets | Fan off, use the 5 V / 2 A charger, not a laptop port | Power budget, plan §5 |
| Hardware dead | Play the pre-recorded video, swap in the spare pre-flashed board | |

Always bring: the phone hotspot (configured), the backup video, a spare pre-flashed ESP32, spare jumpers, the 5 V / 2 A charger.

---

## 10. Practice plan

**Demo roles** (plan §14): Member 5 opens with the problem and architecture; Members 1 and 2 do the walk-through counting; Member 4 does capacity and the fan loop; Member 3 does security; Member 5 does energy; Member 2 does resilience; everyone does history and limitations.

**Mock Q&A, twice before demo day (about 30 minutes each):**
1. Shuffle the questions in §5 and §8.
2. The asker picks a member who does **not** own that area.
3. Answer in under 60 seconds, without notes, then show the code or the dashboard that proves it.
4. Mark each answer *solid*, *shaky* or *wrong*. Every shaky or wrong one goes back to its owner, who explains it to the team before the next round.

**Final check, the day before:**
- [ ] §3 status table matches the repo.
- [ ] §4 numbers match `config.h` and the measured values.
- [ ] Every AI-drafted file in CITATIONS.md has a reviewer's name.
- [ ] The analog-sensor question (R1) has a confirmed answer from the instructor.
- [ ] The demo has run end-to-end in under 10 minutes three times in a row on the **real lab Wi-Fi**.
