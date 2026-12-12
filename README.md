# CSE464 Smart Lab Occupancy Monitor

A door-mounted ESP32 counts people with two PIR sensors placed one after the other across the doorway, reads temperature and humidity with a BME280, and drives a green/amber/red LED sign, a buzzer and a fan (a stand-in LED for now). It streams everything over MQTT/TLS to Mosquitto, Node-RED, InfluxDB and Grafana.

The full design is in **[Lab_Occupancy_IoT_Project_Plan.md](Lab_Occupancy_IoT_Project_Plan.md)**, which is the source of truth for pins, topics and thresholds. The course requirements (R1–R10, report structure, grading, rules) are in **[CSE464_CourseProject.pdf](CSE464_CourseProject.pdf)**.

## Repository layout

| Path | What |
|---|---|
| `firmware/bringup/` | One tiny test sketch per sensor/actuator (PlatformIO envs) |
| `firmware/door-node/` | Main firmware. `include/config.h` holds every pin, calibration constant and threshold |
| `firmware/power-meter/` | Second board: INA219 → CSV over serial (R10) |
| `backend/` | Docker Compose: Mosquitto (TLS + WebSockets), InfluxDB 2, Node-RED, Grafana, and the student web app (`backend/student-app/`) |
| `certs/` | OpenSSL scripts for our own CA and server certificate (output is git-ignored) |
| `tools/` | Python: `fake_node.py` (simulated door node), `wokwi_bridge.py` (connects the Wokwi simulation to the back end); later latency / packet-loss / accuracy / energy analysis |
| `docs/` | Wiring notes (`wiring.md`), back-end setup and operation guide (`backend-guide.md`), file-by-file walkthrough, citations, report figures |
| `sim/wokwi/` | Wokwi simulation of the whole node (VS Code or wokwi.com), with a custom chip for the BME280 |

## Run everything: step by step

This section takes a fresh machine to a running system: back end, dashboards, and a door node (simulated or real). Do the steps in order the first time; after that, "Every day" at the end is enough. Deeper detail for each part: [docs/backend-guide.md](docs/backend-guide.md) (back end, any OS, troubleshooting), [sim/wokwi/README.md](sim/wokwi/README.md) (simulation), [docs/wiring.md](docs/wiring.md) (hardware).

### Step 1: install the tools (once per machine)

| Tool | Needed for | Get it |
|---|---|---|
| Git | the code | your OS package manager |
| Docker + Docker Compose v2 | the back end | Linux: Docker Engine (add yourself to the `docker` group, log in again). Windows/macOS: Docker Desktop |
| Python 3.10+ | `pio`, `fake_node.py`, `wokwi_bridge.py` | python.org or your package manager |
| OpenSSL | certificates | already on Linux/macOS; Git Bash on Windows has it |
| VS Code + **PlatformIO IDE** + **Wokwi Simulator** extensions | firmware and simulation | VS Code marketplace; F1 → *Wokwi: Request a New License* (free account) |
| Node.js 18+ (optional) | running the back-end unit tests | nodejs.org |

### Step 2: get the code and the Python tools

```bash
git clone https://github.com/Akiro-aki/cse464-lab-occupancy.git
cd cse464-lab-occupancy
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt     # PlatformIO, paho-mqtt, pyserial, plotting
source .venv/bin/activate                           # gives you `pio` and the Python tools (Windows: .venv\Scripts\activate)
```
The first `pio run` downloads the ESP32 toolchain (~1 GB into `~/.platformio`). **Linux serial permission:** if an upload fails with "permission denied" on `/dev/ttyUSB0`, add yourself to the `uucp` (Arch) or `dialout` (Debian/Ubuntu) group and log in again. On Windows install the Silicon Labs CP210x driver.

### Step 3: start the back end (first time on this laptop)

Find the laptop's IP on the Wi-Fi you will use (`ip -4 addr`, `ipconfig` on Windows), then:
```bash
cd backend
./setup.sh 192.168.10.5                          # random passwords -> backend/.env (git-ignored) + student-app/config.js
../certs/make_certs.sh localhost 192.168.10.5    # our CA + broker certificate -> certs/out/ (git-ignored)
docker compose up -d --build
docker compose ps                                # all five services "running"
cd ..
```
All passwords are in `backend/.env`. If the IP changes later, re-run `./setup.sh <new IP>` and `../certs/make_certs.sh localhost <new IP>` (the CA is kept), then `docker compose restart mosquitto`.

### Step 4: open the pages

| Open | What | Login (values in `backend/.env`) |
|---|---|---|
| `http://<IP>:8090` | **Student web app**: is the lab free, students inside, comfort (works on phones on the same Wi-Fi) | none |
| `http://<IP>:1880/dashboard` | **Staff dashboard**: live values, fan mode, **fan rule**, capacity, reset | `DASHBOARD_USER` / `DASHBOARD_PASSWORD` |
| `http://localhost:1880` | Node-RED editor (flows; admin) | `NODERED_ADMIN_USER` / `NODERED_ADMIN_PASSWORD` |
| `http://localhost:3000` | Grafana "Lab occupancy: history" | `GRAFANA_ADMIN_USER` / `GRAFANA_ADMIN_PASSWORD` |
| `http://localhost:8086` | InfluxDB UI (this laptop only) | `INFLUX_ADMIN_USER` / `INFLUX_ADMIN_PASSWORD` |

The pages stay empty until a door node sends data. Pick one of the three sources in step 5.

### Step 5: feed it data (pick one)

Simulated data (A and B) is **SYNTHETIC**: it goes under building `sim`, the student app marks it "SIMULATED", and it must never be used for report figures.

**A. Simulated node in the terminal (quickest, no VS Code needed).** From the repo root:
```bash
export MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env | cut -d= -f2)
python tools/fake_node.py --manual        # type i (in), o (out), i 3, 12 (jump to 12), h (help), q (quit)
#   --capacity 3 --hot     small and warm, so the fan rule switches the fan on
#   --presence-only        a node that only knows occupied/vacant
#   --dry-run              print the messages, no broker needed
```
It publishes as lab `sim/sim01`.

**B. The Wokwi simulation of the whole node (PIRs you click, temperature and air sliders, RGB LED, buzzer, fan).**
1. `python sim/wokwi/wokwi_tool.py select lab_demo --build`
2. In VS Code: F1 → *Wokwi: Select Config File* → `sim/wokwi/wokwi.toml` (first time only), then F1 → *Wokwi: Start Simulator*. **Keep the simulator tab visible** (e.g. right-click the tab → *Move into New Window*): Wokwi pauses a hidden simulation, and then nothing reaches the dashboard.
3. In a terminal at the repo root:
   ```bash
   export MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env | cut -d= -f2)
   python tools/wokwi_bridge.py              # Wokwi serial port (localhost:4000) <-> broker; Ctrl+C to stop
   ```
4. Walk in: click PIR A → *Simulate motion*, then PIR B within 3 s. It publishes as lab `sim/wokwi01`. Commands from the dashboard (capacity, reset, fan, fan rule) are typed into the simulation by the bridge.

**C. The real door node (ESP32 hardware).** Bring the parts up one at a time (section 2 below), then flash the door-node firmware (section 3, Phase 2) with the broker IP, `lab301-node` password (`MQTT_PASS_NODE` in `backend/.env`) and `certs/out/ca.crt` in `secrets.h`. Details: [backend guide §4](docs/backend-guide.md#4-connecting-the-real-door-node-esp32). It publishes as lab `eng2/lab301`.

**Which lab the staff dashboard shows.** It shows one lab, set by `DASHBOARD_LAB` in `backend/.env` (default `eng2/lab301`, the real node). For a simulation, add `DASHBOARD_LAB=sim/sim01` (A) or `DASHBOARD_LAB=sim/wokwi01` (B) and run `docker compose up -d nodered` in `backend/`. **Remove the line before the real demo.** The student page and Grafana show every lab anyway.

### Step 6: operate it

| Want to | Do |
|---|---|
| Set the lab's capacity | Staff dashboard → *Capacity*, type a number, Enter |
| Fix a drifted count | Staff dashboard → *Reset count to 0* (Node-RED also resets every lab with people left at 23:00) |
| Force the fan | Staff dashboard → *Fan mode*: On / Off; *Auto* gives control back to the rule |
| **Change when the fan starts** | Staff dashboard → *Fan on above (°C)* (15–40) and *…when more than (%) full* (0–100, **0 = temperature only**), Enter. Default: above 28 °C when more than 80 % full; off 1 °C lower. Admin alternative: Node-RED editor → *Rules* tab → inject node *set fan rule (admin)*: edit the JSON (any lab), click its button |
| See history | Grafana → pick the lab in the *lab* drop-down |
| Watch what the back end does | `docker compose logs -f nodered` in `backend/` (rejected messages, commands sent) |

### Every day (after the first time)

```bash
cd backend && docker compose up -d && cd ..      # start the back end (it also restarts by itself after a reboot)
source .venv/bin/activate                        # then step 5 (A, B or C) for data
```
| Task (in `backend/`) | Command |
|---|---|
| Stop / start | `docker compose down` / `docker compose up -d` |
| Status, logs | `docker compose ps`, `docker compose logs -f nodered` (or `mosquitto`) |
| Apply a changed `.env` | `docker compose up -d` |
| Delete ALL stored data and retained messages | `docker compose down -v`, then `docker compose up -d` |

### Checks before calling something done
```bash
cd firmware/door-node && pio test -e native && cd ../..     # counting state machine (laptop, no board)
cd firmware/bringup && pio run && cd ../..                  # every bring-up sketch builds
node backend/tests/test_flows.js                            # Node-RED rules and validation
cd backend && docker compose config -q && cd ..             # compose file is valid
python sim/wokwi/wokwi_tool.py test-chips                   # Wokwi custom chips
```
Something not working? [Backend guide §7 Troubleshooting](docs/backend-guide.md#7-troubleshooting) and the "Nothing on the dashboard?" list in the [Wokwi README](sim/wokwi/README.md#connect-the-simulation-to-the-back-end).

### Secrets (for the real node)
```bash
cp firmware/door-node/include/secrets.h.example firmware/door-node/include/secrets.h
# edit Wi-Fi, broker IP, MQTT user/password, and paste certs/out/ca.crt
```
`secrets.h`, `backend/.env` and `certs/out/` are git-ignored. Never commit them, and never use default passwords anywhere.

## 2. Hardware bring-up (Week 2)

Wire **one part at a time** following plan §5 and test it before adding the next. Every sketch prints values in physical units at 115200 baud.

```bash
cd firmware/bringup
pio run -e i2c_scan -t upload && pio device monitor      # Ctrl+C to quit the monitor
```

| Env | Part | Expected output |
|---|---|---|
| `i2c_scan` | I2C bus | `found 0x76 BME280…` (0x77 on some boards) |
| `bme280` | BME280 | `T=24.31 °C  RH=45.2 %  P=1012.4 hPa` every 2 s; warns if the board is really a BMP280 |
| `pir` | Door PIRs: A (outside) on GPIO27, B (inside) on GPIO13 | `PIR A (outside) HIGH`, then `PIR B (inside) HIGH`, each `low (was HIGH for 3.20 s)`, then `>>> ENTER (in 1, out 0, inside 1)`. Copy the hold time into `PIR_HOLD_MS` |
| `rgb_led` | RGB LED: red GPIO18, green GPIO19, blue GPIO23 | Red, green, blue alone (the LED must match each printed line), then green → amber → red → purple |
| `buzzer` | Buzzer on GPIO25 | One chirp, then 3 beeps, repeating |
| `fan` | Fan stand-in LED on GPIO26 (later the relay) | `fan ON  (GPIO26 = HIGH)  -> fan LED should be lit`, toggles every 3 s |
| `lab_usb` | The whole node, linked to the back end **over USB** (until the Phase 2 Wi-Fi firmware) | Flash it, then run `MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env \| cut -d= -f2) .venv/bin/python tools/wokwi_bridge.py --serial /dev/ttyUSB0 --echo serial.log`; `tail -f serial.log` in another terminal is the serial monitor. The staff dashboard shows the count, temperature, humidity and fan live. Bench monitoring only: the bridge stamps `ts`, so it is not report data |

Calibration values found here (PIR hold time and A/B order, fan output polarity) go into `firmware/door-node/include/config.h`. See **[docs/wiring.md](docs/wiring.md)** for the gotchas.

### No hardware yet? Simulate it
Every bring-up sketch also runs in **Wokwi** with the full plan §5 wiring, the BME280 can be driven with sliders, and the two PIRs with a click. See **[sim/wokwi/README.md](sim/wokwi/README.md)**:
```bash
python sim/wokwi/wokwi_tool.py select pir --build   # then F1 -> Wokwi: Start Simulator in VS Code
```
To watch the `lab_demo` simulation on the dashboards, run `tools/wokwi_bridge.py` next to it ([step 5B](#step-5-feed-it-data-pick-one)).

## 3. Door-node firmware
_Phase 2: build/flash instructions are added here when the firmware lands._

## 4. Back end
Mosquitto (TLS + WebSockets), InfluxDB 2, Node-RED (ingest, rules, staff dashboard), Grafana and the student web app, all in Docker (plan §8). The back end only depends on the MQTT contract (plan §7.2), not on which sensor the node uses. How to start and use it: **[Run everything](#run-everything-step-by-step)** above (steps 3–6); full guide for any OS, demo day and troubleshooting: **[docs/backend-guide.md](docs/backend-guide.md)**.

Rules that run in Node-RED (plan §8.3): data validation; the **ventilation rule** (fan on when hotter than the lab's threshold and fuller than its percentage, both adjustable on the staff dashboard, stored as the retained `cmd/fan_rule`); the offline alert (2 min); the nightly count reset (23:00).

## 5. Security and energy
_Phase 4: certificates, TLS proof, power meter._

## 6. Evaluation
_Phase 5: latency, packet loss, accuracy and energy plots._

## Citations
The handout ([CSE464_CourseProject.pdf](CSE464_CourseProject.pdf) §7) allows libraries, tutorials and AI assistants **only if cited**, and every member must be able to explain every line. Two documents cover this:

- **[docs/CITATIONS.md](docs/CITATIONS.md)**: every library (with version and licence), every borrowed constant or formula, and a log of which files were drafted with Claude Code (Anthropic). Copy it into the report's references.
- **[docs/walkthrough.md](docs/walkthrough.md)**: a file-by-file explanation, with likely Q&A questions, mapped to each member's role.

A file isn't "done" until a named member has reviewed it, tested it and signed it off in the CITATIONS.md AI log.
