#include <Arduino.h>
#include <TFT_eSPI.h>

// ---------------------------------------------------------------------------
// Minimal TFT hardware check (ILI9341 240x320, SPI)
//
// Use this when the UI demo runs (serial logs appear) but the panel stays dark.
//   1. prints a checkpoint before and after tft.init()
//   2. flashes red / green / blue / white for ~0.9 s each
//   3. draws a static "TFT OK" screen and prints a heartbeat every second
//
// If the serial log reaches [1] init done but the panel never lights:
//   - check module VCC / GND (measure at the pins, not at the PSU)
//   - check the LED (BLK) pin: most modules need it tied to 3.3V
//   - if LED is wired to a GPIO instead, set BL_PIN below (e.g. 7)
// ---------------------------------------------------------------------------

#define BL_PIN -1   // set to the GPIO number if LED/BLK is driven by a GPIO

TFT_eSPI tft;

void setup() {
    Serial.begin(115200);
    delay(800);

    Serial.println();
    Serial.println("=== TFT hardware check ===");
    Serial.println("[cfg] ILI9341 240x320, MOSI=11 MISO=12 SCLK=13 CS=10 DC=9 RST=8");

#if BL_PIN >= 0
    pinMode(BL_PIN, OUTPUT);
    digitalWrite(BL_PIN, HIGH);
    Serial.printf("[bl] GPIO%d driven HIGH\n", BL_PIN);
#else
    Serial.println("[bl] no backlight GPIO configured (LED/BLK should be tied to 3.3V)");
#endif

    Serial.println("[1] tft.init() ...");
    tft.init();
    Serial.println("[1] init done");
    tft.setRotation(0);
    tft.setTextDatum(TL_DATUM);
    Serial.printf("[1] tft size reported: %dx%d\n", tft.width(), tft.height());

    const uint16_t colors[4] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE};
    const char* names[4] = {"RED", "GREEN", "BLUE", "WHITE"};
    for (uint8_t i = 0; i < 4; ++i) {
        Serial.printf("[2] fillScreen(%s)\n", names[i]);
        tft.fillScreen(colors[i]);
        delay(900);
    }

    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("TFT OK", 62, 96, 4);
    tft.drawString("ILI9341 240x320", 38, 136, 2);
    tft.drawString("SPI write path is alive", 16, 162, 1);
    Serial.println("[3] static screen drawn");
}

void loop() {
    static uint32_t last = 0;
    static uint16_t count = 0;

    if (millis() - last >= 1000) {
        last = millis();
        ++count;

        char buf[24];
        snprintf(buf, sizeof(buf), "alive %u", static_cast<unsigned>(count));
        tft.fillRect(0, 220, 240, 24, TFT_BLACK);
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.drawString(buf, 10, 224, 2);

        Serial.printf("[4] heartbeat %u\n", static_cast<unsigned>(count));
    }
}
