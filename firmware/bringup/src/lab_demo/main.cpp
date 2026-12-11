// Lab demo for the Wokwi simulation: try the plan's rules yourself before the Phase 2 firmware exists.
//   - Counting: two PIRs watch the doorway, A the outside half and B the inside half. The crossing
//     state machine in lib/core (DoorCounter, plan §6.3) turns A -> A+B -> B into ENTER, and the
//     reverse into EXIT. In Wokwi, click PIR A then PIR B ("Simulate motion") within 3 s to walk in;
//     B then A to walk out. The ENTER / EXIT buttons are a shortcut that skips the sensors.
//   - The CAPACITY slider sets the lab limit (a stand-in for the dashboard's cmd/capacity).
//   - Sign (plan §6.4): green below 80% of capacity, amber from 80%, red when full;
//     3 beeps on every entry once the lab is already full.
//   - Fan (plan §8.3): on when the lab is hotter than 28 °C AND over 80% full; off when it cools below
//     27 °C OR people leave (hysteresis). Both numbers can be changed from the staff dashboard
//     (cmd/fan_rule, typed in by the bridge as "fanrule 29.5 0"; 0 % = temperature only).
//     Air quality is measured and shown but does not drive the fan.
//     With no back end the node runs this rule itself; with the back end connected, Node-RED decides
//     and the node obeys cmd/fan (plan §7.2 "fan arbitration").
//   - Back end (optional): tools/wokwi_bridge.py reads this serial port through Wokwi's RFC2217 server
//     and publishes to Mosquitto. While it is connected the sketch prints one "@mqtt <kind> <json>"
//     line per MQTT message, and the bridge types commands (cap N, reset, fan on|off|auto) back in.
//   (The old PIR auto-reset, R8c, was dropped: door PIRs can't see people sitting inside. Use "reset".)
// The serial monitor shows one timestamped line per event, a live status line at the bottom
// (students inside, sign, door PIRs, fan, temperature, back end), and a full status panel on request.
// Serial commands (type in the Wokwi serial monitor, then Enter): + - count N  cap N  reset  status  help
//                                                                  fan on|off|auto  fanrule <C> <%>
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <Adafruit_NeoPixel.h>
#include "AirQuality.h"
#include "DoorCounter.h"
#include "config.h"

// Sim only, so you don't wait for real-life times: air read every 2 s instead of every 10 s
// (ENV_PERIOD_MS), so the fan reacts within seconds.
constexpr uint32_t DEMO_ENV_PERIOD_MS = 2000;
constexpr uint32_t DEBOUNCE_MS = 30;
// Only print an air line when the reading changes this much, so the log isn't flooded.
constexpr float AIR_PRINT_STEP_C = 0.5f;
constexpr float AIR_PRINT_STEP_PPM = 25.0f;
// The bridge types "bridge on" every 10 s. Three missed heartbeats = the back end is gone, and the node
// takes the fan rule back (the real firmware waits 60 s for the broker, plan §6.4; shorter here for the demo).
constexpr uint32_t DEMO_BRIDGE_TIMEOUT_MS = 30000;

Adafruit_NeoPixel ring(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);
Adafruit_BME280 bme;
bool haveBme = false;
door::DoorCounter counter(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
bool pirA = false;            // last raw PIR outputs (after PIR_SWAP_AB), for the log and the panel
bool pirB = false;

int count = 0;
int capacity = CAPACITY_DEFAULT;
int lastSliderCapacity = 0;  // the slider only takes over once it is moved, so "cap N" sticks

bool fanOn = false;
bool fanAuto = false;         // true after "fan auto": the node applies the fan rule even with the back end
float fanOnC = FAN_HOT_C;     // fan rule settings: defaults from config.h, changed by "fanrule <C> <%>"
int fanBusyPercent = FAN_BUSY_PERCENT;
bool buzzerOn = false;        // only true while the 3 beeps play (reported in actuator/state)
void updateFan();  // declared early: count changes call it, it is defined in the "Air and fan" section
float lastTempC = NAN;
float lastRh = NAN;
float lastHpa = NAN;
float lastPpm = NAN;
float printedTempC = NAN;     // what the log last showed
float printedPpm = NAN;

uint32_t lastBridgeAt = 0;     // when the bridge last said "bridge on" (0 = never)
bool bridgeWasOnline = false;  // to notice when the back end connects or disappears
uint32_t doorSeq = 0;          // door/event sequence number: lets the back end spot lost or doubled events
uint32_t lastEnvSentAt = 0;

// ---------------------------------------------------------------------------
// Serial output
// Lines end in "\r\n": the Wokwi terminal in VS Code needs the \r (carriage return) to go back to
// the left edge, otherwise every line starts where the previous one ended (a "staircase").
//
// The bottom line is a LIVE status line that is redrawn in place every second:
//   >> inside  4/5  AMBER | door A. | fan off | 24.0 C
// "door A." = PIR A sees someone, PIR B doesn't (".." = empty doorway, "AB" = both).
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

// The lab is "busy" above fanBusyPercent % of capacity (default 80%). As a whole number: more than this
// many students.
int busyAbove() {
  return fanBusyPercent * capacity / 100;
}

// fanBusyPercent 0 means "temperature only", so the lab always counts as busy.
bool labIsBusy() {
  if (fanBusyPercent == 0) return true;
  return count > fanBusyPercent / 100.0f * capacity;
}

// The fan turns off this much below the "on" temperature (1 °C), like the back-end rule.
float fanOffC() {
  return fanOnC - (FAN_HOT_C - FAN_HOT_OFF_C);
}

void printCountLine() {
  Serial.printf("count %2d / %-2d  %s\r\n", count, capacity, signText(currentSign()));
}

const char* signWord() {
  if (currentSign() == SIGN_RED) return "RED";
  if (currentSign() == SIGN_AMBER) return "AMBER";
  return "GREEN";
}

// ---------------------------------------------------------------------------
// Back end through the serial bridge (tools/wokwi_bridge.py)
// The simulation has no network of its own on Wokwi's free plan, so the bridge on the laptop does the
// MQTT part: it reads our "@mqtt <kind> <json>" lines, adds the topic prefix and the timestamp (the
// simulation has no NTP clock), and publishes them over TLS. Commands from the dashboard come back as
// ordinary serial commands.
// ---------------------------------------------------------------------------
bool bridgeOnline() {
  return lastBridgeAt != 0 && millis() - lastBridgeAt < DEMO_BRIDGE_TIMEOUT_MS;
}

// Print one MQTT message for the bridge, on a line of its own. Without a bridge nothing is printed,
// so the serial monitor stays readable.
void sendMqtt(const char* kind, const char* json) {
  if (!bridgeOnline()) return;
  hideLiveLine();
  Serial.printf("@mqtt %s %s\r\n", kind, json);
}

const char* statusWord() {
  if (currentSign() == SIGN_RED) return "full";
  if (currentSign() == SIGN_AMBER) return "almost_full";
  return "available";
}

void sendOccupancy() {
  char json[96];
  snprintf(json, sizeof json, "{\"count\":%d,\"capacity\":%d,\"status\":\"%s\"}", count, capacity, statusWord());
  sendMqtt("occupancy", json);
}

void sendDoorEvent(const char* dir) {
  char json[96];
  doorSeq++;
  snprintf(json, sizeof json, "{\"seq\":%lu,\"dir\":\"%s\",\"count\":%d}", (unsigned long)doorSeq, dir, count);
  sendMqtt("door/event", json);
}

// Add one "name":value field, but only for a real reading: printf turns NaN into "nan", which is not JSON.
void addField(char* json, size_t size, const char* name, float value, int decimals) {
  if (isnan(value)) return;
  char field[32];
  // "%.*f" = a float with `decimals` digits after the point (the * takes that number from the arguments).
  snprintf(field, sizeof field, "\"%s\":%.*f,", name, decimals, value);
  strncat(json, field, size - strlen(json) - 1);
}

void sendEnv() {
  char json[128] = "{";
  addField(json, sizeof json, "t", lastTempC, 2);
  addField(json, sizeof json, "rh", lastRh, 1);
  addField(json, sizeof json, "p", lastHpa, 1);
  addField(json, sizeof json, "aq_ppm", lastPpm, 0);
  if (strlen(json) == 1) return;     // nothing measured: no message
  json[strlen(json) - 1] = '}';      // the last comma becomes the closing brace
  sendMqtt("env", json);
  lastEnvSentAt = millis();
}

// Send the fan / sign / buzzer state, but only when it changed (or when forced for a fresh bridge).
void sendActuators(bool force) {
  static bool sentFan = false;
  static bool sentBuzzer = false;
  static int sentSign = -1;
  if (!force && fanOn == sentFan && buzzerOn == sentBuzzer && currentSign() == sentSign) return;
  sentFan = fanOn;
  sentBuzzer = buzzerOn;
  sentSign = currentSign();
  const char* sign = "green";
  if (currentSign() == SIGN_AMBER) sign = "amber";
  if (currentSign() == SIGN_RED) sign = "red";
  char json[96];
  snprintf(json, sizeof json, "{\"fan\":%s,\"sign\":\"%s\",\"buzzer\":%s}", fanOn ? "true" : "false", sign,
           buzzerOn ? "true" : "false");
  sendMqtt("actuator/state", json);
}

void showLiveLine() {
  char text[96];
  snprintf(text, sizeof text, ">> inside %2d/%-2d %-5s | door %c%c | fan %-3s | %4.1f C | %s", count, capacity,
           signWord(), counter.zoneA() ? 'A' : '.', counter.zoneB() ? 'B' : '.', fanOn ? "ON" : "off", lastTempC,
           bridgeOnline() ? "online" : "local");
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
  snprintf(text, sizeof text, "door     : %s  PIR A %s  PIR B %s", door::stateName(counter.state()),
           pirA ? "HIGH" : "low", pirB ? "HIGH" : "low");
  panelRow(text);
  if (fanOn) {
    snprintf(text, sizeof text, "fan      : ON (hot and busy)");
  } else {
    if (fanBusyPercent == 0) {
      snprintf(text, sizeof text, "fan      : off (on above %.1f C)", fanOnC);
    } else {
      snprintf(text, sizeof text, "fan      : off (on above %.1f C, %d+ in)", fanOnC, busyAbove() + 1);
    }
  }
  panelRow(text);
  if (!bridgeOnline()) {
    snprintf(text, sizeof text, "back end : not connected, fan rule runs here");
  } else if (fanAuto) {
    snprintf(text, sizeof text, "back end : connected, fan auto (rule runs here)");
  } else {
    snprintf(text, sizeof text, "back end : connected, fan obeys Node-RED");
  }
  panelRow(text);
  Serial.println("+------------------------------------------------+");
  Serial.println();
}

void printHelp() {
  hideLiveLine();
  Serial.println();
  Serial.println("Controls");
  Serial.println("  PIR A, then PIR B       walk IN: click each one's 'Simulate motion', B within 3 s of A");
  Serial.println("  PIR B, then PIR A       walk OUT");
  Serial.println("                           each PIR stays HIGH for 3 s, like a real HC-SR501");
  Serial.println("  green button / key 1   ENTER: one student walks in");
  Serial.println("  red button   / key 2   EXIT:  one student walks out");
  Serial.println("  CAPACITY slider        lab limit, 1..40");
  Serial.printf("  BME280 slider          temperature: fan on above %.1f C when over %d%% full\r\n", fanOnC,
                fanBusyPercent);
  Serial.println("  MQ-135 slider          air quality: measured and shown, not used by the fan");
  Serial.println("Serial commands");
  Serial.println("  +  -  count N  cap N  reset  status  help  fan on|off|auto  fanrule <C> <%>");
  Serial.println("Back end: run tools/wokwi_bridge.py on the laptop (sim/wokwi/README.md)");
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
  buzzerOn = true;
  sendActuators(false);
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(150);
    digitalWrite(PIN_BUZZER, LOW);
    delay(150);
  }
  buzzerOn = false;
  sendActuators(false);
}

void setFan(bool on) {
  fanOn = on;
  bool level = on;
  if (RELAY_ACTIVE_LOW) level = !on;
  digitalWrite(PIN_RELAY, level ? HIGH : LOW);
  sendActuators(false);
}

// ---------------------------------------------------------------------------
// Count and capacity
// ---------------------------------------------------------------------------
void personEnters() {
  bool wasAlreadyFull = count >= capacity;
  count++;
  logStart("ENTER");
  printCountLine();
  showSign();
  sendDoorEvent("in");
  sendOccupancy();
  sendActuators(false);
  updateFan();  // the fan depends on the count, so re-check it now
  if (wasAlreadyFull) {
    logStart("BUZZER");
    Serial.println("3 beeps: someone entered a full lab");
    beepFullWarning();
  }
}

void personExits() {
  if (count == 0) {
    logStart("EXIT");
    Serial.println("ignored: the lab is already empty");
    return;
  }
  count--;
  logStart("EXIT");
  printCountLine();
  showSign();
  sendDoorEvent("out");
  sendOccupancy();
  sendActuators(false);
  updateFan();  // the fan depends on the count, so re-check it now
}

void setCount(int newCount, const char* tag) {
  if (newCount < 0) newCount = 0;
  count = newCount;
  logStart(tag);
  printCountLine();
  showSign();
  sendOccupancy();
  sendActuators(false);
  updateFan();  // the fan depends on the count, so re-check it now
}

void setCapacity(int newCapacity) {
  if (newCapacity < 1) newCapacity = 1;
  capacity = newCapacity;
  logStart("CAPACITY");
  printCountLine();
  showSign();
  sendOccupancy();
  sendActuators(false);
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
// Door counting with the two PIRs (same logic as the pir bring-up sketch)
// ---------------------------------------------------------------------------
void updateDoor() {
  static uint32_t lastSampleAt = 0;
  if (millis() - lastSampleAt < DOOR_SAMPLE_PERIOD_MS) return;  // sample at the rate config.h expects
  lastSampleAt = millis();

  bool a = digitalRead(PIN_PIR_A) == HIGH;
  bool b = digitalRead(PIN_PIR_B) == HIGH;
  if (PIR_SWAP_AB) {
    bool tmp = a;
    a = b;
    b = tmp;
  }
  pirA = a;
  pirB = b;

  door::State before = counter.state();
  door::Event event = counter.update(a, b, millis());

  // Log every state change so you can follow the state machine of plan §6.3 as you click the PIRs.
  if (counter.state() != before) {
    logStart("DOOR");
    Serial.printf("%-10s -> %-10s  PIR A %-4s  PIR B %-4s", door::stateName(before), door::stateName(counter.state()),
                  a ? "HIGH" : "low", b ? "HIGH" : "low");
    if (counter.state() == door::WAIT_CLEAR) Serial.print("  (timed out: wait for both PIRs to go low)");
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
// fanOnC and fanBusyPercent start at the config.h defaults and change with "fanrule <C> <%>".
void updateFan() {
  // With the back end connected, Node-RED runs this rule and sends cmd/fan (see commandFan below),
  // unless the dashboard set the fan to "auto".
  if (bridgeOnline() && !fanAuto) return;
  bool wanted = fanOn;
  if (!haveBme || isnan(lastTempC)) {
    wanted = false;  // no temperature, no rule
  } else if (labIsBusy() && lastTempC > fanOnC) {
    wanted = true;
  } else if (!labIsBusy() || lastTempC < fanOffC()) {
    wanted = false;
  }
  if (wanted == fanOn) return;

  setFan(wanted);
  logStart(wanted ? "FAN ON" : "FAN OFF");
  if (wanted) {
    Serial.printf("%.1f C is above %.1f C and %d / %d students is over %d%%\r\n", lastTempC, fanOnC, count,
                  capacity, fanBusyPercent);
  } else if (!labIsBusy()) {
    Serial.printf("%d / %d students is %d%% or less\r\n", count, capacity, fanBusyPercent);
  } else {
    Serial.printf("cooled to %.1f C, below %.1f C\r\n", lastTempC, fanOffC());
  }
}

void updateAir() {
  if (haveBme) {
    lastTempC = bme.readTemperature();
    lastRh = bme.readHumidity();
    lastHpa = bme.readPressure() / 100.0f;  // Pa -> hPa
  }
  lastPpm = readAirPpm(lastTempC, lastRh);  // shown on the panel and in the log, not used by the fan
  bool changed = airChanged();
  if (changed) printAirLine();
  // To the back end every ENV_PERIOD_MS (10 s, like the real node), or at once when a slider moved.
  if (changed || millis() - lastEnvSentAt >= ENV_PERIOD_MS) sendEnv();
  updateFan();
}

// cmd/fan from the back end, typed in by the bridge as "fan on", "fan off" or "fan auto".
void commandFan(String arg) {
  logStart("FAN CMD");
  if (arg == "auto") {
    fanAuto = true;
    Serial.println("auto: the node applies the fan rule itself");
    updateFan();
    return;
  }
  if (arg != "on" && arg != "off") {
    Serial.println("use: fan on | fan off | fan auto");
    return;
  }
  fanAuto = false;
  Serial.printf("%s, from the back end\r\n", arg.c_str());
  setFan(arg == "on");
}

// cmd/fan_rule from the back end, typed in by the bridge as "fanrule 29.5 80" (or typed by you).
// The node keeps these settings for its own rule, used when the back end is gone or the fan is on "auto".
void commandFanRule(String args) {
  args.trim();
  int space = args.indexOf(' ');
  float onC = args.substring(0, space).toFloat();
  int percent = args.substring(space + 1).toInt();
  logStart("FAN RULE");
  // Same limits as the back end. toFloat()/toInt() return 0 for text that isn't a number.
  if (space < 0 || onC < 15 || onC > 40 || percent < 0 || percent > 100) {
    Serial.println("use: fanrule <15-40 C> <0-100 %>, e.g. fanrule 29.5 80 (0 % = temperature only)");
    return;
  }
  fanOnC = onC;
  fanBusyPercent = percent;
  if (percent == 0) {
    Serial.printf("fan on above %.1f C, whatever the number of people; off below %.1f C\r\n", fanOnC, fanOffC());
  } else {
    Serial.printf("fan on above %.1f C when more than %d%% full; off below %.1f C\r\n", fanOnC, percent, fanOffC());
  }
  updateFan();  // only acts when the node runs the rule itself (no back end, or fan "auto")
}

// Called every loop: notices when the bridge appears or disappears.
void checkBridge() {
  bool online = bridgeOnline();
  if (online == bridgeWasOnline) return;
  bridgeWasOnline = online;
  logStart("BACK END");
  if (online) {
    Serial.println("bridge connected: sending the current state; the fan now obeys Node-RED");
    fanAuto = false;
    sendOccupancy();
    sendEnv();
    sendActuators(true);
  } else {
    Serial.println("bridge gone (no heartbeat for 30 s): the node runs the fan rule itself again");
    updateFan();
  }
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
  } else if (line == "bridge on") {
    lastBridgeAt = millis();  // heartbeat from tools/wokwi_bridge.py; checkBridge() reacts to the change
    if (lastBridgeAt == 0) lastBridgeAt = 1;  // 0 means "never"
  } else if (line.startsWith("fan ")) {
    commandFan(line.substring(4));
  } else if (line.startsWith("fanrule ")) {
    commandFanRule(line.substring(8));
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
  pinMode(PIN_PIR_A, INPUT_PULLDOWN);  // an unplugged wire reads "no motion"
  pinMode(PIN_PIR_B, INPUT_PULLDOWN);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_RELAY, OUTPUT);
  setFan(false);
  analogSetPinAttenuation(PIN_MQ135, ADC_11db);
  analogSetPinAttenuation(PIN_SIM_CAPACITY, ADC_11db);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  haveBme = bme.begin(0x76, &Wire) || bme.begin(0x77, &Wire);
  ring.begin();
  ring.setBrightness(LED_BRIGHTNESS);
  lastSliderCapacity = readSliderCapacity();
  showSign();

  Serial.println("\r\n=== Lab demo (simulation) ===");
  if (!haveBme) Serial.println("BME280 NOT found: the hot-and-busy fan rule is off");
  printHelp();
  updateAir();
  printPanel();
}

void loop() {
  static uint32_t lastEnvAt = millis();

  updateDoor();
  if (wasPressed(enterButton)) personEnters();
  if (wasPressed(exitButton)) personExits();

  // Only react when the slider moves (Wokwi's ADC has no noise, so any change is a real move).
  int slider = readSliderCapacity();
  if (slider != lastSliderCapacity) {
    lastSliderCapacity = slider;
    setCapacity(slider);
  }

  if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));
  checkBridge();

  if (millis() - lastEnvAt >= DEMO_ENV_PERIOD_MS) {
    lastEnvAt = millis();
    updateAir();
  }

  // Redraw the live line every second, or right away after an event wiped it.
  static uint32_t lastLiveAt = 0;
  if (!liveLineShown || millis() - lastLiveAt >= 1000) {
    lastLiveAt = millis();
    showLiveLine();
  }
  delay(5);
}
