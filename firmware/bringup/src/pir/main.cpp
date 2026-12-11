// PIR bring-up for the two door PIRs (plan §5, §6.3): A = outside half of the doorway, B = inside half.
// Use it to mount, aim and tune the sensors before the real firmware exists. It prints:
//   - every rising/falling edge of each PIR, with how long OUT stayed HIGH. After a quick wave, that is
//     the hold time: write it into PIR_HOLD_MS in config.h;
//   - ENTER / EXIT from the same DoorCounter state machine the firmware uses, so you can walk through the
//     door and see whether it counts. Walking IN must print "A" before "B". If B comes first, set
//     PIR_SWAP_AB = true in config.h (or swap the wires).
// HC-SR501 set-up: jumper on "H" (repeat trigger), time pot fully anticlockwise (shortest hold), and
// narrow each sensor's view with a tube or card blinders so it only sees its own half of the doorway.
// After power-up each sensor needs ~60 s to settle; early triggers are normal.
#include <Arduino.h>
#include "DoorCounter.h"
#include "config.h"

// The state for one PIR, so the same code handles A and B.
struct Pir {
  const char* name;
  int pin;
  bool high;
  uint32_t risingAt;
  uint32_t fallingAt;
};

Pir pirA = {"A (outside)", PIN_PIR_A, false, 0, 0};
Pir pirB = {"B (inside) ", PIN_PIR_B, false, 0, 0};
door::DoorCounter counter(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
int enters = 0;
int exits = 0;

// Read one PIR and print a line when its output changes.
bool readPir(Pir& p) {
  bool now = digitalRead(p.pin) == HIGH;
  uint32_t t = millis();
  if (now && !p.high) {
    // How long it was LOW before tells you about the HC-SR501 blocking time (~2.5 s after each LOW).
    Serial.printf("[%8.2f s] PIR %s HIGH  (was LOW for %.2f s)\r\n", t / 1000.0, p.name, (t - p.fallingAt) / 1000.0);
    p.risingAt = t;
  } else if (!now && p.high) {
    Serial.printf("[%8.2f s] PIR %s low   (was HIGH for %.2f s)\r\n", t / 1000.0, p.name, (t - p.risingAt) / 1000.0);
    p.fallingAt = t;
  }
  p.high = now;
  return now;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  // Pull-down so an unplugged wire reads "no motion" instead of floating noise.
  pinMode(PIN_PIR_A, INPUT_PULLDOWN);
  pinMode(PIN_PIR_B, INPUT_PULLDOWN);
  Serial.println("\r\n=== Two-PIR door bring-up ===");
  Serial.printf("PIR A (outside) on GPIO%d, PIR B (inside) on GPIO%d. Swap A/B in software: %s\r\n", PIN_PIR_A,
                PIN_PIR_B, PIR_SWAP_AB ? "yes" : "no");
  Serial.printf("Expected hold time %lu ms, crossing timeout %lu ms (config.h)\r\n", (unsigned long)PIR_HOLD_MS,
                (unsigned long)DOOR_CROSSING_TIMEOUT_MS);
  Serial.println("Wait ~60 s for the sensors to settle, then walk through the door slowly, one person at a time.");
}

void loop() {
  static uint32_t lastSampleAt = 0;
  if (millis() - lastSampleAt < DOOR_SAMPLE_PERIOD_MS) return;
  lastSampleAt = millis();

  bool a = readPir(pirA);
  bool b = readPir(pirB);
  if (PIR_SWAP_AB) {
    bool tmp = a;
    a = b;
    b = tmp;
  }

  door::State before = counter.state();
  door::Event event = counter.update(a, b, millis());
  if (counter.state() != before) {
    Serial.printf("             door: %s -> %s\r\n", door::stateName(before), door::stateName(counter.state()));
  }
  if (event == door::ENTER) {
    enters++;
    Serial.printf(">>> ENTER   (in %d, out %d, inside %d)\r\n", enters, exits, enters - exits);
  }
  if (event == door::EXIT) {
    exits++;
    Serial.printf("<<< EXIT    (in %d, out %d, inside %d)\r\n", enters, exits, enters - exits);
  }
}
