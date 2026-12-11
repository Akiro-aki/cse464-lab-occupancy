# Smart Lab Occupancy Monitor — CSE464 IoT Course Project Plan

> **One sentence:** A door-mounted ESP32 node counts people entering and leaving a lab, monitors air quality, shows a FULL / AVAILABLE sign at the door, turns on ventilation automatically, and streams everything over MQTT/TLS to a back end with a live dashboard and history.

*Prepared 2 December 2026. Prices and stock below were checked on that date at Makers Electronics and Electra Store. Stock changes quickly, so re-check before ordering.*

---

## Table of contents

1. [Problem and goals](#1-problem-and-goals)
2. [Requirements coverage (R1–R10)](#2-requirements-coverage-r1r10)
3. [System architecture](#3-system-architecture)
4. [Hardware: bill of materials with store links](#4-hardware-bill-of-materials-with-store-links)
5. [Wiring and pin map](#5-wiring-and-pin-map)
6. [Firmware design](#6-firmware-design)
7. [Communication: wireless choice and MQTT design](#7-communication-wireless-choice-and-mqtt-design)
8. [Back end and dashboard](#8-back-end-and-dashboard)
9. [Security](#9-security)
10. [Energy measurement plan](#10-energy-measurement-plan)
11. [Evaluation plan](#11-evaluation-plan)
12. [Team roles](#12-team-roles)
13. [Roadmap](#13-roadmap)
14. [Demo script (10 minutes)](#14-demo-script-10-minutes)
15. [Risks and mitigations](#15-risks-and-mitigations)
16. [Report outline mapping](#16-report-outline-mapping)
17. [Software, libraries and references](#17-software-libraries-and-references)

---

## 1. Problem and goals

**Problem.** Students waste time walking to labs that are already full, and crowded labs get stuffy because ventilation is not adjusted to occupancy. Lab staff have no data on peak hours.

**Users.**
- Students: "Is lab X free right now?"
- Lab staff / TAs: set capacity, see history, get alerts when full.

**Goals.**
1. Count occupancy at the door to within ±1 person over a 50-crossing test.
2. Show status at the door (green / amber / red) and on a dashboard within about 2 s of a crossing.
3. Automatically ventilate when the lab is hot and crowded, and warn when capacity is reached.
4. Use no camera, so the design is privacy-preserving by construction.
5. Meet all ten course requirements R1–R10 with real measurements.

---

## 2. Requirements coverage (R1–R10)

| Req | How this project meets it | Evidence for the demo/report |
|---|---|---|
| **R1 Sensing** | BME280 (**I2C**, °C / %RH / hPa); MQ-135 gas sensor (**analog/ADC**, converted to an approximate ppm index); two PIR HC-SR501 at the door (digital, one after the other, for counting) | Calibration section: MQ-135 R₀ baseline, BME280 vs. reference thermometer, measured PIR hold time and walk test |
| **R2 Actuation** | WS2812 LED ring (status sign), buzzer, relay → 5 V ventilation fan, all driven by system logic | Live demo |
| **R3 Firmware** | FreeRTOS tasks on the ESP32 (counting, environment, network, UI), with queues and a crossing state machine | Task diagram + state diagram |
| **R4 Wireless** | Wi-Fi 802.11n to the broker, justified with a range / data-rate / power table vs. BLE and LoRa | Section 7.1 |
| **R5 Protocol** | MQTT with a documented topic tree, JSON payloads, QoS, retained messages and a last-will message | Section 7.2 |
| **R6 Back end** | Mosquitto + Node-RED + InfluxDB on a laptop or Raspberry Pi (Docker) | Screenshots |
| **R7 Dashboard** | Grafana / Node-RED Dashboard: live count, status, air quality, history, busy-hours chart | Screenshots + live |
| **R8 Closed loop** | (a) count ≥ capacity → red sign + buzzer on the next entry; (b) hot and crowded (by default t > 28 °C and count > 80% of capacity; staff can change both from the dashboard, 0% = temperature only) → back-end rule sends fan ON. *(c) "no motion for 10 min → reset count" was dropped on 2026-12-11: the door PIRs can't see people sitting inside. A nightly reset at 23:00 (§8.3) replaces it.* | Live demo of both |
| **R9 Security** | MQTT over **TLS (port 8883)**, own CA, per-device credentials + ACLs, no default passwords | Wireshark capture showing encrypted traffic |
| **R10 Energy** | INA219 measurement of active, idle and deep-sleep current; duty-cycle model; battery-life estimate | Section 10 table + calculation |

---

## 3. System architecture

```mermaid
flowchart LR
  subgraph Perception["Perception layer (door node)"]
    PIR["2× PIR HC-SR501<br/>GPIO · door zones A/B · wake-up"]
    BME["BME280<br/>I2C · T/RH/P"]
    MQ["MQ-135<br/>ADC · air quality"]
    MCU["ESP32<br/>FreeRTOS firmware"]
    LED["WS2812 ring<br/>status sign"]
    BUZ["Buzzer"]
    RLY["Relay → 5 V fan"]
    PIR --> MCU
    BME --> MCU
    MQ --> MCU
    MCU --> LED
    MCU --> BUZ
    MCU --> RLY
  end

  subgraph Network["Network layer"]
    WIFI["Wi-Fi 2.4 GHz<br/>(lab AP / phone hotspot)"]
  end

  subgraph Data["Data layer (laptop or Pi, Docker)"]
    BROKER["Mosquitto<br/>MQTT over TLS :8883"]
    NR["Node-RED<br/>rules + ingest"]
    DB["InfluxDB<br/>time-series"]
  end

  subgraph App["Application layer"]
    DASH["Grafana / Node-RED dashboard<br/>live + history (staff, login)"]
    STU["Student web app<br/>live status, no login"]
    ALERT["Telegram alert (optional)"]
    CMD["Commands:<br/>capacity, reset, fan override"]
  end

  MCU <-- "uplink: events, telemetry<br/>downlink: commands" --> WIFI
  WIFI <--> BROKER
  BROKER <--> NR
  NR --> DB
  DB --> DASH
  BROKER -- "MQTT over WebSockets :9001<br/>read-only 'student' user" --> STU
  NR --> ALERT
  CMD --> NR
```

**Where the "thinking" happens (and why):**
- **On the node (edge):** people counting and the FULL-sign/buzzer rule. These must work even if Wi-Fi drops, and need low latency.
- **On the back end:** the ventilation rule (temperature + occupancy → fan command) and alerts. This closes the loop *through the cloud/edge server*, which shows the full sense → think → act path across all four layers. The node also has a fallback rule if the broker is unreachable for more than 60 s.
- **Difference from the handout's Figure 1:** there, Logic is drawn reading from Storage. Here, Node-RED evaluates rules on the live MQTT stream as messages arrive (and writes to InfluxDB in parallel), which is lower latency and keeps working if the database is slow. Every Figure 1 block is still present; the handout allows designs that "differ in detail". Say this in report §2.

---

## 4. Hardware: bill of materials with store links

### 4.1 Core parts (one door node)

Prices are in EGP as listed on 2 Dec 2026, **re-checked on 11 Dec 2026** where possible (Electra product pages; Makers through search results, because its site refused the automated check). Changes found on 11 Dec are marked "(11 Dec)". "OOS" means the product page showed out of stock or sold out when checked.

| # | Part | Qty | Role | Makers Electronics | Electra Store |
|---|---|---|---|---|---|
| 1 | **ESP32 dev board, 30-pin (WROOM-32)** | 1 (+1 spare recommended) | MCU, Wi-Fi | [ESP32 30-Pin CP2102 — 325 (11 Dec; was 280)](https://makerselectronics.com/esp32-boards-egypt/) | [ESP32 30-pin Micro-USB — 320, in stock (11 Dec)](https://electra.store/products/esp32-development-board-wifi-and-bluetooth-30-pin-micro-usb) |
| 2 | *(was: VL53L1X time-of-flight sensor. Replaced on 2026-12-11 by a second PIR, row 5)* | 0 | — | — | — |
| 3 | **MQ-135 air-quality sensor** (analog) | 1 | Air-quality index for monitoring and the dashboard; it is the analog (ADC) sensor that handout Figure 1 requires. Not used by the fan rule | [MQ-135 — 75, OOS](https://makerselectronics.com/product/mq-135-air-quality-gas-sensor-module/) | [MQ-135 — 85](https://electra.store/product/mq-135-air-quality-sensor-module/) |
| 4 | **BME280** (I2C, T/RH/P) | 1 | Room temperature (fan rule), humidity, MQ-135 compensation | [HW-611 BME280 — 285, in stock (11 Dec)](https://makerselectronics.com/product/hw-611-bme280-i2c-pressure-humidity-temperature-sensor-module/) | [SHILLEHTEK BME280 — 275, OOS (11 Dec)](https://electra.store/products/shillehtek-bme280-barometric-pressure-temperature-sensor) |
| 5 | **PIR HC-SR501** | 2 (+1 spare recommended) | People counting at the door: A outside, B inside, one after the other (§6.3); wake from deep sleep | [SR501 PIR — 50 (11 Dec; was 45)](https://makerselectronics.com/product/pir-sensor-sr501) | [HC-SR501 — 60, in stock](https://electra.store/products/pir-motion-sensor-module-hc-sr501) |
| 6 | **WS2812 16-LED ring** | 1 | Door status sign | [WS2812 Round 16 LED — 85](https://makerselectronics.com/product/ws2812-5050-rgb-led-driver-module-round-board-16-led/) | Not found (use Makers, or Makers' [4×4 square board — 70](https://makerselectronics.com/product/ws2812-5050-rgb-led-driver-module-square-board-16-led/)) |
| 7 | **Active buzzer 3–24 V** | 1 | Audible "lab full" warning | [SFM-27 95 dB — 22](https://makerselectronics.com/product/sfm-27-piezo-buzzer-alarm-3-24vdc-95db-30x15mm/) | [95 dB buzzer 3–24 V](https://electra.store/products/95db-buzzer-alarm-3-24v) · [5 V magnetic buzzer — 8](https://electra.store/products/magnetic-buzzer-5v-12mm-2-pin) |
| 8 | **1-channel relay module** | 1 | Switches the fan | [RM1V 5/12/24 V — 50, in stock](https://makerselectronics.com/product/rm1v-relay-module-1-ch-5v-12v-24v/) · [1-ch 5 V active low — 30](https://makerselectronics.com/product/relay-module-1-channel-5v-active-low/) | [1-ch 5 V 10 A low-level — 40, in stock (11 Dec; was 30)](https://electra.store/products/relay-module-5v-10a-1channel-low-level-trigger) |
| 9 | **5 V DC fan 50×50 mm** | 1 | Ventilation actuator | [DC Fan 5V 0.2A 50×50](https://makerselectronics.com/product/dc-fan-5v-5x5cm) | [Fan 5V 5×5 cm — 75](https://electra.store/products/fan-5v-5x5cm-2) · [fan category](https://electra.store/categories/fan) |
| 10 | **INA219 current sensor** (I2C) | 1 | R10 energy measurement | [INA219 — 110, in stock](https://makerselectronics.com/product/ina219-dc-current-measurement-sensor/) | [INA219 — 110, OOS (category)](https://electra.store/categories/current-sensors) |
| 11 | **Breadboard 830** | 2 | Prototyping | [830 split rails — 35](https://makerselectronics.com/product/breadboard-830-point-splitted-power/) | [Breadboard GL-12 830](https://electra.store/products/breadboard-gl-12) |
| 12 | **Jumper wires** (M-M, M-F, F-F) | ~40 each | Wiring modules | [Jumper 20 cm M-M — 0.75 each](https://makerselectronics.com/product/jumper-wire-20-cm-male-to-male-pin/) · [wires category](https://makerselectronics.com/product-category/wires-cables-heat-shrink/wires/) · [65-pc kit — 40](https://makerselectronics.com/product/jumper-wires-for-breadboard-arduino-65-pcs/) | [20 cm F-F 10-pack](https://electra.store/products/jumper-wire-20cm-female-female) · [10 cm M-F](https://electra.store/products/jumper-wire-10cm-male-female) · [140-pc kit — 55](https://electra.store/products/140-pcs-breadboard-jumper-wire-kit) |

### 4.2 Battery / energy-experiment parts (for R10)

| Part | Qty | Makers Electronics | Electra Store |
|---|---|---|---|
| 18650 Li-ion cell (3000 mAh class) | 1 | [Batteries & chargers category](https://makerselectronics.com/product-category/batteries-chargers-connectors-holders/) | [Batteries & accessories category](https://electra.store/products?category=batteries-accessories) |
| TP4056 charger **with 5 V boost** (feeds the ESP32's 5 V pin from one cell) | 1 | [TP4056 Type-C with protection — OOS](https://makerselectronics.com/product/tp4056-type-c-lithium-battery-chargi/) (no boost) | [TP4056 Type-C + boost converter — 110, in stock](https://www.electra.store/products/tp4056-18650-li-ion-usb-type-c-battery-charger-module-with-boost-converter) |
| TP4056 Type-C with protection (if you don't need 5 V) | 1 | (see above) | [TP4056 Type-C 1 A protection — 20, in stock](https://electra.store/products/tp4056-lithium-battery-charging-board-module-type-c-1a-with-battery-protection) |
| 18650 holder | 1 | (battery category above) | [18650 holder 2-slot — 11](https://electra.store/product/2-way-18650-battery-holder) |

### 4.3 Small parts (any store; usually a few EGP each)

- 1 × NPN transistor (2N2222 / BC547) + 1 kΩ resistor, to drive the buzzer
- 330 Ω resistor in series with the WS2812 data line
- 1000 µF / 10 V electrolytic capacitor across the WS2812 5 V supply
- **Voltage divider for MQ-135 analog output:** 10 kΩ + 20 kΩ (scales 0–5 V down to about 0–3.3 V for the ESP32 ADC)
- 5 V / 2 A USB power adapter + USB cable
- Two short tubes (about 5 cm of PVC pipe or rolled black card) or card blinders, to narrow each PIR's view to its own half of the doorway, plus tape or a small bracket to mount them on the door frame

### 4.4 Optional

- **Raspberry Pi** as the edge server. [Raspberry Pi 4 8 GB is 10,500 EGP at Makers](https://makerselectronics.com/product/raspberry-pi-4-computer-model-b/), which is expensive. **A team member's laptop running Docker works just as well** for R6, and the handout says expensive parts aren't needed.
- Second ESP32 or an Arduino as a dedicated **power meter** (reads the INA219 while the node sleeps; see §10).

### 4.5 Total cost

Prices in EGP as listed on 2 Dec 2026, updated with the 11 Dec re-check (§4.1). "Pick" is the recommended store for each item: the cheaper one that was in stock, unless a cheaper part has a technical drawback (noted). Items marked *est.* had no price shown on the page, so the figure is an estimate.

| # | Item | Qty | Makers | Electra | Pick | Line total |
|---|---|---|---|---|---|---|
| 1 | ESP32 30-pin dev board | 1 | 325 | 320 | Electra | 320 |
| 3 | MQ-135 air-quality sensor | 1 | 75 (OOS) | 85 | Electra | 85 |
| 4 | BME280 | 1 | 285 | 275 (OOS) | Makers | 285 |
| 5 | PIR HC-SR501 (door zones A and B) | 2 | 50 | 60 | Makers | 100 |
| 6 | WS2812 16-LED ring | 1 | 85 | — | Makers | 85 |
| 7 | Buzzer (SFM-27, 95 dB) | 1 | 22 | 8 (small 5 V buzzer, quieter) | Makers | 22 |
| 8 | Relay module (RM1V, works reliably with 3.3 V logic) | 1 | 50 | 40 (low-level trigger, see §5 note) | Makers | 50 |
| 9 | 5 V fan 50×50 mm | 1 | *est.* ~75 | 75 (OOS) | Either | 75 |
| 10 | INA219 current sensor | 1 | 110 | 110 (OOS) | Makers | 110 |
| 11 | Breadboard 830 | 2 | 35 | *est.* | Makers | 70 |
| 12 | Jumper wires (65-pc kit + ~40 M-F/F-F at 0.75) | 1 set | 40 + 30 | 55 (kit) | Makers | 70 |
| 13 | Small parts (transistor, resistors, 1000 µF cap) | — | *est.* | *est.* | Either | ~40 |
| | **Subtotal: door node** | | | | | **1,312** |
| 14 | 18650 Li-ion cell | 1 | *est.* | *est.* | Either | ~120 |
| 15 | TP4056 Type-C + 5 V boost module | 1 | OOS | 110 | Electra | 110 |
| 16 | 18650 holder | 1 | — | 11 | Electra | 11 |
| | **Subtotal: battery / energy test** | | | | | **~241** |
| | **TOTAL (recommended build)** | | | | | **≈ 1,553 EGP** |

**Per person:** ≈ 311 EGP for a team of 5, ≈ 388 EGP for a team of 4. (Recalculated on 2026-12-11: the VL53L1X, 375, was replaced by a second PIR; then the 11 Dec price check raised the ESP32 pick to 320, the BME280 to 285 (Electra out of stock) and the PIR to 50.)

**Not included:** delivery fees (both stores deliver across Egypt; Electra showed free shipping over 3,000 EGP), a 5 V/2 A USB adapter and cable (most teams already have one), and the optional spare ESP32 (+280) or Raspberry Pi (not recommended, see §4.4).

**Cheaper options:**

| Change | Saving | Trade-off |
|---|---|---|
| Electra relay instead of RM1V | −10 | May need an NPN transistor to switch reliably from 3.3 V |
| Small 5 V buzzer instead of SFM-27 | −14 | Quieter |
| One breadboard instead of two | −35 | Tighter layout |
| Skip the battery parts; power from USB and *calculate* battery life from the measured current | −241 | Weaker energy section, though R10 only requires measured current + an estimate |
| **Budget build (all of the above except the last)** | **≈ 1,494 EGP** | ≈ 299 EGP each for 5 people |

**Do not drop the BME280.** Since the ToF was replaced by PIRs, the BME280 is the only sensor on a digital bus (I2C), which R1 and handout Figure 1 require.

### 4.6 Important notes about the parts

- **No true CO₂ sensor at either store.** I couldn't find an NDIR CO₂ module (MH-Z19, SCD40/41) at Makers or Electra. The MQ-135 is a cheap metal-oxide sensor that reacts to CO₂ and other gases. Treat its output as an **approximate air-quality index**, and say so honestly in the report. If you want real CO₂ ppm, an MH-Z19C (UART) or SCD40 (I2C) has to be ordered from abroad, which takes weeks. Not worth it for this deadline.
- **Counting sensor decided (11 Dec 2026): two PIRs, one after the other.** A bare VL53L1X was out of stock at both stores (the Makers "VL53L0/1XV2" board appears to be a VL53L0X), so the team chose two HC-SR501 PIRs: A watches the outside half of the doorway, B the inside half. Walking in triggers A, then B. `DoorCounter::update(bool rawA, bool rawB, …)` only takes two "zone occupied" flags, so the counting core is unchanged.
- **What a PIR can and can't do.** A PIR senses *moving* warm bodies, not distance. After the last motion its OUT pin stays HIGH for the hold time (about 3 s at the pot's minimum on the HC-SR501), then it ignores motion for about 2.5 s. So: (1) two people walking close together merge into one crossing, and the counter manages about **one person every ~6 s**; (2) someone standing still in the doorway may go unseen; (3) the door PIRs can't see people sitting in the room, so the old "no motion → count = 0" rule (R8c) was dropped. These are limitations to report honestly (§11, §15).
- **HC-SR501 settings.** Jumper on **H** (repeat trigger: OUT stays HIGH while there is motion), time pot fully anticlockwise (shortest hold), sensitivity low (with the tube, it only needs to see across the door). Each module needs ~60 s to settle after power-up. Its OUT pin is 3.3 V, so it connects straight to the ESP32.
- **MQ-135 output is 0–5 V, but the ESP32 ADC is 3.3 V max.** Always use the voltage divider.
- **The MQ-135 heater draws ~150 mA continuously** and needs a long preheat (the Makers listing says ≥ 24 h burn-in for best accuracy). It dominates the energy budget. That's fine: it gives you a real trade-off to discuss in the energy section (§10).

---

## 5. Wiring and pin map

| ESP32 pin | Connects to | Notes |
|---|---|---|
| 3V3 | BME280 VIN | 3.3 V logic sensor |
| VIN / 5V | 5 V rail (USB adapter or boost module) | Feeds the board, and both PIRs' VCC (HC-SR501 needs 4.5–20 V) |
| GND | Common ground for **everything** | Most "random" bugs are missing grounds |
| GPIO 21 (SDA) | BME280 SDA | I2C bus (BME280 0x76/0x77) |
| GPIO 22 (SCL) | BME280 SCL | 100–400 kHz |
| GPIO 27 | PIR **A** OUT (outside half of the doorway) | **RTC-capable pin**, so it can wake the ESP32 from deep sleep |
| GPIO 13 | PIR **B** OUT (inside half of the doorway) | RTC-capable too. Either PIR wakes the chip (ext1, "any high"). Not a strapping pin |
| GPIO 34 | MQ-135 AO **through 10k/20k divider** | ADC1 input-only pin. **Don't use ADC2 pins; they don't work while Wi-Fi is on.** |
| GPIO 18 | WS2812 DIN via 330 Ω | Ring powered from 5 V; 1000 µF capacitor across 5 V/GND |
| GPIO 25 | NPN base via 1 kΩ → buzzer low side | Buzzer + to 5 V |
| GPIO 26 | Relay IN | See relay note below |
| Relay COM/NO | 5 V → fan + | Fan − to GND |

**5 V rail loads:** WS2812 ring (cap brightness at about 30% in firmware so the ring stays under ~300 mA), MQ-135 heater (~150 mA), relay coil (~70 mA), fan (~200 mA). A 2 A adapter is enough.

**Relay trigger gotcha:** many cheap 5 V "low-level trigger" relay modules don't fully switch OFF with a 3.3 V HIGH from the ESP32. Pick the RM1V or a module with a high/low trigger jumper, or drive the IN pin through an NPN transistor.

**Mounting the two PIRs:** on the side of the door frame at about 1 m height, looking straight across the doorway, about 30–40 cm apart: A on the corridor side, B on the lab side. Put each one inside a short tube (or between card blinders), so it only sees a narrow strip of its own half and not the corridor, the room or the other strip. Check it with the `pir` bring-up env: walking in must print A, then B, and B must drop *after* A once you are inside. If A is still HIGH when you are standing in B's half, narrow A's view more (the unit test `test_pir_outside_sensor_sees_too_much_counts_nothing` shows what happens otherwise). Don't aim either PIR at a window, heater or air vent.

---

## 6. Firmware design

### 6.1 Toolchain

- **Arduino framework on ESP32** using **PlatformIO** (VS Code) or Arduino IDE 2.x
- Version control: one Git repo for firmware, back-end configs and report figures

### 6.2 Task structure (FreeRTOS)

| Task | Priority | Period | Job |
|---|---|---|---|
| `countTask` | High | 50 Hz (`DOOR_SAMPLE_PERIOD_MS` = 20 ms) | Read both PIR pins (A = outside half, B = inside half), run the crossing state machine, push `in`/`out` events to a queue |
| `envTask` | Low | every 10 s | Read BME280 + MQ-135, convert to physical units, publish telemetry |
| `netTask` | Medium | event-driven | Wi-Fi + MQTT/TLS connect and reconnect (with back-off), publish the event queue, handle incoming commands |
| `uiTask` | Medium | on change | Drive the LED ring colour, buzzer pattern and relay according to the shared state |
| `powerTask` | Low | every 30 s | Decide when to enter deep sleep (count = 0 and both door PIRs quiet for N minutes); wake on either PIR |

Shared state (`count`, `capacity`, `fanState`, `mode`) is protected with a mutex. Events go through a FreeRTOS queue so a slow network never blocks counting.

### 6.3 People-counting state machine

Two PIRs watch the doorway one after the other: PIR A the outside half (zone A), PIR B the inside half (zone B). A zone is "occupied" while its PIR's OUT pin is HIGH. Because OUT stays HIGH for the hold time after the person has passed, a normal crossing goes A → A+B → B (A drops first) → nothing, which is the same order the state machine already expects.

```mermaid
stateDiagram-v2
  [*] --> IDLE
  IDLE --> A_FIRST: A occupied, B free
  IDLE --> B_FIRST: B occupied, A free
  A_FIRST --> AB_IN: B also occupied
  AB_IN --> B_ONLY_IN: A free, B occupied
  B_ONLY_IN --> IDLE: both free / count++ (ENTER)
  B_FIRST --> AB_OUT: A also occupied
  AB_OUT --> A_ONLY_OUT: B free, A occupied
  A_ONLY_OUT --> IDLE: both free / count-- (EXIT)
  A_FIRST --> IDLE: both free (turned back)
  B_FIRST --> IDLE: both free (turned back)
  AB_IN --> IDLE: timeout 8 s (via WAIT_CLEAR)
  AB_OUT --> IDLE: timeout 8 s (via WAIT_CLEAR)
```

Rules:
- Never let `count` go below 0.
- Drift is fixed by the staff dashboard's Reset button and the nightly reset at 23:00 (§8.3). *(The old "no PIR motion for 10 min → count = 0" rule was dropped on 2026-12-11: the door PIRs can't see the room.)*
- Debounce: a zone must be occupied for ≥ 2 consecutive samples (`DOOR_DEBOUNCE_SAMPLES`); it reads free again on the first free sample.
- Stepping back mid-crossing is allowed: B_ONLY_IN → AB_IN → A_FIRST (and the mirror for exits), so hesitation doesn't count.
- Both zones occupied straight from IDLE: direction unknown, so stay in IDLE until one zone clears. AB_IN/AB_OUT → both free at once: back to IDLE without counting.
- Implemented in `lib/core/DoorCounter` and unit-tested (`pio test -e native`).
- The 8 s timeout (`DOOR_CROSSING_TIMEOUT_MS`, measured from entering the current state) applies to **every** non-IDLE state. After a timeout, both zones must read free before the machine re-arms, so someone standing in the doorway can't generate events. It must be longer than the PIR hold time (`PIR_HOLD_MS`, measured in bring-up) plus walking time, or real crossings would be thrown away; `config.h` checks this at compile time.

### 6.4 Local rules (edge)

| Condition | Action |
|---|---|
| `count < 0.8 × capacity` | Ring green |
| `0.8 × capacity ≤ count < capacity` | Ring amber |
| `count ≥ capacity` | Ring red; buzzer beeps 3× on every further ENTER |
| Broker unreachable > 60 s | Node runs the §8.3 ventilation rule itself (fallback), with the last `cmd/fan_rule` settings it received (retained), or the `config.h` defaults |

### 6.5 Error handling (needed for report section 4)

- I2C sensor (BME280) not responding → retry 3×, then publish `{"error":"bme_timeout"}` to the status topic and blink the ring purple
- A door PIR HIGH for more than 60 s without a break (stuck, or aimed at a heat source) → publish `{"error":"pir_stuck"}`; the crossing timeout already stops it from counting
- Wi-Fi/MQTT lost → keep counting offline, buffer up to 50 events in RAM, flush on reconnect (sequence numbers let the back end detect gaps)
- Watchdog timer enabled on all tasks
- Out-of-range readings (BME280, MQ-135) are discarded. Each PIR input has a pull-down, so a loose wire reads "nobody" and can only *miss* people, never add phantom ones

### 6.6 Sensor calibration (R1)

| Sensor | Procedure |
|---|---|
| 2× PIR | No unit conversion (digital). With the `pir` bring-up env: measure the hold time after a quick wave and write it to `PIR_HOLD_MS`; adjust tubes and sensitivity until walking in prints A then B every time; set `PIR_SWAP_AB` if the order is reversed; walk-test with team members at different speeds |
| MQ-135 | Preheat ≥ 24 h (at least several hours before measurements); measure Rs in fresh outdoor air, set **R₀** so the reading equals ~420 ppm background; convert with `ppm ≈ a·(Rs/R₀)^b`, using the curve-fit constants from the open-source MQ135 Arduino library (a ≈ 116.6, b ≈ −2.77). Apply BME280 temperature/humidity correction. **State clearly that this is an approximate CO₂-equivalent index.** |
| BME280 | Compare against a reference thermometer/hygrometer; record the offset |
| ADC | Use `analogReadMilliVolts()` (factory eFuse calibration) and multiply by the divider ratio (1.5) |

---

## 7. Communication: wireless choice and MQTT design

### 7.1 Wireless trade-off table (R4)

| | **Wi-Fi (802.11n, 2.4 GHz)** ✅ chosen | BLE 5 | LoRa (SX127x) | Zigbee/Thread |
|---|---|---|---|---|
| Indoor range | 30–50 m | 10–30 m | 1–5 km+ | 10–30 m per hop (mesh) |
| Data rate | Tens of Mbps | 1–2 Mbps | 0.3–50 kbps | 250 kbps |
| Power (TX) | High (~150–250 mA peaks) | Very low | Low (sleeps well) | Low |
| Infrastructure | Lab AP already exists | Needs a gateway (phone/Pi) | Needs a gateway + extra radio module | Needs a coordinator |
| Native IP / TLS to broker | Yes | No (gateway translates) | No | Thread: IPv6, Zigbee: no |
| Latency | ms | ms | Seconds; duty-cycle limits | ms |
| Extra hardware cost | 0 (built into the ESP32) | 0 on the node, gateway needed | ~2 radio modules | Different MCU or module |

**Justification:** the node sits at a lab door, a few metres from existing Wi-Fi. The status sign must update within ~1–2 s. Event traffic is small but bursty. Wi-Fi gives direct IP connectivity and end-to-end TLS with no gateway and no extra cost. The cost is higher power, which is mitigated by PIR-triggered deep sleep and analysed honestly in §10. LoRa would only make sense for many labs across a campus with no Wi-Fi. Mention that as future work.

### 7.2 MQTT topic design (R5)

Base: `cse464/<building>/<labId>/...` (example: `cse464/eng2/lab301/...`)

| Topic | Direction | QoS | Retain | Payload example |
|---|---|---|---|---|
| `…/door/event` | node → broker | 1 | no | `{"seq":1042,"dir":"in","count":17,"ts":1764680123456}` |
| `…/occupancy` | node → broker | 1 | **yes** | `{"count":17,"capacity":25,"status":"available","ts":1764680123456}`; presence-only sensor: `{"status":"occupied","ts":…}` |
| `…/env` | node → broker | 0 | **yes** | `{"t":26.4,"rh":48.2,"p":1009.1,"aq_ppm":810,"aq_raw":1630,"ts":…}` |
| `…/node/status` | node → broker | 1 | **yes** (LWT) | `{"state":"online","fw":"1.2.0","rssi":-61,"uptime":3600}`; the last will publishes `{"state":"offline"}`; before deep sleep the node publishes `{"state":"sleep"}` (a clean disconnect does not fire the last will) |
| `…/actuator/state` | node → broker | 1 | yes | `{"fan":true,"sign":"red","buzzer":false}` |
| `…/cmd/capacity` | dashboard → node | 1 | yes | `{"capacity":30}` |
| `…/cmd/reset` | dashboard → node | 1 | no | `{"count":0}` |
| `…/cmd/fan_rule` | dashboard / Node-RED editor → node **and** Node-RED (added 2026-12-11) | 1 | **yes** | `{"on_c":28,"busy_pct":80}`: fan on above `on_c` °C (off 1 °C below) when more than `busy_pct` % full; `busy_pct` 0 = temperature only. Ranges 15–40 °C, 0–100 %. Retained, so Node-RED and a rebooted node get the lab's setting back |
| `…/cmd/fan` | back end → node | 1 | no | `{"fan":"on","source":"rule:hot_busy"}`, `{"fan":"off","source":"rule:hot_busy"}` or `{"fan":"auto"}` (auto = node applies the §8.3 temperature + occupancy rule itself) |

**Message contract (sensor-agnostic, 2026-12-11).** The counting sensor is still undecided (§4.6), so the back end and the student app depend only on these rules, never on the sensor:
- `occupancy.status` is always present: `available` / `almost_full` / `full` with a counting sensor, or `occupied` / `vacant` with a presence-only sensor (e.g. a PIR).
- `count` and `capacity` are **optional**. Consumers show them only when present. On the back end, "busy" is decided in exactly one place, the `isBusy()` function in the Node-RED ventilation rule; in the student app, `describeOccupancy()` in `app.js` decides what is shown.
- Node-RED checks every message against this contract (required fields, ranges, `ts` in ms) and logs and drops anything else (§8.3).

Design choices to explain in the report:
- **Retained** occupancy, env and status, so a dashboard or student page that just opened shows the current state instantly. (`env` became retained on 2026-12-11 for the student app; it is still QoS 0.)
- **Last will and testament (LWT)**, so the dashboard knows when the node goes offline.
- **QoS 1** for events and commands (at-least-once delivery). Duplicates are filtered with `seq`. **QoS 0** for periodic telemetry, where losing one sample doesn't matter.
- **Sequence numbers** make packet loss measurable (§11).
- **Timestamps** (`ts`) are Unix epoch **milliseconds** from NTP-synced time (also needed for TLS certificate checks). Whole seconds would be too coarse to measure the < 500 ms latency target in §11.
- **Fan arbitration:** Node-RED owns the fan mode (Auto / On / Off). In Auto the ventilation rule sends on/off; in manual mode the dashboard sends on/off and the rule stays quiet. The node obeys the last `cmd/fan` and falls back to its local rule if the broker is unreachable for > 60 s.

---

## 8. Back end and dashboard

### 8.1 Stack (all free, runs in Docker on a laptop or Pi)

| Component | Role |
|---|---|
| **Mosquitto** | MQTT broker with TLS on 8883, password file, ACLs |
| **Node-RED** | Subscribes to `cse464/#`, validates JSON, writes to InfluxDB, runs rules, sends commands and alerts, hosts a phone-friendly dashboard (Dashboard 2.0) |
| **InfluxDB 2.x** | Time-series storage for events, occupancy and environment |
| **Grafana** | History dashboards (busy hours, air quality vs. occupancy) |
| **nginx** | Serves the static student web app (§8.5); the page then talks to Mosquitto itself |

**Cloud alternative** (if nobody can run Docker reliably): HiveMQ Cloud free tier as the TLS broker + Node-RED, or ThingsBoard Cloud for broker + DB + dashboard + rules in one place.

### 8.2 `docker-compose.yml`

The real file is **[backend/docker-compose.yml](backend/docker-compose.yml)** (setup steps in the README, §4). Main points:
- Image tags are pinned (Mosquitto 2.0.23, InfluxDB 2.10.3, Node-RED 4.1.18, Grafana 13.3.3, nginx 1.30.9), so the stack from rehearsal is the one on demo day.
- Every password comes from `backend/.env`, which `backend/setup.sh` fills with random values (no defaults anywhere). Mosquitto builds its password file from it at every start.
- Published ports: 8883 (MQTT/TLS, door node), 9001 (MQTT over WebSockets, student app), 8090 (student page; `STUDENT_APP_PORT` in `.env`, because 8080 is often taken, e.g. by Steam), 1880 (Node-RED editor + staff dashboard), 3000 (Grafana); InfluxDB 8086 on 127.0.0.1 only. Plain MQTT 1883 is reachable only inside the Docker network (Node-RED).
- Runtime data lives in named Docker volumes, so retained messages and history survive restarts.

### 8.3 Back-end rules (Node-RED)

| Rule | Logic |
|---|---|
| **Ventilation (R8 through the back end)** | If `t > on_c` **and** `count > busy_pct % × capacity` → publish `cmd/fan {"fan":"on"}`. Turn off when `t < on_c − 1 °C` **or** the count drops to that percentage or less. Defaults: `on_c` = 28 °C, `busy_pct` = 80 %. **Staff can change both per lab** on the staff dashboard (two boxes under Controls), and an admin from the Node-RED editor ("set fan rule (admin)" inject node); `busy_pct` 0 makes it a temperature-only rule. The setting travels as the retained `cmd/fan_rule` message (§7.2), so it survives restarts and reaches the node for its fallback (added 2026-12-11, team request). The 1 °C gap is hysteresis, so the fan doesn't flap around one temperature. Re-evaluated on every env reading and every count change. Air quality (`aq_ppm`) is stored and shown but does not drive the fan (team decision, 2026-12-08). Defaults are in `config.h` (`FAN_HOT_C`, `FAN_HOT_OFF_C`, `FAN_BUSY_PERCENT`) and `docker-compose.yml`. |
| **Full alert** | On the transition to `status = full` → Telegram message to the TA group (optional) |
| **Offline alert** | `node/status` = offline for > 2 min → alert |
| **Nightly reset** (added 2026-12-11) | Every day at 23:00, every lab that still reports `count > 0` gets `cmd/reset {"count":0}` (not retained). Replaces the dropped R8(c) PIR auto-reset and lets the node deep-sleep overnight |
| **Data validation** | Drop messages with missing fields or out-of-range values; log them |

### 8.4 Dashboard panels

1. Big live number: **17 / 25**, coloured by status
2. Status badge (Available / Almost full / Full) + node online indicator
3. Air quality, temperature and humidity gauges
4. Fan state + manual override button (sends `cmd/fan`)
5. Capacity input + reset button (send `cmd/capacity`, `cmd/reset`)
6. Occupancy over today (line chart)
7. **Busy hours** from stored history: share of time in use for each hour of the day over the last 7 days (Grafana bar chart; simpler than the day × hour heatmap first planned, and it uses the `occupied` field, so it works with any counting sensor)
8. Temperature and occupancy with the fan state overlaid (shows that the fan rule works); air quality vs. occupancy as a second panel

Items 1–5 are the Node-RED staff dashboard (`/dashboard`, staff login); items 6–8 are the Grafana dashboard "Lab occupancy: history". The staff dashboard shows the lab named in `DASHBOARD_LAB` (default `eng2/lab301`).

### 8.5 Student web app (added 2026-12-11)

Answers the student question from §1 ("Is lab X free right now?") with no login, on any phone on the lab network.

| | |
|---|---|
| **What it shows** | One card per lab: Free / Almost full / Full (or Empty / In use with a presence-only sensor), **how many students are inside** (when the sensor can count), temperature, humidity and an air-quality word (Good < 1000, Fair 1000–2000, Poor > 2000 on the approximate MQ-135 index; bands from the German Environment Agency's indoor-CO₂ guidance). It also warns when the door node is offline or asleep, or the data is stale. |
| **How it works** | Plain HTML/CSS/JS (`backend/student-app/`, no framework, no build step) served by nginx on port 8090. The page connects **straight to Mosquitto over WebSockets** (port 9001) with the mqtt.js library and subscribes to `cse464/+/+/occupancy`, `…/env` and `…/node/status`. Retained messages fill the page at once; a new lab appears automatically. |
| **Security** | It logs in as the `student` MQTT user, whose password is in the page's JavaScript **on purpose**: the Mosquitto ACL lets `student` only *read* those three topic patterns (no door events, no commands). Everything is rendered with `textContent`, so a message can't inject HTML. See §9. |
| **Sensor change** | Only `describeOccupancy()` in `app.js` knows what the sensor can measure. |


---

## 9. Security

| Threat | Measure |
|---|---|
| Eavesdropping on the lab network | **MQTT over TLS 1.2 on port 8883**; the ESP32 uses `WiFiClientSecure` with the CA certificate embedded and verifies the broker's certificate |
| Fake device publishing false counts | Per-device username/password; Mosquitto **ACL**: the node can only write to its own `…/lab301/#` topics and read `…/cmd/#` |
| Unauthorized commands | Only the Node-RED user can publish to `…/cmd/#`; the staff dashboard is behind a login. That login also covers the dashboard's socket.io channel (`settings.js` `ioMiddleware`), which Node-RED's HTTP login alone would not cover |
| Student web app | Read-only `student` MQTT user (ACL: read `occupancy`, `env`, `node/status` only). Its password is public by design: it ships in the page's JavaScript |
| Plain WebSockets (port 9001) | The student data is public and read-only, so we use plain `ws://`: phones would reject our self-signed CA on `wss://`. The node hop (8883) is TLS, which meets R9. `wss://` with a publicly trusted certificate is future work. At most 200 WebSocket connections |
| Default credentials | All defaults changed (Mosquitto, Node-RED admin, Grafana admin, InfluxDB); none hard-coded in the public repo (use a `secrets.h` that is git-ignored) |
| Replay / duplicates | `seq` + `ts` checked by the back end |
| Privacy | No camera, no identities. A PIR only senses moving heat (one bit: motion or not), so data is anonymous by design. Explain this in the report. |

**Mosquitto config snippet:**

```conf
listener 8883
cafile   /mosquitto/certs/ca.crt
certfile /mosquitto/certs/server.crt
keyfile  /mosquitto/certs/server.key
require_certificate false
allow_anonymous false
password_file /mosquitto/config/passwd
acl_file      /mosquitto/config/acl
```

**Proof for the demo:** a Wireshark capture of port 8883 shows only TLS application data, while a plain 1883 test (in a separate run) shows readable JSON. That's a "real measure" for the 10% security-and-energy grade.

---

## 10. Energy measurement plan

### 10.1 Setup

```
5 V supply ──► INA219 (V+ → V−) ──► ESP32 node 5 V pin
                    │ I2C
              meter board (second ESP32/Arduino) → serial log → CSV
```

Use a **separate board** to read the INA219. The node can't measure itself while in deep sleep. Log at ≥ 10 Hz to a CSV, then plot.

### 10.2 What to measure

| Mode | What is on | Measure |
|---|---|---|
| **Active (counting + transmit)** | CPU, both PIRs, Wi-Fi TX bursts, LEDs | Average and peak current |
| **Idle awake** | Wi-Fi connected in modem-sleep, both PIRs, no LED animation | Average current |
| **Deep sleep** | RTC + the two PIRs as wake-up sources only | Average current |
| Each of the above **with and without the MQ-135 heater** | | Shows what the gas sensor costs |

### 10.3 Duty-cycle model

Example usage profile for a teaching lab (replace with your own assumptions and **your measured currents**):

- Lab occupied 10 h/day → node awake (active + idle mix)
- Lab empty 14 h/day → deep sleep, woken by either door PIR

```
I_avg = (t_active·I_active + t_idle·I_idle + t_sleep·I_sleep) / 24 h
Battery life (h) = C_battery (mAh) × η / I_avg      (η ≈ 0.8 for converter losses and aging)
```

**Worked example with placeholder numbers (not measurements):**
I_active = 120 mA for 1 h, I_idle = 60 mA for 9 h, I_sleep = 10 mA for 14 h
→ I_avg = (120 + 540 + 140) / 24 ≈ 33 mA → 3000 mAh × 0.8 / 33 ≈ **72 h ≈ 3 days**.
With the MQ-135 heater on all the time (+~150 mA while awake), I_avg roughly triples → about 1 day.

### 10.4 Honest discussion points (examiners like these)

- Dev boards have a USB-serial chip, a power LED and a linear regulator, which waste several mA even in deep sleep. Report the measured value, then estimate the bare-module value (ESP32 deep sleep is ~10 µA per Espressif's datasheet) as "what a custom PCB would achieve".
- The MQ-135 heater dominates. Conclusion: either mains-power the node (realistic for a door), or switch to a low-power digital CO₂/VOC sensor in future work.
- Wi-Fi reconnect after deep sleep costs ~1–3 s at high current. Compare that with staying connected in modem-sleep.

---

## 11. Evaluation plan

| Metric | Method | Target |
|---|---|---|
| **Counting accuracy** | 50+ crossings by single walkers spaced at least 6 s apart (PIR hold + blocking time), in and out, at different speeds, plus someone hesitating in the doorway. Compare with a manual tally. Then a separate set with two people 1–2 s apart and side by side. Report correct / missed / false counts for each set. | ≥ 95% for spaced single walkers; report the close-together and side-by-side failures honestly (expected: counted as one) |
| **End-to-end latency** | Node stamps `ts` (NTP); Node-RED computes `arrival − ts` for 100 events. Also measure the command round-trip: dashboard → node → `actuator/state` | Median < 500 ms; report median and 95th percentile |
| **Packet loss** | Count gaps in `seq` over a 2-hour run, with QoS 0 vs. QoS 1 | QoS 1: 0 lost |
| **Ventilation loop** | Set capacity low (e.g. 3) and walk 3 people in, then warm the BME280 (hand or hair dryer from a distance) past 28 °C; log t, count, fan ON/OFF times. Then walk people out and let it cool | Fan on within one env reading of both conditions holding; off when either clears |
| **Energy** | §10 table + battery-life estimate | Measured, not guessed |
| **Uptime / reconnect** | Turn the Wi-Fi off for 2 min, then on; check buffered events are delivered | No lost counts |

Plot every result (accuracy bar chart, latency CDF, current-vs-time trace). Report figures carry 15% of the grade.

---

## 12. Team roles

Every member must be able to explain the whole system in Q&A (10% of the grade), but each person **owns** one area.

| Member | Owns | Also responsible for |
|---|---|---|
| **1 — Hardware lead** | Wiring, mounting, calibration (PIR tubes and hold time, MQ-135, BME280), wiring diagram (Fritzing/KiCad) | Report §3 Hardware |
| **2 — Firmware lead** | FreeRTOS tasks, counting state machine, local rules, error handling | Report §4 Firmware |
| **3 — Network & security** | Wi-Fi, MQTT/TLS, certificates, ACLs, topic design, Wireshark proof | Report §5 Communication, §7 Security |
| **4 — Back end & dashboard** | Docker stack, Node-RED rules, InfluxDB, Grafana / Dashboard 2.0 | Report §6 Back end |
| **5 — Energy, evaluation, integration** | INA219 power meter, measurements, accuracy and latency tests, plots | Report §8 Energy, §9 Evaluation; report editor |

For a 4-person team: merge roles 3 and 4.

---

## 13. Roadmap

The demo is in **Week 13** lab sessions, and **late submissions are not allowed**. Count backwards from your actual Week 13 date. The plan below assumes about **5 weeks from today (2 Dec 2026)**. If you have less time, merge Weeks 3–4, but **do Week 1 today regardless.**

| Week | Goal | Tasks | Done when |
|---|---|---|---|
| **1 — Approve & order** | Approval + parts in hand | Pitch the idea to the instructor (1 page: problem, R1–R10 table, BOM). Order everything from Makers/Electra (2 PIRs + 1 spare). Create the Git repo. Install PlatformIO, Docker. Each member does a "hello world" in their area (blink, local Mosquitto, etc.) | Approval received; parts ordered; repo created |
| **2 — Bring-up** | Every part works on its own | Read each sensor and print values in physical units; drive ring/buzzer/relay; two-PIR door test (A then B order, hold time); Mosquitto + Node-RED + InfluxDB running in Docker; ESP32 publishes to MQTT (plain 1883 for now) | Each sensor/actuator shows the correct output; data appears in InfluxDB |
| **3 — Integration & closed loop** | End-to-end system | FreeRTOS task structure; counting state machine; local FULL rule; back-end ventilation rule + downlink commands; dashboard v1 (live count, status, gauges, buttons); student web app (§8.5); door mount prototype | Walk through the door → dashboard updates; bad air → fan turns on from a back-end command |
| **4 — Security, energy, robustness** | R9 + R10 + reliability | Generate CA/certs; switch to TLS 8883 + ACLs + passwords; Wireshark proof; INA219 power meter; deep sleep + PIR wake; offline buffering + reconnect; calibration runs (PIR tubes and hold time, MQ-135 R₀) | All of R1–R10 working at the same time; energy CSV logged |
| **5 — Evaluate, write, rehearse** | Grade-ready | 50-crossing accuracy test; latency + packet loss; air-quality loop test; plots; write the IEEE 6–8 page report (everyone writes their section); test **on the real lab Wi-Fi**; full demo rehearsal ×2 with timed Q&A practice | Report submitted; demo runs end-to-end in under 10 min three times in a row |

**Checkpoints:** a short team meeting twice a week; keep the task list in GitHub Issues or a shared sheet.

---

## 14. Demo script (10 minutes)

| Time | What happens | Who |
|---|---|---|
| 0:00–1:00 | Problem + architecture slide (your version of Figure 1) | Member 5 |
| 1:00–3:00 | Walk in/out of the mock door. Count changes on the ring, the staff dashboard (projector) and the student web app (phone, §8.5). Show the latency number. | Members 1, 2 |
| 3:00–4:00 | Set capacity to 3 from the dashboard (downlink). Fourth person enters → red + buzzer. | Member 4 |
| 4:00–5:30 | With 3 of 3 inside (lab over 80% full), warm the BME280 past 28 °C (hand or hair dryer from a distance) → back-end rule → fan ON, logged on the dashboard. One person walks out → fan OFF | Member 4 |
| 5:30–6:30 | Security: show the Wireshark TLS capture + ACL rejection of a fake client | Member 3 |
| 6:30–7:30 | Energy: live INA219 trace (active vs. sleep), battery-life result | Member 5 |
| 7:30–8:30 | Resilience: unplug the Wi-Fi AP → keep counting → reconnect → buffered events arrive; node offline/online indicator | Member 2 |
| 8:30–10:00 | History dashboard (busy hours), evaluation results, limitations | All |

Have a **phone hotspot** configured as backup Wi-Fi, a **pre-recorded video** of the full loop in case of hardware failure, and spare jumpers.

---

## 15. Risks and mitigations

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| PIR hold time merges people walking close together | High | Medium | Shortest hold (pot fully anticlockwise); evaluate with walkers spaced ≥ 6 s and report the merged case as a limitation; dashboard Reset + nightly reset fix drift |
| PIRs see too much (corridor, room, each other's zone) | Medium | High | Tubes or blinders; mount at the narrowest point of the door; check the A-then-B order with the `pir` bring-up env before every demo |
| Lab Wi-Fi blocks port 8883 or has a login page | Medium | High | Test early; phone hotspot as backup; or run the broker on 443 |
| Miscounts (two people side by side) | High | Medium | Document as a limitation; manual Reset button; nightly reset at 23:00; mount at the narrowest point of the door |
| MQ-135 drift / readings not real ppm | High | Low | Call it an "air-quality index"; calibrate R₀; use relative thresholds + hysteresis |
| TLS on ESP32 fails (time not synced, wrong CA) | Medium | High | Sync NTP before connecting; test with `mosquitto_sub --cafile` first |
| Deep sleep makes the node miss exits | Medium | Medium | Only sleep when count = 0 and both door PIRs have been quiet for 10 min; either PIR wakes it |
| Parts damaged (5 V into an ESP32 pin) | Medium | High | Divider on MQ-135; buy a spare ESP32; check wiring before powering |
| Demo-day failure | Low | Very high | Rehearse on the real network; backup video; spare board pre-flashed |

---

## 16. Report outline mapping

IEEE conference format, 6–8 pages:

| Report section | Content from this plan | Key figures |
|---|---|---|
| 1. Introduction | §1 | — |
| 2. System architecture | §3 | Architecture diagram (Figure 1 style) |
| 3. Hardware | §4, §5, §6.6 | Wiring diagram, mounting photo, calibration plot |
| 4. Firmware | §6 | Task diagram, crossing state machine |
| 5. Communication | §7 | Wireless trade-off table, topic table, message examples |
| 6. Back end | §8 | Dashboard screenshots, Node-RED flow, student web app screenshot (phone) |
| 7. Security | §9 | Wireshark screenshot, ACL excerpt |
| 8. Energy | §10 | Current-vs-time trace, duty-cycle table, battery-life calculation |
| 9. Evaluation | §11 | Accuracy chart, latency CDF, packet-loss table |
| 10. Limitations & future work | §15 + below | — |

**Future work ideas:** multi-lab "find a free lab" map; real NDIR CO₂ sensor; LoRaWAN for buildings without Wi-Fi; custom low-power PCB; predicting busy hours from history; mmWave radar (LD2450) or a ToF sensor for in-room counting as a cross-check, which would also bring back the "nobody inside → count = 0" rule.

**Citations:** the handout requires citing all libraries, tutorials and AI assistants used. The running list is **[docs/CITATIONS.md](docs/CITATIONS.md)** (libraries with versions and licences, borrowed constants, AI-assistance log). **[docs/walkthrough.md](docs/walkthrough.md)** prepares every member to explain every line, as the handout requires.

**Evaluation data:** handout §5.9 requires latency, packet loss or accuracy *measured on the real system*. Plots from the simulator are watermarked "SYNTHETIC" and must not go in the report.

---

## 17. Software, libraries and references

**Firmware libraries (Arduino/PlatformIO):**
- `Adafruit BME280` + `Adafruit Unified Sensor`
- `Adafruit NeoPixel` (or `FastLED`)
- **ESP-IDF `esp-mqtt`** (`mqtt_client.h`, built into the ESP32 Arduino core) with its built-in TLS (esp-tls). *Changed from PubSubClient, which can only publish at QoS 0 and so cannot meet the QoS 1 design in §7.2.* Platform pinned to `espressif32@6.9.0` (Arduino core 2.0.17 / IDF 4.4).
- `ArduinoJson`
- `Adafruit INA219` (on the meter board)
- `MQ135` library (curve-fit constants), or implement the formula yourself

**Back end:** Eclipse Mosquitto · Node-RED (+ `node-red-contrib-influxdb`, `@flowfuse/node-red-dashboard`, optional `node-red-contrib-telegrambot`) · InfluxDB 2 · Grafana · Docker Compose · OpenSSL (certificates) · Wireshark

**Useful searches/docs:**
- HC-SR501 PIR module datasheet / user manual (hold-time and sensitivity pots, H/L trigger jumper, ~2.5 s blocking time)
- Espressif ESP32 datasheet (deep-sleep current, ADC limits) and ESP-IDF sleep-modes guide
- Mosquitto TLS and ACL documentation
- MQ-135 datasheet (Hanwei) for the sensitivity curve

**Stores checked:**
- Makers Electronics — https://makerselectronics.com/
- Electra Store — https://electra.store/
