// Lab demo for the Wokwi simulation: try the plan's rules yourself before the Phase 2 firmware exists.
//   - Counting: the VL53L1X looks at two zones of the doorway (A outside, B inside) and the crossing
//     state machine in lib/core (DoorCounter, plan §6.3) turns A -> A+B -> B into ENTER, and the
//     reverse into EXIT. Move the ToF chip's zone sliders to walk through the door.
//     The ENTER / EXIT buttons are a shortcut that skips the sensor.
//   - The CAPACITY slider sets the lab limit (a stand-in for the dashboard's cmd/capacity).
//   - Sign (plan §6.4): green below 80% of capacity, amber from 80%, red when full;
//     3 beeps on every entry once the lab is already full.
//   - Fan (plan §8.3): the node runs the back-end ventilation rule itself here, because there is
//     no Node-RED in the simulation yet. On when the lab is hotter than 28 °C AND over 80% full;
//     off when it cools below 27 °C OR people leave (hysteresis). Air quality is measured and shown
//     but does not drive the fan.
//   - PIR auto-reset (R8c): no motion for a while -> count = 0, which clears counting mistakes.
// The serial monitor shows one timestamped line per event, a live status line at the bottom
// (students inside, sign, fan, air, PIR countdown), and a full status panel on request.
// Serial commands (type in the Wokwi serial monitor, then Enter): + - count N  cap N  reset  status  help
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <Adafruit_NeoPixel.h>
#include <SparkFun_VL53L1X.h>
#include "AirQuality.h"
#include "DoorCounter.h"
#include "config.h"

// Sim only, so you don't wait for real-life times:
//   air read every 2 s instead of every 10 s (ENV_PERIOD_MS), so the fan reacts within seconds;
//   PIR reset after 30 s instead of 10 min (NO_MOTION_RESET_MS).
constexpr uint32_t DEMO_ENV_PERIOD_MS = 2000;
constexpr uint32_t DEMO_NO_MOTION_RESET_MS = 30000;
constexpr uint32_t DEBOUNCE_MS = 30;
// Only print an air line when the reading changes this much, so the log isn't flooded.
constexpr float AIR_PRINT_STEP_C = 0.5f;
constexpr float AIR_PRINT_STEP_PPM = 25.0f;

Adafruit_NeoPixel ring(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);
Adafruit_BME280 bme;
bool haveBme = false;
SFEVL53L1X tof;
bool haveTof = false;
bool tofFailing = false;     // a zone read timed out (I2C problem); logged once
uint16_t lastMmA = 0;        // last distances, for the log and the panel
uint16_t lastMmB = 0;
door::DoorCounter counter(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);

int count = 0;
int capacity = CAPACITY_DEFAULT;
int lastSliderCapacity = 0;  // the slider only takes over once it is moved, so "cap N" sticks

bool fanOn = false;
void updateFan();  // declared early: count changes call it, it is defined in the "Air and fan" section
float lastTempC = NAN;
float lastPpm = NAN;
float printedTempC = NAN;     // what the log last showed
float printedPpm = NAN;

uint32_t lastMotionAt = 0;    // last time the PIR (or a door button) saw someone
bool pirHigh = false;

// ---------------------------------------------------------------------------
// Serial output
// Lines end in "\r\n": the Wokwi terminal in VS Code needs the \r (carriage return) to go back to
// the left edge, otherwise every line starts where the previous one ended (a "staircase").
//
// The bottom line is a LIVE status line that is redrawn in place every second:
//   >> inside  4/5  AMBER | door A. | fan off | 24.0 C | reset 24 s
// "door A." = zone A occupied, zone B free (".." = empty doorway, "AB" = both).
// It is printed with "\r" and no newline, so the next redraw overwrites it. Before any event line
// is printed, the live line is wiped first, so events scroll up and the live line stays at the bottom.
// ---------------------------------------------------------------------------
constexpr int LIVE_LINE_WIDTH = 66;  // keep it short so it never wraps in a narrow terminal
bool liveLineShown = false;

void hideLiveLine() {
  if (!liveLineShown) return;
  Serial.print('\r');
  for (int i = 0; i < LIVE_LINE_WIDTH; i++) Serial.print(' ');
  Serial.print('\r');
  liveLineShown = false;
}

// Every event line starts with the time and a fixed-width tag, e.g.
// [   12.3 s] ENTER      count  4 / 5   AMBER (almost full)
void logStart(const char* tag) {
  hideLiveLine();
  Serial.printf("[%7.1f s] %-10s ", millis() / 1000.0, tag);
}

enum Sign { SIGN_GREEN, SIGN_AMBER, SIGN_RED };

Sign currentSign() {
  if (count >= capacity) return SIGN_RED;
  if (count >= SIGN_AMBER_FRACTION * capacity) return SIGN_AMBER;
  return SIGN_GREEN;
}

const char* signText(Sign s) {
  switch (s) {
    case SIGN_RED: return "RED   (full)";
    case SIGN_AMBER: return "AMBER (almost full)";
    default: return "GREEN (available)";
  }
}

// The lab is "busy" above 80% of capacity. As a whole number: more than this many students.
int busyAbove() {
  return (int)(SIGN_AMBER_FRACTION * capacity);
}

bool labIsBusy() {
  return count > SIGN_AMBER_FRACTION * capacity;
}

void printCountLine() {
  Serial.printf("count %2d / %-2d  %s\r\n", count, capacity, signText(currentSign()));
}

int secondsUntilReset() {
  uint32_t quiet = millis() - lastMotionAt;
  if (quiet >= DEMO_NO_MOTION_RESET_MS) return 0;
  return (DEMO_NO_MOTION_RESET_MS - quiet) / 1000;
}

const char* signWord() {
  if (currentSign() == SIGN_RED) return "RED";
  if (currentSign() == SIGN_AMBER) return "AMBER";
  return "GREEN";
}

void showLiveLine() {
  char pir[16];
  if (pirHigh) {
    snprintf(pir, sizeof pir, "motion");
  } else if (count == 0) {
    snprintf(pir, sizeof pir, "empty");
  } else {
    snprintf(pir, sizeof pir, "reset %d s", secondsUntilReset());
  }
  char text[96];
  snprintf(text, sizeof text, ">> inside %2d/%-2d %-5s | door %c%c | fan %-3s | %4.1f C | %s", count, capacity,
           signWord(), counter.zoneA() ? 'A' : '.', counter.zoneB() ? 'B' : '.', fanOn ? "ON" : "off", lastTempC, pir);
  Serial.print('\r');
  Serial.print(text);
  // Pad with spaces so a shorter line fully covers the previous, longer one.
  for (int i = strlen(text); i < LIVE_LINE_WIDTH; i++) Serial.print(' ');
  liveLineShown = true;
}

// One panel row: the text is padded to a fixed width so the right-hand border always lines up.
void panelRow(const char* text) {
  Serial.printf("|  %-45s |\r\n", text);
}

void printPanel() {
  char text[64];
  hideLiveLine();
  Serial.println();
  Serial.println("+------------------ lab status ------------------+");
  snprintf(text, sizeof text, "students : %d / %d   sign %s", count, capacity, signText(currentSign()));
  panelRow(text);
  if (haveBme) {
    snprintf(text, sizeof text, "air      : %.1f C   %.0f ppm", lastTempC, lastPpm);
  } else {
    snprintf(text, sizeof text, "air      : %.0f ppm (no BME280)", lastPpm);
  }
  panelRow(text);
  if (haveTof) {
    snprintf(text, sizeof text, "door     : %s  A %u mm  B %u mm", door::stateName(counter.state()), lastMmA,
             lastMmB);
  } else {
    snprintf(text, sizeof text, "door     : VL53L1X not found (buttons only)");
  }
  panelRow(text);
  if (fanOn) {
    snprintf(text, sizeof text, "fan      : ON (hot and busy)");
  } else {
    snprintf(text, sizeof text, "fan      : off (on above %.0f C, %d+ in)", FAN_HOT_C, busyAbove() + 1);
  }
  panelRow(text);
  if (pirHigh) {
    snprintf(text, sizeof text, "PIR      : motion now");
  } else if (count == 0) {
    snprintf(text, sizeof text, "PIR      : quiet, lab empty");
  } else {
    snprintf(text, sizeof text, "PIR      : quiet, count resets in %d s", secondsUntilReset());
  }
  panelRow(text);
  Serial.println("+------------------------------------------------+");
  Serial.println();
}

void printHelp() {
  hideLiveLine();
  Serial.println();
  Serial.println("Controls");
  Serial.printf("  ToF zone sliders       walk through the door (below %u mm = someone there)\r\n",
                TOF_FLOOR_MM - TOF_THRESHOLD_MM);
  Serial.println("                           in:  A, then A+B, then B, then clear");
  Serial.println("                           out: B, then A+B, then A, then clear");
  Serial.println("  green button / key 1   ENTER: one student walks in");
  Serial.println("  red button   / key 2   EXIT:  one student walks out");
  Serial.println("  CAPACITY slider        lab limit, 1..40");
  Serial.println("  PIR -> Simulate motion keeps the count alive (30 s reset in this demo)");
  Serial.printf("  BME280 slider          temperature: fan on above %.0f C when over 80%% full\r\n", FAN_HOT_C);
  Serial.println("  MQ-135 slider          air quality: measured and shown, not used by the fan");
  Serial.println("Serial commands");
  Serial.println("  +  -  count N  cap N  reset  status  help");
}

// ---------------------------------------------------------------------------
// Outputs
// ---------------------------------------------------------------------------
void showSign() {
  uint32_t colour = ring.Color(0, 255, 0);
  if (currentSign() == SIGN_RED) colour = ring.Color(255, 0, 0);
  if (currentSign() == SIGN_AMBER) colour = ring.Color(255, 120, 0);
  for (int i = 0; i < LED_COUNT; i++) ring.setPixelColor(i, colour);
  ring.show();
}

void beepFullWarning() {
  // Blocks for ~0.9 s. Fine for a demo; the real firmware plays it from its own task.
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(150);
    digitalWrite(PIN_BUZZER, LOW);
    delay(150);
  }
}

void setFan(bool on) {
  fanOn = on;
  bool level = on;
  if (RELAY_ACTIVE_LOW) level = !on;
  digitalWrite(PIN_RELAY, level ? HIGH : LOW);
}

// ---------------------------------------------------------------------------
// Count and capacity
// ---------------------------------------------------------------------------
void personEnters() {
  bool wasAlreadyFull = count >= capacity;
  count++;
  lastMotionAt = millis();  // in the real room, someone walking in also triggers the PIR
  logStart("ENTER");
  printCountLine();
  showSign();
  updateFan();  // the fan depends on the count, so re-check it now
  if (wasAlreadyFull) {
    logStart("BUZZER");
    Serial.println("3 beeps: someone entered a full lab");
    beepFullWarning();
  }
}

void personExits() {
  lastMotionAt = millis();
  if (count == 0) {
    logStart("EXIT");
    Serial.println("ignored: the lab is already empty");
    return;
  }
  count--;
  logStart("EXIT");
  printCountLine();
  showSign();
  updateFan();  // the fan depends on the count, so re-check it now
}

void setCount(int newCount, const char* tag) {
  if (newCount < 0) newCount = 0;
  count = newCount;
  logStart(tag);
  printCountLine();
  showSign();
  updateFan();  // the fan depends on the count, so re-check it now
}

void setCapacity(int newCapacity) {
  if (newCapacity < 1) newCapacity = 1;
  capacity = newCapacity;
  logStart("CAPACITY");
  printCountLine();
  showSign();
  updateFan();  // the fan depends on the count, so re-check it now
}

int readSliderCapacity() {
  // 0..4095 -> 1..SIM_CAPACITY_MAX
  return 1 + analogRead(PIN_SIM_CAPACITY) * (SIM_CAPACITY_MAX - 1) / 4095;
}

// ---------------------------------------------------------------------------
// Buttons: report one press per falling edge, ignoring contact bounce.
// ---------------------------------------------------------------------------
struct Button {
  int pin;
  bool lastStable;      // true = released (INPUT_PULLUP reads HIGH)
  bool lastRaw;
  uint32_t changedAt;
};

Button enterButton = {PIN_SIM_ENTER, true, true, 0};
Button exitButton = {PIN_SIM_EXIT, true, true, 0};

bool wasPressed(Button& b) {
  bool raw = digitalRead(b.pin) == HIGH;
  if (raw != b.lastRaw) {
    b.lastRaw = raw;
    b.changedAt = millis();
  }
  if (millis() - b.changedAt < DEBOUNCE_MS || raw == b.lastStable) return false;
  b.lastStable = raw;
  return raw == false;  // only the press counts, not the release
}

// ---------------------------------------------------------------------------
// PIR auto-reset (R8c)
// ---------------------------------------------------------------------------
void updatePir() {
  bool high = digitalRead(PIN_PIR) == HIGH;
  if (high) lastMotionAt = millis();  // OUT stays HIGH while someone keeps moving
  if (high != pirHigh) {
    pirHigh = high;
    logStart("PIR");
    if (high) {
      Serial.println("motion: someone is in the lab");
    } else {
      Serial.printf("quiet: count resets in %lu s unless there is motion\r\n",
                    (unsigned long)(DEMO_NO_MOTION_RESET_MS / 1000));
    }
  }

  if (count > 0 && millis() - lastMotionAt >= DEMO_NO_MOTION_RESET_MS) {
    logStart("PIR RESET");
    Serial.printf("no motion for %lu s, so the lab must be empty: count %d -> 0\r\n",
                  (unsigned long)(DEMO_NO_MOTION_RESET_MS / 1000), count);
    setCount(0, "COUNT");
  }
}

// ---------------------------------------------------------------------------
// Door counting with the VL53L1X (same reading code as the tof_two_zone bring-up sketch)
// ---------------------------------------------------------------------------
// SparkFun's setROI() replaces the centre with 199 for ROIs over 10 SPADs, so write the centre
// register ourselves afterwards (see tof_two_zone for the full story).
void setRoiCenter(uint8_t center) {
  const uint16_t kRoiCentreRegister = 0x007F;
  Wire.beginTransmission(0x29);
  Wire.write(kRoiCentreRegister >> 8);
  Wire.write(kRoiCentreRegister & 0xFF);
  Wire.write(center);
  Wire.endTransmission();
}

// One single-shot measurement of one zone. False if the sensor didn't answer in time.
bool readZone(uint8_t center, uint16_t& mm, uint8_t& status) {
  tof.setROI(TOF_ROI_WIDTH, TOF_ROI_HEIGHT, center);
  setRoiCenter(center);
  tof.startRanging();
  uint32_t start = millis();
  while (!tof.checkForDataReady()) {
    if (millis() - start > 200) {
      tof.stopRanging();
      return false;
    }
    delay(1);
  }
  mm = tof.getDistance();
  status = tof.getRangeStatus();
  tof.clearInterrupt();
  tof.stopRanging();
  return true;
}

// Occupied = a valid reading (status 0) closer than the floor minus the margin.
bool zoneOccupied(uint16_t mm, uint8_t status) {
  return status == 0 && mm < TOF_FLOOR_MM - TOF_THRESHOLD_MM;
}

void updateDoor() {
  uint8_t centerA = TOF_SWAP_ZONES ? TOF_CENTER_B : TOF_CENTER_A;
  uint8_t centerB = TOF_SWAP_ZONES ? TOF_CENTER_A : TOF_CENTER_B;
  uint8_t statusA = 255;
  uint8_t statusB = 255;
  bool ok = readZone(centerA, lastMmA, statusA) && readZone(centerB, lastMmB, statusB);
  if (!ok) {
    if (!tofFailing) {
      logStart("DOOR");
      Serial.println("ToF read timed out (I2C problem?): door counting paused");
    }
    tofFailing = true;
    return;
  }
  if (tofFailing) {
    logStart("DOOR");
    Serial.println("ToF answering again: door counting resumed");
    tofFailing = false;
  }

  door::State before = counter.state();
  door::Event event = counter.update(zoneOccupied(lastMmA, statusA), zoneOccupied(lastMmB, statusB), millis());

  // Log every state change so you can follow the state machine of plan §6.3 as you move the sliders.
  if (counter.state() != before) {
    logStart("DOOR");
    Serial.printf("%-10s -> %-10s  A %4u mm  B %4u mm", door::stateName(before), door::stateName(counter.state()),
                  lastMmA, lastMmB);
    if (counter.state() == door::WAIT_CLEAR) Serial.print("  (timed out: clear both zones)");
    Serial.println();
  }
  if (event == door::ENTER) personEnters();
  if (event == door::EXIT) personExits();
}

// ---------------------------------------------------------------------------
// Air and fan
// ---------------------------------------------------------------------------
float readAirPpm(float tempC, float rh) {
  uint32_t sum = 0;
  for (int i = 0; i < 32; i++) sum += analogReadMilliVolts(PIN_MQ135);  // the ESP32 ADC is noisy
  float vAo = sum / 32 / 1000.0f * MQ_DIVIDER_RATIO;
  float rs = aq::sensorResistanceKohm(vAo, MQ_RL_KOHM, MQ_VC_VOLTS);
  if (rs < 0) return NAN;
  if (haveBme) rs = rs / aq::correctionFactor(tempC, rh);
  return aq::ppmFromRs(rs, MQ_R0_KOHM, MQ_CURVE_A, MQ_CURVE_B);
}

// True when the new reading differs enough from the last printed one (or nothing was printed yet).
bool airChanged() {
  if (isnan(printedPpm) || fabsf(lastPpm - printedPpm) >= AIR_PRINT_STEP_PPM) return true;
  if (haveBme && (isnan(printedTempC) || fabsf(lastTempC - printedTempC) >= AIR_PRINT_STEP_C)) return true;
  return false;
}

void printAirLine() {
  logStart("AIR");
  if (haveBme) Serial.printf("%5.1f C  ", lastTempC);
  Serial.printf("%5.0f ppm", lastPpm);
  Serial.println();
  printedTempC = lastTempC;
  printedPpm = lastPpm;
}

// Fan rule (plan §8.3): hot AND busy turns it on; cooled down OR people left turns it off.
// The 1 °C gap between on (28) and off (27) stops the relay clicking when the room sits at 28 °C.
void updateFan() {
  bool wanted = fanOn;
  if (!haveBme || isnan(lastTempC)) {
    wanted = false;  // no temperature, no rule
  } else if (labIsBusy() && lastTempC > FAN_HOT_C) {
    wanted = true;
  } else if (!labIsBusy() || lastTempC < FAN_HOT_OFF_C) {
    wanted = false;
  }
  if (wanted == fanOn) return;

  setFan(wanted);
  logStart(wanted ? "FAN ON" : "FAN OFF");
  if (wanted) {
    Serial.printf("%.1f C is above %.0f C and %d / %d students is over 80%%\r\n", lastTempC, FAN_HOT_C, count,
                  capacity);
  } else if (!labIsBusy()) {
    Serial.printf("%d / %d students is 80%% or less\r\n", count, capacity);
  } else {
    Serial.printf("cooled to %.1f C, below %.0f C\r\n", lastTempC, FAN_HOT_OFF_C);
  }
}

void updateAir() {
  float rh = NAN;
  if (haveBme) {
    lastTempC = bme.readTemperature();
    rh = bme.readHumidity();
  }
  lastPpm = readAirPpm(lastTempC, rh);  // shown on the panel and in the log, not used by the fan
  if (airChanged()) printAirLine();
  updateFan();
}

// ---------------------------------------------------------------------------
// Serial commands
// ---------------------------------------------------------------------------
void handleCommand(String line) {
  line.trim();
  if (line == "+") {
    personEnters();
  } else if (line == "-") {
    personExits();
  } else if (line.startsWith("count ")) {
    setCount(line.substring(6).toInt(), "COUNT");
  } else if (line.startsWith("cap ")) {
    setCapacity(line.substring(4).toInt());
  } else if (line == "reset") {
    setCount(0, "COUNT");
  } else if (line == "status") {
    printPanel();
  } else if (line.length() > 0) {
    printHelp();
  }
}

// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);  // so readStringUntil never stalls the buttons for long
  delay(500);

  pinMode(PIN_SIM_ENTER, INPUT_PULLUP);
  pinMode(PIN_SIM_EXIT, INPUT_PULLUP);
  pinMode(PIN_PIR, INPUT_PULLDOWN);  // an unplugged wire reads "no motion"
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_RELAY, OUTPUT);
  setFan(false);
  analogSetPinAttenuation(PIN_MQ135, ADC_11db);
  analogSetPinAttenuation(PIN_SIM_CAPACITY, ADC_11db);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  haveBme = bme.begin(0x76, &Wire) || bme.begin(0x77, &Wire);
  haveTof = tof.begin() == 0;  // SparkFun returns 0 on success
  if (haveTof) {
    tof.setDistanceModeLong();
    tof.setTimingBudgetInMs(TOF_TIMING_BUDGET_MS);
    tof.setIntermeasurementPeriod(TOF_TIMING_BUDGET_MS);
    if (TOF_OFFSET_MM != 0) tof.setOffset(TOF_OFFSET_MM);
  }
  ring.begin();
  ring.setBrightness(LED_BRIGHTNESS);
  lastSliderCapacity = readSliderCapacity();
  showSign();

  Serial.println("\r\n=== Lab demo (simulation) ===");
  if (!haveBme) Serial.println("BME280 NOT found: the hot-and-busy fan rule is off");
  if (!haveTof) Serial.println("VL53L1X NOT found: door counting is off, use the buttons");
  printHelp();
  updateAir();
  printPanel();
}

void loop() {
  static uint32_t lastEnvAt = millis();

  if (haveTof) updateDoor();  // ~70 ms: two zone measurements of 33 ms each
  if (wasPressed(enterButton)) personEnters();
  if (wasPressed(exitButton)) personExits();

  // Only react when the slider moves (Wokwi's ADC has no noise, so any change is a real move).
  int slider = readSliderCapacity();
  if (slider != lastSliderCapacity) {
    lastSliderCapacity = slider;
    setCapacity(slider);
  }

  if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));

  updatePir();

  if (millis() - lastEnvAt >= DEMO_ENV_PERIOD_MS) {
    lastEnvAt = millis();
    updateAir();
  }

  // Redraw the live line every second (for the PIR countdown), or right away after an event wiped it.
  static uint32_t lastLiveAt = 0;
  if (!liveLineShown || millis() - lastLiveAt >= 1000) {
    lastLiveAt = millis();
    showLiveLine();
  }
  delay(5);
}
