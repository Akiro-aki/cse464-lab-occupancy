// I2C scanner: run this FIRST after wiring. If a sensor isn't listed here, no library will find it.
#include <Arduino.h>
#include <Wire.h>
#include "config.h"

static const char* guessName(uint8_t addr) {
  switch (addr) {
    case 0x29: return "VL53L1X / VL53L0X (ToF)";
    case 0x76: case 0x77: return "BME280 / BMP280";
    case 0x40: case 0x41: case 0x44: case 0x45: return "INA219 (power meter)";
    default: return "unknown";
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);  // scan slowly: long jumper wires tolerate 100 kHz better
  Serial.printf("\r\nI2C scan on SDA=%d SCL=%d\r\n", PIN_I2C_SDA, PIN_I2C_SCL);
}

void loop() {
  int found = 0;
  for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  found 0x%02X  %s\r\n", addr, guessName(addr));
      found++;
    }
  }
  if (found == 0) Serial.println("  nothing found: check 3V3, GND, and that SDA/SCL aren't swapped");
  Serial.printf("scan done, %d device(s). Rescanning in 5 s...\r\n\r\n", found);
  delay(5000);
}
