# Component list: prices and store links

Shopping list for one door node, taken from plan §4 (`Lab_Occupancy_IoT_Project_Plan.md`).
If this file and the plan ever disagree, the plan wins.

- Prices are in **EGP**, as listed on **2 Dec 2026** and re-checked on **11 Dec 2026**
  (Electra product pages; Makers through search results, because its site refused the automated check).
- **OOS** = the page showed out of stock or sold out when checked. *est.* = no price on the page, so the figure is an estimate.
- Stock and prices change quickly. **Re-check every link before ordering.**
- Stores: [Makers Electronics](https://makerselectronics.com/) and [Electra Store](https://electra.store/). Both deliver across Egypt.

## 1. Door node (recommended build)

"Buy here" is the cheaper store that had it in stock, unless the cheaper part has a technical drawback (see Notes).

| # | Part | Qty | Unit (EGP) | Line total | Buy here | Alternative |
|---|---|---|---|---|---|---|
| 1 | ESP32 dev board, 30-pin (WROOM-32). Bought: DevKit V1, CP2102, USB-C | 1 | 320 | 320 | [Electra: ESP32 30-pin Micro-USB](https://electra.store/products/esp32-development-board-wifi-and-bluetooth-30-pin-micro-usb) | [Makers: ESP32 30-pin CP2102](https://makerselectronics.com/esp32-boards-egypt/) (325) |
| 3 | BME280 temp / humidity / pressure (I2C) | 1 | 285 | 285 | [Makers: HW-611 BME280](https://makerselectronics.com/product/hw-611-bme280-i2c-pressure-humidity-temperature-sensor-module/) | [Electra: SHILLEHTEK BME280](https://electra.store/products/shillehtek-bme280-barometric-pressure-temperature-sensor) (275, OOS) |
| 4 | PIR motion sensor HC-SR501 (door zones A and B) | 2 | 50 | 100 | [Makers: SR501 PIR](https://makerselectronics.com/product/pir-sensor-sr501) | [Electra: HC-SR501](https://electra.store/products/pir-motion-sensor-module-hc-sr501) (60) |
| 5 | RGB LED, 5 mm clear, 4-pin common cathode (status sign; replaced the WS2812 ring, 85, on 2026-12-12) | 1 | ~5 (*est.*) | ~5 | Any store | — |
| 6 | Active buzzer 3–24 V, 95 dB | 1 | 22 | 22 | [Makers: SFM-27](https://makerselectronics.com/product/sfm-27-piezo-buzzer-alarm-3-24vdc-95db-30x15mm/) | [Electra: 5 V magnetic buzzer](https://electra.store/products/magnetic-buzzer-5v-12mm-2-pin) (8, quieter) |
| 7 | 1-channel relay module (fan switch; until it is fitted, a stand-in LED on GPIO26) | 1 | 50 | 50 | [Makers: RM1V 5/12/24 V](https://makerselectronics.com/product/rm1v-relay-module-1-ch-5v-12v-24v/) | [Electra: 1-ch 5 V 10 A low-level](https://electra.store/products/relay-module-5v-10a-1channel-low-level-trigger) (40) |
| 8 | 5 V DC fan, 50×50 mm | 1 | ~75 | 75 | [Makers: DC fan 5 V 0.2 A](https://makerselectronics.com/product/dc-fan-5v-5x5cm) (*est.*) | [Electra: fan 5 V 5×5 cm](https://electra.store/products/fan-5v-5x5cm-2) (75, OOS) |
| 9 | INA219 current sensor (I2C, energy test) | 1 | 110 | 110 | [Makers: INA219](https://makerselectronics.com/product/ina219-dc-current-measurement-sensor/) | [Electra: current sensors](https://electra.store/categories/current-sensors) (110, OOS) |
| 10 | Breadboard, 830 points | 2 | 35 | 70 | [Makers: 830 split rails](https://makerselectronics.com/product/breadboard-830-point-splitted-power/) | [Electra: GL-12 830](https://electra.store/products/breadboard-gl-12) (*est.*) |
| 11 | Jumper wires: 65-pc M-M kit + ~40 M-F/F-F | 1 set | 40 + 30 | 70 | [Makers: 65-pc kit](https://makerselectronics.com/product/jumper-wires-for-breadboard-arduino-65-pcs/) + [single wires, 0.75 each](https://makerselectronics.com/product-category/wires-cables-heat-shrink/wires/) | [Electra: 140-pc kit](https://electra.store/products/140-pcs-breadboard-jumper-wire-kit) (55) |
| 12 | Small parts (see §3) | — | — | ~40 | Any store | — |
| | **Subtotal: door node** | | | **1,147** | | |

## 2. Battery and energy experiment (R10)

| # | Part | Qty | Unit (EGP) | Line total | Buy here | Alternative |
|---|---|---|---|---|---|---|
| 13 | 18650 Li-ion cell (3000 mAh class) | 1 | ~120 (*est.*) | ~120 | [Electra: batteries](https://electra.store/products?category=batteries-accessories) | [Makers: batteries & chargers](https://makerselectronics.com/product-category/batteries-chargers-connectors-holders/) |
| 14 | TP4056 Type-C charger **with 5 V boost** | 1 | 110 | 110 | [Electra: TP4056 + boost](https://www.electra.store/products/tp4056-18650-li-ion-usb-type-c-battery-charger-module-with-boost-converter) | [Makers: TP4056 Type-C](https://makerselectronics.com/product/tp4056-type-c-lithium-battery-chargi/) (OOS, no boost) |
| 15 | 18650 holder | 1 | 11 | 11 | [Electra: 2-slot holder](https://electra.store/product/2-way-18650-battery-holder) | Makers battery category |
| | **Subtotal: battery / energy test** | | | **~241** | | |

Only need to charge the cell, not power the ESP32 from it? The plain
[Electra TP4056 Type-C 1 A with protection](https://electra.store/products/tp4056-lithium-battery-charging-board-module-type-c-1a-with-battery-protection) is 20 EGP.

## 3. Small parts (any store, a few EGP each)

| Part | Qty | Used for |
|---|---|---|
| NPN transistor (2N2222 or BC547) | 1 | Drives the buzzer |
| 1 kΩ resistor | 1 | Transistor base |
| 220 Ω resistor | 2 | RGB LED red leg; fan stand-in LED |
| 5 mm LED, any colour | 1 | Stand-in for the fan on GPIO26 until the relay and fan are fitted |
| 100 Ω resistor | 2 | RGB LED green and blue legs |
| 1000 µF / 10 V electrolytic capacitor | 1 | Across the 5 V rail (fan surge, Wi-Fi peaks on USB power) |
| Short tubes (~5 cm PVC pipe or rolled black card) | 2 | Narrow each PIR's view to its half of the doorway |
| Tape or small bracket | — | Mount the PIRs on the door frame |
| 5 V / 2 A USB adapter + cable | 1 | Power (most teams already have one; not in the total) |

## 4. Total

| | EGP |
|---|---|
| Door node | 1,147 |
| Battery / energy test | ~241 |
| **Total (recommended build)** | **≈ 1,388** |
| Per person, team of 5 | ≈ 278 |
| Per person, team of 4 | ≈ 347 |

**Not included:** delivery fees (Electra showed free shipping over 3,000 EGP) and the USB adapter.

**Recommended spares (not in the total):** 1 × ESP32 (+320) and 1 × HC-SR501 PIR (+50).

**Optional, not recommended:** [Raspberry Pi 4 8 GB at Makers, 10,500 EGP](https://makerselectronics.com/product/raspberry-pi-4-computer-model-b/).
A team member's laptop running Docker does the same job for the back end.

### Cheaper options

| Change | Saving | Trade-off |
|---|---|---|
| Electra relay instead of RM1V | −10 | Low-level trigger; may need an NPN transistor to switch reliably from 3.3 V |
| Small 5 V buzzer instead of SFM-27 | −14 | Quieter |
| One breadboard instead of two | −35 | Tighter layout |
| **All three above (budget build)** | **≈ 1,329 total** | ≈ 266 EGP each for 5 people |
| Skip the battery parts, power from USB and calculate battery life from measured current | −241 | Weaker energy section (R10 still only needs measured current + an estimate) |

## 5. Notes before you order

- **Don't drop the BME280.** It is the only sensor on a digital bus (I2C), which R1 and handout Figure 1 require.
- **MQ-135 dropped (2026-12-12).** The node has no air-quality sensor now. It was the only analog (ADC) sensor, which handout Figure 1 shows, so check with the instructor (plan §4.6).
- **HC-SR501:** jumper on H, time pot fully anticlockwise, sensitivity low; give it ~60 s to settle after power-up.

Full details: plan §4 (parts), §5 (wiring and pins), `docs/wiring.md`.
