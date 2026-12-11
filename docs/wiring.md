# Wiring notes and gotchas

The pin map is in plan §5 and `firmware/door-node/include/config.h`. This page lists what usually goes wrong.

## Bring-up order
1. ESP32 alone: flash `i2c_scan` (it should print "nothing found").
2. I2C bus: BME280 on 3V3, SDA=21, SCL=22. `i2c_scan` should show 0x76 (or 0x77).
3. MQ-135 with the **divider fitted first**, then `mq135`. Leave it heating while you do the rest.
4. Door PIRs: A on GPIO27, B on GPIO13, both VCC on 5 V. Run `pir` on the bench first (wave at each one), then mount them on the real door frame (below) and walk through.
5. Ring, buzzer, relay + fan, one at a time.

## Gotchas
- **Common ground.** Every module, the 5 V rail and the ESP32 share GND. Most "random" bugs are a missing ground.
- **MQ-135 AO is 0–5 V.** GPIO34 tolerates at most 3.3 V, so never connect AO directly. The divider is AO → 10 kΩ → GPIO34 → 20 kΩ → GND, giving V_pin = V_AO × 2/3 (the firmware multiplies by 1.5).
- **MQ-135 load resistor.** Read the SMD resistor code next to the potentiometer on the module: `102` = 1 kΩ, `103` = 10 kΩ. Set `MQ_RL_KOHM` to match, or Rs and ppm are off by 10×.
- **MQ-135 heater** draws ~150 mA from 5 V and needs hours of preheat before R₀ calibration (plan §4.6, §6.6).
- **ADC2 pins are dead while Wi-Fi is on.** Keep analog inputs on ADC1 (GPIO32–39). GPIO34 is ADC1 and input-only.
- **BMP280 sold as BME280.** If `bme280` reports chip ID 0x58, there is no humidity sensor. The firmware still works but RH is missing.
- **WS2812:** 330 Ω in series with DIN, 1000 µF across the ring's 5 V/GND, brightness capped at 30% in software. The ring holds its last colour when the data line goes quiet. That's why the firmware blanks it before deep sleep.
- **Relay modules:** many low-level-trigger boards never fully release with a 3.3 V HIGH. Test with the `relay` env; if the module LED stays on, use the RM1V or an NPN driver. Set `RELAY_ACTIVE_LOW` to match the board.
- **PIR HC-SR501:** set the jumper to H (repeat trigger) and the delay (time) pot fully anticlockwise. Turn the sensitivity pot down too: with a tube it only has to see across the door. It needs ~60 s after power-up to settle, so early triggers are normal. VCC needs 5 V (4.5–20 V), but OUT is 3.3 V, so it goes straight to the ESP32 pin.
- **Which pot is which** differs between HC-SR501 clones. Find out with `pir`: the time pot changes the printed `was HIGH for … s`.
- **Boot pins:** none of the plan's pins are strapping pins (0, 2, 5, 12, 15), so nothing here blocks flashing. (GPIO13 for PIR B was picked for that reason, and because it is RTC-capable for deep-sleep wake-up.)

## Mounting the door PIRs
Mount both on the side of the door frame at about 1 m height, looking straight across the doorway, 30–40 cm apart: **A on the corridor side, B on the lab side**. Put each inside a short tube (about 5 cm of PVC pipe or rolled black card) so it only sees a narrow strip of its own half: not the corridor, not the room, and not the other strip.

Check with `pir`, walking slowly:
- Walking **in** must print `PIR A … HIGH` before `PIR B … HIGH`, and A must go `low` *before* B. Then `>>> ENTER`.
- If B comes first, set `PIR_SWAP_AB = true` in `config.h` instead of remounting.
- If A stays HIGH as long as B, A still sees you inside: narrow its tube. Otherwise nothing is counted.
- Write the printed `was HIGH for … s` after a quick wave into `PIR_HOLD_MS`. `DOOR_CROSSING_TIMEOUT_MS` must stay above it plus ~2 s (the build fails otherwise).
- Walk through again a few seconds after the last person: a PIR ignores motion for ~2.5 s after it drops, so people closer than ~6 s apart are counted as one. That's a known limitation (plan §4.6, §15).
