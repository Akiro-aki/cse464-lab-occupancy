// Fan output bring-up: switches the fan output on and off every 3 s and prints the expected state.
// For now the fan is a stand-in LED: D26 -> 220 Ω -> LED anode, LED cathode (short leg) -> GND.
// Later, with the relay: 5 V -> relay COM, relay NO -> fan +, fan - -> GND, D26 -> relay IN.
// If the relay's LED/click never turns OFF, it's a low-level-trigger board that 3.3 V can't fully
// release: use the RM1V, set its jumper, or drive IN through an NPN (plan §5 relay note).
// If ON and OFF are swapped, flip FAN_ACTIVE_LOW in config.h.
#include <Arduino.h>
#include "config.h"

static void setFan(bool on) {
  bool level = FAN_ACTIVE_LOW ? !on : on;
  digitalWrite(PIN_FAN, level ? HIGH : LOW);
  Serial.printf("fan %s  (GPIO%d = %s)  -> fan LED should be %s\r\n", on ? "ON " : "OFF", PIN_FAN,
                level ? "HIGH" : "LOW", on ? "lit" : "dark");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_FAN, OUTPUT);
  setFan(false);
  Serial.printf("\r\n=== Fan output bring-up (FAN_ACTIVE_LOW=%s) ===\r\n", FAN_ACTIVE_LOW ? "true" : "false");
}

void loop() {
  delay(3000);
  setFan(true);
  delay(3000);
  setFan(false);
}
