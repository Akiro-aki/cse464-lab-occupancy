# Wiring notes and gotchas

The pin map is in plan §5 and `firmware/door-node/include/config.h`. This page has the wire-by-wire connection table and lists what usually goes wrong. For the current bench build, tick through [wiring-checklist.md](wiring-checklist.md).

## The board
We use the **30-pin ESP32 DevKit V1** (ESP32-WROOM-32, CP2102 USB-serial, USB-C); PlatformIO board `esp32doit-devkit-v1`, Wokwi part `wokwi-esp32-devkit-v1`. Pins are labelled `D13`, `D27`… on the silkscreen; every pin in plan §5 is broken out on it.
- **Power comes in through the board's USB-C, and 5 V comes out on `VIN`.** There is no pin labelled 5V. Run a wire from VIN to the breadboard's 5 V rail and from GND to the GND rail; everything 5 V hangs off that rail. VIN is USB 5 V minus a diode, about 4.6–4.7 V. Never connect a second supply to VIN while USB is plugged in.
- **Use a 5 V / 2 A phone charger for the full node.** With the real relay and fan fitted, all parts together peak near 0.55 A (budget in plan §5); with the stand-in LED it is about 0.3 A. A laptop port (500/900 mA) is enough for bring-up, but with the real fan on it can brown out: the ESP32 restarts and prints `Brownout detector was triggered`. That is a power problem, not a code bug.
- **Short, thick USB cable.** Thin long cables drop several hundred mV at 1 A, and the PIRs want at least 4.5 V. If a PIR acts randomly only when the fan is on, measure VIN with a multimeter.
- **Two GND pins:** `GND` next to `3V3` and `GND` next to `VIN`. They are the same net.
- **USB-C cable:** many cheap boards lack the USB-C CC resistors, so a C-to-C cable gives no power. Use an **A-to-C** cable, and one that carries data. Linux sees the CP2102 as `/dev/ttyUSB0` (`lsusb`: `10c4:ea60 Silicon Labs CP210x`).
- **Upload stuck at `Connecting....`?** Hold **BOOT**, tap **EN**, release BOOT when the dots start.
- The blue on-board LED is on GPIO2. We don't use it, but it is handy for a blink test.

## Connection table
Pin names as printed on the DevKit V1. "5 V rail" and "GND rail" are the breadboard's + and − strips. Pin numbers come from `config.h`; if one ever changes there, change it here too.

### Power
| From | To |
|---|---|
| USB charger (5 V / 2 A) | Board's USB-C socket, A-to-C cable |
| **VIN** | 5 V rail |
| **GND** (both pins) | GND rail |
| 1000 µF capacitor | Across 5 V rail and GND rail (long leg / + to 5 V). Needed once the real fan is fitted; harmless now |

### ESP32 pins used
| ESP32 pin | Goes to |
|---|---|
| 3V3 | BME280 VCC (nothing else on 3V3) |
| D21 | BME280 SDA |
| D22 | BME280 SCL |
| D27 | PIR **A** OUT (corridor side) |
| D13 | PIR **B** OUT (lab side) |
| D18 | 220 Ω → RGB LED **red** leg |
| D19 | 100 Ω → RGB LED **green** leg |
| D23 | 100 Ω → RGB LED **blue** leg |
| D25 | 1 kΩ → NPN base (buzzer) |
| D26 | 220 Ω → fan stand-in LED (later: relay IN) |

### Each module
| Module | Module pin | Connect to |
|---|---|---|
| **BME280** (HW-611) | VCC | 3V3 |
| | GND | GND rail |
| | SCL / SDA | D22 / D21 |
| | CSB / SDO (6-pin version only) | CSB open; SDO to GND gives address 0x76 |
| **PIR A** (HC-SR501) | VCC / GND | 5 V rail / GND rail |
| | OUT | D27 (OUT is 3.3 V, so it connects directly) |
| **PIR B** (HC-SR501) | VCC / GND | 5 V rail / GND rail |
| | OUT | D13 |
| **RGB LED** (5 mm, common cathode) | Cathode (**longest** leg) | GND rail |
| | Red leg (outer leg, next to the cathode) | 220 Ω to D18 |
| | Green leg (on the other side of the cathode) | 100 Ω to D19 |
| | Blue leg (the other outer leg) | 100 Ω to D23 |
| **NPN** (2N2222 / BC547) | Base | 1 kΩ to D25 |
| | Emitter | GND rail |
| | Collector | Buzzer − |
| **Buzzer** | + | 5 V rail |
| | − | NPN collector |
| **Fan stand-in LED** (5 mm, any colour) | Anode (long leg) | 220 Ω to D26 |
| | Cathode (short leg, flat side) | GND rail |

**Later, when the relay and fan arrive** (take the LED and its resistor off D26):

| Module | Module pin | Connect to |
|---|---|---|
| **Relay module** | VCC / GND | 5 V rail / GND rail |
| | IN | D26 |
| | COM | 5 V rail |
| | NO | Fan + (red) |
| **Fan** | − (black) | GND rail |

RGB LED, legs pointing down, longest leg second from the left:
```
   R    cathode    G    B
   |       |       |    |
 220 Ω    GND    100 Ω 100 Ω
   |               |    |
  D18             D19  D23
```
Leg order varies between makers; the `rgb_led` bring-up lights each leg alone, so a swap shows at once.

Fan stand-in LED:
```
D26 ──[220 Ω]──► LED ── GND
```

**Check before power-up:** module pin order differs between clones, so read each label (the PIR's is under the white dome). 2N2222 and BC547 have different leg orders: check E-B-C in the datasheet of the one you have.

## Bring-up order
1. ESP32 alone: flash `i2c_scan` (it should print "nothing found").
2. I2C bus: BME280 on 3V3, SDA=21, SCL=22. `i2c_scan` should show 0x76 (or 0x77).
3. Door PIRs: A on GPIO27, B on GPIO13, both VCC on 5 V. Run `pir` on the bench first (wave at each one), then mount them on the real door frame (below) and walk through.
4. RGB LED (`rgb_led`), buzzer, then the fan stand-in LED (`fan`), one at a time.

## Gotchas
- **Common ground.** Every module, the 5 V rail and the ESP32 share GND. Most "random" bugs are a missing ground.
- **ADC2 pins are dead while Wi-Fi is on.** If an analog sensor is ever added back, put it on ADC1 (GPIO32–39); GPIO34 is free and input-only.
- **BMP280 sold as BME280.** If `bme280` reports chip ID 0x58, there is no humidity sensor. The firmware still works but RH is missing.
- **RGB LED:** it must be **common cathode** (longest leg to GND, a colour lights when its pin is HIGH). If nothing lights in `rgb_led`, you may have a common-anode one: its longest leg goes to 3V3 and every colour is inverted. Never wire a leg without its resistor: the GPIO and the LED are both damaged without one. Amber is red plus a little green; tune `LED_AMBER_GREEN` in `config.h` by eye. The LED turns off by itself in deep sleep (the pins stop driving), so no blanking is needed.
- **Fan stand-in LED:** if it never lights in `fan`, it is probably in backwards (long leg goes to the resistor). Keep `FAN_ACTIVE_LOW = false` for the LED.
- **Relay modules (later):** many low-level-trigger boards never fully release with a 3.3 V HIGH. Test with the `fan` env; if the module LED stays on, use the RM1V or an NPN driver. Set `FAN_ACTIVE_LOW` to match the board.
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
