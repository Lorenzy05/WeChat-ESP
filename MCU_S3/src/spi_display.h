#ifndef SPI_DISPLAY_H
#define SPI_DISPLAY_H

#include <Arduino.h>
#include <TFT_eSPI.h>

/**
 * SpiDisplay - UI layer for the 2.8" ILI9341 (240x320, portrait).
 *
 * Screens:
 *   boot : logo + progress bar
 *   chat : dark chat UI (status header, bubbles, compose bar, toast)
 *   menu : three-row channel picker (family group / ZhengYi / ZhengRong)
 *   keypad : T9 input
 *
 * Usage:
 *   SpiDisplay ui;
 *   ui.begin(0);
 *   ui.bootScreen();
 *   ui.bootProgress(100);
 *   ui.setChatTitle("陈家一家亲", "FAMILY");
 *   ui.showChat();
 *   ui.setWifi(true);
 *   ui.addMessage("Hi!", false, "18:02");
 *   ...
 *   void loop() { ui.update(); }   // cursor blink + toast timeout
 *
 * The layout is designed for portrait orientation only (rotation 0 or 2).
 */
class SpiDisplay {
public:
    static constexpr int16_t WIDTH  = 240;
    static constexpr int16_t HEIGHT = 320;
    static constexpr uint8_t MAX_MESSAGES = 32;

    struct Message {
        char text[192];
        char sender[20];   // parsed from "Name: text", empty for own sends
        char time[6];      // "18:02", or empty to hide the timestamp
        bool outgoing;
        bool pending;      // queued, not published yet
        uint32_t id;       // storage id (0 for messages not in history)
    };

    SpiDisplay();

    bool begin(uint8_t rotation = 0);
    bool ready() const { return _ready; }

    // --- screens ---
    void bootScreen();
    void bootProgress(uint8_t percent);
    void showChat();
    void showMenu(uint8_t selected = 0);
    void showKeypad();

    // --- panel power ---
    void sleep();                      // blank to black, stop all redraws
    void wake();                       // resume redraws (caller repaints)
    bool asleep() const { return _asleep; }

    // --- chat data ---
    void setChatTitle(const char* title, const char* to);
    void addMessage(const char* text, bool outgoing, const char* timeLabel = "",
                    bool pending = false, uint32_t id = 0);
    bool markPendingSent(uint32_t id, const char* timeLabel);
    void clearMessages();
    void setComposeText(const char* text);

    // --- chat history scrolling (UP / DOWN on the remote) ---
    void scrollUp();                   // show older messages
    void scrollDown();                 // back towards the newest
    uint8_t scrollOffset() const { return _scroll; }

    // --- T9 keypad data ---
    void setKeypadBuffer(const char* text);
    void setKeypadGroup(char key, const char* letters, uint8_t count);

    // --- status header ---
    void setWifi(bool connected);
    void setMqtt(bool connected);
    void setBattery(uint8_t percent);
    void setUnread(uint8_t count);

    // --- overlay ---
    void showToast(const char* text, uint32_t durationMs = 2200);
    bool toastVisible() const { return _toastActive; }

    // --- call from loop() ---
    void update();

private:
    enum Screen : uint8_t { SCREEN_BOOT, SCREEN_CHAT, SCREEN_MENU, SCREEN_KEYPAD };

    struct LineLayout {
        char lines[6][64];
        uint8_t count;
        int16_t width;
        int16_t height;
    };

    TFT_eSPI _tft;

    bool _ready = false;
    bool _asleep = false;
    Screen _screen = SCREEN_BOOT;

    Message _messages[MAX_MESSAGES];
    uint8_t _messageCount = 0;
    uint8_t _scroll = 0;   // messages hidden below the viewport

    char _chatTitle[24] = "陈家一家亲";
    char _chatTo[20] = "FAMILY";

    bool _wifiUp = false;
    bool _mqttUp = false;
    uint8_t _battery = 100;
    uint8_t _unread = 0;

    char _compose[40] = "";
    bool _cursorOn = true;
    uint32_t _lastBlink = 0;

    char _toast[48] = "";
    bool _toastActive = false;
    bool _toastDrawn = false;
    uint32_t _toastUntil = 0;

    uint8_t _menuSelected = 0;

    // T9 keypad state
    char _keypadBuffer[64] = "";
    char _keypadGroupKey = 0;
    char _keypadLetters[8] = "";
    uint8_t _keypadLetterCount = 0;

    bool _headerDirty = true;
    bool _contentDirty = true;
    bool _composeDirty = true;

    // drawing helpers
    void _drawHeader();
    void _drawStatusIcons();
    void _drawWifiIcon(int16_t cx, int16_t cy);
    void _drawMqttIcon(int16_t cx, int16_t cy);
    void _drawBatteryIcon(int16_t x, int16_t y, uint8_t percent);
    void _drawMessages();
    void _drawBubble(const Message& msg, const LineLayout& layout, int16_t top);
    void _drawComposeBar();
    void _drawMenu();
    void _drawKeypad();
    void _drawKeypadInput();
    void _drawKeypadGroupArea();
    void _drawKeypadGrid();
    void _drawToast();
    void _layoutMessage(const Message& msg, LineLayout& out);
    uint8_t _wrapText(const char* text, int16_t maxWidth, char lines[][64], uint8_t maxLines);
    const char* _composeVisible();

    // UTF-8 bitmap text (20 px YaHei, src/cjk_font.h)
    static uint16_t _nextCodepoint(const char*& p);
    static int16_t _glyphIndex(uint16_t cp);
    static uint8_t _glyphWidth(uint16_t cp);
    int16_t _textWidthUtf8(const char* text);
    int16_t _drawTextUtf8(const char* text, int16_t x, int16_t top,
                          uint16_t color, int16_t maxRight = WIDTH);
};

#endif  // SPI_DISPLAY_H
