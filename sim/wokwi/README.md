# Wokwi simulation of the door node

Wokwi simulates the ESP32 and the whole node wiring from plan §5, so firmware can be developed and debugged before the hardware arrives or while a part is broken. One `diagram.json` is shared by every target.

> **Simulation is not evidence.** The handout (§5.9) wants latency, packet loss and accuracy *measured on the real system*, and R10 wants *measured* current. Use Wokwi to find bugs early. Report numbers must come from the hardware. If you show the simulation in the report, cite Wokwi (see `docs/CITATIONS.md`).

## What is simulated

| Real part (plan §4) | In Wokwi | Fidelity |
|---|---|---|
| ESP32 DevKit (30-pin) | `board-esp32-devkit-c-v4` | Full firmware runs unchanged |
| VL53L1X ToF | **custom chip** `chips/vl53l1x.chip.c` | Real register protocol for the SparkFun/ST driver. Two sliders give the distance seen by zone A (ROI centre < 199) and zone B (> 199); full view = nearer of the two. Offset register, data-ready, range status and XSHUT are modelled. Fault slider: 1 = invalid readings, 2 = I2C dead |
| BME280 | **custom chip** `chips/bme280.chip.c` | Real register protocol. Raw ADC values are computed so the Adafruit library reads back the T / RH / P sliders exactly |
| MQ-135 + 10k/20k divider | **custom chip** `chips/mq135.chip.c` | Slider in ppm (CO₂-equivalent index). Outputs the voltage GPIO34 would see, by running the firmware's formula backwards. No heater warm-up, drift or gas cross-sensitivity |
| PIR HC-SR501 | `wokwi-pir-motion-sensor` | Click it → **Simulate motion**. `delayTime` 3 s like the real pot at minimum |
| WS2812 16-LED ring | `wokwi-led-ring` | Colours and brightness. The 330 Ω resistor and 1000 µF cap aren't needed in simulation |
| Buzzer via NPN | `wokwi-buzzer` + orange LED | No transistor in Wokwi, so the buzzer sits directly on GPIO25. Wokwi's buzzer seems to expect a tone, so a steady HIGH may be silent: **watch the orange "BUZZER" LED** |
| Relay + 5 V fan | `wokwi-relay-module` + blue LED | The blue "FAN" LED is the fan |
| *(not on the real board)* | 2 × `wokwi-pushbutton` + `wokwi-slide-potentiometer` | **Simulation-only** controls for `lab_demo`: ENTER (green, GPIO32, key `1`), EXIT (red, GPIO33, key `2`), CAPACITY slider (GPIO35, 1–40). These pins are free in plan §5, so every other target ignores them |

The three custom chips were checked on this machine with `test_chips.mjs`. That test drives the compiled `.wasm` with the same I2C transactions the real drivers send, and decodes the BME280 readings with the Adafruit library's own integer code. What has **not** been checked is a run inside Wokwi itself (no Wokwi licence here), so do the first-run checks below once.

## Option A: VS Code + PlatformIO (main way, runs our real builds)

One-time setup:
1. Install the VS Code extensions **PlatformIO IDE** and **Wokwi Simulator**.
2. Press F1 → **Wokwi: Request a New License** (free with a Wokwi account).

Each time:
```bash
# from the repo root, with the venv active (README §1)
python sim/wokwi/wokwi_tool.py select tof_two_zone --build   # builds that env and writes sim/wokwi/wokwi.toml
```
Then in VS Code:
1. F1 → **Wokwi: Select Config File** → `sim/wokwi/wokwi.toml`. This is only needed the first time, because the file isn't at the workspace root.
2. F1 → **Wokwi: Start Simulator**.

The serial monitor opens in the simulator tab. **After every rebuild, stop and restart the simulator**: it keeps running the firmware it loaded at start. Click a chip to show its sliders. To switch sketches, run `select <target> --build` again and restart the simulator. `python sim/wokwi/wokwi_tool.py list` shows all targets; `door-node` becomes available once Phase 2 is built.

## Option B: wokwi.com in the browser (no install)

```bash
python sim/wokwi/wokwi_tool.py export-web tof_two_zone     # -> sim/wokwi/web/tof_two_zone/
```
1. On https://wokwi.com, create a new **ESP32** project (Arduino).
2. Replace `sketch.ino` and `diagram.json` with the exported ones.
3. Add every other exported file with the same name: `config.h`, `libraries.txt`, the `*.chip.c` and `*.chip.json` files, plus `AirQuality.*` for `mq135`. wokwi.com compiles the chips itself.

The export is a **copy**. Edit the sketches in `firmware/bringup/` and re-export; never edit the copy. wokwi.com may use a newer Arduino-ESP32 core than our pinned 2.0.17, so if something compiles differently there, trust the VS Code route.

## What to try, and what you should see

| Target | Do this | Expected serial output |
|---|---|---|
| `i2c_scan` | nothing | `found 0x29 VL53L1X…` and `found 0x76 BME280…`, `2 device(s)` |
| `tof_single` | move both ToF sliders | `d=2100 mm status=0 (valid)` (±3 mm noise), then `mean=2100 … TOF_FLOOR_MM = 2100`. A slider below 1500 → `OCCUPIED`. Fault 1 → `status=1 (sigma fail)`. Fault 2 → `ERROR: VL53L1X not found` after reset |
| `tof_two_zone` | **walk in**: A→700, B→700, A→2100, B→2100 | `A: 700 mm s0 [X]  B: 2100 mm s0 [ ]`, then both `[X]`, then only B. About 14 Hz per zone |
| `bme280` | move the T/RH/P sliders | `chip ID 0x60 (BME280, good)`, `T=24.00 °C  RH=45.0 %  P=1009.0 hPa` |
| `mq135` | ppm slider; set the BME280 to **20 °C / 33 %RH** for an exact round trip | At 420 ppm: `pin= 245 mV  AO=0.367 V  Rs= 12.61 kOhm … index= 419 ppm`. At 1000 ppm: `pin= 327 mV … index≈ 1000`. The ±1–5 ppm error comes from the whole-millivolt ADC reading. At other T/RH the index differs by the real correction factor (e.g. ~379 at 24 °C/45 %), because the model doesn't apply it |
| `pir` | click the PIR → Simulate motion | `MOTION`, then ~3 s later `no motion (OUT was HIGH for 3.0 s)` |
| `ws2812` | nothing | Green → amber → red → purple → white, then a blue LED chasing |
| `buzzer` | nothing | Orange LED: one short flash, then 3 flashes |
| `relay` | nothing | Blue FAN LED on/off every 3 s, matching `relay ON` / `relay OFF` |
| `lab_demo` | see [Try it yourself](#try-it-yourself-lab_demo) | count from the ToF sliders; sign, beeps, fan (temperature + count) and PIR reset follow the plan's rules |

The `pin= … mV` values come from `config.h` with `MQ_RL_KOHM = 1.0` and `MQ_R0_KOHM = 20.0`. If you change those, change the `rlKohm` / `r0Kohm` attrs of `mq` in `diagram.json` too.

## Try it yourself: `lab_demo`

The bring-up sketches each test one part. `lab_demo` puts the plan's rules together so you can play with them. People are counted by the **VL53L1X and the real crossing state machine** (`lib/core/DoorCounter`, plan §6.3), the same code the Phase 2 firmware will use. The buttons are a shortcut that skips the sensor. The slider stands in for the dashboard's capacity setting.

```bash
python sim/wokwi/wokwi_tool.py select lab_demo --build     # or: export-web lab_demo
```

| Control | What it does |
|---|---|
| **ToF chip sliders** (click the VL53L1X) | walk through the door. Below 1500 mm = someone in that zone. **In:** zone A → 700, zone B → 700, A → 2100, B → 2100. **Out:** the same with B first. Wait about half a second between moves: a zone only counts after 2 readings in a row (~140 ms) |
| Green **ENTER** button (keyboard `1`) | count + 1 (skips the sensor) |
| Red **EXIT** button (keyboard `2`) | count − 1 (never below 0) |
| **CAPACITY** slider | lab limit, 1–40. It starts at `CAPACITY_DEFAULT` (25) and takes over once you move it |
| Serial monitor: `+`  `-`  `count 24`  `cap 10`  `reset`  `status`  `help` | exact values without clicking 24 times; `status` prints the panel below |
| PIR → *Simulate motion* | someone is moving in the lab, so the count is kept |
| BME280 temperature slider | drives the fan together with the count |
| MQ-135 slider | air-quality index: measured, logged and shown on the panel, but **not** used by the fan |

**What the rules do** (constants in `config.h`):

| Rule (plan) | Condition | You should see |
|---|---|---|
| Counting (§6.3) | A, A+B, B, clear = ENTER; mirror = EXIT; turning back or standing > 3 s = nothing | a `DOOR` line per state change, then `ENTER` / `EXIT`. The live line shows the zones: `door A.` = only A occupied |
| Sign (§6.4) | count < 80% of capacity | green ring, `-> available` |
| | 80% ≤ count < capacity | amber ring, `-> almost full` |
| | count ≥ capacity | red ring, `-> full` |
| Buzzer (§6.4, R8a) | an ENTER when the lab is **already** full | `lab was already full: 3 beeps`, orange LED flashes 3× |
| Fan (§8.3, R8b) | T > 28 °C **and** count > 80% of capacity | `FAN ON  29.0 C is above 28 C and 5 / 5 students is over 80%`. Off when T < 27 °C **or** the count drops to 80% or less: `FAN OFF  4 / 5 students is 80% or less`. A count change re-checks the fan at once; a temperature change is seen at the next reading (every 2 s) |
| PIR auto-reset (§6.3, R8c) | no motion for **30 s** in the demo (10 min for real, `NO_MOTION_RESET_MS`) | `PIR RESET  no motion for 30 s ... count 4 -> 0`, ring back to green. ENTER/EXIT presses count as motion, since in a real room someone walking in also triggers the PIR |

**When the fan reacts.** Count changes re-check the fan immediately, so it turns on the moment the lab goes over 80% while hot, and off the moment someone leaves. Temperature is read every 2 s in the demo (every 10 s in the real firmware, `ENV_PERIOD_MS`), so a temperature change is seen at the next reading. **Temperature alone never starts the fan**: the lab must also be over 80% full. In the real system the rule runs in Node-RED. `lab_demo` runs it on the node only because the simulation has no back end yet.

**Quick script to try:**
0. Walk in with the ToF sliders (A 700, B 700, A 2100, B 2100). The log shows `DOOR IDLE -> A_FIRST`, `-> AB_IN`, `-> B_ONLY_IN`, `-> IDLE`, then `ENTER count 1`. Walk out (B first) for `EXIT`. Set only A to 700 and back: `A_FIRST -> IDLE`, no count (turned back). Leave both at 700 for over 3 s: `WAIT_CLEAR`, no count.
1. `cap 5`: ring green. Press ENTER 4 times: amber at 4. Once more: red at 5. Once more: 3 beeps.
2. Press EXIT 3 times (count 6 → 3 of 5): amber at 4, green at 3.
3. `count 5`, then set the BME280 to 29 °C: within ~2 s, `FAN ON`. Set it to 27.5 °C: still on (the 1 °C gap). Set it to 26 °C: `FAN OFF  cooled to 26.0 C`.
4. Back at 29 °C with the fan on, press EXIT once (4 / 5 is not over 80%): `FAN OFF` at once. Press ENTER: `FAN ON` at once. Moving the MQ-135 slider changes the logged ppm but never the fan.

5. `count 3` and wait without touching anything: after 30 s, `PIR RESET` and the count drops to 0. Do it again, but click the PIR → *Simulate motion* every ~20 s: the count stays.

**Reading the serial monitor.** The **bottom line is live**: it is redrawn in place every second and always shows how many students are inside, the sign colour, the fan, the air index and the PIR countdown. Above it, every event is one line: the time, a fixed-width tag, then the details. Air lines only appear when the reading changes (by 0.5 °C or 25 ppm), so the log stays quiet when nothing happens. Type `status` for the full panel:

```
[   40.6 s] DOOR       IDLE       -> A_FIRST     A  700 mm  B 2100 mm
[   41.0 s] DOOR       A_FIRST    -> AB_IN       A  700 mm  B  700 mm
[   41.3 s] DOOR       AB_IN      -> B_ONLY_IN   A 2100 mm  B  700 mm
[   41.7 s] DOOR       B_ONLY_IN  -> IDLE        A 2100 mm  B 2100 mm
[   41.7 s] ENTER      count  4 / 5   AMBER (almost full)
[   43.0 s] AIR         29.0 C    420 ppm
[   43.0 s] FAN ON     29.0 C is above 28 C and 4 / 5 students is over 80%
[   46.1 s] ENTER      count  5 / 5   RED   (full)

+------------------ lab status ------------------+
|  students : 5 / 5   sign RED   (full)          |
|  air      : 29.0 C   420 ppm                   |
|  door     : IDLE  A 2100 mm  B 2100 mm         |
|  fan      : ON (hot and busy)                  |
|  PIR      : quiet, count resets in 24 s        |
+------------------------------------------------+

>> inside  5/5  RED   | door .. | fan ON  | 29.0 C | reset 24 s
```
(The example is typed from the code's format strings, not captured from a run.)

## Scenario: one lab session, step by step

This scenario follows one lab session through the bring-up targets and tests each part of the story. Until Phase 2 there is no `door-node` target, so **you play the decision logic**: read the serial output and check that the plan's rule (plan §6, §8.3) would fire. Once `door-node` exists, the same steps become one run with no target switching. The values come from `config.h`: floor 2100 mm, threshold 600 mm, so a zone counts as occupied **below 1500 mm**.

| # | What happens in the lab | Target | What you do in Wokwi | Pass when you see | Tests |
|---|---|---|---|---|---|
| 1 | 08:55, the node powers up in an empty lab | `i2c_scan` | nothing | `found 0x29`, `found 0x76`, `2 device(s)` | R1 wiring |
| 2 | The TA checks the empty doorway | `tof_single` | leave both ToF sliders at 2100 | `d=2100 mm status=0 (valid)` ±3 mm, then `TOF_FLOOR_MM = 2100` | R1 calibration |
| 3 | A student **walks in** (outside → inside) | `tof_two_zone` | A→700, B→700, A→2100, B→2100 | Flags go `A [X] B [ ]` → both `[X]` → `A [ ] B [X]` → both empty | Counting order for ENTER |
| 4 | A student **walks out** (inside → outside) | `tof_two_zone` | B→700, A→700, B→2100, A→2100 | Same flags in reverse order: B first, A last | Counting order for EXIT |
| 5 | Someone stops in the doorway, then backs out | `tof_two_zone` | A→700, then A→2100 (never touch B) | Only A is ever `[X]` | Must count as *no crossing* in Phase 2 |
| 6 | The lab warms up and fills | `bme280` | T→29, RH→55 | `T=29.00 °C  RH=55.0 %` | R1; above 28 °C, the fan input of the R8(b) rule |
| 7 | Air goes stale | `mq135` | Set the BME280 to 20 °C / 33 %RH first, then ppm 420 → 1200 | `index≈ 420` → `index≈ 1200`. Logged and shown on the dashboard only: the fan doesn't use air quality | R1 analog sensor (Figure 1) |
| 8 | Lab is hot (29 °C) and over 80% full, so the back end turns the fan on | `relay` | nothing | Blue FAN LED on exactly while serial says `relay ON` | R2 / R8(b) output |
| 9 | Lab reaches capacity, one more person enters | `ws2812` then `buzzer` | nothing | Ring shows green → amber → **red**; orange LED gives 3 flashes | R2 / R8(a) outputs |
| 10 | A ToF cable comes loose | `tof_single` | Fault slider → 2, then reset the ESP32 | `ERROR: VL53L1X not found` | Error path → purple ring in Phase 2 |
| 11 | Everyone leaves; then a cleaner walks past | `pir` (or `lab_demo` for the reset itself) | Click PIR → *Simulate motion* once | `MOTION`, then `no motion` after ~3 s | R8(c) input: 10 min of no motion resets the count |
| 12 | Students leave and the lab cools | `bme280` | T 29 → 26 | `T=26.00 °C`. Below 27 °C (or at 80% full or less), so the fan turns off; the 1 °C gap stops it flapping at 28 °C | R8(b) hysteresis |

Steps 6–9 and 12 can also be done in one run with `lab_demo` (above), where the sensors actually drive the sign, buzzer and fan. Switch targets with `python sim/wokwi/wokwi_tool.py select <target> --build` and restart the simulator. If a step fails, the target tells you which part to debug before the real hardware is involved. Every result here is still simulation, so none of it goes in the report as a measurement.

## First-run checks (please report back)
These are the points I could not confirm without running Wokwi:
1. **ADC scaling.** The Wokwi docs say chip analog outputs use a 5 V reference "regardless of the MCU". Run `mq135` at 420 ppm. If `pin=` isn't about 245 mV, set the `mq` attr `voltScale` to `245 / <printed mV>` in `diagram.json`.
2. **Relay polarity.** The Wokwi docs contradict themselves about `transistor: "npn"`. In `relay`, the FAN LED must be on when the line says `relay ON`. If it's inverted, change the relay attr `transistor` to `"pnp"` in `diagram.json`. Do **not** change `RELAY_ACTIVE_LOW`, which describes the real board.
3. **Buzzer sound.** Expect silence on a steady HIGH; the LED is the indicator.

## Maintaining the chips
```bash
python sim/wokwi/wokwi_tool.py build-chips   # clang + wasm-ld (lld); downloads wokwi-api.h if missing
python sim/wokwi/wokwi_tool.py test-chips    # node; must print "all chip checks passed"
```
The compiled `.chip.wasm` files are committed so teammates without clang can run the simulation. Rebuild and re-test whenever a `.chip.c` changes.

## Coming with later phases
- **Phase 2:** a `door-node` target. Count by moving the zone sliders, test the PIR auto-reset (shortened via config), and use the ToF fault slider to trigger the `tof_timeout` error path.
- **Phases 3–4:** connecting the simulated node to the local Mosquitto broker. The server certificate will need the hostname Wokwi uses to reach your computer. Check what your Wokwi licence allows for that before relying on it for the demo.
