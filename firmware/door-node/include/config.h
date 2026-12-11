// config.h: the ONE place for pins, calibration constants, thresholds and topic names.
// Values come from Lab_Occupancy_IoT_Project_Plan.md; if you change one, update the plan too.
// Pure C++ (no Arduino includes) so the bring-up sketches and native tests can share it.
#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------------
// Pin map (plan §5)
// ---------------------------------------------------------------------------
constexpr int PIN_I2C_SDA = 21;
constexpr int PIN_I2C_SCL = 22;
constexpr uint32_t I2C_CLOCK_HZ = 400000;  // the BME280 handles 400 kHz

// Door counting with two PIRs one after the other (plan §4.6, §6.3): A sees the outside half of the
// doorway, B the inside half. Both are RTC-capable pins, so either can wake the chip from deep sleep (ext1).
constexpr int PIN_PIR_A  = 27;  // outside
constexpr int PIN_PIR_B  = 13;  // inside (not a strapping pin, no boot-time output)
constexpr int PIN_MQ135  = 34;  // ADC1 only: ADC2 pins stop working once Wi-Fi is on
constexpr int PIN_LED    = 18;  // WS2812 DIN through 330 Ω
constexpr int PIN_BUZZER = 25;  // NPN base through 1 kΩ, buzzer on the low side
constexpr int PIN_RELAY  = 26;  // relay module IN

// ---------------------------------------------------------------------------
// Door counting with two PIRs (plan §6.3)
// ---------------------------------------------------------------------------
// HC-SR501 settings: jumper on "H" (repeat trigger: OUT stays HIGH while there is motion) and the time pot
// fully anticlockwise. PIR_HOLD_MS is how long OUT stays HIGH after the last motion: measure it with the
// pir bring-up env ("OUT was HIGH for ... s" after a quick wave) and write the value here.
constexpr uint32_t PIR_HOLD_MS = 3000;
// If walking IN shows B before A in the pir bring-up env, the sensors are swapped: set this to true.
constexpr bool     PIR_SWAP_AB = false;
// The PIR pins are read every DOOR_SAMPLE_PERIOD_MS. A zone only counts as occupied after
// DOOR_DEBOUNCE_SAMPLES HIGH readings in a row (filters short glitches on the wire).
constexpr uint32_t DOOR_SAMPLE_PERIOD_MS   = 20;
constexpr uint8_t  DOOR_DEBOUNCE_SAMPLES   = 2;
// A half-finished crossing is abandoned after this long in one state. A PIR keeps OUT HIGH for
// PIR_HOLD_MS after the person has gone, so a normal crossing sits in the "A+B" state for about that
// long: the timeout must be clearly longer, or real crossings would be thrown away.
constexpr uint32_t DOOR_CROSSING_TIMEOUT_MS = 8000;
static_assert(DOOR_CROSSING_TIMEOUT_MS > PIR_HOLD_MS + 2000,
              "DOOR_CROSSING_TIMEOUT_MS must be longer than the PIR hold time plus a walking margin");

// ---------------------------------------------------------------------------
// MQ-135 air-quality index (plan §6.6). This is an approximate CO2-equivalent, NOT true CO2 ppm.
// ---------------------------------------------------------------------------
constexpr float MQ_DIVIDER_RATIO = 1.5f;   // 10k (top) / 20k (bottom): V_AO = V_pin * (30/20)
constexpr float MQ_VC_VOLTS      = 5.0f;   // module supply
// Load resistor ON THE MODULE: read the SMD code near the pot. "102" = 1 kΩ, "103" = 10 kΩ.
constexpr float MQ_RL_KOHM       = 1.0f;
// R0 = sensor resistance in fresh outdoor air (~420 ppm). Get it from the mq135 bring-up env
// after >= several hours of preheat. The placeholder below WILL give wrong ppm until replaced.
constexpr float MQ_R0_KOHM       = 20.0f;
constexpr float MQ_CURVE_A       = 116.6020682f;  // curve fit from the open-source MQ135 library
constexpr float MQ_CURVE_B       = -2.769034857f;
constexpr float MQ_CLEAN_AIR_PPM = 420.0f;

// ---------------------------------------------------------------------------
// Actuators
// ---------------------------------------------------------------------------
constexpr uint8_t LED_COUNT      = 16;
constexpr uint8_t LED_BRIGHTNESS = 77;     // ~30% of 255 keeps the ring under ~300 mA (plan §5)
// Many cheap relay modules switch ON when IN is pulled LOW. Check yours with the relay bring-up env.
constexpr bool    RELAY_ACTIVE_LOW = false;

// ---------------------------------------------------------------------------
// Rules (plan §6.4 sign, §8.3 ventilation)
// ---------------------------------------------------------------------------
constexpr int      CAPACITY_DEFAULT      = 25;     // until the dashboard sends cmd/capacity
constexpr float    SIGN_AMBER_FRACTION   = 0.8f;   // amber from 80% of capacity, red at 100%
constexpr uint32_t ENV_PERIOD_MS         = 10000;  // envTask period (plan §6.2)
// Fan: on when hotter than FAN_HOT_C AND count > FAN_BUSY_PERCENT % of capacity; off below FAN_HOT_OFF_C
// OR when the count drops to that percentage or less. The 1 °C gap stops the fan flapping.
// These are DEFAULTS: staff can change the temperature and the percentage per lab from the dashboard
// (retained cmd/fan_rule {"on_c":28,"busy_pct":80}; busy_pct 0 = temperature only). The node keeps the
// gap: off at on_c - (FAN_HOT_C - FAN_HOT_OFF_C).
constexpr float    FAN_HOT_C             = 28.0f;
constexpr float    FAN_HOT_OFF_C         = 27.0f;
constexpr int      FAN_BUSY_PERCENT      = 80;
// R8(c) "no motion for 10 min -> count = 0" was dropped (2026-12-11): the door PIRs can't see people
// sitting inside. Count drift is fixed by the dashboard's Reset button and a nightly reset from Node-RED.

// ---------------------------------------------------------------------------
// Simulation-only controls (sim/wokwi, lab_demo sketch). Free pins on the real board (plan §5).
// ---------------------------------------------------------------------------
constexpr int PIN_SIM_ENTER    = 32;  // pushbutton to GND: one person walks in
constexpr int PIN_SIM_EXIT     = 33;  // pushbutton to GND: one person walks out
constexpr int PIN_SIM_CAPACITY = 35;  // slide potentiometer (ADC1, input-only pin)
constexpr int SIM_CAPACITY_MAX = 40;  // slider range is 1..40 people
