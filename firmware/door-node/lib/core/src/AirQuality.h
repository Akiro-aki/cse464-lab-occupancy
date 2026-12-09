// MQ-135 maths: voltage -> sensor resistance -> approximate CO2-equivalent index.
// Pure C++ so it can be unit-tested on the laptop and shared with the bring-up sketch.
#pragma once

namespace aq {

// Rs from the module's AO voltage. The sensor and the module's load resistor RL form a divider
// across Vc: V_AO = Vc * RL / (Rs + RL), so Rs = RL * (Vc - V_AO) / V_AO.
// Returns a negative value if the voltage is unusable (wire off / sensor dead).
float sensorResistanceKohm(float vAoVolts, float rlKohm, float vcVolts);

// Temperature/humidity correction from the MQ135 Arduino library (datasheet curve fit).
// Divide Rs by this factor before converting to ppm.
float correctionFactor(float tempC, float rhPercent);

// ppm ≈ a * (Rs/R0)^b
float ppmFromRs(float rsKohm, float r0Kohm, float a, float b);

// Inverse of the above: the R0 that would make the current Rs read `refPpm` (fresh air calibration).
float r0FromRs(float rsKohm, float refPpm, float a, float b);

}  // namespace aq
