// Wokwi model of the ST VL53L1X time-of-flight sensor: only what the SparkFun / ST "ULD" driver uses.
//
// How it behaves:
//  - I2C address 0x29, 16-bit register addresses, auto-increment (like the real chip).
//  - Model ID 0xEACC at 0x010F, so SparkFun's begin() accepts it.
//  - Writing 0x40 to SYSTEM__MODE_START (0x0087) starts ranging; a new result is ready every
//    `periodMs` (default 33 ms = our timing budget). 0x00 stops it.
//  - The distance depends on the ROI centre register (0x007F), which is how two-zone counting works:
//      centre < 199 -> slider "Zone A", centre > 199 -> slider "Zone B", centre == 199 (whole view) -> nearer of the two.
//  - The offset register (0x001E, 11.2 fixed point) is added, so the offset calibration can be tried out.
//  - Fault slider: 1 = readings come back with "sigma fail" status, 2 = chip stops answering (tests error paths).
//  - XSHUT pulled low = sensor off (no I2C answer), like the real breakout.
// Register names follow ST's VL53L1X ULD API (vl53l1x_class.h in the SparkFun library).
#include "wokwi-api.h"

#ifdef CHIP_FREESTANDING
// Built locally without a C library (see wokwi_tool.py build-chips). The compiler may still emit calls to
// memset/memcpy for struct initialisation, so we provide tiny versions. wokwi.com builds with libc instead.
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#endif

#define I2C_ADDRESS              0x29
#define REG_COUNT                0x0200  // the driver never touches registers above 0x01FF

#define ALGO__PART_TO_PART_RANGE_OFFSET_MM 0x001E
#define GPIO_HV_MUX__CTRL                  0x0030
#define GPIO__TIO_HV_STATUS                0x0031
#define ROI_CONFIG__USER_ROI_CENTRE_SPAD   0x007F
#define SYSTEM__INTERRUPT_CLEAR            0x0086
#define SYSTEM__MODE_START                 0x0087
#define RESULT__RANGE_STATUS               0x0089
#define RESULT__FINAL_RANGE_MM_SD0         0x0096
#define RESULT__OSC_CALIBRATE_VAL          0x00DE
#define FIRMWARE__SYSTEM_STATUS            0x00E5
#define IDENTIFICATION__MODEL_ID           0x010F

// Raw range-status codes as the chip reports them (the driver maps 9 -> 0 "valid", 6 -> 1, 4 -> 2).
#define RAW_STATUS_VALID       9
#define RAW_STATUS_SIGMA_FAIL  6
#define RAW_STATUS_SIGNAL_FAIL 4

typedef struct {
  uint8_t regs[REG_COUNT];
  uint16_t pointer;        // current register address
  uint8_t addressBytes;    // register-address bytes received so far in this write
  pin_t xshut;
  timer_t timer;
  uint32_t distA, distB, fault, noise, periodMs;  // attribute handles
  uint32_t random;         // state of a tiny pseudo-random generator for measurement noise
} chip_state_t;

// One static instance: avoids malloc, so the chip also builds without a C library.
static chip_state_t chip;

static uint8_t interruptPolarity(void) {
  // Same rule as VL53L1X_GetInterruptPolarity(): bit 4 of GPIO_HV_MUX__CTRL, inverted.
  return ((chip.regs[GPIO_HV_MUX__CTRL] & 0x10) >> 4) ? 0 : 1;
}

static void setDataReady(bool ready) {
  uint8_t bit = ready ? interruptPolarity() : !interruptPolarity();
  chip.regs[GPIO__TIO_HV_STATUS] = (chip.regs[GPIO__TIO_HV_STATUS] & ~1u) | bit;
}

static int offsetMm(void) {
  // Offset is stored as a 13-bit two's-complement number in units of 1/4 mm.
  int raw = ((chip.regs[ALGO__PART_TO_PART_RANGE_OFFSET_MM] << 8) | chip.regs[ALGO__PART_TO_PART_RANGE_OFFSET_MM + 1]) & 0x1FFF;
  if (raw & 0x1000) raw -= 0x2000;
  return raw / 4;
}

static int noiseMm(void) {
  int amplitude = (int)attr_read(chip.noise);
  if (amplitude <= 0) return 0;
  chip.random = chip.random * 1103515245u + 12345u;  // classic LCG; good enough for jitter
  return (int)((chip.random >> 16) % (uint32_t)(2 * amplitude + 1)) - amplitude;
}

// Called every periodMs while ranging: produce one measurement for the current ROI.
static void onMeasurement(void *user_data) {
  (void)user_data;
  uint8_t centre = chip.regs[ROI_CONFIG__USER_ROI_CENTRE_SPAD];
  int a = (int)attr_read(chip.distA);
  int b = (int)attr_read(chip.distB);
  int truth;
  if (centre < 199) truth = a;
  else if (centre > 199) truth = b;
  else truth = (a < b) ? a : b;  // full view sees whichever is nearer

  int mm = truth + offsetMm() + noiseMm();
  if (mm < 0) mm = 0;

  uint8_t status = RAW_STATUS_VALID;
  if (attr_read(chip.fault) == 1) status = RAW_STATUS_SIGMA_FAIL;
  else if (truth >= 4000) status = RAW_STATUS_SIGNAL_FAIL;  // nothing in range

  chip.regs[RESULT__RANGE_STATUS] = status;
  chip.regs[RESULT__FINAL_RANGE_MM_SD0] = (uint8_t)(mm >> 8);
  chip.regs[RESULT__FINAL_RANGE_MM_SD0 + 1] = (uint8_t)(mm & 0xFF);
  setDataReady(true);
}

static void writeRegister(uint16_t address, uint8_t value) {
  if (address >= REG_COUNT) return;
  if (address == IDENTIFICATION__MODEL_ID || address == IDENTIFICATION__MODEL_ID + 1) return;  // read-only
  chip.regs[address] = value;

  if (address == SYSTEM__INTERRUPT_CLEAR && (value & 0x01)) {
    setDataReady(false);
  } else if (address == SYSTEM__MODE_START) {
    if (value & 0x40) {          // continuous ranging
      setDataReady(false);
      timer_start(chip.timer, attr_read(chip.periodMs) * 1000, true);
    } else if (value & 0x10) {   // single shot
      setDataReady(false);
      timer_start(chip.timer, attr_read(chip.periodMs) * 1000, false);
    } else {
      timer_stop(chip.timer);
    }
  }
}

static bool sensorPowered(void) {
  return pin_read(chip.xshut) == HIGH && attr_read(chip.fault) != 2;
}

static bool onConnect(void *user_data, uint32_t address, bool read) {
  (void)user_data; (void)address;
  if (!sensorPowered()) return false;  // NACK: looks exactly like a dead/unplugged sensor
  if (!read) chip.addressBytes = 0;
  return true;
}

static bool onWrite(void *user_data, uint8_t data) {
  (void)user_data;
  if (chip.addressBytes == 0) { chip.pointer = (uint16_t)(data << 8); chip.addressBytes = 1; }
  else if (chip.addressBytes == 1) { chip.pointer |= data; chip.addressBytes = 2; }
  else { writeRegister(chip.pointer, data); chip.pointer++; }
  return true;
}

static uint8_t onRead(void *user_data) {
  (void)user_data;
  uint8_t value = (chip.pointer < REG_COUNT) ? chip.regs[chip.pointer] : 0;
  chip.pointer++;
  return value;
}

static void onDisconnect(void *user_data) { (void)user_data; }

void chip_init(void) {
  chip.regs[IDENTIFICATION__MODEL_ID] = 0xEA;
  chip.regs[IDENTIFICATION__MODEL_ID + 1] = 0xCC;
  chip.regs[FIRMWARE__SYSTEM_STATUS] = 0x03;     // "booted"
  chip.regs[RESULT__OSC_CALIBRATE_VAL] = 0x01;   // non-zero so intermeasurement maths doesn't divide by 0
  chip.regs[RESULT__OSC_CALIBRATE_VAL + 1] = 0x48;
  chip.regs[ROI_CONFIG__USER_ROI_CENTRE_SPAD] = 199;
  chip.random = 12345u;

  chip.distA = attr_init("distA", 2100);  // empty doorway: floor at ~2.1 m (plan §5)
  chip.distB = attr_init("distB", 2100);
  chip.fault = attr_init("fault", 0);
  chip.noise = attr_init("noise", 3);         // ± mm of jitter, like a real sensor
  chip.periodMs = attr_init("periodMs", 33);  // = TOF_TIMING_BUDGET_MS

  chip.xshut = pin_init("XSHUT", INPUT_PULLUP);  // the breakout has a pull-up on XSHUT
  pin_init("GPIO1", INPUT);

  const timer_config_t timer_config = { .user_data = &chip, .callback = onMeasurement };
  chip.timer = timer_init(&timer_config);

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
