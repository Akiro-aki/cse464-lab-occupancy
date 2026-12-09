// Wokwi model of the MQ-135 module AND the 10k/20k divider in front of GPIO34 (plan §5).
// Wokwi only has basic analog support (no resistor networks), so the chip outputs the voltage that
// the ESP32 pin would see after the divider.
//
// It runs the firmware's maths backwards (config.h / AirQuality.cpp):
//   ppm = a * (Rs/R0)^b   ->   Rs = R0 * (ppm/a)^(1/b)
//   V_AO = Vc * RL / (Rs + RL)        (sensor + module load resistor form a divider)
//   V_pin = V_AO / 1.5                (our 10k/20k divider)
// So with the same RL and R0 as config.h, the bring-up sketch should print back the slider value
// (apart from the BME280 temperature/humidity correction, which this model doesn't apply).
//
// Attributes (set them in diagram.json "attrs" to match config.h):
//   rlKohm (1.0) = MQ_RL_KOHM, r0Kohm (20.0) = MQ_R0_KOHM,
//   voltScale (1.0) = fudge factor in case Wokwi's ESP32 ADC scaling differs; see sim/wokwi/README.md.
#include "wokwi-api.h"

#ifdef CHIP_FREESTANDING
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#endif

#define CURVE_A       116.6020682  // same constants as config.h (from the MQ135 library)
#define CURVE_B      -2.769034857
#define VC_VOLTS      5.0
#define DIVIDER_RATIO 1.5
#define LN2           0.69314718055994530942

typedef struct {
  pin_t aout;
  uint32_t ppm, rlKohm, r0Kohm, voltScale;
  timer_t timer;
} chip_state_t;

static chip_state_t chip;

// Natural log and exp written out by hand, so the chip needs no maths library when built locally.
// ln(x): write x = m * 2^k with m in [1,2), then ln(m) = 2*atanh((m-1)/(m+1)) as a fast-converging series.
static double lnApprox(double x) {
  if (x <= 0.0) return -1e300;
  int k = 0;
  while (x >= 2.0) { x /= 2.0; k++; }
  while (x < 1.0) { x *= 2.0; k--; }
  double s = (x - 1.0) / (x + 1.0), s2 = s * s, term = s, sum = 0.0;
  for (int n = 1; n < 40; n += 2) { sum += term / n; term *= s2; }
  return 2.0 * sum + k * LN2;
}

// exp(y): y = k*ln2 + r with |r| <= ln2/2, Taylor series for e^r, then multiply by 2^k.
static double expApprox(double y) {
  int k = (int)(y / LN2 + (y >= 0 ? 0.5 : -0.5));
  double r = y - k * LN2, term = 1.0, sum = 1.0;
  for (int n = 1; n < 25; n++) { term *= r / n; sum += term; }
  while (k > 0) { sum *= 2.0; k--; }
  while (k < 0) { sum /= 2.0; k++; }
  return sum;
}

static void update(void *user_data) {
  (void)user_data;
  double ppm = attr_read_float(chip.ppm);
  double rl = attr_read_float(chip.rlKohm);
  double r0 = attr_read_float(chip.r0Kohm);
  double rs = r0 * expApprox(lnApprox(ppm / CURVE_A) / CURVE_B);  // (ppm/a)^(1/b)
  double vAo = VC_VOLTS * rl / (rs + rl);
  double vPin = vAo / DIVIDER_RATIO * attr_read_float(chip.voltScale);
  pin_dac_write(chip.aout, (float)vPin);
}

void chip_init(void) {
  chip.ppm = attr_init_float("ppm", 420.0f);  // fresh outdoor air
  chip.rlKohm = attr_init_float("rlKohm", 1.0f);
  chip.r0Kohm = attr_init_float("r0Kohm", 20.0f);
  chip.voltScale = attr_init_float("voltScale", 1.0f);
  chip.aout = pin_init("AOUT", ANALOG);
  pin_init("VCC", INPUT);
  pin_init("GND", INPUT);

  const timer_config_t timer_config = { .user_data = &chip, .callback = update };
  chip.timer = timer_init(&timer_config);
  timer_start(chip.timer, 100000, true);  // re-read the slider every 100 ms
  update(&chip);
}
