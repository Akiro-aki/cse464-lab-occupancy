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
constexpr uint32_t I2C_CLOCK_HZ = 400000;  // VL53L1X and BME280 both handle 400 kHz

constexpr int PIN_PIR    = 27;  // RTC-capable, so it can wake the chip from deep sleep (ext0)
constexpr int PIN_MQ135  = 34;  // ADC1 only: ADC2 pins stop working once Wi-Fi is on
constexpr int PIN_LED    = 18;  // WS2812 DIN through 330 Ω
constexpr int PIN_BUZZER = 25;  // NPN base through 1 kΩ, buzzer on the low side
constexpr int PIN_RELAY  = 26;  // relay module IN

// ---------------------------------------------------------------------------
// VL53L1X time-of-flight (plan §6.3, §6.6)
// ---------------------------------------------------------------------------
// Floor distance = mean of 100 samples in the empty doorway (run the tof_single bring-up env).
constexpr uint16_t TOF_FLOOR_MM     = 2100;
// A zone is "occupied" when distance < TOF_FLOOR_MM - TOF_THRESHOLD_MM (plan: ~600 mm margin).
constexpr uint16_t TOF_THRESHOLD_MM = 600;
// Offset from the built-in calibration ('o' command in tof_single). 0 = not calibrated.
constexpr int16_t  TOF_OFFSET_MM    = 0;
// Long mode needs at least 33 ms per measurement; two zones alternate → ~14 Hz each.
constexpr uint16_t TOF_TIMING_BUDGET_MS = 33;
// Two-zone ROI: 8 SPADs wide x 16 tall, centres from ST's people-counting reference.
// NOTE: SparkFun's setROI() forces the centre to 199 for any ROI > 10 SPADs, so the centre register (0x007F)
// must be written separately after setROI(). See setRoiCenter() in the tof_two_zone bring-up sketch.
constexpr uint8_t  TOF_ROI_WIDTH    = 8;
constexpr uint8_t  TOF_ROI_HEIGHT   = 16;
constexpr uint8_t  TOF_CENTER_A     = 167;  // zone A = outside half of the doorway
constexpr uint8_t  TOF_CENTER_B     = 231;  // zone B = inside half
// If walking IN shows B before A in tof_two_zone, the sensor is rotated 180°: set this to true.
constexpr bool     TOF_SWAP_ZONES   = false;
// Crossing state machine (plan §6.3): a zone only counts as occupied after this many samples in a row,
// and any half-finished crossing is abandoned after this long in one state.
constexpr uint8_t  TOF_DEBOUNCE_SAMPLES     = 2;
constexpr uint32_t TOF_CROSSING_TIMEOUT_MS  = 3000;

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
// Fan: on when hotter than FAN_HOT_C AND count > 80% of capacity; off below FAN_HOT_OFF_C OR when
// count drops to 80% or less. The 1 °C gap stops the fan flapping around one temperature.
constexpr float    FAN_HOT_C             = 28.0f;
constexpr float    FAN_HOT_OFF_C         = 27.0f;
constexpr uint32_t NO_MOTION_RESET_MS    = 10UL * 60 * 1000;  // R8(c): no PIR motion for 10 min -> count = 0

// ---------------------------------------------------------------------------
// Simulation-only controls (sim/wokwi, lab_demo sketch). Free pins on the real board (plan §5).
// ---------------------------------------------------------------------------
constexpr int PIN_SIM_ENTER    = 32;  // pushbutton to GND: one person walks in
constexpr int PIN_SIM_EXIT     = 33;  // pushbutton to GND: one person walks out
constexpr int PIN_SIM_CAPACITY = 35;  // slide potentiometer (ADC1, input-only pin)
constexpr int SIM_CAPACITY_MAX = 40;  // slider range is 1..40 people
