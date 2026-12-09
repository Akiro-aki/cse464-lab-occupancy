# CSE464 Smart Lab Occupancy Monitor

A door-mounted ESP32 counts people with a VL53L1X time-of-flight sensor, watches air quality with an MQ-135 and a BME280, and drives a green/amber/red LED sign, a buzzer and a fan relay. It streams everything over MQTT/TLS to Mosquitto, Node-RED, InfluxDB and Grafana.

The full design is in **[Lab_Occupancy_IoT_Project_Plan.md](Lab_Occupancy_IoT_Project_Plan.md)**, which is the source of truth for pins, topics and thresholds. The course requirements (R1–R10, report structure, grading, rules) are in **[CSE464_CourseProject.pdf](CSE464_CourseProject.pdf)**.

## Repository layout

| Path | What |
|---|---|
| `firmware/bringup/` | One tiny test sketch per sensor/actuator (PlatformIO envs) |
| `firmware/door-node/` | Main firmware. `include/config.h` holds every pin, calibration constant and threshold |
| `firmware/power-meter/` | Second board: INA219 → CSV over serial (R10) |
| `backend/` | Docker Compose: Mosquitto (TLS), InfluxDB 2, Node-RED, Grafana |
| `certs/` | OpenSSL scripts for our own CA and server certificate (output is git-ignored) |
| `tools/` | Python: MQTT simulator, latency / packet-loss / accuracy / energy analysis |
| `docs/` | Wiring notes, security proof steps, report figures |
| `sim/wokwi/` | Wokwi simulation of the whole node (VS Code or wokwi.com), with custom chips for the ToF, BME280 and MQ-135 |

## 1. One-time setup

### Firmware toolchain (PlatformIO)
Either install the **PlatformIO IDE** extension in VS Code, or use the CLI:

```bash
# from the repo root; uv is optional (python3 -m venv .venv && .venv/bin/pip install ... also works)
uv venv --python 3.12 .venv
uv pip install --python .venv/bin/python -r tools/requirements.txt
source .venv/bin/activate        # gives you `pio` and the Python tools
```

The first `pio run` downloads the ESP32 toolchain (~1 GB into `~/.platformio`).

**Linux serial permission:** if upload fails with "permission denied" on `/dev/ttyUSB0`, add yourself to the `uucp` (Arch) or `dialout` (Debian/Ubuntu) group and log in again. The CP2102 on the Makers board needs no driver on Linux; on Windows install the Silicon Labs CP210x driver.

### Secrets
```bash
cp firmware/door-node/include/secrets.h.example firmware/door-node/include/secrets.h
# edit Wi-Fi, broker IP, MQTT user/password, and paste the CA cert (see certs/)
```
`secrets.h` is git-ignored. Never commit it, and never use default passwords anywhere.

## 2. Hardware bring-up (Week 2)

Wire **one part at a time** following plan §5 and test it before adding the next. Every sketch prints values in physical units at 115200 baud.

```bash
cd firmware/bringup
pio run -e i2c_scan -t upload && pio device monitor      # Ctrl+C to quit the monitor
```

| Env | Part | Expected output |
|---|---|---|
| `i2c_scan` | I2C bus | `found 0x29 VL53L1X…` and `found 0x76 BME280…` (0x77 on some boards) |
| `tof_single` | VL53L1X | `d=2093 mm status=0 (valid)` pointing at the floor; every 100 samples a `mean/sd` line → copy the mean into `TOF_FLOOR_MM` |
| `tof_two_zone` | VL53L1X ROI | `A: 2090 mm s0 [ ]  B: 2087 mm s0 [ ]  ~13 Hz/zone`; walking in shows `[X]` on A, then A+B, then B |
| `bme280` | BME280 | `T=24.31 °C  RH=45.2 %  P=1012.4 hPa` every 2 s; warns if the board is really a BMP280 |
| `mq135` | MQ-135 on GPIO34 | `pin= 812 mV  AO=1.218 V  Rs=  3.11 kOhm  index= … ppm \| R0 if this is fresh air: 4.94 kOhm (avg of 30: 4.90)`. The ppm index means nothing until `MQ_R0_KOHM` is calibrated |
| `pir` | PIR on GPIO27 | `[  73.4 s] MOTION` / `no motion (OUT was HIGH for 3.2 s)` |
| `ws2812` | LED ring on GPIO18 | Green → amber → red → purple → white, then one blue LED chasing around |
| `buzzer` | Buzzer on GPIO25 | One chirp, then 3 beeps, repeating |
| `relay` | Relay on GPIO26 | `relay ON (GPIO26 = HIGH) -> fan should be SPINNING`, toggles every 3 s |

Calibration values found here (floor distance, ToF offset, MQ-135 RL and R₀, relay polarity) go into `firmware/door-node/include/config.h`. See **[docs/wiring.md](docs/wiring.md)** for the gotchas.

### No hardware yet? Simulate it
Every bring-up sketch also runs in **Wokwi** with the full plan §5 wiring, and the ToF, BME280 and MQ-135 can be driven with sliders. See **[sim/wokwi/README.md](sim/wokwi/README.md)**:
```bash
python sim/wokwi/wokwi_tool.py select tof_two_zone --build   # then F1 -> Wokwi: Start Simulator in VS Code
```

## 3. Door-node firmware
_Phase 2: build/flash instructions are added here when the firmware lands._

## 4. Back end
_Phase 3: Docker Compose stack and simulator instructions._

## 5. Security and energy
_Phase 4: certificates, TLS proof, power meter._

## 6. Evaluation
_Phase 5: latency, packet loss, accuracy and energy plots._

## Citations
The handout ([CSE464_CourseProject.pdf](CSE464_CourseProject.pdf) §7) allows libraries, tutorials and AI assistants **only if cited**, and every member must be able to explain every line. Two documents cover this:

- **[docs/CITATIONS.md](docs/CITATIONS.md)**: every library (with version and licence), every borrowed constant or formula, and a log of which files were drafted with Claude Code (Anthropic). Copy it into the report's references.
- **[docs/walkthrough.md](docs/walkthrough.md)**: a file-by-file explanation, with likely Q&A questions, mapped to each member's role.

A file isn't "done" until a named member has reviewed it, tested it and signed it off in the CITATIONS.md AI log.
