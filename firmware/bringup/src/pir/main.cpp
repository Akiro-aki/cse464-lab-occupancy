// PIR HC-SR501 bring-up: prints every rising/falling edge with a timestamp and the pulse length.
// Set the board's jumper to "H" (repeat trigger) and the time pot fully anticlockwise (~3 s),
// so OUT stays HIGH while someone keeps moving. The firmware does its own 10-minute timing.
#include <Arduino.h>
#include "config.h"

void setup() {
  Serial.begin(115200);
  delay(500);
  // Pull-down so an unplugged wire reads "no motion" instead of floating noise.
  pinMode(PIN_PIR, INPUT_PULLDOWN);
  Serial.println("\r\n=== PIR bring-up ===");
  Serial.printf("GPIO%d. The sensor needs ~60 s after power-up to settle; early triggers are normal.\r\n", PIN_PIR);
}

void loop() {
  static int last = -1;
  static uint32_t risingAt = 0, lastMotionAt = 0;
  int now = digitalRead(PIN_PIR);
  uint32_t t = millis();

  if (now != last) {
    if (now == HIGH) {
      risingAt = t;
      Serial.printf("[%8.1f s] MOTION   (quiet for %.1f s before this)\r\n", t / 1000.0, (t - lastMotionAt) / 1000.0);
    } else if (last == HIGH) {
      lastMotionAt = t;
      Serial.printf("[%8.1f s] no motion (OUT was HIGH for %.1f s)\r\n", t / 1000.0, (t - risingAt) / 1000.0);
    } else {
      Serial.printf("[%8.1f s] start: OUT=LOW\r\n", t / 1000.0);
    }
    last = now;
  }
  delay(20);
}
