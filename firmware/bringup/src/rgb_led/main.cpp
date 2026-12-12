// RGB status LED bring-up: one 5 mm common-cathode RGB LED (plan §5, §6.4).
// Wiring: longest leg (cathode) to GND; red leg -> 220 Ω -> GPIO18, green -> 100 Ω -> GPIO19,
// blue -> 100 Ω -> GPIO23. Common cathode means a leg lights when its pin is HIGH.
// First each colour alone (to catch swapped legs), then the door-sign colours.
#include <Arduino.h>
#include "config.h"

struct Swatch { const char* name; uint8_t r, g, b; };
static const Swatch kSingles[] = {
  {"red leg only   (GPIO18)", 255, 0, 0},
  {"green leg only (GPIO19)", 0, 255, 0},
  {"blue leg only  (GPIO23)", 0, 0, 255},
};
static const Swatch kSignColours[] = {
  {"GREEN  (available)",    0, 255, 0},
  {"AMBER  (almost full)",  255, LED_AMBER_GREEN, 0},
  {"RED    (full)",         255, 0, 0},
  {"PURPLE (sensor error)", 160, 0, 255},
};

// analogWrite uses the ESP32's LEDC PWM, so 0-255 sets the brightness of each leg.
static void setLed(uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(PIN_LED_R, r);
  analogWrite(PIN_LED_G, g);
  analogWrite(PIN_LED_B, b);
}

static void show(const Swatch& c) {
  Serial.printf("%s\r\n", c.name);
  setLed(c.r, c.g, c.b);
  delay(2000);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  setLed(0, 0, 0);
  Serial.println("\r\n=== RGB LED bring-up ===");
  Serial.printf("R=GPIO%d  G=GPIO%d  B=GPIO%d, common cathode to GND\r\n", PIN_LED_R, PIN_LED_G, PIN_LED_B);
  Serial.println("If a colour below doesn't match the line printed, two legs are swapped.");
  Serial.println("If nothing lights at all, the LED may be common ANODE: the long leg would go to 3V3.");
}

void loop() {
  for (const auto& c : kSingles) show(c);
  for (const auto& c : kSignColours) show(c);
  Serial.println("off");
  setLed(0, 0, 0);
  delay(1000);
}
