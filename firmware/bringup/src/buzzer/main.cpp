// Buzzer bring-up: GPIO25 -> 1 kΩ -> NPN base; buzzer + to 5 V, buzzer - to the collector.
// Plays the two patterns the firmware uses: a single chirp and the 3-beep "lab full" warning.
// Note: an ACTIVE buzzer beeps by itself on DC. If you only hear faint clicks, it's a passive one.
#include <Arduino.h>
#include "config.h"

static void beep(int ms) {
  digitalWrite(PIN_BUZZER, HIGH);
  delay(ms);
  digitalWrite(PIN_BUZZER, LOW);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  Serial.println("\r\n=== Buzzer bring-up ===");
}

void loop() {
  Serial.println("single chirp (100 ms)");
  beep(100);
  delay(2000);
  Serial.println("FULL warning: 3 x 150 ms");
  for (int i = 0; i < 3; i++) { beep(150); delay(150); }
  delay(3000);
}
