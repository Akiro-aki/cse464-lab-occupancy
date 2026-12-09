// BME280 bring-up: temperature (°C), relative humidity (%RH), pressure (hPa) every 2 s.
// Also detects the common trap of a BMP280 sold as a "BME280" (same board, no humidity sensor).
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include "config.h"

Adafruit_BME280 bme;

static int readChipId(uint8_t addr) {
  Wire.beginTransmission(addr);
  Wire.write(0xD0);  // chip-ID register
  if (Wire.endTransmission() != 0) return -1;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  Serial.println("\r\n=== BME280 bring-up ===");

  uint8_t addr = 0;
  for (uint8_t a : {0x76, 0x77}) {
    int id = readChipId(a);
    if (id < 0) continue;
    Serial.printf("Device at 0x%02X, chip ID 0x%02X ", a, id);
    if (id == 0x60) Serial.println("(BME280, good)");
    else if (id == 0x58) Serial.println("(BMP280! no humidity: this board is mislabelled)");
    else Serial.println("(unexpected)");
    if (id == 0x60) addr = a;
  }
  if (addr == 0 || !bme.begin(addr, &Wire)) {
    Serial.println("ERROR: no BME280 found. Run i2c_scan; check 3V3 (not 5 V on bare chips).");
    while (true) delay(1000);
  }
  // Forced mode, x1 oversampling: one fresh reading per request and no self-heating between reads.
  bme.setSampling(Adafruit_BME280::MODE_FORCED, Adafruit_BME280::SAMPLING_X1, Adafruit_BME280::SAMPLING_X1,
                  Adafruit_BME280::SAMPLING_X1, Adafruit_BME280::FILTER_OFF);
  Serial.printf("Using address 0x%02X. Compare with a reference thermometer and note the offset.\r\n", addr);
}

void loop() {
  bme.takeForcedMeasurement();
  float t = bme.readTemperature();
  float rh = bme.readHumidity();
  float p = bme.readPressure() / 100.0f;  // Pa -> hPa
  bool sane = t > -10 && t < 60 && rh >= 0 && rh <= 100 && p > 800 && p < 1100;
  Serial.printf("T=%.2f °C  RH=%.1f %%  P=%.1f hPa%s\r\n", t, rh, p, sane ? "" : "   <-- out of range, check wiring");
  delay(2000);
}
