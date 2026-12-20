/**
 * Test_I2C_Connection.cpp
 *
 * Gentle standalone test for the 0.96" I2C OLED (SSD1306, 128x64).
 *
 * Why gentle: the previous version flashed a full-white screen and an 8x8
 * checkerboard. Those are maximum-current patterns; on a weak 3.3 V rail
 * they can look like "snow"/corruption and make the charge pump (or the
 * buck converter) whine. This version only draws thin lines, text, a small
 * block and a moving bar, so it verifies the panel without stressing it.
 *
 * Wiring (see config.h): SDA = GPIO15, SCL = GPIO16, VCC = 3V3, GND = GND.
 * Serial monitor: 115200.
 */

#include <Arduino.h>
#include <Wire.h>
#include <esp_system.h>
#include <Adafruit_SSD1306.h>

#include "config.h"

static const uint8_t OLED_ADDR_A = 0x3C;
static const uint8_t OLED_ADDR_B = 0x3D;

static Adafruit_SSD1306 oled(128, 64, &Wire, -1);
static uint8_t oledAddr = 0;

// ---------------------------------------------------------------------------
// bus helpers
// ---------------------------------------------------------------------------

static bool i2cAck(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

static uint8_t oledCommand(uint8_t addr, uint8_t cmd) {
    Wire.beginTransmission(addr);
    Wire.write(0x00);   // command stream
    Wire.write(cmd);
    return Wire.endTransmission();
}

static void printIdleLevels(const char* tag, bool configurePins) {
    if (configurePins) {
        pinMode(I2C_SDA_PIN, INPUT_PULLUP);
        pinMode(I2C_SCL_PIN, INPUT_PULLUP);
        delay(10);
    }

    int sda = digitalRead(I2C_SDA_PIN);
    int scl = digitalRead(I2C_SCL_PIN);

    Serial.printf("[bus] %s: SDA(GPIO%d)=%d  SCL(GPIO%d)=%d\n",
                  tag, I2C_SDA_PIN, sda, I2C_SCL_PIN, scl);

    if (!sda || !scl) {
        Serial.println("[bus] WARNING: a line is stuck LOW (short or SDA/SCL swapped with GND/VCC)");
    }
}

static void scanBus() {
    Serial.println("[scan] probing 0x08..0x77 ...");
    uint8_t found = 0;

    for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
        if (i2cAck(addr)) {
            ++found;
            const char* note = "";
            if (addr == OLED_ADDR_A || addr == OLED_ADDR_B) {
                note = " <- SSD1306 OLED";
            }
            Serial.printf("[scan] ACK 0x%02X%s\n", addr, note);
        }
        delay(1);
    }

    if (found == 0) {
        Serial.println("[scan] nothing found - check SDA/SCL, VCC and shared GND");
    } else {
        Serial.printf("[scan] %u device(s) responded\n", found);
    }
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

static void drawStaticScreen() {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);

    // thin frame
    oled.drawRect(0, 0, 128, 64, SSD1306_WHITE);
    oled.drawFastHLine(0, 11, 128, SSD1306_WHITE);

    oled.setTextSize(1);
    oled.setCursor(5, 3);
    oled.print("HomeBuddy");

    char line[22];
    snprintf(line, sizeof(line), "0x%02X  SSD1306", oledAddr);
    oled.setCursor(62, 3);
    oled.print(line);

    oled.setTextSize(2);
    oled.setCursor(10, 20);
    oled.print("OLED OK");

    oled.setTextSize(1);
    oled.setCursor(10, 42);
    oled.print("128x64  I2C 3.3V");
    oled.setCursor(10, 52);
    oled.print("no full-white pattern");

    // a small bright block: enough to prove pixels work, low current
    oled.fillRect(106, 40, 14, 14, SSD1306_WHITE);

    oled.display();
}

static void drawProgress(uint8_t percent) {
    constexpr int16_t X = 8;
    constexpr int16_t Y = 60;
    constexpr int16_t W = 112;

    oled.fillRect(X, Y, W, 3, SSD1306_BLACK);
    oled.drawRect(X, Y, W, 3, SSD1306_WHITE);

    int16_t fill = static_cast<int16_t>(W * percent / 100);
    if (fill > 2) {
        oled.fillRect(X + 1, Y + 1, fill - 2, 1, SSD1306_WHITE);
    }
    oled.display();
}

// ---------------------------------------------------------------------------
// test
// ---------------------------------------------------------------------------

static void testOled(uint8_t addr) {
    Serial.println();
    Serial.println("--------------------------------------------------");
    Serial.printf("[oled] testing address 0x%02X\n", addr);

    uint8_t err = oledCommand(addr, 0xAE);  // display off
    Serial.printf("[oled] command 0xAE -> %s (%u)\n", err == 0 ? "ACK" : "NACK", err);

    err = oledCommand(addr, 0xAF);          // display on
    Serial.printf("[oled] command 0xAF -> %s (%u)\n", err == 0 ? "ACK" : "NACK", err);

    bool ok = oled.begin(SSD1306_SWITCHCAPVCC, addr, false, false);
    Serial.printf("[oled] Adafruit begin() = %s\n", ok ? "true" : "false");

    if (!ok) {
        Serial.println("[oled] begin() failed - check the address and module power");
        return;
    }

    Serial.println("[oled] stage 1: static frame + text for 5 s");
    drawStaticScreen();
    delay(5000);

    Serial.println("[oled] stage 2: moving progress bar for 4 s (proves refresh)");
    for (uint8_t p = 0; p <= 100; p += 10) {
        drawProgress(p);
        delay(400);
    }

    Serial.println("[oled] stage 3: invert for 1 s (whole screen, same current)");
    oled.invertDisplay(true);
    delay(1000);
    oled.invertDisplay(false);

    Serial.println("[oled] stage 4: back to the static screen");
    drawStaticScreen();

    Serial.println("[oled] done - if this looks clean, the panel is fine");
    Serial.println("[oled] note: a high-pitched whine during bright patterns is the");
    Serial.println("[oled]       charge pump / buck converter, not a damaged panel");
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(115200);
    delay(600);

    Serial.println();
    Serial.println("==================================================");
    Serial.println("  HomeBuddy - gentle 0.96\" OLED test");
    Serial.println("==================================================");

    Serial.printf("[sys] reset reason = %d\n", static_cast<int>(esp_reset_reason()));
    Serial.printf("[sys] chip = %s\n", ESP.getChipModel());

    printIdleLevels("before Wire.begin", true);

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);
    delay(30);
    Wire.setClock(100000);

    printIdleLevels("after Wire.begin", false);
    scanBus();

    for (uint8_t i = 0; i < 2; ++i) {
        uint8_t candidate = (i == 0) ? OLED_ADDR_A : OLED_ADDR_B;
        if (i2cAck(candidate)) {
            oledAddr = candidate;
            break;
        }
    }

    if (oledAddr) {
        testOled(oledAddr);
    } else {
        Serial.println("[oled] no SSD1306 at 0x3C / 0x3D");
        Serial.println("[oled] check: VCC 3.3V, GND shared with ESP32, SDA=15, SCL=16");
    }

    Serial.println();
    Serial.println("==================================================");
    Serial.println("  done - heartbeat every 5 s");
    Serial.println("==================================================");
}

void loop() {
    static uint32_t last = 0;
    if (millis() - last >= 5000) {
        last = millis();
        Serial.printf("[alive] %lus  oled=0x%02X\n",
                      static_cast<unsigned long>(millis() / 1000), oledAddr);
    }
    delay(50);
}
