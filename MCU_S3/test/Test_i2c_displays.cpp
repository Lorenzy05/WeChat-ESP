/**
 * Test_i2c_displays.cpp
 *
 * OLED status panel + SPI T9 keypad test (no 1602 LCD any more).
 *
 * Screen flow:
 *   boot  -> chat screen
 *   TEST  -> keypad input screen
 *   TEST  -> back to the chat screen (from the keypad)
 *   PLAY  -> send the message, return to the chat screen and stay there
 *
 * T9 input (IR remote):
 *   digit 2-9        start a letter group, e.g. 2 -> A B C
 *   digit 1-4        while a group is shown: commit that letter
 *                    (2 then 1 = A, 8 then 3 = V)
 *   digit 1          no group active: symbols "+ - ? , . = space"
 *   digit 0          space
 *   C                clear everything
 *   BACKSPACE        group shown -> cancel group; otherwise delete last letter
 *   PLAY             send
 *
 * I2C wiring (see config.h): SDA = GPIO15, SCL = GPIO16, 100 kHz.
 */

#include <Arduino.h>

#include "config.h"
#include "I2C_display.h"
#include "IRremote_Control.h"
#include "spi_display.h"

static SpiDisplay ui;
static I2CDisplay panels;
static IRremoteControl remote(IR_RX_PIN);

// ---------------------------------------------------------------------------
// T9 groups
// ---------------------------------------------------------------------------

struct T9Group {
    char key;
    const char* chars;
};

static const T9Group T9_GROUPS[] = {
    {'1', "+-?,.= "},   // 7 entries, the 7th one is the space
    {'2', "ABC"},
    {'3', "DEF"},
    {'4', "GHI"},
    {'5', "JKL"},
    {'6', "MNO"},
    {'7', "PQRS"},
    {'8', "TUV"},
    {'9', "WXYZ"},
};

static const uint8_t T9_GROUP_COUNT =
    static_cast<uint8_t>(sizeof(T9_GROUPS) / sizeof(T9_GROUPS[0]));

// ---------------------------------------------------------------------------
// state
// ---------------------------------------------------------------------------

static char input[65] = "";
static uint8_t inputLen = 0;

static char pendingKey = 0;              // '1'..'9' while a group is shown
static const char* pendingChars = nullptr;
static uint8_t pendingCount = 0;

static bool chatMode = true;             // boot directly into the chat screen

static bool oledDirty = true;
static uint8_t unreadCount = 1;
static bool wifiUp = true;
static bool mqttUp = false;

static char lastMsg[48] = "Dinner at 6? We're having pasta.";
static char lastTime[6] = "18:02";

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static const char* groupChars(char key) {
    for (uint8_t i = 0; i < T9_GROUP_COUNT; ++i) {
        if (T9_GROUPS[i].key == key) return T9_GROUPS[i].chars;
    }
    return nullptr;
}

static void buildT9Line(char* out, size_t n) {
    if (chatMode) {
        snprintf(out, n, "Chat - TEST to type");
    } else if (pendingKey) {
        snprintf(out, n, "T9 %c: pick 1-%u", pendingKey,
                 static_cast<unsigned>(pendingCount));
    } else if (inputLen > 0) {
        snprintf(out, n, "T9 typing %u chars", static_cast<unsigned>(inputLen));
    } else {
        snprintf(out, n, "T9 ready");
    }
}

static void refreshOled() {
    if (!panels.ready()) {
        oledDirty = false;
        return;
    }

    I2CDisplay::Status s;
    memset(&s, 0, sizeof(s));
    s.wifi = wifiUp;
    s.mqtt = mqttUp;
    s.battery = 92;
    s.unread = unreadCount;
    snprintf(s.message, sizeof(s.message), "%s", lastMsg);
    snprintf(s.time, sizeof(s.time), "%s", lastTime);
    buildT9Line(s.t9, sizeof(s.t9));

    panels.oledShowStatus(s);
    oledDirty = false;
}

// ---------------------------------------------------------------------------
// T9 input state machine
// ---------------------------------------------------------------------------

static void appendChar(char c) {
    if (inputLen < sizeof(input) - 1) {
        input[inputLen++] = c;
        input[inputLen] = '\0';
    }
}

static void startGroup(char key) {
    const char* chars = groupChars(key);
    if (!chars) return;

    pendingKey = key;
    pendingChars = chars;
    pendingCount = static_cast<uint8_t>(strlen(chars));

    ui.setKeypadGroup(key, chars, pendingCount);
    oledDirty = true;

    Serial.printf("[t9] group %c -> %s\n", key, chars);
}

static void commitPending(uint8_t index) {
    char c = pendingChars[index];
    appendChar(c);

    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;

    ui.setKeypadGroup(0, nullptr, 0);
    ui.setKeypadBuffer(input);
    oledDirty = true;

    Serial.printf("[t9] committed '%c' -> \"%s\"\n", (c == ' ') ? '_' : c, input);
}

static void onDigit(char digit) {
    if (pendingKey) {
        uint8_t index = static_cast<uint8_t>(digit - '0');
        if (index >= 1 && index <= pendingCount) {
            commitPending(index - 1);
            return;
        }
        // out of range: treat the digit as a new group selection
    }

    if (digit == '0') {
        appendChar(' ');
        pendingKey = 0;
        pendingChars = nullptr;
        pendingCount = 0;

        ui.setKeypadGroup(0, nullptr, 0);
        ui.setKeypadBuffer(input);
        oledDirty = true;
        Serial.println("[t9] space");
        return;
    }

    startGroup(digit);
}

static void clearInput() {
    inputLen = 0;
    input[0] = '\0';
    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;

    ui.setKeypadGroup(0, nullptr, 0);
    ui.setKeypadBuffer(input);
    oledDirty = true;
}

static void onBackspace() {
    if (pendingKey) {
        pendingKey = 0;
        pendingChars = nullptr;
        pendingCount = 0;
        ui.setKeypadGroup(0, nullptr, 0);
        ui.showToast("Group cancelled");
        oledDirty = true;
        Serial.println("[back] pending group cancelled");
    } else if (inputLen > 0) {
        input[--inputLen] = '\0';
        ui.setKeypadBuffer(input);
        oledDirty = true;
        Serial.printf("[back] deleted -> \"%s\"\n", input);
    }
}

// ---------------------------------------------------------------------------
// screens
// ---------------------------------------------------------------------------

static void showChatScreen() {
    chatMode = true;
    ui.showChat();
    ui.setComposeText(input);
    oledDirty = true;
}

static void showKeypadScreen() {
    chatMode = false;
    ui.showKeypad();
    ui.setKeypadBuffer(input);
    ui.setKeypadGroup(pendingKey, pendingChars, pendingCount);
    oledDirty = true;
}

static void sendMessage() {
    if (inputLen == 0) {
        ui.showToast("Nothing to send");
        Serial.println("[send] ignored, buffer empty");
        return;
    }

    input[inputLen] = '\0';
    Serial.printf("[send] \"%s\"\n", input);

    ui.addMessage(input, true, "now");

    snprintf(lastMsg, sizeof(lastMsg), "%s", input);
    snprintf(lastTime, sizeof(lastTime), "now");
    unreadCount = 0;
    ui.setUnread(0);

    inputLen = 0;
    input[0] = '\0';
    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;

    // send -> back to chat, and stay there until TEST is pressed
    showChatScreen();
    ui.showToast("Message sent", 1800);
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(115200);
    delay(500);

    Serial.println();
    Serial.println("========================================");
    Serial.println("  HomeBuddy - OLED status + T9 keypad");
    Serial.println("========================================");

    panels.begin();

    ui.begin(0);
    ui.setWifi(wifiUp);
    ui.setMqtt(mqttUp);
    ui.setBattery(92);
    ui.setUnread(unreadCount);

    ui.bootScreen();
    ui.bootProgress(40);
    delay(250);
    ui.bootProgress(80);
    delay(250);
    ui.bootProgress(100);
    delay(350);

    panels.oledBoot();
    delay(700);

    remote.begin();

    ui.addMessage("Dinner at 6? We're having pasta.", false, "18:02");
    ui.addMessage("Yes! I'll be home by 5:30.", true, "18:03");
    ui.addMessage("Can you grab some milk on the way?", false, "18:05");

    showChatScreen();
    refreshOled();

    Serial.println("[ui] chat ready");
    Serial.println("  TEST : open the keypad (again = back to chat)");
    Serial.println("  2-9  : start letter group (1 = symbols)");
    Serial.println("  1-4  : pick letter inside the group");
    Serial.println("  0    : space");
    Serial.println("  C    : clear all");
    Serial.println("  BKSP : cancel group / delete last letter");
    Serial.println("  PLAY : send and return to the chat screen");
}

void loop() {
    ui.update();

    if (remote.available()) {
        RemoteKey key = remote.getKey();
        uint32_t raw = remote.getRawCode();

        Serial.printf("[ir] %s (0x%08lX)\n", remote.getKeyName(),
                      static_cast<unsigned long>(raw));

        if (key == REMOTE_TEST) {
            if (chatMode) {
                showKeypadScreen();
            } else {
                showChatScreen();
            }
            remote.resume();
            return;
        }

        if (chatMode) {
            // stay on the chat screen; only TEST opens the input page
            Serial.println("[chat] key ignored - press TEST to type");
            remote.resume();
            return;
        }

        if (key >= REMOTE_0 && key <= REMOTE_9) {
            onDigit(static_cast<char>('0' + (key - REMOTE_0)));
        } else if (key == REMOTE_START) {
            onBackspace();
        } else if (key == REMOTE_PLAY) {
            sendMessage();
        } else if (key == REMOTE_C) {
            clearInput();
            Serial.println("[clear] buffer reset");
        } else {
            Serial.printf("[ir] %s unused in the T9 demo\n", remote.getKeyName());
        }

        remote.resume();
    }

    if (oledDirty) refreshOled();

    delay(5);
}
