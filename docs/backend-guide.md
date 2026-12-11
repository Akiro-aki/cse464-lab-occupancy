# Back end and student app: setup and operation guide

This guide takes a team member from a fresh clone to a running back end, then explains how to operate it
day to day and on demo day. It works on Linux, macOS and Windows. The design behind it is in the plan
(§7 MQTT, §8 back end, §8.5 student app, §9 security); the file-by-file explanation is in
[walkthrough.md](walkthrough.md) §6.

**What runs:** five Docker containers on one laptop: Mosquitto (MQTT broker), Node-RED (checks, rules,
staff dashboard), InfluxDB (history), Grafana (history charts), and nginx (serves the student web page).

---

## 1. Prerequisites (once per machine)

| Need | Linux | macOS | Windows |
|---|---|---|---|
| **Docker** with Compose v2 (`docker compose version` works) | Docker Engine + compose plugin. Add yourself to the `docker` group (`sudo usermod -aG docker $USER`, then log out and in) and start it (`sudo systemctl start docker`) | Docker Desktop | Docker Desktop (WSL 2 backend) |
| **A bash shell** for the two setup scripts | built in | built in | **Git Bash** (installed with Git for Windows) or WSL. Run every command below in it |
| **OpenSSL** (`openssl version`) | usually installed | built in (LibreSSL is fine) | comes with Git Bash |
| **Python 3.10+** with a venv, for the simulated node | `python3 -m venv .venv && .venv/bin/pip install paho-mqtt pyserial` | same as Linux | `python -m venv .venv && .venv/Scripts/pip install paho-mqtt pyserial` |
| Node.js (optional, only for `node backend/tests/test_flows.js`) | any recent | any recent | any recent |

The full `pip install -r tools/requirements.txt` (README §1) also works; it additionally installs PlatformIO for the firmware.

The first `docker compose up --build` downloads about 1.5 GB of images and needs internet. After that the stack runs offline.

> **Windows path note:** where this guide says `.venv/bin/python`, use `.venv/Scripts/python`.

---

## 2. First-time setup on a machine

Everything secret or machine-specific is **not in git** and is created on each machine by the steps below:
`backend/.env` (passwords), `backend/student-app/config.js` (this laptop's IP), and the certificates in
`certs/out/` and `backend/mosquitto/certs/`.

### 2.1 Find this laptop's IP address on the lab Wi-Fi
| OS | Command | Look for |
|---|---|---|
| Linux | `ip -4 addr` or `hostname -I` | e.g. `192.168.10.5` on your Wi-Fi interface |
| macOS | `ipconfig getifaddr en0` | e.g. `192.168.1.23` |
| Windows | `ipconfig` | "IPv4 Address" under your Wi-Fi adapter |

Below, `<IP>` means this address.

### 2.2 Run the setup
```bash
git clone https://github.com/Akiro-aki/cse464-lab-occupancy.git   # or: git pull, if you already have it
cd cse464-lab-occupancy/backend

./setup.sh <IP>                          # random passwords into .env + student-app/config.js
../certs/make_certs.sh localhost <IP>    # our own CA + the broker's TLS certificate
docker compose up -d --build             # build Node-RED, start all five containers
docker compose ps                        # all five should be "running" after ~30 s
```
If `./setup.sh` says "permission denied", run `bash setup.sh <IP>` and `bash ../certs/make_certs.sh localhost <IP>`.

### 2.3 Check that it works (2 minutes)
1. `docker compose ps`: `mosquitto`, `influxdb` (healthy), `nodered`, `grafana` and `student-app` are all running.
2. `docker compose logs nodered | grep "Connected to broker"` prints one line.
3. Open `http://<IP>:8090`. The page says **Live** in green and "Waiting for lab data…".
4. Start the simulated node (§3.1). Within a few seconds a "Simulated lab" card appears on the page.
5. `node tests/test_flows.js` (optional) prints six `ok` lines.

---

## 3. Operating it

### 3.1 Feed it data without hardware: the simulated node
Run from the **repo root** (not `backend/`), in a second terminal:
```bash
MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env | cut -d= -f2) .venv/bin/python tools/fake_node.py --manual
```
It connects over TLS on port 8883 exactly like the ESP32 will, and publishes under `cse464/sim/sim01/…`.
That keeps it apart from the real lab, and the app marks it **SIMULATED**. Its data is synthetic: never use it for report figures.

**Manual mode commands** (type, then Enter):

| Type | Effect |
|---|---|
| `i` / `o` | one person walks in / out |
| `i 3` / `o 3` | three people in / out |
| `12` | jump to 12 people (no door events) |
| `h` | help |
| `q` | quit like a power cut: about 20 s later the app shows "door sensor is offline" |

Walking into a lab that is **already full** prints `BEEP BEEP BEEP` and reports `"buzzer": true`, like the real node's buzzer rule.

**Other options** (combine freely):

| Option | Use it to |
|---|---|
| *(no `--manual`)* | people walk in and out at random (`--walk-every 4` seconds on average) |
| `--capacity 5` | make Full easy to reach (default 25) |
| `--hot` | start at 29 °C so the ventilation rule can switch the fan on |
| `--presence-only` | act like a presence-only node: occupied/vacant, no count (in manual mode `i` = occupied, `o` = vacant) |
| `--dry-run` | print the messages without connecting (no Docker needed) |

### 3.1b Or feed it from the Wokwi simulation
The `lab_demo` simulation (two PIRs you click, temperature and air sliders, capacity slider) can feed the back end too, through its serial port: start it in VS Code, then run `tools/wokwi_bridge.py` from the repo root:
```bash
MQTT_PASS_SIM=$(grep '^MQTT_PASS_SIM=' backend/.env | cut -d= -f2) .venv/bin/python tools/wokwi_bridge.py
```
It publishes under `cse464/sim/wokwi01/…` (so it can run next to `fake_node.py`) and passes the dashboard's capacity, reset and fan commands back into the simulation. Full steps and what to expect: [sim/wokwi/README.md, "Connect the simulation to the back end"](../sim/wokwi/README.md#connect-the-simulation-to-the-back-end). Synthetic data, like `fake_node.py`.

### 3.2 Student web app: `http://<IP>:8090`
No login. Works on any phone on the same Wi-Fi. One card per lab with Free / Almost full / Full (or Empty / In use for a presence-only sensor), students inside, temperature, humidity and air quality. A banner appears when the node is offline or asleep, or the data is older than 60 s. The dot at the top shows the connection to the broker.

### 3.3 Staff dashboard: `http://<IP>:1880/dashboard`
Log in with `DASHBOARD_USER` / `DASHBOARD_PASSWORD` from `backend/.env` (`cat backend/.env`).

| Control | What it does |
|---|---|
| People inside, Status, Door node | live values for one lab |
| Temperature / Humidity / Air gauges | live env readings |
| **Fan mode: Auto / On / Off** | Auto = the back-end rule decides (by default on above 28 °C when more than 80% full, off below 27 °C or when it empties). On/Off = manual override; the rule stays quiet until you press Auto |
| **Fan rule** (two boxes, type a number, press Enter) | *Fan on above (°C)*: 15–40. *…when more than (%) full*: 0–100, **0 = temperature only**. The line above the boxes shows the rule in words. Sent as the retained `cmd/fan_rule`, so it survives restarts; the fan reacts at once if the new rule says so |
| **Capacity** (type a number, press Enter) | sends `cmd/capacity` to the node (retained, so a rebooting node gets it back) |
| **Reset count to 0** | sends `cmd/reset`; use it when the count has drifted |
| Red pop-up | a door node has been offline for more than 2 minutes |

**Admin, from the Node-RED editor** (`http://<IP>:1880`, admin login): in the **Rules** tab, double-click the inject node *set fan rule (admin)*, edit its JSON (`{"lab":"eng2/lab301","on_c":28,"busy_pct":80}`; any lab, not just the dashboard's), close it, and click its button. No Deploy needed for a one-off change.

The door PIRs can't see people sitting inside, so the count can drift. Besides this button, Node-RED resets every lab that still reports people **every night at 23:00** (Rules tab, *nightly reset*; the time is set in the "every night 23:00" inject node). To try it without waiting, open the Node-RED editor and click that inject node's button.

The dashboard shows **one lab**, set by `DASHBOARD_LAB` in `backend/.env` (default `eng2/lab301`, the real node). To watch the simulated node, add `DASHBOARD_LAB=sim/sim01` (or `sim/wokwi01` for the Wokwi simulation) to `.env` and run `docker compose up -d nodered`. Remove the line before the demo.

### 3.4 Grafana (history): `http://localhost:3000`
Log in with `GRAFANA_ADMIN_USER` / `GRAFANA_ADMIN_PASSWORD`. Open **Dashboards → Lab occupancy → Lab occupancy: history** and pick the lab at the top (`sim01` or `lab301`). Panels: occupancy, temperature + people + fan (shows the fan rule working), air vs. people, busy hours (last 7 days).

### 3.5 Node-RED editor: `http://localhost:1880`
Log in with `NODERED_ADMIN_USER` / `NODERED_ADMIN_PASSWORD`. Three tabs: **1 Ingest**, **2 Rules**, **3 Staff dashboard**.
- After changing a flow, press **Deploy**. Node-RED saves it to `backend/nodered/flows.json`, which is the file to commit. Then run `node backend/tests/test_flows.js`.
- **Never type a real password into a node's credentials.** They contain `${MQTT_PASS_NODERED}` and `${INFLUX_TOKEN}`, which Node-RED fills in from `.env`. `flows_cred.json` is committed unencrypted because it only holds those references.
- Rule thresholds (28 / 27 °C, 80%, 2 min) are environment variables in `docker-compose.yml`. Keep them equal to `config.h`. The fan numbers are only **defaults**: once staff set a lab's fan rule on the dashboard, the retained `cmd/fan_rule` message wins (clear it with an empty retained publish to go back to the defaults).

### 3.6 Everyday commands (run in `backend/`)
| Task | Command |
|---|---|
| Start / stop | `docker compose up -d` / `docker compose down` |
| Status | `docker compose ps` |
| Logs (rejected messages, commands sent) | `docker compose logs -f nodered` |
| Logs (who connects, subscriptions) | `docker compose logs -f mosquitto` |
| Apply a changed `.env` | `docker compose up -d` (recreates only what changed) |
| Rebuild after changing `nodered/Dockerfile` | `docker compose up -d --build` |
| Delete ALL stored data (history, retained messages) and start clean | `docker compose down -v` then `docker compose up -d` |

---

## 4. Connecting the real door node (ESP32)

**Pick ONE laptop as the demo server.** Each machine makes its own CA, so the ESP32 must be flashed with the CA of the laptop it will talk to.

1. On that laptop, complete §2 with its lab Wi-Fi IP.
2. Copy `firmware/door-node/include/secrets.h.example` to `secrets.h` and fill in:
   - the Wi-Fi name and password, and the backup hotspot;
   - `MQTT_HOST_PRIMARY` = `<IP>`;
   - `MQTT_PASS` = `MQTT_PASS_NODE` from `backend/.env` (`MQTT_USER` stays `lab301-node`);
   - `CA_CERT_PEM` = the contents of `certs/out/ca.crt` (the certificate, never `ca.key`).
3. Flash the node. In `docker compose logs -f mosquitto` you should see `New client connected … u'lab301-node'`.
4. Make sure `DASHBOARD_LAB` is not set to `sim/sim01`.

If the laptop's IP changes (new network, hotspot), re-run `./setup.sh <new IP>` and `../certs/make_certs.sh localhost <new IP>`, then `docker compose restart mosquitto`. The CA is kept, so only `MQTT_HOST_*` in `secrets.h` needs updating. You can list both the lab IP and the hotspot IP: `make_certs.sh localhost 192.168.10.5 192.168.43.100`.

---

## 5. How everything is connected

```
 SENSORS & ACTUATORS          DOOR NODE              NETWORK             LAPTOP (Docker)                     PEOPLE
 PIR A (out) ─ GPIO27 ──┐                                               ┌─ Mosquitto (broker) ─┐
 PIR B (in) ── GPIO13 ──┤                                               │   :8883 TLS  ◄───────┼── door node
 BME280 ── I2C 21/22 ───┤                                               │   :9001 WebSockets ──┼──► student phones
 MQ-135 ── ADC GPIO34 ──┼──►  ESP32  ◄══ Wi-Fi ══►  lab AP / hotspot ══►│   :1883 (internal) ──┼─┐
 LED ring ◄─ GPIO18 ────┤   counting,                                   └──────────────────────┘ │
 Buzzer ◄─── GPIO25 ────┤   sign and                                     Node-RED :1880 ◄────────┘──► staff dashboard
 Relay/fan ◄ GPIO26 ────┘   buzzer rules                                   ▼ checks, stores, fan rule
                                                                         InfluxDB ──► Grafana :3000
                                                                         nginx :8090 ──► student page files
```

1. **Sensors → ESP32 (wires, plan §5):** two door PIRs, A (outside) on GPIO27 and B (inside) on GPIO13, BME280 on the I2C bus (GPIO21/22), MQ-135 through a voltage divider into the ADC (GPIO34). Outputs: LED ring GPIO18, buzzer GPIO25 via an NPN transistor, fan relay GPIO26. One common GND, 5 V / 2 A supply.
2. **ESP32 → laptop:** the same Wi-Fi network. MQTT over TLS to `<IP>:8883` as user `lab301-node`. The ESP32 checks the broker's certificate against our CA. Counting, the sign and the buzzer run **on the ESP32**, so the door keeps working without Wi-Fi.
3. **Inside the laptop:** Mosquitto passes every message to Node-RED (internal port 1883). Node-RED checks it, stores it in InfluxDB, runs the fan rule, and sends `cmd/fan` back through Mosquitto to the ESP32.
4. **Laptop → people:** phones load the page from nginx (:8090), then connect **directly to Mosquitto over WebSockets (:9001)** as the read-only `student` user. Staff use the Node-RED dashboard (:1880) and Grafana (:3000).

Example: someone walks in. The ESP32 counts +1 and updates the ring, then publishes `door/event` + `occupancy`. Mosquitto delivers it at the same moment to Node-RED (stores it, re-checks the fan rule) and to every open student page (the card updates).

---

## 6. Demo-day checklist
- [ ] One demo laptop, set up per §2 with its **lab Wi-Fi** IP; the ESP32 flashed per §4.
- [ ] `docker compose ps`: all running. `DASHBOARD_LAB` is not `sim/sim01`.
- [ ] Open the student page **on a phone** (proves the Wi-Fi and firewall let devices through).
- [ ] Staff dashboard logged in on the projector; Grafana open in another tab.
- [ ] Phone hotspot configured, with its IP already in the certificate (§4); backup Wi-Fi in `secrets.h`.
- [ ] Optional dry run with `fake_node.py --manual --capacity 3 --hot`: type `3` to see Full + fan on, `i` for the buzzer, `o` for fan off.

---

## 7. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `failed to bind host port …: address already in use` | Another program uses that port. For the student page, set `STUDENT_APP_PORT=8091` in `.env`. For others, find it with `ss -ltnp` (Linux) or `netstat -ano` (Windows), and stop it |
| `docker compose`: `required variable … is missing … run ./setup.sh first` | No `backend/.env` yet: run §2.2 |
| `mosquitto` keeps restarting | `docker compose logs mosquitto`. Usually missing certificates (run `make_certs.sh`) or Windows line endings (re-clone; `.gitattributes` forces LF) |
| `fake_node.py` / ESP32: certificate verify failed, or hostname mismatch | The address you connect to is not in the certificate. Re-run `make_certs.sh localhost <IP>` with the address you use, restart mosquitto. `fake_node.py` must run from the repo root (it reads `certs/out/ca.crt`) |
| `Connection refused: not authorised` | Wrong password. Passwords come from `backend/.env`; after editing it, run `docker compose up -d` |
| Student page: "Missing config.js" | Run `./setup.sh <IP>` |
| Student page stuck on "Connecting…" / "No connection" | Port 9001 isn't reachable. Check `brokerHost` in `student-app/config.js` (re-run `./setup.sh <IP>`), the firewall, and that the phone is on the same Wi-Fi (some networks isolate clients; use the hotspot) |
| Staff dashboard keeps asking for a password | Use `DASHBOARD_USER` / `DASHBOARD_PASSWORD`, not the Node-RED admin login |
| `nodered` exits with `EACCES` / permission denied on `/data` | Linux only: `backend/nodered` is owned by another user id. Check that `NODERED_UID`/`NODERED_GID` in `.env` match `id -u` / `id -g`, then `docker compose up -d` |
| Changed `INFLUX_*` passwords in `.env` and InfluxDB now refuses | InfluxDB only reads them on its very first start. Either put the old values back, or wipe and recreate: `docker compose down -v && docker compose up -d` (deletes history) |
| Grafana panels say "No data" | Pick the right lab at the top, widen the time range, and check that a node (real or simulated) is running |
| Fan switches on and off quickly | Expected when the count hovers right at 80% of capacity, e.g. 2↔3 with capacity 3: the rule has hysteresis on temperature, not on the count (plan §8.3) |
| Docker: `permission denied … docker.sock` (Linux) | Add yourself to the `docker` group and log out and in, or prefix commands with `sudo` |
