// WS2812 16-LED ring bring-up: cycles the door-sign colours, then a chase to check every LED.
// Brightness is capped at ~30% (LED_BRIGHTNESS), which keeps the ring under ~300 mA (plan §5).
// Wiring: DIN via 330 Ω, ring on 5 V, 1000 µF cap across the ring's 5 V/GND, common ground.
#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include "config.h"

Adafruit_NeoPixel ring(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);

struct Swatch { const char* name; uint8_t r, g, b; };
static const Swatch kColours[] = {
  {"GREEN  (available)",   0, 255,   0},
  {"AMBER  (almost full)", 255, 120,  0},
  {"RED    (full)",        255,   0,   0},
  {"PURPLE (sensor error)", 160,  0, 255},
  {"WHITE  (worst-case current)", 255, 255, 255},
};

static void fill(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < LED_COUNT; i++) ring.setPixelColor(i, ring.Color(r, g, b));
  ring.show();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  ring.begin();
  ring.setBrightness(LED_BRIGHTNESS);
  ring.clear();
  ring.show();
  Serial.println("\r\n=== WS2812 ring bring-up ===");
  Serial.printf("GPIO%d, %u LEDs, brightness %u/255 (%.0f%%)\r\n", PIN_LED, LED_COUNT, LED_BRIGHTNESS,
                LED_BRIGHTNESS * 100.0 / 255);
}

void loop() {
  for (const auto& c : kColours) {
    // Each LED draws up to ~20 mA per channel at full brightness; scale by channels lit and brightness.
    float mA = LED_COUNT * 20.0f * (c.r + c.g + c.b) / 255.0f * LED_BRIGHTNESS / 255.0f;
    Serial.printf("%-30s est. %.0f mA\r\n", c.name, mA);
    fill(c.r, c.g, c.b);
    delay(2000);
  }
  Serial.println("chase: one blue LED should walk around all 16 positions");
  for (int i = 0; i < LED_COUNT; i++) {
    ring.clear();
    ring.setPixelColor(i, ring.Color(0, 0, 255));
    ring.show();
    delay(80);
  }
  ring.clear();
  ring.show();
  delay(500);
}
