#include <Arduino.h>
#include "spi_display.h"

// ---------------------------------------------------------------------------
// SpiDisplay UI demo
//   boot screen -> chat conversation -> toast -> T9 typing -> menu -> restart
//   Everything is non-blocking: loop() drives both the UI and the timeline.
// ---------------------------------------------------------------------------

static SpiDisplay ui;

static uint8_t  phase = 0;
static uint8_t  step = 0;
static uint32_t stepStart = 0;

static const char* TYPING_TEXT = "SURE SEE YOU SOON";
static uint8_t  typedCount = 0;
static uint32_t lastCharAt = 0;

static void enterPhase(uint8_t nextPhase) {
    phase = nextPhase;
    step = 0;
    stepStart = millis();
}

static void advance() {
    ++step;
    stepStart = millis();
}

static bool waited(uint32_t ms) {
    return (millis() - stepStart) >= ms;
}

void setup() {
    Serial.begin(115200);
    delay(600);

    Serial.println();
    Serial.println("==========================================");
    Serial.println("  SpiDisplay UI demo - ILI9341 240x320");
    Serial.println("==========================================");

    if (!ui.begin(0)) {
        Serial.println("ERROR: display init failed");
        while (true) delay(1000);
    }

    ui.bootScreen();
    ui.bootProgress(0);
    enterPhase(0);
    Serial.println("[boot] power-on screen");
}

void loop() {
    ui.update();

    switch (phase) {
        case 0:  // boot progress
            if (step == 0 && waited(400)) {
                ui.bootProgress(45);
                advance();
            } else if (step == 1 && waited(400)) {
                ui.bootProgress(82);
                advance();
            } else if (step == 2 && waited(400)) {
                ui.bootProgress(100);
                advance();
            } else if (step == 3 && waited(700)) {
                ui.showChat();
                ui.setWifi(true);
                ui.setMqtt(true);
                ui.setBattery(86);
                enterPhase(1);
                Serial.println("[chat] session ready (wifi + mqtt + battery 86%)");
            }
            break;

        case 1:  // conversation warm-up
            if (step == 0 && waited(700)) {
                ui.addMessage("Dinner at 6? We're having pasta.", false, "18:02");
                ui.setUnread(1);
                ui.showToast("New message from Mom");
                advance();
                Serial.println("[chat] incoming #1, unread=1, toast");
            } else if (step == 1 && waited(3000)) {
                ui.setUnread(0);
                ui.addMessage("Yes! I'll be home by 5:30.", true, "18:03");
                advance();
                Serial.println("[chat] outgoing #1");
            } else if (step == 2 && waited(1600)) {
                ui.addMessage("Can you grab some milk on the way?", false, "18:04");
                ui.showToast("Don't forget the milk", 1600);
                advance();
                Serial.println("[chat] incoming #2, toast");
            } else if (step == 3 && waited(1800)) {
                ui.setComposeText("");
                typedCount = 0;
                lastCharAt = millis();
                enterPhase(2);
                Serial.println("[t9] typing \"SURE SEE YOU SOON\"");
            }
            break;

        case 2: {  // T9 typing animation
            size_t len = strlen(TYPING_TEXT);
            if (typedCount < len) {
                if (millis() - lastCharAt >= 220) {
                    ++typedCount;
                    char buf[40];
                    memcpy(buf, TYPING_TEXT, typedCount);
                    buf[typedCount] = '\0';
                    ui.setComposeText(buf);
                    lastCharAt = millis();
                }
            } else if (millis() - lastCharAt >= 700) {
                ui.addMessage("Sure, see you soon!", true, "18:05");
                ui.setComposeText("");
                enterPhase(3);
                Serial.println("[chat] message sent");
            }
            break;
        }

        case 3:  // menu tour
            if (step == 0) {
                ui.showMenu(0);
                advance();
            } else if (step == 1 && waited(900)) {
                ui.showMenu(1);
                advance();
            } else if (step == 2 && waited(900)) {
                ui.showMenu(2);
                advance();
            } else if (step == 3 && waited(900)) {
                ui.showMenu(3);
                advance();
            } else if (step == 4 && waited(1100)) {
                enterPhase(4);
            }
            break;

        case 4:  // back to chat, then restart
            if (step == 0) {
                ui.showChat();
                ui.showToast("All systems nominal", 1800);
                advance();
                Serial.println("[demo] back to chat");
            } else if (step == 1 && waited(3200)) {
                ui.clearMessages();
                ui.setUnread(0);
                ui.setComposeText("");
                ui.bootScreen();
                ui.bootProgress(0);
                enterPhase(0);
                Serial.println("[demo] restart");
            }
            break;
    }
}
