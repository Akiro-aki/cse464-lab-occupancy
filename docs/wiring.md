# Wiring notes and gotchas

The pin map is in plan §5 and `firmware/door-node/include/config.h`. This page lists what usually goes wrong.

## Bring-up order
1. ESP32 alone: flash `i2c_scan` (it should print "nothing found").
2. I2C bus: VL53L1X + BME280 on 3V3, SDA=21, SCL=22. `i2c_scan` should show 0x29 and 0x76/0x77.
3. ToF: `tof_single` (floor calibration), then `tof_two_zone` mounted on the real door frame.
4. MQ-135 with the **divider fitted first**, then `mq135`. Leave it heating while you do the rest.
5. PIR, ring, buzzer, relay + fan, one at a time.

## Gotchas
- **Common ground.** Every module, the 5 V rail and the ESP32 share GND. Most "random" bugs are a missing ground.
- **MQ-135 AO is 0–5 V.** GPIO34 tolerates at most 3.3 V, so never connect AO directly. The divider is AO → 10 kΩ → GPIO34 → 20 kΩ → GND, giving V_pin = V_AO × 2/3 (the firmware multiplies by 1.5).
- **MQ-135 load resistor.** Read the SMD resistor code next to the potentiometer on the module: `102` = 1 kΩ, `103` = 10 kΩ. Set `MQ_RL_KOHM` to match, or Rs and ppm are off by 10×.
- **MQ-135 heater** draws ~150 mA from 5 V and needs hours of preheat before R₀ calibration (plan §4.6, §6.6).
- **ADC2 pins are dead while Wi-Fi is on.** Keep analog inputs on ADC1 (GPIO32–39). GPIO34 is ADC1 and input-only.
- **BMP280 sold as BME280.** If `bme280` reports chip ID 0x58, there is no humidity sensor. The firmware still works but RH is missing.
- **WS2812:** 330 Ω in series with DIN, 1000 µF across the ring's 5 V/GND, brightness capped at 30% in software. The ring holds its last colour when the data line goes quiet. That's why the firmware blanks it before deep sleep.
- **Relay modules:** many low-level-trigger boards never fully release with a 3.3 V HIGH. Test with the `relay` env; if the module LED stays on, use the RM1V or an NPN driver. Set `RELAY_ACTIVE_LOW` to match the board.
- **PIR HC-SR501:** set the jumper to H (repeat trigger) and the delay pot to minimum. It needs ~60 s after power-up to settle, so early triggers are normal.
- **Boot pins:** none of the plan's pins are strapping pins (0, 2, 5, 12, 15), so nothing here blocks flashing.

## ToF mounting
Mount the sensor above the door frame at the centre, pointing straight down. The two ROI zones split the view along the **direction of travel**. If walking in lights zone B first in `tof_two_zone`, set `TOF_SWAP_ZONES = true` instead of remounting.
