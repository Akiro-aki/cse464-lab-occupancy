# CSE464 Lab Occupancy Monitor: project rules

ESP32 door node that counts people, reads temperature/humidity, drives a status sign, buzzer and fan (a stand-in LED for now),
and streams over MQTT/TLS to Mosquitto, Node-RED, InfluxDB and Grafana. Graded live in Week 13 on R1–R10,
so **reliability beats features**.

## Source of truth
- `CSE464_CourseProject.pdf` is the course handout: R1–R10, Figure 1 (every block must exist), report structure, grading, rules.
  The plan already maps to it (plan §2, §16); if the two ever conflict, the handout wins, so flag it to the user.
- `Lab_Occupancy_IoT_Project_Plan.md` defines hardware, pins, topics, thresholds, security and evaluation.
  If code has to differ from it, update the plan in the same change and say so.
- Firmware pins, calibration constants, thresholds and topic names live only in
  `firmware/door-node/include/config.h`. The bring-up sketches include that same file (`-I ../door-node/include`).
- Agreed deviations from the original plan (already written back into it):
  esp-mqtt instead of PubSubClient (so QoS 1 publish works), `ts` in epoch **milliseconds**,
  `{"fan":"off"}` and `{"state":"sleep"}` payloads, timeout on every non-IDLE counter state.

## Layout
- `firmware/bringup/`: one PlatformIO env per sensor or actuator (`pio run -e pir -t upload`)
- `firmware/door-node/`: main firmware. `lib/core/` is pure C++ (no Arduino) and unit-tested with `pio test -e native`
- `firmware/power-meter/`: INA219 to CSV
- `sim/wokwi/`: Wokwi simulation (`diagram.json`, custom chip for the BME280, two PIRs at the door, `wokwi_tool.py`). Keep `diagram.json` in step with plan §5
- `backend/`: Docker Compose stack; `certs/`: OpenSSL scripts; `tools/`: Python (uses `.venv`); `docs/`: notes and figures

## Hard rules
- Never commit secrets: `secrets.h`, `backend/.env`, the mosquitto `passwd` file, anything in `certs/out/`, `*.key`.
  Only `*.example` templates go in git. Never use default passwords.
- Platform is pinned to `espressif32@6.9.0` (Arduino core 2.0.17, IDF 4.4). The esp-mqtt and task-watchdog APIs differ
  in IDF 5, so don't bump it casually.
- Comments explain *why*, not *what*. Keep the code readable for students.
- **Handout rule: students must be able to explain every line, and all reuse must be cited.** So:
  plain C++/Python (no clever templates, macro tricks or one-liners), and every new library, borrowed constant,
  tutorial or AI-drafted file gets an entry in `docs/CITATIONS.md` in the same change. Each phase also extends `docs/walkthrough.md`.
- **Report data must be measured on the real system** (handout §5.9). Any plot from simulator or synthetic data must carry a
  "SYNTHETIC: not a measurement" watermark and a `_synthetic` filename suffix. Test runs write to a scratch dir, never to `docs/figures/`.
- R10 says "active and idle": energy analysis must always report both modes (sleep is extra).
- Commit only when asked.

## Before calling something done
Run what can run here and report results honestly, including anything not run:
- `cd firmware/door-node && pio run -e esp32dev && pio test -e native`
- `cd firmware/bringup && pio run` (all envs), `cd firmware/power-meter && pio run`
- `cd backend && docker compose config -q`
- `.venv/bin/python tools/<script>.py --help` and the dry-run/synthetic modes
- If `sim/wokwi/chips/*.c` changed: `python sim/wokwi/wokwi_tool.py build-chips && python sim/wokwi/wokwi_tool.py test-chips`
Activate tools with `source .venv/bin/activate` (or `.venv/bin/pio`).
