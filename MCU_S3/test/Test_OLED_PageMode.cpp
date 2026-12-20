/**
 * Test_OLED_PageMode.cpp
 *
 * Decisive test for the 0.96" I2C OLED when the normal Adafruit output looks
 * like snow / mostly-lit dots.
 *
 * Why: Adafruit_SSD1306::display() uses the SSD1306 "horizontal addressing"
 * commands 0x21 / 0x22. Some 128x64 modules actually carry an SH1106 (or a
 * page-mode-only clone). Those chips ignore 0x21 / 0x22, so the whole 1 KB
 * frame buffer is written into page 0: only the top 8 pixel rows move and the
 * other 7 pages keep random power-on data -> exactly the "snow + moving top
 * strip" symptom.
 *
 * This sketch draws with Adafruit_GFX but pushes the buffer page by page with
 * the classic page-mode commands (0xB0..0xB7 + column), which both SSD1306 and
 * SH1106 understand.
 *
 * Wiring (see config.h): SDA = GPIO15, SCL = GPIO16, VCC = 3V3, GND = GND.
 * Serial monitor: 115200.
 */

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>

#include "config.h"

static const uint8_t OLED_ADDR = 0x3C;

static TwoWire& bus = Wire;
static Adafruit_SSD1306 oled(128, 64, &bus, -1);

static void cmd(uint8_t c) {
    bus.beginTransmission(OLED_ADDR);
    bus.write(0x00);
    bus.write(c);
    bus.endTransmission();
}

// Push the GFX buffer with page addressing: works on SSD1306 and SH1106.
static void flushPages() {
    const uint8_t* buf = oled.getBuffer();
    if (!buf) return;

    for (uint8_t page = 0; page < 8; ++page) {
        bus.beginTransmission(OLED_ADDR);
        bus.write(0x00);              // command stream
        bus.write(0xB0 | page);       // page start
        bus.write(0x00);              // column low nibble = 0
        bus.write(0x10);              // column high nibble = 0
        bus.endTransmission();

        const uint8_t* row = buf + page * 128;
        for (uint8_t x = 0; x < 128; x += 16) {
            bus.beginTransmission(OLED_ADDR);
            bus.write(0x40);          // data stream
            bus.write(row + x, 16);
            bus.endTransmission();
        }
    }
}

static void drawStatic() {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);

    oled.drawRect(0, 0, 128, 64, SSD1306_WHITE);

    // orientation markers: TOP must be at the top, BOTTOM at the bottom
    oled.setTextSize(1);
    oled.setCursor(16, 3);
    oled.print("TOP");
    oled.setCursor(44, 55);
    oled.print("BOTTOM");

    // top-left corner marker
    oled.fillRect(2, 2, 10, 10, SSD1306_WHITE);

    oled.setTextSize(2);
    oled.setCursor(52, 16);
    oled.print("HB");

    oled.setTextSize(1);
    oled.setCursor(34, 36);
    oled.print("PAGE MODE");

    flushPages();
}

static void drawBar(uint8_t x) {
    oled.fillRect(8, 45, 112, 6, SSD1306_BLACK);
    oled.fillRect(8 + x, 45, 6, 6, SSD1306_WHITE);
    flushPages();
}

void setup() {
    Serial.begin(115200);
    delay(600);

    Serial.println();
    Serial.println("==================================================");
    Serial.println("  HomeBuddy - OLED page-mode test");
    Serial.println("  (works for SSD1306 and SH1106)");
    Serial.println("==================================================");

    bus.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);
    delay(50);
    bus.setClock(100000);

    bus.beginTransmission(OLED_ADDR);
    Serial.printf("[i2c] 0x%02X -> %s\n", OLED_ADDR,
                  bus.endTransmission() == 0 ? "ACK" : "NACK");

    if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR, false, false)) {
        Serial.println("[oled] begin() failed");
        return;
    }

    // Switch the controller to page addressing mode.
    // SSD1306: 0x20 0x02 = page mode. SH1106: ignored, page mode is native.
    cmd(0x20);
    cmd(0x02);

    Serial.println("[oled] static screen: TOP marker + HB + BOTTOM for 6 s");
    drawStatic();
    delay(6000);

    Serial.println("[oled] moving bar 6 s: left -> right (tells orientation)");
    for (uint8_t x = 0; x <= 100; x += 4) {
        drawBar(x);
        delay(120);
    }

    Serial.println("[oled] back to static screen");
    drawStatic();

    Serial.println("[oled] done. If text is readable, the panel is fine and the");
    Serial.println("[oled] issue is the SSD1306-only 0x21/0x22 addressing.");
}

void loop() {
    static uint32_t last = 0;
    if (millis() - last >= 5000) {
        last = millis();
        Serial.printf("[alive] %lus\n", static_cast<unsigned long>(millis() / 1000));
    }
    delay(50);
}
