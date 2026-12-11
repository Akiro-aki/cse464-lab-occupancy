# Wokwi simulation of the door node

Wokwi simulates the ESP32 and the whole node wiring from plan §5, so firmware can be developed and debugged before the hardware arrives or while a part is broken. One `diagram.json` is shared by every target.

> **Simulation is not evidence.** The handout (§5.9) wants latency, packet loss and accuracy *measured on the real system*, and R10 wants *measured* current. Use Wokwi to find bugs early. Report numbers must come from the hardware. If you show the simulation in the report, cite Wokwi (see `docs/CITATIONS.md`).

## What is simulated

| Real part (plan §4) | In Wokwi | Fidelity |
|---|---|---|
| ESP32 DevKit (30-pin) | `board-esp32-devkit-c-v4` | Full firmware runs unchanged |
| BME280 | **custom chip** `chips/bme280.chip.c` | Real register protocol. Raw ADC values are computed so the Adafruit library reads back the T / RH / P sliders exactly |
| MQ-135 + 10k/20k divider | **custom chip** `chips/mq135.chip.c` | Slider in ppm (CO₂-equivalent index). Outputs the voltage GPIO34 would see, by running the firmware's formula backwards. No heater warm-up, drift or gas cross-sensitivity |
| 2 × PIR HC-SR501 at the door | 2 × `wokwi-pir-motion-sensor`: `pirA` (outside, GPIO27) and `pirB` (inside, GPIO13) | Click one → **Simulate motion**: OUT goes HIGH for `delayTime` = 3 s (the real pot at minimum), then a 1.2 s `inhibitTime` blocks it. No field of view: *you* decide which zone the "person" is in by which PIR you click |
| WS2812 16-LED ring | `wokwi-led-ring` | Colours and brightness. The 330 Ω resistor and 1000 µF cap aren't needed in simulation |
| Buzzer via NPN | `wokwi-buzzer` + orange LED | No transistor in Wokwi, so the buzzer sits directly on GPIO25. Wokwi's buzzer seems to expect a tone, so a steady HIGH may be silent: **watch the orange "BUZZER" LED** |
| Relay + 5 V fan | `wokwi-relay-module` + blue LED | The blue "FAN" LED is the fan |
| *(not on the real board)* | 2 × `wokwi-pushbutton` + `wokwi-slide-potentiometer` | **Simulation-only** controls for `lab_demo`: ENTER (green, GPIO32, key `1`), EXIT (red, GPIO33, key `2`), CAPACITY slider (GPIO35, 1–40). These pins are free in plan §5, so every other target ignores them |

The two custom chips were checked on this machine with `test_chips.mjs`. That test drives the compiled `.wasm` with the same I2C transactions the real driver sends, and decodes the BME280 readings with the Adafruit library's own integer code. What has **not** been checked is a run inside Wokwi itself (no Wokwi licence here), so do the first-run checks below once.

## Option A: VS Code + PlatformIO (main way, runs our real builds)

One-time setup:
1. Install the VS Code extensions **PlatformIO IDE** and **Wokwi Simulator**.
2. Press F1 → **Wokwi: Request a New License** (free with a Wokwi account).

Each time:
```bash
# from the repo root, with the venv active (README §1)
python sim/wokwi/wokwi_tool.py select pir --build   # builds that env and writes sim/wokwi/wokwi.toml
```
Then in VS Code:
1. F1 → **Wokwi: Select Config File** → `sim/wokwi/wokwi.toml`. This is only needed the first time, because the file isn't at the workspace root.
2. F1 → **Wokwi: Start Simulator**.

The serial monitor opens in the simulator tab. **After every rebuild, stop and restart the simulator**: it keeps running the firmware it loaded at start. Click a chip to show its sliders. To switch sketches, run `select <target> --build` again and restart the simulator. `python sim/wokwi/wokwi_tool.py list` shows all targets; `door-node` becomes available once Phase 2 is built.

## Option B: wokwi.com in the browser (no install)

```bash
python sim/wokwi/wokwi_tool.py export-web pir      # -> sim/wokwi/web/pir/
```
1. On https://wokwi.com, create a new **ESP32** project (Arduino).
2. Replace `sketch.ino` and `diagram.json` with the exported ones.
3. Add every other exported file with the same name: `config.h`, `libraries.txt`, the `*.chip.c` and `*.chip.json` files, plus the `lib/core` files (`AirQuality.*`, `DoorCounter.*`) where the sketch uses them. wokwi.com compiles the chips itself.

The export is a **copy**. Edit the sketches in `firmware/bringup/` and re-export; never edit the copy. wokwi.com may use a newer Arduino-ESP32 core than our pinned 2.0.17, so if something compiles differently there, trust the VS Code route.

## What to try, and what you should see

| Target | Do this | Expected serial output |
|---|---|---|
| `i2c_scan` | nothing | `found 0x76 BME280…`, `1 device(s)` |
| `bme280` | move the T/RH/P sliders | `chip ID 0x60 (BME280, good)`, `T=24.00 °C  RH=45.0 %  P=1009.0 hPa` |
| `mq135` | ppm slider; set the BME280 to **20 °C / 33 %RH** for an exact round trip | At 420 ppm: `pin= 245 mV  AO=0.367 V  Rs= 12.61 kOhm … index= 419 ppm`. At 1000 ppm: `pin= 327 mV … index≈ 1000`. The ±1–5 ppm error comes from the whole-millivolt ADC reading. At other T/RH the index differs by the real correction factor (e.g. ~379 at 24 °C/45 %), because the model doesn't apply it |
| `pir` | **walk in**: click `pirA` → Simulate motion, then `pirB` within 3 s | `PIR A (outside) HIGH`, `PIR B (inside) HIGH`, `low (was HIGH for 3.00 s)` for each, with `door: IDLE -> A_FIRST -> AB_IN -> B_ONLY_IN -> IDLE` and then `>>> ENTER`. B first, then A: `<<< EXIT` |
| `ws2812` | nothing | Green → amber → red → purple → white, then a blue LED chasing |
| `buzzer` | nothing | Orange LED: one short flash, then 3 flashes |
| `relay` | nothing | Blue FAN LED on/off every 3 s, matching `relay ON` / `relay OFF` |
| `lab_demo` | see [Try it yourself](#try-it-yourself-lab_demo) | count from the two PIRs; sign, beeps and fan (temperature + count) follow the plan's rules |

The `pin= … mV` values come from `config.h` with `MQ_RL_KOHM = 1.0` and `MQ_R0_KOHM = 20.0`. If you change those, change the `rlKohm` / `r0Kohm` attrs of `mq` in `diagram.json` too.

## Try it yourself: `lab_demo`

The bring-up sketches each test one part. `lab_demo` puts the plan's rules together so you can play with them. People are counted by the **two door PIRs and the real crossing state machine** (`lib/core/DoorCounter`, plan §6.3), the same code the Phase 2 firmware will use. The buttons are a shortcut that skips the sensors. The slider stands in for the dashboard's capacity setting.

```bash
python sim/wokwi/wokwi_tool.py select lab_demo --build     # or: export-web lab_demo
```

| Control | What it does |
|---|---|
| **PIR A, then PIR B** (click each → *Simulate motion*) | walk **in**. Click B within 3 s of A, while A is still HIGH, but not at the very same moment: both at once gives no direction and counts nothing. **B, then A** = walk **out** |
| Green **ENTER** button (keyboard `1`) | count + 1 (skips the sensor) |
| Red **EXIT** button (keyboard `2`) | count − 1 (never below 0) |
| **CAPACITY** slider | lab limit, 1–40. It starts at `CAPACITY_DEFAULT` (25) and takes over once you move it |
| Serial monitor: `+`  `-`  `count 24`  `cap 10`  `reset`  `status`  `help` | exact values without clicking 24 times; `status` prints the panel below |
| Serial monitor: `fan on` / `fan off` / `fan auto` | what the back end's `cmd/fan` turns into (the bridge types it for you, see [below](#connect-the-simulation-to-the-back-end)) |
| Serial monitor: `fanrule 30 0` | change the fan rule: on above 30 °C, 0 % = whatever the number of people (`fanrule 28 80` = the default). The dashboard's fan-rule boxes arrive as this command |
| BME280 temperature slider | drives the fan together with the count |
| MQ-135 slider | air-quality index: measured, logged and shown on the panel, but **not** used by the fan |

**What the rules do** (constants in `config.h`):

| Rule (plan) | Condition | You should see |
|---|---|---|
| Counting (§6.3) | A, A+B, B, clear = ENTER; mirror = EXIT; only one PIR, or one state held for more than 8 s (`DOOR_CROSSING_TIMEOUT_MS`) = nothing | a `DOOR` line per state change, then `ENTER` / `EXIT`. The live line shows the PIRs: `door A.` = only PIR A is HIGH |
| Sign (§6.4) | count < 80% of capacity | green ring, `-> available` |
| | 80% ≤ count < capacity | amber ring, `-> almost full` |
| | count ≥ capacity | red ring, `-> full` |
| Buzzer (§6.4, R8a) | an ENTER when the lab is **already** full | `lab was already full: 3 beeps`, orange LED flashes 3× |
| Fan (§8.3, R8b) | T > 28 °C **and** count > 80% of capacity (the defaults; `fanrule` changes both) | `FAN ON  29.0 C is above 28 C and 5 / 5 students is over 80%`. Off when T < 27 °C **or** the count drops to 80% or less: `FAN OFF  4 / 5 students is 80% or less`. A count change re-checks the fan at once; a temperature change is seen at the next reading (every 2 s) |

**When the fan reacts.** Count changes re-check the fan immediately, so it turns on the moment the lab goes over 80% while hot, and off the moment someone leaves. Temperature is read every 2 s in the demo (every 10 s in the real firmware, `ENV_PERIOD_MS`), so a temperature change is seen at the next reading. **Temperature alone never starts the fan**: the lab must also be over 80% full. In the real system the rule runs in Node-RED. `lab_demo` runs it on the node while no back end is connected; with the bridge (below), Node-RED decides and the sketch obeys `cmd/fan`.

**Quick script to try:**
0. Click PIR A, then PIR B about a second later. The log shows `DOOR IDLE -> A_FIRST`, `-> AB_IN`, then (when A drops 3 s later) `-> B_ONLY_IN`, `-> IDLE`, then `ENTER count 1`. Wait until both are low, then click B, then A for `EXIT`. Click only A: `A_FIRST -> IDLE` when it drops, no count (turned back).
1. `cap 5`: ring green. Press ENTER 4 times: amber at 4. Once more: red at 5. Once more: 3 beeps.
2. Press EXIT 3 times (count 6 → 3 of 5): amber at 4, green at 3.
3. `count 5`, then set the BME280 to 29 °C: within ~2 s, `FAN ON`. Set it to 27.5 °C: still on (the 1 °C gap). Set it to 26 °C: `FAN OFF  cooled to 26.0 C`.
4. Back at 29 °C with the fan on, press EXIT once (4 / 5 is not over 80%): `FAN OFF` at once. Press ENTER: `FAN ON` at once. Moving the MQ-135 slider changes the logged ppm but never the fan.
5. `reset`: the count goes back to 0. That stands in for the dashboard's Reset button and the nightly reset, which replaced the old PIR auto-reset (R8c was dropped on 2026-12-11: door PIRs can't see people sitting in the room).

**Reading the serial monitor.** The **bottom line is live**: it is redrawn in place every second and always shows how many students are inside, the sign colour, the door PIRs, the fan and the temperature. Above it, every event is one line: the time, a fixed-width tag, then the details. Air lines only appear when the reading changes (by 0.5 °C or 25 ppm), so the log stays quiet when nothing happens. Type `status` for the full panel:

```
[   40.6 s] DOOR       IDLE       -> A_FIRST     PIR A HIGH  PIR B low
[   41.6 s] DOOR       A_FIRST    -> AB_IN       PIR A HIGH  PIR B HIGH
[   43.6 s] DOOR       AB_IN      -> B_ONLY_IN   PIR A low   PIR B HIGH
[   44.6 s] DOOR       B_ONLY_IN  -> IDLE        PIR A low   PIR B low
[   44.6 s] ENTER      count  4 / 5   AMBER (almost full)
[   43.0 s] AIR         29.0 C    420 ppm
[   43.0 s] FAN ON     29.0 C is above 28 C and 4 / 5 students is over 80%
[   46.1 s] ENTER      count  5 / 5   RED   (full)

+------------------ lab status ------------------+
|  students : 5 / 5   sign RED   (full)          |
|  air      : 29.0 C   420 ppm                   |
|  door     : IDLE  PIR A low  PIR B low         |
|  fan      : ON (hot and busy)                  |
+------------------------------------------------+

>> inside  5/5  RED   | door .. | fan ON  | 29.0 C
```
(The example is typed from the code's format strings, not captured from a run.)

## Scenario: one lab session, step by step

This scenario follows one lab session through the bring-up targets and tests each part of the story. Until Phase 2 there is no `door-node` target, so **you play the decision logic**: read the serial output and check that the plan's rule (plan §6, §8.3) would fire. Once `door-node` exists, the same steps become one run with no target switching. The values come from `config.h`: each PIR holds OUT HIGH for 3 s, and a half-finished crossing is dropped after 8 s.

| # | What happens in the lab | Target | What you do in Wokwi | Pass when you see | Tests |
|---|---|---|---|---|---|
| 1 | 08:55, the node powers up in an empty lab | `i2c_scan` | nothing | `found 0x76`, `1 device(s)` | R1 wiring |
| 2 | The TA checks both door PIRs | `pir` | click `pirA`, wait 5 s, click `pirB` | Each prints `HIGH`, then `low (was HIGH for 3.00 s)`, and nothing is counted | R1 wiring, hold time |
| 3 | A student **walks in** (outside → inside) | `pir` | `pirA`, then `pirB` within 3 s | `IDLE -> A_FIRST -> AB_IN -> B_ONLY_IN -> IDLE`, `>>> ENTER` | Counting order for ENTER |
| 4 | A student **walks out** (inside → outside) | `pir` | `pirB`, then `pirA` within 3 s | `IDLE -> B_FIRST -> AB_OUT -> A_ONLY_OUT -> IDLE`, `<<< EXIT` | Counting order for EXIT |
| 5 | Someone looks in, then backs out | `pir` | `pirA` only | `IDLE -> A_FIRST`, then `-> IDLE` when it drops; no ENTER | Counts as *no crossing* |
| 6 | The lab warms up and fills | `bme280` | T→29, RH→55 | `T=29.00 °C  RH=55.0 %` | R1; above 28 °C, the fan input of the R8(b) rule |
| 7 | Air goes stale | `mq135` | Set the BME280 to 20 °C / 33 %RH first, then ppm 420 → 1200 | `index≈ 420` → `index≈ 1200`. Logged and shown on the dashboard only: the fan doesn't use air quality | R1 analog sensor (Figure 1) |
| 8 | Lab is hot (29 °C) and over 80% full, so the back end turns the fan on | `relay` | nothing | Blue FAN LED on exactly while serial says `relay ON` | R2 / R8(b) output |
| 9 | Lab reaches capacity, one more person enters | `ws2812` then `buzzer` | nothing | Ring shows green → amber → **red**; orange LED gives 3 flashes | R2 / R8(a) outputs |
| 10 | A PIR wire comes loose | `pir` | in `diagram.json`, delete the `pirB:OUT` connection, restart, walk in | Only `PIR A` lines, no ENTER: the pull-down keeps B "low" instead of floating | A dead sensor misses people but never adds phantom ones |
| 11 | End of the day, the count has drifted | `lab_demo` | type `count 3`, then `reset` | `COUNT  count  0 / 25` | Stand-in for the dashboard Reset and the 23:00 nightly reset |
| 12 | Students leave and the lab cools | `bme280` | T 29 → 26 | `T=26.00 °C`. Below 27 °C (or at 80% full or less), so the fan turns off; the 1 °C gap stops it flapping at 28 °C | R8(b) hysteresis |

Steps 6–9 and 12 can also be done in one run with `lab_demo` (above), where the sensors actually drive the sign, buzzer and fan. Switch targets with `python sim/wokwi/wokwi_tool.py select <target> --build` and restart the simulator. If a step fails, the target tells you which part to debug before the real hardware is involved. Every result here is still simulation, so none of it goes in the report as a measurement.

## Connect the simulation to the back end

`lab_demo` can feed the real back end, so the staff dashboard, the student page and Grafana show the simulated lab live, and the dashboard's capacity, reset and fan controls act on the simulation.

**How.** On Wokwi's free plan the simulated ESP32 can only reach the public internet, not the broker on your laptop (that needs the paid *Private IoT Gateway*). So the simulation uses its **serial port** instead. Wokwi for VS Code serves it on TCP port 4000 (`rfc2217ServerPort` in `wokwi.toml`), and `tools/wokwi_bridge.py` does the MQTT part:

```
lab_demo (Wokwi) --"@mqtt occupancy {...}"--> :4000 --> wokwi_bridge.py --MQTT/TLS--> Mosquitto :8883 --> Node-RED, InfluxDB, dashboards
                 <--"cap 30" / "reset" / "fan on"--     <-- cmd/capacity, cmd/reset, cmd/fan <--
```

**Steps**
1. Start the back end (`docs/backend-guide.md`), with certificates from `certs/make_certs.sh`.
2. `python sim/wokwi/wokwi_tool.py select lab_demo --build`, then F1 → **Wokwi: Start Simulator**. Keep the simulator tab **visible**: Wokwi pauses a hidden simulation.
3. In a terminal at the repo root:
   ```bash
   source .venv/bin/activate
   export MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env | cut -d= -f2)
   python tools/wokwi_bridge.py
   ```
   The bridge prints `Serial connected`, `Connected to the broker`, then one line per message. The sketch logs `BACK END  bridge connected` and the live line ends in `online`.
4. Look at it:
   - **Student page** (`http://<laptop-IP>:8090`): a "wokwi01" card marked SIMULATED.
   - **Staff dashboard**: it shows one lab. Add `DASHBOARD_LAB=sim/wokwi01` to `backend/.env` and run `docker compose up -d nodered` (from `backend/`). Remove the line again before the real demo.
   - **Grafana**: pick `wokwi01` in the *lab* drop-down.

**What happens**
- Every count change sends `door/event` and `occupancy`; the air reading goes out every 10 s, or at once when you move a slider. The sign, fan and buzzer go out as `actuator/state`.
- **The fan is Node-RED's job while the bridge is connected.** Make the lab hot (BME280 > 28 °C) and over 80 % full, and within a second the bridge types `fan on` into the sketch (`FAN CMD  on, from the back end`). The sketch stops running the rule itself. The dashboard's Auto/On/Off buttons work too.
- Capacity from the dashboard arrives as `cap N`; Reset as `reset`; the fan-rule boxes as `fanrule 30.0 50`.
- Stop the simulator, and the bridge publishes `offline`: the student card shows the offline banner. Start it again, and the bridge reconnects by itself. Stop the bridge, and after 30 s without its heartbeat the sketch takes the fan rule back (`BACK END  bridge gone`).

**Nothing on the dashboard?** Check three things. (1) Is the bridge running? (2) Is the simulator *running*? Wokwi pauses a simulation as soon as its tab is hidden, for example when you switch to the browser to look at the dashboard. The bridge then prints `No output from the simulator for 10 s: it is paused`. Drag the simulator tab into its own VS Code window (right-click the tab → *Move into New Window*) or a split pane, so it stays visible next to the browser. (3) The staff dashboard shows only the lab in `DASHBOARD_LAB` (`sim/wokwi01` for this); the student page and Grafana show every lab.

**Limits.** This does **not** simulate the ESP32's own Wi-Fi, TLS or NTP: the bridge does the TLS hop from the laptop. The bridge stamps `ts` when a line arrives (the simulation has no clock), so latency measured this way means nothing. Everything goes under building `sim` and is **synthetic**: never use it for report figures. With a paid Wokwi plan, the simulated ESP32 could instead join `Wokwi-GUEST` and connect to `host.wokwi.internal:8883` directly; that would need networking code in the sketch and `host.wokwi.internal` in the server certificate.

## First-run checks (please report back)
These are the points I could not confirm without running Wokwi:
1. **ADC scaling.** The Wokwi docs say chip analog outputs use a 5 V reference "regardless of the MCU". Run `mq135` at 420 ppm. If `pin=` isn't about 245 mV, set the `mq` attr `voltScale` to `245 / <printed mV>` in `diagram.json`.
2. **Relay polarity.** The Wokwi docs contradict themselves about `transistor: "npn"`. In `relay`, the FAN LED must be on when the line says `relay ON`. If it's inverted, change the relay attr `transistor` to `"pnp"` in `diagram.json`. Do **not** change `RELAY_ACTIVE_LOW`, which describes the real board.
3. **Buzzer sound.** Expect silence on a steady HIGH; the LED is the indicator.
4. **Serial bridge.** The bridge was tested here against a stand-in TCP server, not against Wokwi itself. With `lab_demo` running, `python tools/wokwi_bridge.py` must print `Serial connected (rfc2217://localhost:4000)`, and the Wokwi serial monitor must still show the sketch's output. If the bridge can't connect, check that `wokwi.toml` contains `rfc2217ServerPort = 4000` and that your Wokwi licence allows it.

## Maintaining the chips
```bash
python sim/wokwi/wokwi_tool.py build-chips   # clang + wasm-ld (lld); downloads wokwi-api.h if missing
python sim/wokwi/wokwi_tool.py test-chips    # node; must print "all chip checks passed"
```
The compiled `.chip.wasm` files are committed so teammates without clang can run the simulation. Rebuild and re-test whenever a `.chip.c` changes.

## Coming with later phases
- **Phase 2:** a `door-node` target. Count by clicking the two PIRs, and check that the node only deep-sleeps with a count of 0 and wakes on either PIR (ext1).
- **Phases 3–4:** the simulation already reaches the back end through the serial bridge (above). Connecting the simulated ESP32 over Wi-Fi itself needs the paid Private IoT Gateway.
