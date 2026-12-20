#include "spi_display.h"

#include "cjk_font.h"

namespace {

constexpr int16_t SCR_W = SpiDisplay::WIDTH;
constexpr int16_t SCR_H = SpiDisplay::HEIGHT;

// --- layout ---------------------------------------------------------------
constexpr int16_t HEADER_H   = 32;
constexpr int16_t MSG_TOP    = 36;
constexpr int16_t MSG_BOTTOM = 266;
constexpr int16_t MSG_GAP    = 8;

constexpr int16_t COMPOSE_Y = 270;
constexpr int16_t COMPOSE_H = 30;
constexpr int16_t FOOTER_Y  = 303;

constexpr int16_t BUBBLE_MAX_W = 184;
constexpr int16_t BUBBLE_PAD_X = 8;
constexpr int16_t BUBBLE_PAD_Y = 8;
constexpr int16_t LINE_H       = 28;   // 26 px bitmap + 2 px leading
constexpr int16_t SENDER_H     = 12;
constexpr int16_t TIME_H       = 12;
constexpr int16_t MSG_MARGIN   = 8;
constexpr int16_t IN_X         = 34;
constexpr int16_t AVATAR_CX    = 16;

// --- palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t COL_BG       = rgb565(10, 14, 26);
constexpr uint16_t COL_HEADER   = rgb565(15, 21, 38);
constexpr uint16_t COL_DIVIDER  = rgb565(30, 39, 64);
constexpr uint16_t COL_TEXT     = rgb565(230, 237, 247);
constexpr uint16_t COL_MUTED    = rgb565(124, 137, 166);
constexpr uint16_t COL_ACCENT   = rgb565(34, 211, 238);
constexpr uint16_t COL_IN       = rgb565(28, 36, 56);
constexpr uint16_t COL_OUT      = rgb565(37, 99, 235);
constexpr uint16_t COL_INPUT    = rgb565(20, 28, 46);
constexpr uint16_t COL_ROW      = rgb565(18, 26, 44);
constexpr uint16_t COL_ROW_SEL  = rgb565(27, 39, 64);
constexpr uint16_t COL_GREEN    = rgb565(52, 211, 153);
constexpr uint16_t COL_RED      = rgb565(248, 113, 113);
constexpr uint16_t COL_AMBER    = rgb565(251, 191, 36);
constexpr uint16_t COL_VIOLET   = rgb565(167, 139, 250);
constexpr uint16_t COL_AVATAR   = rgb565(43, 58, 90);
constexpr uint16_t COL_TOAST    = rgb565(22, 32, 56);
constexpr uint16_t COL_TIME_OUT = rgb565(198, 218, 255);
constexpr uint16_t COL_LABEL    = rgb565(172, 188, 219);

constexpr uint8_t MAX_TEXT_LINES = 6;
constexpr uint8_t MAX_LINE_LEN   = 64;

}  // namespace

SpiDisplay::SpiDisplay() {}

// ---------------------------------------------------------------------------
// lifecycle
// ---------------------------------------------------------------------------

bool SpiDisplay::begin(uint8_t rotation) {
    _tft.init();
    _tft.setRotation(rotation & 0x03);
    _tft.setTextDatum(TL_DATUM);
    _tft.setTextWrap(false);
    _tft.fillScreen(COL_BG);
    _ready = true;
    _lastBlink = millis();
    return true;
}

// ---------------------------------------------------------------------------
// panel power
// ---------------------------------------------------------------------------

void SpiDisplay::sleep() {
    if (!_ready || _asleep) return;

    // The BL pin is tied to 3.3V on this module, so the backlight cannot be
    // switched off in software. Paint the GRAM black and stop SPI traffic.
    _tft.fillScreen(TFT_BLACK);
    _asleep = true;
    Serial.println("[tft] screen blanked (backlight stays on)");
}

void SpiDisplay::wake() {
    if (!_ready || !_asleep) return;

    _asleep = false;   // the caller redraws the screen
    Serial.println("[tft] wake");
}

// ---------------------------------------------------------------------------
// boot screen
// ---------------------------------------------------------------------------

void SpiDisplay::bootScreen() {
    if (!_ready) return;
    _screen = SCREEN_BOOT;
    _headerDirty = _contentDirty = _composeDirty = false;

    _tft.fillScreen(COL_BG);

    // logo tile
    _tft.fillRoundRect(88, 60, 64, 64, 16, COL_ACCENT);
    _drawTextUtf8("暖", 110, 79, COL_BG);

    // product name
    _drawTextUtf8("暖家", 100, 148, COL_TEXT);

    _tft.setTextColor(COL_MUTED);
    int16_t lw = _tft.textWidth("Family Terminal", 2);
    _tft.drawString("Family Terminal", (SCR_W - lw) / 2, 184, 2);

    // progress track
    _tft.fillRoundRect(40, 246, 160, 10, 5, COL_INPUT);
    _tft.drawRoundRect(40, 246, 160, 10, 5, COL_DIVIDER);

    // version footer
    lw = _tft.textWidth("ESP32-S3 N16R8 | SPI 10MHz", 1);
    _tft.drawString("ESP32-S3 N16R8 | SPI 10MHz", (SCR_W - lw) / 2, 296, 1);

    bootProgress(0);
}

void SpiDisplay::bootProgress(uint8_t percent) {
    if (!_ready || _screen != SCREEN_BOOT) return;
    if (percent > 100) percent = 100;

    _tft.fillRoundRect(42, 248, 156, 6, 3, COL_INPUT);
    int16_t fillW = static_cast<int16_t>(156L * percent / 100);
    if (fillW >= 6) {
        _tft.fillRoundRect(42, 248, fillW, 6, 3, COL_ACCENT);
    } else if (fillW > 0) {
        _tft.fillRect(42, 248, fillW, 6, COL_ACCENT);
    }

    char buf[8];
    snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(percent));
    int16_t tw = _tft.textWidth(buf, 2);
    _tft.fillRect(40, 260, 160, 20, COL_BG);
    _tft.setTextColor(COL_TEXT);
    _tft.drawString(buf, (SCR_W - tw) / 2, 262, 2);
}

// ---------------------------------------------------------------------------
// screens
// ---------------------------------------------------------------------------

void SpiDisplay::showChat() {
    if (!_ready) return;
    _screen = SCREEN_CHAT;
    _scroll = 0;

    _tft.fillScreen(COL_BG);
    _drawHeader();
    _drawMessages();
    _drawComposeBar();

    _headerDirty = _contentDirty = _composeDirty = false;
    _lastBlink = millis();
    _cursorOn = true;

    if (_toastActive) {
        _drawToast();
        _toastDrawn = true;
    }
}

void SpiDisplay::showMenu(uint8_t selected) {
    if (!_ready) return;
    _screen = SCREEN_MENU;
    _menuSelected = (selected > 2) ? 2 : selected;

    _drawMenu();
    _headerDirty = _contentDirty = _composeDirty = false;

    if (_toastActive) {
        _drawToast();
        _toastDrawn = true;
    }
}

void SpiDisplay::showKeypad() {
    if (!_ready) return;
    _screen = SCREEN_KEYPAD;

    _drawKeypad();

    _headerDirty = _contentDirty = _composeDirty = false;
    _lastBlink = millis();
    _cursorOn = true;

    if (_toastActive) {
        _drawToast();
        _toastDrawn = true;
    }
}

// ---------------------------------------------------------------------------
// chat data
// ---------------------------------------------------------------------------

void SpiDisplay::addMessage(const char* text, bool outgoing, const char* timeLabel,
                            bool pending, uint32_t id) {
    if (!text) return;

    bool scrolled = (_scroll > 0);

    if (_messageCount >= MAX_MESSAGES) {
        for (uint8_t i = 1; i < MAX_MESSAGES; ++i) {
            _messages[i - 1] = _messages[i];
        }
        _messageCount = MAX_MESSAGES - 1;
    }

    Message& m = _messages[_messageCount++];
    m.sender[0] = '\0';

    // Incoming lines are "Name: text" (the wire format shared with the
    // phones); show the name as a small label and keep the body separate so a
    // long name does not eat half of the bubble.
    const char* body = text;
    const char* sep = strstr(text, ": ");
    uint8_t sepLen = 2;
    if (!sep) {
        sep = strstr(text, "：");
        sepLen = 3;
    }
    if (sep && sep != text && static_cast<size_t>(sep - text) < sizeof(m.sender)) {
        size_t n = static_cast<size_t>(sep - text);
        memcpy(m.sender, text, n);
        m.sender[n] = '\0';
        body = sep + sepLen;
    }

    snprintf(m.text, sizeof(m.text), "%s", body);
    snprintf(m.time, sizeof(m.time), "%s", timeLabel ? timeLabel : "");
    m.outgoing = outgoing;
    m.pending = pending;
    m.id = id;

    // Keep the message the user is reading on screen when new ones arrive.
    if (scrolled && _scroll < _messageCount - 1) ++_scroll;

    _contentDirty = true;
}

bool SpiDisplay::markPendingSent(uint32_t id, const char* timeLabel) {
    for (uint8_t i = 0; i < _messageCount; ++i) {
        Message& m = _messages[i];
        if (m.id == id && m.pending) {
            m.pending = false;
            snprintf(m.time, sizeof(m.time), "%s", timeLabel ? timeLabel : "");
            _contentDirty = true;
            return true;
        }
    }
    return false;
}

void SpiDisplay::clearMessages() {
    _messageCount = 0;
    _scroll = 0;
    _contentDirty = true;
}

void SpiDisplay::setChatTitle(const char* title, const char* to) {
    snprintf(_chatTitle, sizeof(_chatTitle), "%s", title ? title : "");
    snprintf(_chatTo, sizeof(_chatTo), "%s", to ? to : "");
    _headerDirty = true;
}

void SpiDisplay::scrollUp() {
    if (_messageCount == 0) return;
    if (_scroll < _messageCount - 1) {
        ++_scroll;
        _contentDirty = true;
        _composeDirty = true;
    }
}

void SpiDisplay::scrollDown() {
    if (_scroll == 0) return;
    --_scroll;
    _contentDirty = true;
    _composeDirty = true;
}

void SpiDisplay::setComposeText(const char* text) {
    snprintf(_compose, sizeof(_compose), "%s", text ? text : "");
    _composeDirty = true;
    _cursorOn = true;
    _lastBlink = millis();
}

void SpiDisplay::setKeypadBuffer(const char* text) {
    snprintf(_keypadBuffer, sizeof(_keypadBuffer), "%s", text ? text : "");

    if (_ready && !_asleep && _screen == SCREEN_KEYPAD) {
        _drawKeypadInput();
        _lastBlink = millis();
        _cursorOn = true;
    }
}

void SpiDisplay::setKeypadGroup(char key, const char* letters, uint8_t count) {
    _keypadGroupKey = key;
    _keypadLetterCount = 0;
    _keypadLetters[0] = '\0';

    if (key && letters) {
        size_t n = strlen(letters);
        if (n > sizeof(_keypadLetters) - 1) n = sizeof(_keypadLetters) - 1;
        memcpy(_keypadLetters, letters, n);
        _keypadLetters[n] = '\0';
        _keypadLetterCount = (count < n) ? count : static_cast<uint8_t>(n);
    }

    if (_ready && !_asleep && _screen == SCREEN_KEYPAD) {
        _drawKeypadGrid();
        _drawKeypadGroupArea();
    }
}

// ---------------------------------------------------------------------------
// status header state
// ---------------------------------------------------------------------------

void SpiDisplay::setWifi(bool connected) {
    _wifiUp = connected;
    _headerDirty = true;
}

void SpiDisplay::setMqtt(bool connected) {
    _mqttUp = connected;
    _headerDirty = true;
}

void SpiDisplay::setBattery(uint8_t percent) {
    _battery = (percent > 100) ? 100 : percent;
    _headerDirty = true;
}

void SpiDisplay::setUnread(uint8_t count) {
    _unread = count;
    _headerDirty = true;
}

// ---------------------------------------------------------------------------
// toast
// ---------------------------------------------------------------------------

void SpiDisplay::showToast(const char* text, uint32_t durationMs) {
    snprintf(_toast, sizeof(_toast), "%s", text ? text : "");
    _toastActive = true;
    _toastDrawn = false;
    _toastUntil = millis() + durationMs;

    if (_ready && !_asleep && _screen != SCREEN_BOOT && !_contentDirty && !_composeDirty) {
        _drawToast();
        _toastDrawn = true;
    }
}

// ---------------------------------------------------------------------------
// periodic update
// ---------------------------------------------------------------------------

void SpiDisplay::update() {
    if (!_ready || _asleep) return;
    uint32_t now = millis();

    if (_screen == SCREEN_CHAT) {
        if (_headerDirty) {
            _drawHeader();
            _headerDirty = false;
        }
        if (_contentDirty) {
            _drawMessages();
            _contentDirty = false;
            if (_toastActive) _toastDrawn = false;
        }
        if (_composeDirty) {
            _drawComposeBar();
            _composeDirty = false;
            _lastBlink = now;
            _cursorOn = true;
        }

        if (now - _lastBlink >= 500) {
            _lastBlink = now;
            _cursorOn = !_cursorOn;
            _drawComposeBar();
        }
    }

    if (_screen == SCREEN_KEYPAD) {
        if (_headerDirty) {
            _drawHeader();
            _headerDirty = false;
        }
        if (now - _lastBlink >= 500) {
            _lastBlink = now;
            _cursorOn = !_cursorOn;
            _drawKeypadInput();
        }
    }

    if (_toastActive && _screen != SCREEN_BOOT) {
        if (!_toastDrawn) {
            _drawToast();
            _toastDrawn = true;
        }
        if (static_cast<int32_t>(now - _toastUntil) >= 0) {
            _toastActive = false;
            _toastDrawn = false;
            if (_screen == SCREEN_CHAT) {
                _drawMessages();
                _drawComposeBar();
            } else if (_screen == SCREEN_MENU) {
                _drawMenu();
            } else if (_screen == SCREEN_KEYPAD) {
                _drawKeypad();
            }
        }
    }
}

// ---------------------------------------------------------------------------
// header
// ---------------------------------------------------------------------------

void SpiDisplay::_drawHeader() {
    _tft.fillRect(0, 0, SCR_W, HEADER_H, COL_HEADER);
    _tft.drawFastHLine(0, HEADER_H - 1, SCR_W, COL_DIVIDER);

    // logo tile
    _tft.fillRoundRect(8, 2, 28, 28, 8, COL_ACCENT);
    _drawTextUtf8("暖", 12, 3, COL_BG);

    // title
    const char* title = _chatTitle;
    if (_screen == SCREEN_MENU) title = "频道";
    else if (_screen == SCREEN_KEYPAD) title = "新消息";
    _drawTextUtf8(title, 42, 3, COL_TEXT);

    _drawStatusIcons();
}

void SpiDisplay::_drawStatusIcons() {
    constexpr int16_t UNREAD_RIGHT = 160;

    if (_unread > 0) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(_unread));
        int16_t tw = _tft.textWidth(buf, 1);
        int16_t w = tw + 10;
        int16_t x = UNREAD_RIGHT - w;
        _tft.fillRoundRect(x, 9, w, 14, 7, COL_ACCENT);
        _tft.setTextColor(COL_BG);
        _tft.drawString(buf, x + 5, 12, 1);
    }

    _drawWifiIcon(177, 16);
    _drawMqttIcon(196, 16);
    _drawBatteryIcon(209, 9, _battery);
}

void SpiDisplay::_drawWifiIcon(int16_t cx, int16_t cy) {
    uint16_t color = _wifiUp ? COL_GREEN : COL_MUTED;
    int16_t base = cy + 5;
    _tft.fillRoundRect(cx - 8, base - 4, 3, 4, 1, color);
    _tft.fillRoundRect(cx - 3, base - 7, 3, 7, 1, color);
    _tft.fillRoundRect(cx + 2, base - 11, 3, 11, 1, color);
}

void SpiDisplay::_drawMqttIcon(int16_t cx, int16_t cy) {
    _tft.drawCircle(cx, cy, 5, COL_DIVIDER);
    _tft.fillCircle(cx, cy, 3, _mqttUp ? COL_GREEN : COL_RED);
}

void SpiDisplay::_drawBatteryIcon(int16_t x, int16_t y, uint8_t percent) {
    if (percent > 100) percent = 100;
    uint16_t color = (percent > 50) ? COL_GREEN : (percent > 20 ? COL_AMBER : COL_RED);

    constexpr int16_t W = 24;
    constexpr int16_t H = 14;

    _tft.drawRoundRect(x, y, W, H, 3, COL_MUTED);
    _tft.fillRoundRect(x + W, y + 4, 3, 6, 1, COL_MUTED);

    int16_t fillW = static_cast<int16_t>((W - 4) * percent / 100);
    if (fillW >= 4) {
        _tft.fillRoundRect(x + 2, y + 2, fillW, H - 4, 2, color);
    } else if (fillW > 0) {
        _tft.fillRect(x + 2, y + 2, fillW, H - 4, color);
    }

    char buf[5];
    snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(percent));
    _tft.setTextColor(color);
    _tft.drawString(buf, x + W + 7, y - 1, 2);
}

// ---------------------------------------------------------------------------
// messages
// ---------------------------------------------------------------------------

void SpiDisplay::_drawMessages() {
    _tft.fillRect(0, HEADER_H, SCR_W, MSG_BOTTOM - HEADER_H + 1, COL_BG);

    if (_messageCount == 0) {
        const char* title = "暂无消息";
        int16_t tw = _textWidthUtf8(title);
        _drawTextUtf8(title, (SCR_W - tw) / 2, 124, COL_MUTED);

        const char* hint = "按 TEST 开始输入";
        tw = _textWidthUtf8(hint);
        _drawTextUtf8(hint, (SCR_W - tw) / 2, 158, COL_MUTED);
        return;
    }

    int16_t start = static_cast<int16_t>(_messageCount) - 1 - _scroll;
    if (start < 0) {
        start = 0;
        _scroll = _messageCount - 1;
    }

    int16_t y = MSG_BOTTOM;
    for (int i = start; i >= 0; --i) {
        LineLayout layout;
        _layoutMessage(_messages[i], layout);
        int16_t top = y - layout.height;
        if (top < MSG_TOP) break;
        _drawBubble(_messages[i], layout, top);
        y = top - MSG_GAP;
    }

    if (_scroll > 0) {
        char buf[8];
        snprintf(buf, sizeof(buf), "UP %u", static_cast<unsigned>(_scroll));
        int16_t tw = _tft.textWidth(buf, 1);
        int16_t w = tw + 10;
        int16_t x = SCR_W - MSG_MARGIN - w;
        _tft.fillRoundRect(x, MSG_TOP + 2, w, 13, 6, COL_HEADER);
        _tft.drawRoundRect(x, MSG_TOP + 2, w, 13, 6, COL_DIVIDER);
        _tft.setTextColor(COL_ACCENT);
        _tft.drawString(buf, x + 5, MSG_TOP + 5, 1);
    }
}

void SpiDisplay::_drawBubble(const Message& msg, const LineLayout& layout, int16_t top) {
    const int16_t w = layout.width;
    const int16_t h = layout.height;
    const int16_t x = msg.outgoing ? (SCR_W - MSG_MARGIN - w) : IN_X;
    const uint16_t fill = msg.outgoing ? COL_OUT : COL_IN;

    _tft.fillRoundRect(x, top, w, h, 9, fill);

    if (msg.outgoing) {
        _tft.fillTriangle(x + w - 1, top + 12, x + w + 5, top + 17, x + w - 1, top + 22, fill);
    } else {
        _tft.fillTriangle(x - 5, top + 15, x, top + 11, x, top + 19, fill);

        // avatar disc with a tiny speech-bubble glyph
        _tft.fillCircle(AVATAR_CX, top + 9, 9, COL_AVATAR);
        _tft.fillRoundRect(AVATAR_CX - 5, top + 5, 10, 7, 2, COL_MUTED);
        _tft.fillTriangle(AVATAR_CX - 3, top + 11, AVATAR_CX + 1, top + 11,
                          AVATAR_CX - 2, top + 15, COL_MUTED);
    }

    int16_t textTop = top + BUBBLE_PAD_Y;

    if (!msg.outgoing && msg.sender[0]) {
        char sender[20];
        snprintf(sender, sizeof(sender), "%s", msg.sender);
        while (strlen(sender) > 0 &&
               _tft.textWidth(sender, 1) > w - 2 * BUBBLE_PAD_X) {
            sender[strlen(sender) - 1] = '\0';
        }
        _tft.setTextColor(COL_LABEL);
        _tft.drawString(sender, x + BUBBLE_PAD_X, textTop, 1);
        textTop += SENDER_H;
    }

    for (uint8_t i = 0; i < layout.count; ++i) {
        _drawTextUtf8(layout.lines[i], x + BUBBLE_PAD_X,
                      textTop + i * LINE_H, COL_TEXT, x + w - BUBBLE_PAD_X);
    }

    if (msg.pending) {
        const char* queued = "...";
        int16_t tw = _tft.textWidth(queued, 1);
        _tft.setTextColor(COL_TIME_OUT);
        _tft.drawString(queued, x + w - BUBBLE_PAD_X - tw,
                        textTop + layout.count * LINE_H + 2, 1);
    } else if (msg.time[0]) {
        int16_t tw = _tft.textWidth(msg.time, 1);
        _tft.setTextColor(msg.outgoing ? COL_TIME_OUT : COL_MUTED);
        _tft.drawString(msg.time, x + w - BUBBLE_PAD_X - tw,
                        textTop + layout.count * LINE_H + 2, 1);
    }
}

void SpiDisplay::_layoutMessage(const Message& msg, LineLayout& out) {
    out.count = _wrapText(msg.text, BUBBLE_MAX_W - 2 * BUBBLE_PAD_X,
                          out.lines, MAX_TEXT_LINES);

    int16_t textW = 0;
    for (uint8_t i = 0; i < out.count; ++i) {
        int16_t w = _textWidthUtf8(out.lines[i]);
        if (w > textW) textW = w;
    }

    out.width = textW + 2 * BUBBLE_PAD_X;
    if (out.width < 48) out.width = 48;
    if (out.width > BUBBLE_MAX_W) out.width = BUBBLE_MAX_W;

    out.height = 2 * BUBBLE_PAD_Y + out.count * LINE_H;
    if (!msg.outgoing && msg.sender[0]) out.height += SENDER_H;
    if (msg.time[0] || msg.pending) out.height += TIME_H;
}

uint8_t SpiDisplay::_wrapText(const char* text, int16_t maxWidth,
                              char lines[][MAX_LINE_LEN], uint8_t maxLines) {
    if (!text || !*text || maxLines == 0) {
        if (maxLines > 0) lines[0][0] = '\0';
        return 0;
    }

    uint8_t count = 0;
    const char* p = text;

    while (*p && count < maxLines) {
        while (*p == ' ') ++p;
        if (!*p) break;

        const char* lineStart = p;
        const char* scan = p;
        const char* end = p;
        const char* lastSpace = nullptr;
        int16_t width = 0;

        while (*scan) {
            const char* charStart = scan;
            uint16_t cp = _nextCodepoint(scan);
            uint8_t cw = _glyphWidth(cp);

            if (width + cw > maxWidth) {
                scan = charStart;
                break;
            }

            width += cw;
            end = scan;
            if (cp == ' ') lastSpace = charStart;
        }

        // A single glyph wider than the bubble would stall the loop; let it
        // occupy its own line instead.
        if (end == lineStart) {
            _nextCodepoint(scan);
            end = scan;
        }

        const char* cut = end;
        if (*scan && lastSpace && lastSpace > lineStart) cut = lastSpace;
        if (cut == lineStart) cut = end;

        size_t len = static_cast<size_t>(cut - lineStart);
        if (len >= MAX_LINE_LEN) len = MAX_LINE_LEN - 1;

        memcpy(lines[count], lineStart, len);
        lines[count][len] = '\0';

        while (len > 0 && lines[count][len - 1] == ' ') {
            lines[count][--len] = '\0';
        }
        if (len > 0) ++count;

        p = cut;
        while (*p == ' ') ++p;
    }

    if (*p && count > 0) {
        char* last = lines[count - 1];
        int16_t ellipsisW = _textWidthUtf8("...");
        size_t len = strlen(last);

        while (len > 0 && _textWidthUtf8(last) > maxWidth - ellipsisW) {
            size_t i = len - 1;
            while (i > 0 && (static_cast<uint8_t>(last[i]) & 0xC0) == 0x80) --i;
            last[i] = '\0';
            len = i;
        }
        if (len + 3 < MAX_LINE_LEN) {
            strcat(last, "...");
        }
    }

    return count;
}

// ---------------------------------------------------------------------------
// compose bar + footer
// ---------------------------------------------------------------------------

const char* SpiDisplay::_composeVisible() {
    constexpr int16_t MAX_TEXT_W = 186;
    const char* p = _compose;
    while (*p && _textWidthUtf8(p) > MAX_TEXT_W) {
        _nextCodepoint(p);
    }
    return p;
}

void SpiDisplay::_drawComposeBar() {
    _tft.fillRect(0, MSG_BOTTOM + 1, SCR_W, SCR_H - MSG_BOTTOM - 1, COL_BG);
    _tft.drawFastHLine(0, COMPOSE_Y - 2, SCR_W, COL_DIVIDER);

    _tft.fillRoundRect(8, COMPOSE_Y, 224, COMPOSE_H, 15, COL_INPUT);

    _tft.setTextColor(COL_ACCENT);
    _tft.drawString(">", 18, COMPOSE_Y + 7, 2);

    constexpr int16_t TEXT_X = 34;
    const char* visible = _composeVisible();

    if (*visible) {
        _drawTextUtf8(visible, TEXT_X, COMPOSE_Y + 2, COL_TEXT, 228);
    }

    if (_cursorOn) {
        int16_t cx = TEXT_X + _textWidthUtf8(visible) + 1;
        _tft.fillRect(cx, COMPOSE_Y + 4, 2, 20, COL_ACCENT);
    }

    char right[24] = "UP/DN: scroll";
    if (_scroll > 0) {
        snprintf(right, sizeof(right), "UP %u / DN: scroll",
                 static_cast<unsigned>(_scroll));
    }
    _tft.setTextColor(COL_MUTED);
    _tft.drawString("TEST: type", 10, FOOTER_Y, 1);
    _tft.drawString(right, SCR_W - 10 - _tft.textWidth(right, 1), FOOTER_Y, 1);
}

// ---------------------------------------------------------------------------
// menu
// ---------------------------------------------------------------------------

void SpiDisplay::_drawMenu() {
    _tft.fillScreen(COL_BG);
    _drawHeader();

    const char* labels[3] = {"陈家一家亲", "ZhengYi", "ZhengRong"};
    const char* tags[3] = {"GROUP", "PRIVATE", "PRIVATE"};
    const char letters[3] = {'G', 'Y', 'R'};
    const uint16_t accents[3] = {COL_ACCENT, COL_GREEN, COL_AMBER};

    for (uint8_t i = 0; i < 3; ++i) {
        int16_t y = 60 + i * 64;
        bool selected = (i == _menuSelected);

        _tft.fillRoundRect(10, y, 220, 50, 10, selected ? COL_ROW_SEL : COL_ROW);
        if (selected) {
            _tft.drawRoundRect(10, y, 220, 50, 10, COL_ACCENT);
            _tft.fillRoundRect(12, y + 13, 3, 24, 1, COL_ACCENT);
        }

        _tft.fillRoundRect(24, y + 11, 28, 28, 7, accents[i]);
        char letter[2] = {letters[i], '\0'};
        int16_t lw = _tft.textWidth(letter, 2);
        _tft.setTextColor(COL_BG);
        _tft.drawString(letter, 24 + (28 - lw) / 2, y + 16, 2);

        _drawTextUtf8(labels[i], 62, y + 2,
                      selected ? COL_TEXT : COL_MUTED);

        _tft.setTextColor(COL_MUTED);
        _tft.drawString(tags[i], 62, y + 34, 1);
        _tft.drawString(">", 210, y + 17, 2);
    }

    const char* hint = "UP/DOWN  select     START  open";
    int16_t hw = _tft.textWidth(hint, 1);
    _tft.setTextColor(COL_MUTED);
    _tft.drawString(hint, (SCR_W - hw) / 2, 292, 1);
}

// ---------------------------------------------------------------------------
// T9 keypad
// ---------------------------------------------------------------------------

void SpiDisplay::_drawKeypad() {
    _tft.fillScreen(COL_BG);
    _drawHeader();
    _drawKeypadInput();
    _drawKeypadGrid();
    _drawKeypadGroupArea();
}

void SpiDisplay::_drawKeypadInput() {
    _tft.fillRect(0, 32, SCR_W, 46, COL_BG);
    _tft.fillRoundRect(8, 34, 224, 42, 10, COL_INPUT);

    _tft.setTextColor(COL_MUTED);
    char toLine[28];
    snprintf(toLine, sizeof(toLine), "TO: %s", _chatTo);
    _tft.drawString(toLine, 18, 37, 1);

    _tft.setTextColor(COL_ACCENT);
    _tft.drawString(">", 18, 52, 2);

    constexpr int16_t TEXT_X = 34;
    constexpr int16_t MAX_TEXT_W = 184;
    const char* p = _keypadBuffer;
    while (*p && _textWidthUtf8(p) > MAX_TEXT_W) {
        _nextCodepoint(p);
    }

    if (*p) _drawTextUtf8(p, TEXT_X, 46, COL_TEXT, 228);

    if (_cursorOn) {
        int16_t cx = TEXT_X + _textWidthUtf8(p) + 1;
        _tft.fillRect(cx, 49, 2, 20, COL_ACCENT);
    }
}

void SpiDisplay::_drawKeypadGroupArea() {
    if (_keypadGroupKey == 0 || _keypadLetterCount == 0) return;

    // Popup panel: the keypad grid stays underneath, the group tiles sit on top.
    _tft.fillRoundRect(3, 78, 234, 60, 10, COL_BG);
    _tft.drawRoundRect(3, 78, 234, 60, 10, COL_ACCENT);

    char label[28];
    snprintf(label, sizeof(label), "GROUP %c   PICK 1-%u",
             _keypadGroupKey, static_cast<unsigned>(_keypadLetterCount));
    _tft.setTextColor(COL_ACCENT);
    _tft.drawString(label, 10, 81, 1);

    const uint8_t count = _keypadLetterCount;
    const int16_t gap = (count > 4) ? 4 : 6;

    int16_t tileW;
    if (count == 4) {
        tileW = 52;
    } else if (count < 4) {
        tileW = 70;
    } else {
        tileW = (SCR_W - 12 - (count - 1) * gap) / count;
    }

    constexpr int16_t TILE_H = 44;
    constexpr int16_t Y0 = 92;
    const int16_t total = count * tileW + (count - 1) * gap;
    const int16_t x0 = (SCR_W - total) / 2;
    const bool big = (count <= 4);

    for (uint8_t i = 0; i < count; ++i) {
        int16_t x = x0 + i * (tileW + gap);

        _tft.fillRoundRect(x, Y0, tileW, TILE_H, 6, COL_ROW);
        _tft.drawRoundRect(x, Y0, tileW, TILE_H, 6, COL_ROW_SEL);

        char idx[2] = {static_cast<char>('1' + i), '\0'};
        _tft.setTextColor(COL_ACCENT);
        _tft.drawString(idx, x + 3, Y0 + 2, 1);

        char letter = _keypadLetters[i];
        if (letter == ' ') {
            int16_t sw = _tft.textWidth("SP", 2);
            _tft.setTextColor(COL_TEXT);
            _tft.drawString("SP", x + (tileW - sw) / 2, Y0 + 14, 2);
        } else {
            char lt[2] = {letter, '\0'};
            uint8_t font = big ? 4 : 2;
            int16_t lw = _tft.textWidth(lt, font);
            int16_t ly = big ? Y0 + 6 : Y0 + 14;
            _tft.setTextColor(COL_TEXT);
            _tft.drawString(lt, x + (tileW - lw) / 2, ly, font);
        }
    }
}

void SpiDisplay::_drawKeypadGrid() {
    constexpr int16_t CELL_W = 78;
    constexpr int16_t CELL_H = 54;
    constexpr int16_t GAP_X = 2;
    constexpr int16_t GAP_Y = 3;
    constexpr int16_t X0 = 1;
    constexpr int16_t Y0 = 80;

    for (uint8_t i = 0; i < 12; ++i) {
        int16_t col = i % 3;
        int16_t row = i / 3;
        int16_t x = X0 + col * (CELL_W + GAP_X);
        int16_t y = Y0 + row * (CELL_H + GAP_Y);

        bool isSend = (i == 11);
        _tft.fillRoundRect(x, y, CELL_W, CELL_H, 8, isSend ? COL_ACCENT : COL_ROW);
        if (!isSend) {
            _tft.drawRoundRect(x, y, CELL_W, CELL_H, 8, COL_ROW_SEL);
        }

        if (isSend) {
            _tft.setTextColor(COL_BG);
            _tft.setTextSize(2);
            int16_t w = _tft.textWidth("SEND", 2);
            _tft.drawString("SEND", x + (CELL_W - w) / 2, y + 4, 2);
            _tft.setTextSize(1);
            w = _tft.textWidth("PLAY", 1);
            _tft.drawString("PLAY", x + (CELL_W - w) / 2, y + 38, 1);
            continue;
        }

        if (i == 10) {  // 'C' key
            _tft.setTextColor(COL_AMBER);
            int16_t w = _tft.textWidth("C", 2);
            _tft.drawString("C", x + (CELL_W - w) / 2, y + 10, 2);
            _tft.setTextColor(COL_MUTED);
            w = _tft.textWidth("CLEAR", 1);
            _tft.drawString("CLEAR", x + (CELL_W - w) / 2, y + 28, 1);
            continue;
        }

        char digit = (i == 9) ? '0' : static_cast<char>('1' + i);
        char lt[2] = {digit, '\0'};
        int16_t dw = _tft.textWidth(lt, 2);
        _tft.setTextColor(COL_LABEL);
        _tft.drawString(lt, x + (CELL_W - dw) / 2, y + 2, 2);

        const char* label = "";
        switch (digit) {
            case '1': label = "+-?";  break;
            case '2': label = "ABC";  break;
            case '3': label = "DEF";  break;
            case '4': label = "GHI";  break;
            case '5': label = "JKL";  break;
            case '6': label = "MNO";  break;
            case '7': label = "PQRS"; break;
            case '8': label = "TUV";  break;
            case '9': label = "WXYZ"; break;
            case '0': label = "SPC";  break;
            default: break;
        }

        _tft.setTextColor(COL_TEXT);
        _tft.setTextSize(2);
        int16_t labelW = _tft.textWidth(label, 2);
        if (labelW > CELL_W - 4) {
            _tft.setTextSize(1);
            labelW = _tft.textWidth(label, 2);
            _tft.drawString(label, x + (CELL_W - labelW) / 2, y + 32, 2);
        } else {
            _tft.drawString(label, x + (CELL_W - labelW) / 2, y + 18, 2);
        }
        _tft.setTextSize(1);
    }
}

// ---------------------------------------------------------------------------
// toast overlay
// ---------------------------------------------------------------------------

void SpiDisplay::_drawToast() {
    if (!_toast[0]) return;

    char text[48];
    snprintf(text, sizeof(text), "%s", _toast);

    constexpr int16_t MAX_TOAST_TEXT_W = SCR_W - 16 - 28;
    while (strlen(text) > 0 && _textWidthUtf8(text) > MAX_TOAST_TEXT_W) {
        size_t len = strlen(text);
        size_t i = len - 1;
        while (i > 0 && (static_cast<uint8_t>(text[i]) & 0xC0) == 0x80) --i;
        text[i] = '\0';
    }

    int16_t tw = _textWidthUtf8(text);
    int16_t w = tw + 28;
    int16_t h = 34;
    int16_t x = (SCR_W - w) / 2;
    int16_t y = 100;

    _tft.fillRoundRect(x, y, w, h, 12, COL_TOAST);
    _tft.drawRoundRect(x, y, w, h, 12, COL_ACCENT);
    _drawTextUtf8(text, x + (w - tw) / 2, y + 4, COL_TEXT);
}

// ---------------------------------------------------------------------------
// UTF-8 bitmap text (20 px Microsoft YaHei, generated into cjk_font.h)
// ---------------------------------------------------------------------------

uint16_t SpiDisplay::_nextCodepoint(const char*& p) {
    uint8_t c = static_cast<uint8_t>(*p);
    if (c == 0) return 0;
    if (c < 0x80) {
        ++p;
        return c;
    }

    uint8_t n;
    uint32_t cp;
    if ((c & 0xE0) == 0xC0) {
        n = 2;
        cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        n = 3;
        cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
        n = 4;
        cp = c & 0x07;
    } else {
        ++p;
        return '?';
    }

    for (uint8_t i = 1; i < n; ++i) {
        if ((static_cast<uint8_t>(p[i]) & 0xC0) != 0x80) {
            ++p;
            return '?';
        }
        cp = (cp << 6) | (static_cast<uint8_t>(p[i]) & 0x3F);
    }

    p += n;
    return (cp <= 0xFFFF) ? static_cast<uint16_t>(cp) : '?';
}

int16_t SpiDisplay::_glyphIndex(uint16_t cp) {
    int16_t lo = 0;
    int16_t hi = HB_GLYPH_COUNT - 1;

    while (lo <= hi) {
        int16_t mid = static_cast<int16_t>(lo + (hi - lo) / 2);
        uint16_t value = pgm_read_word(&HB_CPS[mid]);
        if (value == cp) return mid;
        if (value < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

uint8_t SpiDisplay::_glyphWidth(uint16_t cp) {
    int16_t index = _glyphIndex(cp);
    if (index < 0) index = _glyphIndex('?');
    return pgm_read_byte(&HB_WIDTHS[index]);
}

int16_t SpiDisplay::_textWidthUtf8(const char* text) {
    if (!text) return 0;

    int16_t width = 0;
    const char* p = text;
    while (*p) {
        width += _glyphWidth(_nextCodepoint(p));
    }
    return width;
}

int16_t SpiDisplay::_drawTextUtf8(const char* text, int16_t x, int16_t top,
                                  uint16_t color, int16_t maxRight) {
    if (!text) return 0;

    int16_t startX = x;
    const char* p = text;

    while (*p) {
        uint16_t cp = _nextCodepoint(p);
        int16_t index = _glyphIndex(cp);
        if (index < 0) index = _glyphIndex('?');
        if (index < 0) break;

        uint8_t w = pgm_read_byte(&HB_WIDTHS[index]);
        if (x + w > maxRight) break;

        if (cp != ' ') {
            uint32_t offset = pgm_read_dword(&HB_OFFSETS[index]);
            _tft.drawBitmap(x, top, HB_BITMAPS + offset, w, HB_GLYPH_HEIGHT, color);
        }
        x += w;
    }

    return x - startX;
}
