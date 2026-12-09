// Wokwi model of the Bosch BME280 (temperature / humidity / pressure) on I2C address 0x76.
//
// The Adafruit library reads raw ADC values and converts them using factory calibration coefficients,
// exactly as on real hardware. So this model:
//   1. publishes a fixed set of calibration coefficients (the example values from Bosch's datasheet),
//   2. when a measurement is triggered, searches for the raw ADC values that the datasheet's
//      compensation formulas turn back into the slider values (binary search: the formulas are monotonic).
// Also modelled: chip ID 0x60, soft reset, forced vs normal mode, and "skipped" oversampling (reads 0x80000,
// which the library turns into NAN). BME280 I2C writes are (register, value) pairs; reads auto-increment.
#include "wokwi-api.h"

#ifdef CHIP_FREESTANDING
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#endif

#define I2C_ADDRESS   0x76
#define REG_CHIP_ID   0xD0
#define REG_RESET     0xE0
#define REG_CTRL_HUM  0xF2
#define REG_STATUS    0xF3
#define REG_CTRL_MEAS 0xF4
#define REG_CONFIG    0xF5
#define REG_PRESS_MSB 0xF7  // F7..F9 pressure, FA..FC temperature, FD..FE humidity

// Datasheet example calibration (Bosch BME280/BMP280 datasheet worked example); H values are typical.
static const uint16_t T1 = 27504; static const int16_t T2 = 26435, T3 = -1000;
static const uint16_t P1 = 36477; static const int16_t P2 = -10685, P3 = 3024, P4 = 2855, P5 = 140,
                                                      P6 = -7, P7 = 15500, P8 = -14600, P9 = 6000;
static const uint8_t H1 = 75; static const int16_t H2 = 370; static const uint8_t H3 = 0;
static const int16_t H4 = 313, H5 = 50; static const int8_t H6 = 30;

typedef struct {
  uint8_t regs[256];
  uint8_t pointer;
  bool expectRegister;  // writes alternate: register address, then value
  uint32_t temperature, humidity, pressure;  // attribute handles
} chip_state_t;

static chip_state_t chip;

// ---- Datasheet compensation formulas (floating-point version, section 8.1) ----
static double tFineFromAdc(int32_t adcT) {
  double v1 = (adcT / 16384.0 - T1 / 1024.0) * T2;
  double v2 = (adcT / 131072.0 - T1 / 8192.0) * (adcT / 131072.0 - T1 / 8192.0) * T3;
  return v1 + v2;
}

static double pressurePa(int32_t adcP, double tFine) {
  double v1 = tFine / 2.0 - 64000.0;
  double v2 = v1 * v1 * P6 / 32768.0;
  v2 = v2 + v1 * P5 * 2.0;
  v2 = v2 / 4.0 + P4 * 65536.0;
  v1 = (P3 * v1 * v1 / 524288.0 + P2 * v1) / 524288.0;
  v1 = (1.0 + v1 / 32768.0) * P1;
  if (v1 == 0.0) return 0.0;
  double p = 1048576.0 - adcP;
  p = (p - v2 / 4096.0) * 6250.0 / v1;
  v1 = P9 * p * p / 2147483648.0;
  v2 = p * P8 / 32768.0;
  return p + (v1 + v2 + P7) / 16.0;
}

static double humidityPercent(int32_t adcH, double tFine) {
  double h = tFine - 76800.0;
  h = (adcH - (H4 * 64.0 + H5 / 16384.0 * h)) *
      (H2 / 65536.0 * (1.0 + H6 / 67108864.0 * h * (1.0 + H3 / 67108864.0 * h)));
  return h * (1.0 - H1 * h / 524288.0);
}

// ---- Inverse: find raw ADC values for the slider values ----
static int32_t adcForTemperature(double celsius) {
  int32_t lo = 0, hi = 0xFFFFF;  // 20-bit ADC
  while (lo < hi) {
    int32_t mid = lo + (hi - lo) / 2;
    if (tFineFromAdc(mid) / 5120.0 < celsius) lo = mid + 1; else hi = mid;
  }
  return lo;
}

static int32_t adcForPressure(double pascal, double tFine) {
  int32_t lo = 0, hi = 0xFFFFF;  // pressure FALLS as the raw value rises
  while (lo < hi) {
    int32_t mid = lo + (hi - lo) / 2;
    if (pressurePa(mid, tFine) > pascal) lo = mid + 1; else hi = mid;
  }
  return lo;
}

static int32_t adcForHumidity(double percent, double tFine) {
  int32_t lo = 0, hi = 0xFFFF;  // 16-bit ADC
  while (lo < hi) {
    int32_t mid = lo + (hi - lo) / 2;
    if (humidityPercent(mid, tFine) < percent) lo = mid + 1; else hi = mid;
  }
  return lo;
}

static void store20(uint8_t reg, int32_t adc, bool skipped) {
  if (skipped) adc = 0x80000;  // what the chip reports when that measurement is disabled
  chip.regs[reg] = (uint8_t)(adc >> 12);
  chip.regs[reg + 1] = (uint8_t)(adc >> 4);
  chip.regs[reg + 2] = (uint8_t)((adc & 0x0F) << 4);
}

static void measure(void) {
  uint8_t meas = chip.regs[REG_CTRL_MEAS];
  bool skipT = ((meas >> 5) & 7) == 0;
  bool skipP = ((meas >> 2) & 7) == 0;
  bool skipH = (chip.regs[REG_CTRL_HUM] & 7) == 0;

  int32_t adcT = adcForTemperature(attr_read_float(chip.temperature));
  double tFine = tFineFromAdc(adcT);
  int32_t adcP = adcForPressure(attr_read_float(chip.pressure) * 100.0, tFine);
  int32_t adcH = adcForHumidity(attr_read_float(chip.humidity), tFine);

  store20(REG_PRESS_MSB, adcP, skipP);
  store20(REG_PRESS_MSB + 3, adcT, skipT);
  if (skipH) adcH = 0x8000;
  chip.regs[REG_PRESS_MSB + 6] = (uint8_t)(adcH >> 8);
  chip.regs[REG_PRESS_MSB + 7] = (uint8_t)(adcH & 0xFF);
  chip.regs[REG_STATUS] = 0;  // measurement is instant in the model: never "busy"
}

static void loadCalibration(void) {
  const uint16_t tp[12] = { T1, (uint16_t)T2, (uint16_t)T3, P1, (uint16_t)P2, (uint16_t)P3, (uint16_t)P4,
                            (uint16_t)P5, (uint16_t)P6, (uint16_t)P7, (uint16_t)P8, (uint16_t)P9 };
  for (int i = 0; i < 12; i++) {  // 0x88..0x9F, little-endian
    chip.regs[0x88 + 2 * i] = (uint8_t)(tp[i] & 0xFF);
    chip.regs[0x89 + 2 * i] = (uint8_t)(tp[i] >> 8);
  }
  chip.regs[0xA1] = H1;
  chip.regs[0xE1] = (uint8_t)(H2 & 0xFF);
  chip.regs[0xE2] = (uint8_t)((uint16_t)H2 >> 8);
  chip.regs[0xE3] = H3;
  chip.regs[0xE4] = (uint8_t)(H4 >> 4);                          // H4 bits 11..4
  chip.regs[0xE5] = (uint8_t)((H4 & 0x0F) | ((H5 & 0x0F) << 4));  // H4 bits 3..0, H5 bits 3..0
  chip.regs[0xE6] = (uint8_t)(H5 >> 4);                          // H5 bits 11..4
  chip.regs[0xE7] = (uint8_t)H6;
}

static void writeRegister(uint8_t reg, uint8_t value) {
  switch (reg) {
    case REG_RESET:
      if (value == 0xB6) { chip.regs[REG_CTRL_HUM] = 0; chip.regs[REG_CTRL_MEAS] = 0; chip.regs[REG_CONFIG] = 0; }
      break;
    case REG_CTRL_HUM:
    case REG_CONFIG:
      chip.regs[reg] = value;
      break;
    case REG_CTRL_MEAS:
      chip.regs[reg] = value;
      if ((value & 0x03) == 0x01 || (value & 0x03) == 0x02) {  // forced: measure once, back to sleep
        measure();
        chip.regs[REG_CTRL_MEAS] = value & ~0x03;
      } else if ((value & 0x03) == 0x03) {                    // normal mode
        measure();
      }
      break;
    default:
      break;  // calibration, ID and data registers are read-only
  }
}

static bool onConnect(void *user_data, uint32_t address, bool read) {
  (void)user_data; (void)address;
  if (read) {
    if ((chip.regs[REG_CTRL_MEAS] & 0x03) == 0x03) measure();  // normal mode: always fresh data
  } else {
    chip.expectRegister = true;
  }
  return true;
}

static bool onWrite(void *user_data, uint8_t data) {
  (void)user_data;
  if (chip.expectRegister) chip.pointer = data;
  else writeRegister(chip.pointer, data);
  chip.expectRegister = !chip.expectRegister;
  return true;
}

static uint8_t onRead(void *user_data) {
  (void)user_data;
  return chip.regs[chip.pointer++];  // uint8_t pointer wraps at 0xFF like a register file
}

static void onDisconnect(void *user_data) { (void)user_data; }

void chip_init(void) {
  chip.regs[REG_CHIP_ID] = 0x60;  // BME280 (a BMP280 would be 0x58)
  loadCalibration();

  chip.temperature = attr_init_float("temperature", 24.0f);
  chip.humidity = attr_init_float("humidity", 45.0f);
  chip.pressure = attr_init_float("pressure", 1009.0f);

  const i2c_config_t i2c_config = {
    .user_data = &chip,
    .address = I2C_ADDRESS,
    .scl = pin_init("SCL", INPUT),
    .sda = pin_init("SDA", INPUT),
    .connect = onConnect,
    .read = onRead,
    .write = onWrite,
    .disconnect = onDisconnect,
  };
  i2c_init(&i2c_config);
}
