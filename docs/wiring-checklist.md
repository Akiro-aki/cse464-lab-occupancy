# Wiring checklist (current bench build)

Tick each box as you go. This is the **current** build: no MQ-135, two 330 Ω resistors on the RGB LED,
blue leg and fan LED not fitted yet. The final design and the gotchas are in [wiring.md](wiring.md);
pins come from `firmware/door-node/include/config.h`.

## 0. Before you start

- [X]  USB cable unplugged while wiring
- [X]  Parts on hand: ESP32 DevKit V1, BME280, 2 × HC-SR501, RGB LED (common cathode), buzzer,
  NPN (2N2222 / BC547), 2 × 330 Ω, 1 kΩ (or 10 kΩ for now), jumper wires, breadboard
- [X]  Read the pin labels on every module (clones differ; the PIR labels are under the white dome)
- [X]  Checked the E-B-C leg order of **your** transistor in its datasheet (2N2222 and BC547 differ)

## 1. Power rails

- [X]  ESP32 **VIN** → breadboard 5 V rail
- [X]  ESP32 **GND** (both pins) → breadboard GND rail
- [X]  If the breadboard rails are split in the middle, bridge them

## 2. BME280 (I2C)

- [X]  VCC → **3V3** (not 5 V)
- [X]  GND → GND rail
- [X]  SDA → **D21**
- [X]  SCL → **D22**
- [X]  6-pin version only: CSB open, SDO → GND (address 0x76)

## 3. Door PIRs (HC-SR501)

- [X]  Jumper on **H** (repeat trigger), time pot fully anticlockwise, sensitivity low
- [X]  PIR **A** (corridor side): VCC → 5 V rail, GND → GND rail, OUT → **D27**
- [X]  PIR **B** (lab side): VCC → 5 V rail, GND → GND rail, OUT → **D13**

## 4. RGB LED (status sign)

- [X]  Longest leg (cathode) → GND rail
- [X]  Red leg → **330 Ω** → **D18**
- [X]  Green leg → **330 Ω** → **D19**
- [ ]  Blue leg left unconnected (D23 empty for now)
- [ ]  No leg goes to a pin without its resistor

## 5. Buzzer (through the NPN)

- [X]  NPN base → **1 kΩ** (or 10 kΩ for now) → **D25**
- [X]  NPN emitter → GND rail
- [X]  NPN collector → buzzer −
- [X]  Buzzer + → 5 V rail

## 6. Final check before power

- [ ]  Nothing connects 5 V to an ESP32 GPIO pin
- [ ]  Every module's GND goes to the common GND rail
- [ ]  No bare leads touching each other
- [ ]  Plug in a **5 V / 2 A charger** with an A-to-C data cable

## 7. Bring-up tests (`cd firmware/bringup`, then `pio run -e <env> -t upload && pio device monitor`)

- [ ]  `i2c_scan`: prints `found 0x76` (or 0x77), `1 device(s)`
- [ ]  `bme280`: prints `chip ID 0x60` and a sensible `T=… °C  RH=… %  P=… hPa`
  (chip ID 0x58 = BMP280, no humidity)
- [ ]  `pir` (wait ~60 s after power-up for the PIRs to settle):
  - [ ]  Wave at A: `PIR A (outside) HIGH`, then `low (was HIGH for … s)`
  - [ ]  Wave at B: `PIR B (inside) HIGH`, then `low`
  - [ ]  Copied the printed hold time into `PIR_HOLD_MS` in `config.h`
- [ ]  `rgb_led`:
  - [ ]  Red step lights red, green step lights green (swap D18/D19 wires if reversed)
  - [ ]  Blue step stays dark (expected: blue not wired)
  - [ ]  Amber looks different from both green and red; if not, raise `LED_AMBER_GREEN`
    (try 120–180) and re-flash
- [ ]  `buzzer`: one chirp, then 3 beeps

## 8. Mount the door PIRs (see wiring.md, "Mounting the door PIRs")

- [ ]  Both on the door frame at ~1 m, 30–40 cm apart, A corridor side, B lab side
- [ ]  Each inside a short tube so it only sees its own half of the doorway
- [ ]  Walking **in** with `pir` prints A HIGH before B HIGH, and A drops first, then `>>> ENTER`
- [ ]  Walking **out** prints `<<< EXIT`
- [ ]  If the order is reversed, set `PIR_SWAP_AB = true` in `config.h`

## 9. Still to do (needs more 330 Ω resistors)

- [ ]  Blue leg → 330 Ω → **D23**; `rgb_led` blue step lights blue, purple shows purple
- [ ]  Fan stand-in LED: **D26** → 330 Ω → LED long leg, short leg → GND
- [ ]  `fan`: LED lit exactly while the monitor says `fan ON`
- [ ]  Later: relay + 5 V fan replace the fan LED on D26 (wiring.md, "Later, when the relay and fan arrive");
  re-check `FAN_ACTIVE_LOW` with `fan`; add the 1000 µF capacitor across the 5 V rail
