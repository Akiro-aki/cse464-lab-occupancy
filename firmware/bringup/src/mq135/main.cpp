// MQ-135 bring-up and R0 calibration (plan §6.6).
// Chain: GPIO34 millivolts -> x1.5 divider -> module AO volts -> Rs -> ppm index.
// Calibrate R0 OUTDOORS (or by an open window) after the heater has run for hours:
// the "R0 if this is fresh air" column converges to the value for MQ_R0_KOHM in config.h.
// The BME280 is optional: if found, Rs is temperature/humidity corrected, like in the real firmware.
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include "AirQuality.h"
#include "config.h"

Adafruit_BME280 bme;
bool haveBme = false;

// Average many samples: the ESP32 ADC is noisy (±20 mV is normal).
static uint32_t readPinMilliVolts() {
  uint32_t sum = 0;
  for (int i = 0; i < 32; i++) { sum += analogReadMilliVolts(PIN_MQ135); delayMicroseconds(200); }
  return sum / 32;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  analogSetPinAttenuation(PIN_MQ135, ADC_11db);  // 0–~3.1 V usable range
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  haveBme = bme.begin(0x76, &Wire) || bme.begin(0x77, &Wire);

  Serial.println("\r\n=== MQ-135 bring-up ===");
  Serial.printf("GPIO%d, divider x%.2f, RL=%.1f kOhm (CHECK the resistor on your module), R0=%.1f kOhm\r\n",
                PIN_MQ135, MQ_DIVIDER_RATIO, MQ_RL_KOHM, MQ_R0_KOHM);
  Serial.printf("BME280 %s\r\n", haveBme ? "found: using T/RH correction" : "not found: no correction");
  Serial.println("Readings drift for the first minutes of heating; ignore them until stable.\r\n");
}

void loop() {
  static uint32_t samples = 0;
  static double r0Sum = 0;

  uint32_t mv = readPinMilliVolts();
  float vAo = mv / 1000.0f * MQ_DIVIDER_RATIO;
  float rs = aq::sensorResistanceKohm(vAo, MQ_RL_KOHM, MQ_VC_VOLTS);

  float t = NAN, rh = NAN, factor = 1.0f;
  if (haveBme) {
    t = bme.readTemperature();
    rh = bme.readHumidity();
    factor = aq::correctionFactor(t, rh);
  }
  float rsCorr = rs / factor;
  float ppm = aq::ppmFromRs(rsCorr, MQ_R0_KOHM, MQ_CURVE_A, MQ_CURVE_B);
  float r0Here = aq::r0FromRs(rsCorr, MQ_CLEAN_AIR_PPM, MQ_CURVE_A, MQ_CURVE_B);
  if (r0Here > 0) { r0Sum += r0Here; samples++; }

  Serial.printf("pin=%4u mV  AO=%.3f V  Rs=%6.2f kOhm", mv, vAo, rs);
  if (haveBme) Serial.printf("  (T=%.1f RH=%.0f corr=%.3f)", t, rh, factor);
  Serial.printf("  index=%5.0f ppm  | R0 if this is fresh air: %.2f kOhm (avg of %lu: %.2f)\r\n", ppm, r0Here,
                (unsigned long)samples, samples ? r0Sum / samples : 0.0);

  if (mv > 3100) Serial.println("  WARNING: near ADC limit. Is the divider fitted? Never feed 5 V to GPIO34.");
  if (mv < 30) Serial.println("  WARNING: ~0 V. Check AO wire, divider, and that the heater has 5 V.");
  delay(2000);
}
