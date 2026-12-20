#include "I2C_display.h"

#include <Wire.h>

#include "config.h"

namespace {

constexpr uint8_t OLED_ADDR_A = 0x3C;
constexpr uint8_t OLED_ADDR_B = 0x3D;
constexpr uint8_t OLED_W = 128;
constexpr uint8_t OLED_H = 64;

}  // namespace

I2CDisplay::I2CDisplay() : _wire(&Wire), _oled(OLED_W, OLED_H, &Wire, -1) {}

// ---------------------------------------------------------------------------
// init
// ---------------------------------------------------------------------------

bool I2CDisplay::begin() {
    _wire->begin(I2C_SDA_PIN, I2C_SCL_PIN, static_cast<uint32_t>(I2C_CLOCK_HZ));
    delay(30);

    Serial.printf("[i2c] bus on SDA=%d SCL=%d @ %luHz\n",
                  I2C_SDA_PIN, I2C_SCL_PIN,
                  static_cast<unsigned long>(I2C_CLOCK_HZ));

    _scan();

    if (!_oledAddr) {
        Serial.println("[oled] no SSD1306 found (expected 0x3C or 0x3D)");
        return false;
    }

    _oledReady = _oled.begin(SSD1306_SWITCHCAPVCC, _oledAddr, false, false);
    if (_oledReady) {
        // Adafruit uses the SSD1306-only horizontal addressing (0x21/0x22).
        // SH1106 / page-mode clones ignore those and pile the whole buffer
        // into page 0, which looks like snow. Page mode works on both.
        _cmd(0x20);
        _cmd(0x02);
        _oled.clearDisplay();
        _flush();
        Serial.printf("[oled] SSD1306 ready at 0x%02X\n", _oledAddr);
    } else {
        Serial.printf("[oled] begin() failed at 0x%02X\n", _oledAddr);
    }

    return _oledReady;
}

void I2CDisplay::_scan() {
    Serial.println("[i2c] scanning 0x08..0x77 ...");
    uint8_t found = 0;

    for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
        _wire->beginTransmission(addr);
        uint8_t err = _wire->endTransmission();

        if (err == 0) {
            ++found;
            Serial.printf("[i2c] device found at 0x%02X\n", addr);

            if (!_oledAddr && (addr == OLED_ADDR_A || addr == OLED_ADDR_B)) {
                _oledAddr = addr;
            }
        }
        delay(1);
    }

    if (found == 0) {
        Serial.println("[i2c] nothing on the bus - check SDA/SCL/VCC/GND wiring");
    } else {
        Serial.printf("[i2c] %u device(s) found\n", found);
    }
}

// ---------------------------------------------------------------------------
// page-mode flush (SSD1306 + SH1106)
// ---------------------------------------------------------------------------

void I2CDisplay::_cmd(uint8_t c) {
    _wire->beginTransmission(_oledAddr);
    _wire->write(0x00);   // command stream
    _wire->write(c);
    _wire->endTransmission();
}

void I2CDisplay::_flush() {
    const uint8_t* buf = _oled.getBuffer();
    if (!buf) return;

    for (uint8_t page = 0; page < 8; ++page) {
        _wire->beginTransmission(_oledAddr);
        _wire->write(0x00);
        _wire->write(0xB0 | page);   // page start
        _wire->write(0x00);          // column low nibble = 0
        _wire->write(0x10);          // column high nibble = 0
        _wire->endTransmission();

        const uint8_t* row = buf + page * OLED_W;
        for (uint8_t x = 0; x < OLED_W; x += 16) {
            _wire->beginTransmission(_oledAddr);
            _wire->write(0x40);      // data stream
            _wire->write(row + x, 16);
            _wire->endTransmission();
        }
    }
}

// ---------------------------------------------------------------------------
// dashboard
// ---------------------------------------------------------------------------

void I2CDisplay::oledClear() {
    if (!_oledReady) return;
    _oled.clearDisplay();
    _flush();
}

void I2CDisplay::oledBoot() {
    if (!_oledReady) return;

    Status s{};
    s.battery = 100;
    oledShowStatus(s);
}

void I2CDisplay::_drawWifiBars(int16_t x, int16_t baseY, int16_t rssi,
                               bool wifi, bool mqtt) {
    constexpr int16_t W = 7;
    constexpr int16_t GAP = 4;

    uint8_t level = 0;
    if (wifi) {
        if (rssi >= -55) level = 4;
        else if (rssi >= -65) level = 3;
        else if (rssi >= -75) level = 2;
        else level = 1;
    }

    for (uint8_t i = 0; i < 4; ++i) {
        int16_t h = 8 + i * 7;              // 8, 15, 22, 29
        int16_t bx = x + i * (W + GAP);
        int16_t by = baseY - h;

        if (i < level && mqtt) {
            _oled.fillRect(bx, by, W, h, SSD1306_WHITE);
        } else {
            _oled.drawRect(bx, by, W, h, SSD1306_WHITE);
        }
    }

    if (!wifi) {
        _oled.drawLine(x, baseY, x + 4 * W + 3 * GAP, baseY - 29,
                       SSD1306_WHITE);
    }
}

void I2CDisplay::_drawBattery(int16_t x, int16_t y, uint8_t percent) {
    if (percent > 100) percent = 100;

    constexpr int16_t W = 30;
    constexpr int16_t H = 14;

    _oled.drawRect(x, y, W, H, SSD1306_WHITE);
    _oled.fillRect(x + W, y + 4, 3, 6, SSD1306_WHITE);

    int16_t fillW = static_cast<int16_t>((W - 4) * percent / 100);
    if (fillW > 0) {
        _oled.fillRect(x + 2, y + 2, fillW, H - 4, SSD1306_WHITE);
    }
}

void I2CDisplay::_drawBatteryBar(int16_t x, int16_t y, int16_t w, int16_t h,
                                 uint8_t percent) {
    if (percent > 100) percent = 100;

    _oled.drawRoundRect(x, y, w, h, 3, SSD1306_WHITE);

    constexpr int16_t PAD = 2;
    int16_t innerW = w - 2 * PAD;
    int16_t innerH = h - 2 * PAD;
    int16_t fillW = static_cast<int16_t>(innerW * percent / 100);

    if (fillW > 0) {
        _oled.fillRect(x + PAD, y + PAD, fillW, innerH, SSD1306_WHITE);
    }

    // Quarter ticks: black inside the filled part, white in the empty part,
    // so the bar reads like four battery cells.
    for (uint8_t q = 1; q < 4; ++q) {
        int16_t offset = static_cast<int16_t>(innerW * q / 4);
        int16_t tx = x + PAD + offset;
        uint16_t color = (offset < fillW) ? SSD1306_BLACK : SSD1306_WHITE;
        _oled.drawFastVLine(tx, y + PAD, innerH, color);
    }

    char buf[5];
    snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(percent));
    _oled.setTextSize(1);
    _oled.setTextColor(SSD1306_WHITE);
    _oled.setCursor(x + w + 4, y);
    _oled.print(buf);
}

void I2CDisplay::_drawEnvelope(int16_t x, int16_t y, uint8_t unread) {
    constexpr int16_t W = 40;
    constexpr int16_t H = 24;

    _oled.drawRect(x, y, W, H, SSD1306_WHITE);
    _oled.drawLine(x, y, x + W / 2, y + H / 2, SSD1306_WHITE);
    _oled.drawLine(x + W - 1, y, x + W / 2, y + H / 2, SSD1306_WHITE);

    char buf[4];
    if (unread > 9) {
        snprintf(buf, sizeof(buf), "9+");
    } else {
        snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(unread));
    }

    constexpr int16_t R = 8;
    int16_t cx = x + W - 2;
    int16_t cy = y - 2;

    _oled.fillCircle(cx, cy, R, SSD1306_WHITE);

    int16_t tw = static_cast<int16_t>(strlen(buf) * 6);
    _oled.setTextSize(1);
    _oled.setTextColor(SSD1306_BLACK);
    _oled.setCursor(cx - tw / 2, cy - 3);
    _oled.print(buf);
    _oled.setTextColor(SSD1306_WHITE);
}

void I2CDisplay::_drawMiniWifi(int16_t x, int16_t baseY, int16_t rssi,
                               bool wifi, bool mqtt) {
    constexpr int16_t W = 3;
    constexpr int16_t GAP = 2;

    uint8_t level = 0;
    if (wifi) {
        if (rssi >= -55) level = 4;
        else if (rssi >= -65) level = 3;
        else if (rssi >= -75) level = 2;
        else level = 1;
    }

    for (uint8_t i = 0; i < 4; ++i) {
        int16_t h = 4 + i * 2;              // 4, 6, 8, 10
        int16_t bx = x + i * (W + GAP);
        int16_t by = baseY - h;

        if (i < level && mqtt) {
            _oled.fillRect(bx, by, W, h, SSD1306_WHITE);
        } else {
            _oled.drawRect(bx, by, W, h, SSD1306_WHITE);
        }
    }
}

void I2CDisplay::_drawMiniBattery(int16_t x, int16_t y, uint8_t percent) {
    if (percent > 100) percent = 100;

    constexpr int16_t W = 18;
    constexpr int16_t H = 9;

    _oled.drawRect(x, y, W, H, SSD1306_WHITE);
    _oled.fillRect(x + W, y + 3, 2, 4, SSD1306_WHITE);

    int16_t fillW = static_cast<int16_t>((W - 4) * percent / 100);
    if (fillW > 0) {
        _oled.fillRect(x + 2, y + 2, fillW, H - 4, SSD1306_WHITE);
    }
}

void I2CDisplay::_drawSmallEnvelope(int16_t x, int16_t y, uint8_t unread) {
    constexpr int16_t W = 16;
    constexpr int16_t H = 11;

    _oled.drawRect(x, y, W, H, SSD1306_WHITE);
    _oled.drawLine(x, y, x + W / 2, y + H / 2, SSD1306_WHITE);
    _oled.drawLine(x + W - 1, y, x + W / 2, y + H / 2, SSD1306_WHITE);

    if (unread == 0) return;

    char buf[4];
    if (unread > 9) {
        snprintf(buf, sizeof(buf), "9+");
    } else {
        snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(unread));
    }

    _oled.setTextSize(1);
    _oled.setTextColor(SSD1306_WHITE);
    _oled.setCursor(x + W + 4, y + 1);
    _oled.print(buf);
}

void I2CDisplay::oledShowStatus(const Status& status) {
    if (!_oledReady) return;

    _oled.clearDisplay();
    _oled.setTextColor(SSD1306_WHITE);

    _drawWifiBars(2, 36, status.rssi, status.wifi, status.mqtt);
    _drawBattery(92, 6, status.battery);

    if (status.unread > 0) {
        _drawEnvelope(44, 28, status.unread);
    }

    // full-width-ish battery gauge with the percentage printed at its end
    _drawBatteryBar(2, 55, 96, 8, status.battery);

    _flush();
}

// ---------------------------------------------------------------------------
// low-power lock screen (SPI panel is asleep)
// ---------------------------------------------------------------------------
//
//   [wifi bars]                         [battery]
//   [envelope] 3
//
//          [?] [?] [?] [?]
//
// POWER arms the prompt (????), digits 4-5-1-2 fill it with '*', PLAY checks.
// The four boxes are empty while unarmed so a stray keypress cannot start
// filling the PIN.

void I2CDisplay::oledShowSleep(const Status& status, uint8_t passFilled,
                               bool armed, bool wrong) {
    if (!_oledReady) return;

    _oled.clearDisplay();
    _oled.setTextColor(SSD1306_WHITE);

    _drawMiniWifi(2, 14, status.rssi, status.wifi, status.mqtt);
    _drawMiniBattery(106, 3, status.battery);
    _drawSmallEnvelope(6, 24, status.unread);

    constexpr int16_t BOX = 18;
    constexpr int16_t GAP = 8;
    constexpr int16_t X0  = (OLED_W - (4 * BOX + 3 * GAP)) / 2;   // 16
    constexpr int16_t Y0  = 40;

    if (wrong) {
        _oled.setTextSize(2);
        constexpr int16_t TW = 5 * 12;   // "WRONG" at size 2
        _oled.setCursor((OLED_W - TW) / 2, Y0 + 1);
        _oled.print("WRONG");
    } else {
        _oled.setTextSize(2);
        for (uint8_t i = 0; i < 4; ++i) {
            int16_t x = X0 + i * (BOX + GAP);
            _oled.drawRect(x, Y0, BOX, BOX, SSD1306_WHITE);
            if (armed) {
                _oled.setCursor(x + 3, Y0 + 1);
                _oled.print(i < passFilled ? '*' : '?');
            }
        }
    }

    _flush();
}
