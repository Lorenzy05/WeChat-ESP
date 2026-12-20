#ifndef I2C_DISPLAY_H
#define I2C_DISPLAY_H

#include <Arduino.h>
#include <Adafruit_SSD1306.h>

/**
 * I2CDisplay - 0.96" 128x64 I2C OLED (address 0x3C or 0x3D).
 *
 * The panel only shows three things:
 *   - WiFi signal bars (filled = WiFi + MQTT up, outline = WiFi only)
 *   - battery icon + percentage
 *   - envelope + unread badge when the group has new messages
 *
 * The buffer is flushed with page-mode commands (0xB0..0xB7) instead of the
 * Adafruit display() path, because some modules use an SH1106 controller that
 * ignores SSD1306's horizontal addressing (0x21/0x22) and turns the screen
 * into snow otherwise.
 */
class I2CDisplay {
public:
    struct Status {
        bool wifi;
        bool mqtt;
        int16_t rssi;      // dBm while connected, 0 when down
        uint8_t battery;   // 0..100
        uint8_t unread;    // 0 hides the envelope
    };

    I2CDisplay();

    bool begin();

    bool ready() const { return _oledReady; }
    uint8_t address() const { return _oledAddr; }

    void oledBoot();
    void oledShowStatus(const Status& status);
    void oledShowSleep(const Status& status, uint8_t passFilled,
                       bool armed, bool wrong);
    void oledClear();

private:
    TwoWire* _wire;
    Adafruit_SSD1306 _oled;

    uint8_t _oledAddr = 0;
    bool _oledReady = false;

    void _scan();
    void _cmd(uint8_t c);
    void _flush();

    void _drawWifiBars(int16_t x, int16_t baseY, int16_t rssi,
                       bool wifi, bool mqtt);
    void _drawBattery(int16_t x, int16_t y, uint8_t percent);
    void _drawBatteryBar(int16_t x, int16_t y, int16_t w, int16_t h,
                         uint8_t percent);
    void _drawEnvelope(int16_t x, int16_t y, uint8_t unread);
    void _drawMiniWifi(int16_t x, int16_t baseY, int16_t rssi,
                       bool wifi, bool mqtt);
    void _drawMiniBattery(int16_t x, int16_t y, uint8_t percent);
    void _drawSmallEnvelope(int16_t x, int16_t y, uint8_t unread);
};

#endif  // I2C_DISPLAY_H
