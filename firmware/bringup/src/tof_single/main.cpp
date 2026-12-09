// VL53L1X bring-up, full field of view.
// 1) Check the sensor answers and gives sane distances.
// 2) Calibrate: with the doorway EMPTY, read the 100-sample floor statistics → TOF_FLOOR_MM in config.h.
// 3) Optional: type 'o' with a white target exactly 140 mm away to run ST's offset calibration.
#include <Arduino.h>
#include <Wire.h>
#include <SparkFun_VL53L1X.h>
#include <math.h>
#include "config.h"

SFEVL53L1X tof;

static const char* statusName(uint8_t s) {
  switch (s) {
    case 0: return "valid";
    case 1: return "sigma fail (noisy)";
    case 2: return "signal fail (target too dark/far)";
    case 4: return "out of bounds";
    case 7: return "wrap-around (target beyond range)";
    default: return "other error";
  }
}

// Running stats over the last batch of valid samples.
static const int kBatch = 100;
static double sum = 0, sumSq = 0;
static uint16_t minD = 0xFFFF, maxD = 0;
static int n = 0;

static void resetStats() { sum = sumSq = 0; minD = 0xFFFF; maxD = 0; n = 0; }

static void runOffsetCalibration() {
  Serial.println("\r\nOffset calibration: target must be 140 mm away, white/grey, filling the view.");
  Serial.println("Starting in 3 s...");
  delay(3000);
  tof.stopRanging();
  tof.calibrateOffset(140);
  Serial.printf("Offset = %d mm  -> put TOF_OFFSET_MM = %d in config.h\r\n\r\n", tof.getOffset(), tof.getOffset());
  tof.startRanging();
  resetStats();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);

  Serial.println("\r\n=== VL53L1X single-zone bring-up ===");
  if (tof.begin() != 0) {  // SparkFun's begin() returns 0 on success
    Serial.println("ERROR: VL53L1X not found at 0x29. Run the i2c_scan env and check wiring.");
    while (true) delay(1000);
  }
  Serial.printf("Sensor ID 0x%04X (VL53L1X = 0xEACC)\r\n", tof.getSensorID());

  tof.setDistanceModeLong();  // floor at ~2.1 m is beyond short mode's 1.3 m
  tof.setTimingBudgetInMs(TOF_TIMING_BUDGET_MS);
  tof.setIntermeasurementPeriod(TOF_TIMING_BUDGET_MS);
  if (TOF_OFFSET_MM != 0) tof.setOffset(TOF_OFFSET_MM);
  tof.startRanging();
  Serial.printf("Long mode, %u ms budget, offset %d mm. Commands: 'o' offset calib, 'r' reset stats\r\n",
                TOF_TIMING_BUDGET_MS, tof.getOffset());
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'o') runOffsetCalibration();
    if (c == 'r') { resetStats(); Serial.println("stats reset"); }
  }

  uint32_t start = millis();
  while (!tof.checkForDataReady()) {
    if (millis() - start > 200) { Serial.println("timeout waiting for data (I2C problem?)"); return; }
    delay(1);
  }
  uint16_t d = tof.getDistance();
  uint8_t status = tof.getRangeStatus();
  tof.clearInterrupt();

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint > 200) {  // print at ~5 Hz so the monitor stays readable
    lastPrint = millis();
    bool occupied = (status == 0) && d < (TOF_FLOOR_MM - TOF_THRESHOLD_MM);
    Serial.printf("d=%4u mm  status=%u (%s)%s\r\n", d, status, statusName(status), occupied ? "  OCCUPIED" : "");
  }

  if (status != 0) return;  // invalid readings are discarded, same as the real firmware
  sum += d; sumSq += (double)d * d; n++;
  if (d < minD) minD = d;
  if (d > maxD) maxD = d;
  if (n == kBatch) {
    double mean = sum / n;
    double sd = sqrt(fmax(0.0, sumSq / n - mean * mean));
    Serial.printf("\r\n--- %d samples: mean=%.0f mm  sd=%.1f mm  min=%u  max=%u ---\r\n", n, mean, sd, minD, maxD);
    Serial.printf("If the doorway was empty: TOF_FLOOR_MM = %.0f, zone occupied below %.0f mm\r\n\r\n",
                  mean, mean - TOF_THRESHOLD_MM);
    resetStats();
  }
}
