#include "AirQuality.h"
#include <math.h>

namespace aq {

float sensorResistanceKohm(float vAoVolts, float rlKohm, float vcVolts) {
  // Below ~10 mV the division explodes and the reading is noise anyway.
  if (vAoVolts < 0.01f || vAoVolts >= vcVolts) return -1.0f;
  return rlKohm * (vcVolts - vAoVolts) / vAoVolts;
}

float correctionFactor(float tempC, float rhPercent) {
  // Constants copied from the MQ135 library (G. Krocker), which fit the datasheet's T/RH curves.
  if (tempC < 20.0f) {
    return 0.00035f * tempC * tempC - 0.02718f * tempC + 1.39538f - (rhPercent - 33.0f) * 0.0018f;
  }
  return -0.003333333f * tempC - 0.001923077f * rhPercent + 1.130128205f;
}

float ppmFromRs(float rsKohm, float r0Kohm, float a, float b) {
  if (rsKohm <= 0.0f || r0Kohm <= 0.0f) return -1.0f;
  return a * powf(rsKohm / r0Kohm, b);
}

float r0FromRs(float rsKohm, float refPpm, float a, float b) {
  if (rsKohm <= 0.0f || refPpm <= 0.0f) return -1.0f;
  return rsKohm * powf(a / refPpm, 1.0f / b);
}

}  // namespace aq
