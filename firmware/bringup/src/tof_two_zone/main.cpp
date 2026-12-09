// VL53L1X two-zone ROI test: the exact sensing the counter uses.
// Zone A (outside half) and zone B (inside half) are measured one after the other by moving the
// region of interest across the 16x16 SPAD array. Walk IN slowly: you should see A light up first,
// then A+B, then B. If B comes first, set TOF_SWAP_ZONES = true in config.h (sensor is rotated).
#include <Arduino.h>
#include <Wire.h>
#include <SparkFun_VL53L1X.h>
#include "config.h"

SFEVL53L1X tof;

// Gotcha: SparkFun's setROI() (copied from ST's driver) silently replaces the centre with 199 (the middle)
// whenever the ROI is wider or taller than 10 SPADs, and our zones are 8x16. Both "zones" would then
// look at the same spot and direction detection could never work. ST's people-counting code writes the
// centre register separately after setting the size, and so do we.
static void setRoiCenter(uint8_t center) {
  const uint16_t kRoiCentreRegister = 0x007F;  // ST name: ROI_CONFIG__USER_ROI_CENTRE_SPAD (16-bit address)
  Wire.beginTransmission(0x29);
  Wire.write(kRoiCentreRegister >> 8);
  Wire.write(kRoiCentreRegister & 0xFF);
  Wire.write(center);
  Wire.endTransmission();
}

// Single-shot per zone: set ROI, range once, stop. Slower than continuous ranging, but every reading
// is guaranteed to belong to the ROI we just set (switching ROI mid-stream can mix zones).
static bool readZone(uint8_t center, uint16_t& mm, uint8_t& status) {
  tof.setROI(TOF_ROI_WIDTH, TOF_ROI_HEIGHT, center);  // sets the size (and a centre that may be overridden)
  setRoiCenter(center);                                // the centre we actually want
  tof.startRanging();
  uint32_t start = millis();
  while (!tof.checkForDataReady()) {
    if (millis() - start > 200) { tof.stopRanging(); return false; }
    delay(1);
  }
  mm = tof.getDistance();
  status = tof.getRangeStatus();
  tof.clearInterrupt();
  tof.stopRanging();
  return true;
}

static bool occupied(uint16_t mm, uint8_t status) {
  return status == 0 && mm < (TOF_FLOOR_MM - TOF_THRESHOLD_MM);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);

  Serial.println("\r\n=== VL53L1X two-zone ROI test ===");
  if (tof.begin() != 0) {
    Serial.println("ERROR: VL53L1X not found. Run i2c_scan first.");
    while (true) delay(1000);
  }
  tof.setDistanceModeLong();
  tof.setTimingBudgetInMs(TOF_TIMING_BUDGET_MS);
  tof.setIntermeasurementPeriod(TOF_TIMING_BUDGET_MS);
  if (TOF_OFFSET_MM != 0) tof.setOffset(TOF_OFFSET_MM);
  Serial.printf("ROI %ux%u, centres A=%u B=%u%s, occupied below %u mm\r\n", TOF_ROI_WIDTH, TOF_ROI_HEIGHT,
                TOF_CENTER_A, TOF_CENTER_B, TOF_SWAP_ZONES ? " (swapped)" : "",
                TOF_FLOOR_MM - TOF_THRESHOLD_MM);
}

void loop() {
  const uint8_t centerA = TOF_SWAP_ZONES ? TOF_CENTER_B : TOF_CENTER_A;
  const uint8_t centerB = TOF_SWAP_ZONES ? TOF_CENTER_A : TOF_CENTER_B;
  uint16_t a = 0, b = 0;
  uint8_t sa = 255, sb = 255;
  bool okA = readZone(centerA, a, sa);
  bool okB = readZone(centerB, b, sb);
  if (!okA || !okB) { Serial.println("timeout reading a zone (I2C problem?)"); return; }

  bool oa = occupied(a, sa), ob = occupied(b, sb);

  // Measure the real sample rate: this is what the debounce and timeout are tuned against.
  static uint32_t pairs = 0, rateStart = millis();
  pairs++;
  static float hz = 0;
  if (millis() - rateStart >= 2000) { hz = pairs * 1000.0f / (millis() - rateStart); pairs = 0; rateStart = millis(); }

  // Print every sample while someone is in view, otherwise only twice a second.
  static uint32_t lastPrint = 0;
  static bool wasActive = false;
  bool active = oa || ob;
  if (active || wasActive || millis() - lastPrint > 500) {
    lastPrint = millis();
    Serial.printf("A: %4u mm s%u [%c]   B: %4u mm s%u [%c]   %.1f Hz/zone\r\n",
                  a, sa, oa ? 'X' : ' ', b, sb, ob ? 'X' : ' ', hz);
  }
  wasActive = active;
}
