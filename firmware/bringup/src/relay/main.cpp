// Relay + fan bring-up: toggles the relay every 3 s and prints the expected state.
// Fan wiring: 5 V -> relay COM, relay NO -> fan +, fan - -> GND.
// If the module's LED/click never turns OFF, it's a low-level-trigger board that 3.3 V can't fully
// release: use the RM1V, set its jumper, or drive IN through an NPN (plan §5 relay note).
// If ON and OFF are swapped, flip RELAY_ACTIVE_LOW in config.h.
#include <Arduino.h>
#include "config.h"

static void setRelay(bool on) {
  bool level = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(PIN_RELAY, level ? HIGH : LOW);
  Serial.printf("relay %s  (GPIO%d = %s)  -> fan should be %s\r\n", on ? "ON " : "OFF", PIN_RELAY,
                level ? "HIGH" : "LOW", on ? "SPINNING" : "stopped");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_RELAY, OUTPUT);
  setRelay(false);
  Serial.printf("\r\n=== Relay bring-up (RELAY_ACTIVE_LOW=%s) ===\r\n", RELAY_ACTIVE_LOW ? "true" : "false");
}

void loop() {
  delay(3000);
  setRelay(true);
  delay(3000);
  setRelay(false);
}
