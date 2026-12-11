# Citations and reuse log

The course handout (§7 Rules) allows libraries, tutorials and AI assistants **only if they are cited in the report**, and every member must be able to explain every line submitted. This file is the running list. Copy the relevant entries into the report's references. **Add to it whenever you add a library, borrow a constant, follow a tutorial, or use an AI tool.**

Versions are the ones PlatformIO and pip actually resolved on 2026-12-04. Re-check with `pio pkg list` and `pip list` before submitting.

## 1. Firmware libraries and platform

| Library / package | Version | Licence | Used in | Source |
|---|---|---|---|---|
| PlatformIO `espressif32` platform | 6.9.0 | Apache-2.0 | all firmware | https://github.com/platformio/platform-espressif32 |
| Arduino core for ESP32 (`framework-arduinoespressif32`) | 2.0.17 (IDF 4.4) | LGPL-2.1 | all firmware (Wire, Preferences, analogReadMilliVolts) | https://github.com/espressif/arduino-esp32 |
| ESP-IDF `esp-mqtt` (`mqtt_client.h`), `esp-tls`, mbedTLS | bundled with IDF 4.4 | Apache-2.0 | door-node MQTT/TLS (Phase 2) | https://github.com/espressif/esp-mqtt |
| Adafruit BME280 Library | 2.3.0 | BSD | bme280, mq135, door-node | https://github.com/adafruit/Adafruit_BME280_Library |
| Adafruit Unified Sensor | 1.1.15 | Apache-2.0 | dependency of BME280 | https://github.com/adafruit/Adafruit_Sensor |
| Adafruit BusIO | 1.17.4 | MIT | dependency of BME280 | https://github.com/adafruit/Adafruit_BusIO |
| Adafruit NeoPixel | 1.15.6 | LGPL-3.0 | ws2812, door-node | https://github.com/adafruit/Adafruit_NeoPixel |
| Unity test framework (via PlatformIO) | 2.6.1 | MIT | door-node native tests (`pio test -e native`) | https://github.com/ThrowTheSwitch/Unity |

_Phase 2 adds ArduinoJson; Phase 4 adds Adafruit INA219. Add their rows when they land._

## 2. Constants, formulas and designs taken from others

| What | Where in our code | Source |
|---|---|---|
| HC-SR501 behaviour: repeat-trigger jumper (H), hold time adjustable from about 3 s, ~2.5 s blocking time after OUT drops, 4.5–20 V supply with a 3.3 V output, ~60 s settling after power-up | `config.h` `PIR_HOLD_MS`, `pir` sketch, plan §4.6, `docs/wiring.md` | HC-SR501 PIR motion detector datasheet (as distributed by module sellers, e.g. the "HC-SR501 PIR MOTION DETECTOR" sheet) and Adafruit's "PIR Motion Sensor" guide, https://learn.adafruit.com/pir-passive-infrared-proximity-motion-sensor. **Our `PIR_HOLD_MS` must be replaced by the value measured on our own modules.** |
| MQ-135 curve fit `ppm = a·(Rs/R0)^b`, a = 116.6020682, b = −2.769034857 | `config.h` `MQ_CURVE_A/B`, `AirQuality.cpp` | G. Krocker, *MQ135* Arduino library, https://github.com/GeorgK/MQ135 (GPL-3.0; only the numeric constants are used, no code copied) |
| MQ-135 temperature/humidity correction constants | `AirQuality.cpp` `correctionFactor()` | same MQ135 library (derived from the Hanwei MQ-135 datasheet curves) |
| MQ-135 load-resistor relation Rs = RL·(Vc − V)/V | `AirQuality.cpp` | Hanwei MQ-135 datasheet (standard voltage-divider relation) |
| Air-quality words Good < 1000, Fair 1000–2000, Poor > 2000 ppm (applied to our approximate MQ-135 index) | `backend/student-app/app.js` `describeAir()`, staff dashboard gauge colours in `flows.json` | German Environment Agency (Umweltbundesamt), Ad-hoc-Arbeitsgruppe Innenraumrichtwerte, "Gesundheitliche Bewertung von Kohlendioxid in der Innenraumluft", *Bundesgesundheitsblatt* 51:1358–1369, 2008: < 1000 ppm harmless, 1000–2000 ppm elevated, > 2000 ppm unacceptable. https://www.umweltbundesamt.de/sites/default/files/medien/pdfs/kohlendioxid_2008.pdf |
| Node-RED settings: `adminAuth` with custom `users`/`authenticate` functions, `httpNodeMiddleware`, Dashboard 2.0 `dashboard.middleware`, `credentialSecret`, `${ENV}` in credentials | `backend/nodered/settings.js`, `flows_cred.json` | Node-RED documentation, "Securing Node-RED" and "Using environment variables", https://nodered.org/docs/user-guide/runtime/securing-node-red ; Dashboard 2.0 `dashboard.ioMiddleware` setting, read from its source (`nodes/config/ui_base.js`) |
| Grafana provisioning file format, Flux queries (`aggregateWindow`, `fill(usePrevious)`, `date.hour`, `timezone.location`) | `backend/grafana/` | Grafana docs "Provision Grafana", https://grafana.com/docs/grafana/latest/administration/provisioning/ ; InfluxData Flux docs, https://docs.influxdata.com/flux/ |
| ~420 ppm outdoor CO₂ baseline for R₀ calibration | `config.h` `MQ_CLEAN_AIR_PPM` | NOAA Global Monitoring Laboratory, atmospheric CO₂ trends, https://gml.noaa.gov/ccgg/trends/ |
| ADC1-only while Wi-Fi is on; GPIO34 input-only; RTC pins (GPIO27, GPIO13) for ext0/ext1 wake; strapping pins to avoid; ~10 µA deep sleep | `config.h`, plan §5 / §10 | Espressif *ESP32 Series Datasheet* and ESP-IDF *Sleep Modes* / *ADC* guides |
| WS2812 300–500 Ω series resistor and bulk capacitor | `docs/wiring.md` | Adafruit NeoPixel Überguide, "Best Practices" |
| BME280 register map, compensation formulas (floating-point, datasheet §8.1) and the example calibration coefficients | `sim/wokwi/chips/bme280.chip.c` | Bosch Sensortec *BME280 datasheet*; checked against the Adafruit library's integer formulas in `test_chips.mjs` |

## 3. Simulation

| Tool | Version | Licence | Used in | Source |
|---|---|---|---|---|
| Wokwi simulator (VS Code extension or wokwi.com) | current | proprietary, free licence for community use | `sim/wokwi/` | https://wokwi.com, docs https://docs.wokwi.com |
| `wokwi-api.h` (Wokwi Chips API header) | API v1 | from Wokwi (downloaded at build time, not committed) | custom chips | https://wokwi.com/api/chips/wokwi-api.h |
| ESP32 DevKitC v4 board definition (pin names) | — | — | `diagram.json` pin names checked against it | https://github.com/wokwi/wokwi-boards |
| clang / wasm-ld (LLVM) | system | Apache-2.0 with LLVM exception | compiling chips to WebAssembly | https://llvm.org |
| Node.js | system | MIT | `test_chips.mjs` | https://nodejs.org |
| Wokwi for VS Code RFC2217 serial server (`rfc2217ServerPort`) | current | as Wokwi above | `wokwi_tool.py select`, `tools/wokwi_bridge.py` | https://docs.wokwi.com/vscode/project-config ; Private IoT Gateway / `host.wokwi.internal` (paid, not used): https://docs.wokwi.com/guides/esp32-wifi |

## 4. Back end and tools
Back-end versions are the pinned tags in `backend/docker-compose.yml` and `backend/nodered/Dockerfile` (2026-12-11). _Phases 4–5 add Wireshark and the analysis tools._

| Package | Version | Licence | Used in | Source |
|---|---|---|---|---|
| Eclipse Mosquitto (Docker image `eclipse-mosquitto`) | 2.0.23 | EPL-2.0 / EDL-1.0 | MQTT broker: TLS, WebSockets, passwords, ACL | https://mosquitto.org |
| InfluxDB 2 (image `influxdb:2.10.3-alpine`) | 2.10.3 | MIT | time-series storage | https://github.com/influxdata/influxdb |
| Node-RED (image `nodered/node-red:4.1.18-22`) | 4.1.18 | Apache-2.0 | ingest, rules, staff dashboard host | https://nodered.org |
| `@flowfuse/node-red-dashboard` (Dashboard 2.0) | 1.38.0 | Apache-2.0 | staff dashboard widgets | https://github.com/FlowFuse/node-red-dashboard |
| `node-red-contrib-influxdb` | 0.7.0 | Apache-2.0 | Node-RED → InfluxDB writes | https://github.com/mblackstock/node-red-contrib-influxdb |
| Grafana (image `grafana/grafana`) | 13.3.3 | AGPL-3.0 | history dashboard | https://grafana.com/oss/grafana/ |
| nginx (image `nginx:1.30.9-alpine`) | 1.30.9 | BSD-2-Clause | serves the static student web app | https://nginx.org |
| MQTT.js browser build (`vendor/mqtt.min.js`, copied unchanged from the npm package; npm integrity sha512 checked) | 5.17.0 | MIT (`vendor/mqtt.LICENSE.md`) | student web app MQTT over WebSockets | https://github.com/mqttjs/MQTT.js |
| Docker Engine + Docker Compose | system | Apache-2.0 | running the stack | https://docs.docker.com/compose/ |
| OpenSSL | system | Apache-2.0 | `certs/make_certs.sh` (CA + server certificate) | https://www.openssl.org |
| paho-mqtt (Python) | 2.2.0 | EPL-2.0 / EDL-1.0 | tools/ | https://github.com/eclipse-paho/paho.mqtt.python |
| pyserial (Python) | 3.5 | BSD-3-Clause | `tools/wokwi_bridge.py` (`serial_for_url` with `rfc2217://`) | https://github.com/pyserial/pyserial |
| matplotlib | 3.11.2 | PSF-based (matplotlib licence) | tools/ plots | https://matplotlib.org |
| NumPy | 2.5.5 | BSD-3-Clause | tools/ | https://numpy.org |
| PlatformIO Core | 6.2.0 | Apache-2.0 | build system | https://platformio.org |

## 5. AI assistance log

The handout requires citing AI assistants. Suggested reference: *Anthropic, "Claude Code" (model Claude Opus 5.5), AI coding assistant, used Dec. 2026.*

| Date | Tool | What it produced | Reviewed / tested by (fill in) |
|---|---|---|---|
| 2026-12-04 | Claude Code (Claude Opus 5.5) | Repo scaffolding: `CLAUDE.md`, `README.md`, `.gitignore`, `docs/wiring.md`, `docs/walkthrough.md`, this file | |
| 2026-12-04 | Claude Code | `firmware/door-node/include/config.h`, `secrets.h.example`, `lib/core/AirQuality.*` | |
| 2026-12-04 | Claude Code | `firmware/bringup/` (9 sketches + `platformio.ini`) | |
| 2026-12-04 | Claude Code | Wokwi simulation: `sim/wokwi/` (diagram.json, 3 custom chips + tests, wokwi_tool.py, README); found and fixed the `setROI()` centre bug in `tof_two_zone` | |
| 2026-12-04 | Claude Code | Review of the plan against the handout: switch from PubSubClient to esp-mqtt for QoS 1, `ts` in ms, state-machine step-back/timeout fixes, deep-sleep LWT note | |
| 2026-12-07 | Claude Code | `sim/wokwi/README.md`: "Scenario: one lab session" step-by-step simulation test; removed a stray line from `wokwi_tool.py` | |
| 2026-12-07 | Claude Code | `firmware/bringup/src/lab_demo/` + `[env:lab_demo]`; simulation-only controls in `sim/wokwi/diagram.json`; rule and sim-pin constants in `config.h`; plan §8.3 fan-off clarification; README and walkthrough sections | |
| 2026-12-07 | Claude Code | `lab_demo`: PIR auto-reset, event-log and status-panel serial output; `NO_MOTION_RESET_MS` in `config.h` | |
| 2026-12-07 | Claude Code | `\r\n` line endings in all bring-up sketches (Wokwi VS Code staircase fix); live status line in `lab_demo` | |
| 2026-12-07 | Claude Code | `lib/core/DoorCounter.*` (plan §6.3 state machine), its unit tests and `door-node/platformio.ini` (native env); ToF door counting in `lab_demo`; `TOF_DEBOUNCE_SAMPLES` / `TOF_CROSSING_TIMEOUT_MS` in `config.h`; plan §6.3 clarifications | |
| 2026-12-08 | Claude Code | Fan rule changed to temperature + occupancy only (team request): `lab_demo`, `config.h` (`FAN_ON_PPM`/`FAN_OFF_PPM` removed), plan §2/§4/§6.4/§7/§8.3/§8.4/§11/§13, README, walkthrough | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Back end: `backend/docker-compose.yml`, `.env.example`, `setup.sh`, `mosquitto/config/*` (conf, ACL, entrypoint), `nodered/` (Dockerfile, settings.js, flows.json, flows_cred.json), `grafana/` (datasource, provider, dashboard), `tests/test_flows.js`; `certs/make_certs.sh` | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Student web app `backend/student-app/` (index.html, style.css, app.js, config.example.js; mqtt.js vendored, not written by AI); `tools/fake_node.py`; plan §3/§7.2/§8/§8.5/§9/§13/§14/§16, README §4, walkthrough §6 | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Live-test fixes: staff-dashboard login via `dashboard.middleware`, stale fan reports in the ventilation rule, private Mosquitto password/ACL files, student page on port 8090; `fake_node.py --manual` and simulated buzzer rule | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Portability for other machines: `.gitattributes` (LF), portable `setup.sh` (awk), Node-RED `user:` from `NODERED_UID`; `docs/backend-guide.md` (setup and operation guide) | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Switch from the VL53L1X ToF to two PIRs (team decision): `config.h` PIR pins/timing and `static_assert`; `pir` bring-up rewritten for both PIRs + `DoorCounter`; `lab_demo` counts from two Wokwi PIRs, auto-reset removed; `tof_*` envs, the VL53L1X Wokwi chip and its tests removed; new PIR-timing unit tests; Node-RED *nightly reset* rule + test (replaces the dropped R8(c)); plan §2–§6/§8.3/§9–§17, README, `docs/wiring.md`, `sim/wokwi/README.md`, walkthrough, backend guide | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Wokwi simulation → back end over the serial port: `tools/wokwi_bridge.py`; `lab_demo` `@mqtt` output, `fan on/off/auto` and bridge heartbeat; `rfc2217ServerPort` in `wokwi_tool.py`; `pyserial` in `tools/requirements.txt`; sim/wokwi README section, backend guide §3.1b, README, walkthrough §4b | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | Adjustable fan rule (team request): Node-RED *read fan rule*, *fan rule command*, *set fan rule (admin)* inject, dashboard boxes + *show fan rule*; ventilation rule takes per-lab `on_c` / `busy_pct`; tests; `cmd/fan_rule` in plan §7.2/§8.3; `FAN_BUSY_PERCENT` in `config.h`; `lab_demo` `fanrule` command and bridge translation; bridge "simulation paused" warning; backend guide, Wokwi README, walkthrough | |
| 2026-12-11 | Claude Code (Claude Opus 5.5) | README "Run everything: step by step" guide; plan §4.1/§4.5 prices re-checked (Electra product pages, Makers via search results) and totals recalculated; doc consistency pass for the adjustable fan rule | |

Rule for the team: a file listed here is **not done** until a named member has read it, can explain every line, and has tested it on hardware or with the native tests.
