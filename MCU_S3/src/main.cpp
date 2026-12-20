/**
 * main.cpp
 *
 * 暖家 family terminal:
 *   - SPI ILI9341 chat UI + T9 keypad
 *   - minimal I2C OLED status (WiFi bars / battery / unread envelope)
 *   - WiFi + MQTT: family group + private chats with ZhengYi / ZhengRong
 *
 * Screen flow:
 *   boot  -> chat screen
 *   MENU  -> channel picker (family group / ZhengYi / ZhengRong)
 *   TEST  -> keypad input screen
 *   TEST  -> back to the chat screen (from the keypad)
 *   PLAY  -> publish the message, return to the chat screen and stay there
 *
 * Payload: {"msg":"HomeBuddy: <text>"}
 *
 * T9 input (IR remote):
 *   digit 2-9        start a letter group, e.g. 2 -> A B C
 *   digit 1-4        while a group is shown: commit that letter
 *   digit 1          no group active: symbols "+ - ? , . = space"
 *   digit 0          space
 *   C                clear everything
 *   BACKSPACE        group shown -> cancel group; otherwise delete last letter
 *   PLAY             send
 */

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <time.h>

#include "config.h"
#include "secrets.h"
#include "battery_meter.h"
#include "button.h"
#include "I2C_display.h"
#include "IRremote_Control.h"
#include "message_store.h"
#include "mqtt_client.h"
#include "spi_display.h"
#include "wifi_manager.h"

static SpiDisplay ui;
static I2CDisplay panels;
static IRremoteControl remote(IR_RX_PIN);
static ButtonManager buttons;
static WifiManager wifi;
static MqttClient mqtt;
static MessageStore store;

// ---------------------------------------------------------------------------
// chat channels
// ---------------------------------------------------------------------------

enum ChatChannel : uint8_t {
    CH_GROUP = 0,
    CH_YI = 1,
    CH_RONG = 2,
    CH_COUNT = 3,
};

static const char* const CH_TOPICS[CH_COUNT] = {
    TOPIC_GROUP, TOPIC_PRIVATE_YI, TOPIC_PRIVATE_RONG
};
static const char* const CH_TITLES[CH_COUNT] = {
    "家庭群聊", "ZhengYi", "ZhengRong"
};
static const char* const CH_TO[CH_COUNT] = {
    "FAMILY", "ZhengYi", "ZhengRong"
};

static uint8_t activeChannel = CH_GROUP;
static bool menuMode = false;
static uint8_t menuSelected = 0;

static const char* channelTopic(uint8_t ch) {
    return CH_TOPICS[(ch < CH_COUNT) ? ch : 0];
}

static const char* channelTitle(uint8_t ch) {
    return CH_TITLES[(ch < CH_COUNT) ? ch : 0];
}

static const char* channelTo(uint8_t ch) {
    return CH_TO[(ch < CH_COUNT) ? ch : 0];
}

// ButtonManager scans GPIO 1, 2, 4, 5 in that order (see button.h).
// The lock PIN uses the GPIO number as the digit: 4, 5, 1, 2.
static const uint8_t BUTTON_DIGIT[NUM_BUTTONS] = {1, 2, 4, 5};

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

static char input[128] = "";
static uint8_t inputLen = 0;

static char pendingKey = 0;              // '1'..'9' while a group is shown
static const char* pendingChars = nullptr;
static uint8_t pendingCount = 0;

static bool chatMode = true;             // boot directly into the chat screen

static bool oledDirty = true;
static uint8_t unreadCount = 0;
static bool wifiUp = false;
static bool mqttUp = false;
static uint8_t batteryPct = 100;         // INA3221 pack reading, 100% until first poll

static char clientId[32] = "";
static uint32_t lastOledRefresh = 0;
static uint32_t lastQueueTry = 0;
static bool hadPending = false;

// NTP is deferred so it does not pile DNS/UDP traffic on top of the WiFi
// association current burst.
static bool ntpPending = false;
static uint32_t ntpDue = 0;

// TX power is raised back to the normal level only after the link has been
// stable for BOOT_TX_BOOST_MS.
static bool wifiTxBoosted = false;
static uint32_t wifiUpSince = 0;

// Survives a brown-out reset as long as the RTC domain stays powered.
// Cleared on a real power-on so the serial log can show "boot #N".
RTC_NOINIT_ATTR static uint32_t bootCount;

static const char* resetReasonName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:   return "power-on";
        case ESP_RST_EXT:       return "external";
        case ESP_RST_SW:        return "software";
        case ESP_RST_PANIC:     return "panic";
        case ESP_RST_INT_WDT:   return "int-wdt";
        case ESP_RST_TASK_WDT:  return "task-wdt";
        case ESP_RST_WDT:       return "wdt";
        case ESP_RST_DEEPSLEEP: return "deepsleep";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        default:                return "other";
    }
}

// ---------------------------------------------------------------------------
// power mode + PIN lock
// ---------------------------------------------------------------------------
//
// Boot -> low-power lock screen (SPI panel asleep, OLED compact).
// POWER arms the PIN prompt, 4-5-1-2 + PLAY unlocks the full UI.
// 15 minutes without any IR key falls back to sleep.

enum class UiMode : uint8_t { SLEEP, AWAKE };

// setup() ends with enterSleep(); until then the boot UI is treated as awake.
static UiMode uiMode = UiMode::AWAKE;

static uint32_t lastActivity = 0;
static uint32_t lastLockInput = 0;
static uint32_t wrongUntil = 0;

static bool lockArmed = false;
static bool lockWrong = false;
static uint8_t lockLen = 0;
static uint8_t lockDigits[4] = {0};

// PIN: press 4, 5, 1, 2 then PLAY. Change here if needed.
static const uint8_t LOCK_CODE[4] = {4, 5, 1, 2};

static constexpr uint32_t IDLE_SLEEP_MS = 15UL * 60UL * 1000UL;
static constexpr uint32_t LOCK_ARM_MS    = 30UL * 1000UL;
static constexpr uint32_t WRONG_SHOW_MS  = 1500UL;

// Broker echoes our own publishes back to us. Keep a small ring of recently
// sent texts so a burst of queued messages is not re-added as incoming.
struct EchoEntry {
    char text[256];
    uint32_t at;
};
static EchoEntry echoRing[16];
static uint8_t echoNext = 0;

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static void rememberEcho(const char* text) {
    snprintf(echoRing[echoNext].text, sizeof(echoRing[echoNext].text), "%s", text);
    echoRing[echoNext].at = millis();
    echoNext = (echoNext + 1) % (sizeof(echoRing) / sizeof(echoRing[0]));
}

static bool isOwnEcho(const char* text) {
    for (uint8_t i = 0; i < sizeof(echoRing) / sizeof(echoRing[0]); ++i) {
        if (echoRing[i].text[0] && strcmp(echoRing[i].text, text) == 0 &&
            millis() - echoRing[i].at < 60000UL) {
            return true;
        }
    }
    return false;
}

static const char* groupChars(char key) {
    for (uint8_t i = 0; i < T9_GROUP_COUNT; ++i) {
        if (T9_GROUPS[i].key == key) return T9_GROUPS[i].chars;
    }
    return nullptr;
}

static const char* timeNow() {
    static char buf[6];
    struct tm t;

    if (!getLocalTime(&t, 0)) {
        buf[0] = '\0';
        return buf;
    }

    strftime(buf, sizeof(buf), "%H:%M", &t);
    return buf;
}

static const char* buildClientId() {
    uint64_t mac = ESP.getEfuseMac();
    snprintf(clientId, sizeof(clientId), "hb-%s-%04X",
             MY_NAME, static_cast<unsigned>(mac & 0xFFFF));
    return clientId;
}

// ---------------------------------------------------------------------------
// buzzer
// ---------------------------------------------------------------------------
//
// One short "di" per incoming message, on any channel (also while the
// screen is asleep). tone() is non-blocking, so the MQTT callback is not
// held up by the beep.

static constexpr uint16_t BUZZER_FREQ_HZ = 2700;
static constexpr uint16_t BEEP_MS = 90;

static void beep(uint16_t ms = BEEP_MS) {
    tone(BUZZER_PIN, BUZZER_FREQ_HZ, ms);
}

static void refreshOled() {
    if (!panels.ready()) {
        oledDirty = false;
        return;
    }

    I2CDisplay::Status s{};
    s.wifi = wifiUp;
    s.mqtt = mqttUp;
    s.rssi = wifiUp ? wifi.rssi() : 0;
    s.battery = batteryPct;
    s.unread = unreadCount;

    if (uiMode == UiMode::SLEEP) {
        panels.oledShowSleep(s, lockLen, lockArmed, lockWrong);
    } else {
        panels.oledShowStatus(s);
    }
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
}

static void onBackspace() {
    if (pendingKey) {
        pendingKey = 0;
        pendingChars = nullptr;
        pendingCount = 0;
        ui.setKeypadGroup(0, nullptr, 0);
        ui.showToast("已取消分组");
        Serial.println("[back] pending group cancelled");
    } else if (inputLen > 0) {
        input[--inputLen] = '\0';
        ui.setKeypadBuffer(input);
        Serial.printf("[back] deleted -> \"%s\"\n", input);
    }
}

// ---------------------------------------------------------------------------
// screens
// ---------------------------------------------------------------------------

static void showChatScreen() {
    chatMode = true;
    menuMode = false;

    unreadCount = 0;
    ui.setUnread(0);

    ui.setChatTitle(channelTitle(activeChannel), channelTo(activeChannel));
    ui.showChat();
    ui.setComposeText(input);
    oledDirty = true;
}

static void showKeypadScreen() {
    chatMode = false;
    menuMode = false;
    ui.setChatTitle(channelTitle(activeChannel), channelTo(activeChannel));
    ui.showKeypad();
    ui.setKeypadBuffer(input);
    ui.setKeypadGroup(pendingKey, pendingChars, pendingCount);
}

static void showMenuScreen() {
    chatMode = false;
    menuMode = true;
    menuSelected = activeChannel;
    ui.showMenu(menuSelected);
}

// ---------------------------------------------------------------------------
// group chat
// ---------------------------------------------------------------------------

static void handleMqttMessage(const char* topic, const char* payload,
                              unsigned int length) {
    uint8_t channel = CH_GROUP;
    bool known = false;
    for (uint8_t i = 0; i < CH_COUNT; ++i) {
        if (topic && strcmp(topic, CH_TOPICS[i]) == 0) {
            channel = i;
            known = true;
            break;
        }
    }
    if (!known) {
        Serial.printf("[mqtt] unknown topic \"%s\" ignored\n",
                      topic ? topic : "");
        return;
    }

    char raw[512];
    unsigned int n = (length < sizeof(raw) - 1) ? length : sizeof(raw) - 1;
    memcpy(raw, payload, n);
    raw[n] = '\0';

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, raw);

    char text[384];
    const char* msg = err ? "" : (doc["msg"] | "");
    snprintf(text, sizeof(text), "%s", (msg && *msg) ? msg : raw);

    size_t len = strlen(text);
    while (len > 0 && (text[len - 1] == '\n' || text[len - 1] == '\r' ||
                       text[len - 1] == ' ')) {
        text[--len] = '\0';
    }
    if (!text[0]) return;

    // The broker echoes our own publish back to us; drop the exact copy.
    if (isOwnEcho(text)) {
        Serial.println("[mqtt] own echo ignored");
        return;
    }

    Serial.printf("[mqtt] rx ch=%u %s\n", static_cast<unsigned>(channel), text);

    // 滴一声：任何频道的新消息都会响，锁屏状态下也响。
    beep();

    char shown[192];
    snprintf(shown, sizeof(shown), "%s", text);

    const char* now = timeNow();
    uint32_t id = store.append(channel, shown, now, false, false);
    if (channel == activeChannel) {
        ui.addMessage(shown, false, now, false, id);
    }

    bool viewing = (uiMode == UiMode::AWAKE && chatMode && !menuMode &&
                    channel == activeChannel);
    if (uiMode == UiMode::SLEEP) {
        if (unreadCount < 99) ++unreadCount;
        ui.setUnread(unreadCount);
        oledDirty = true;
        Serial.printf("[sleep] message stored, unread=%u\n", unreadCount);
    } else if (!viewing) {
        if (unreadCount < 99) ++unreadCount;
        ui.setUnread(unreadCount);
        char toast[48];
        snprintf(toast, sizeof(toast), "%s 新消息", channelTitle(channel));
        ui.showToast(toast, 1800);
        oledDirty = true;
    }
}

static void sendMessage() {
    if (inputLen == 0) {
        ui.showToast("没有内容");
        Serial.println("[send] ignored, buffer empty");
        return;
    }

    input[inputLen] = '\0';

    char line[384];
    snprintf(line, sizeof(line), "%s: %s", MY_DISPLAY_NAME, input);

    bool sent = false;
    if (mqtt.connected()) {
        JsonDocument doc;
        doc["msg"] = line;

        char payload[512];
        size_t n = serializeJson(doc, payload, sizeof(payload));
        if (n > 0 && n < sizeof(payload)) {
            sent = mqtt.publish(channelTopic(activeChannel), payload);
            if (sent) rememberEcho(line);
        }
    }

    const char* now = timeNow();
    uint32_t id = store.append(activeChannel, input, now, true, !sent);
    ui.addMessage(input, true, now, !sent, id);

    Serial.printf("[send] ch=%u %s (%s)\n",
                  static_cast<unsigned>(activeChannel), input,
                  sent ? "sent" : "queued");

    unreadCount = 0;
    ui.setUnread(0);

    inputLen = 0;
    input[0] = '\0';
    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;

    // send -> back to chat, and stay there until TEST is pressed
    showChatScreen();
    ui.showToast(sent ? "已发送" : "已排队，联网后发送",
                 sent ? 1500 : 2200);
}

static void flushOnePending() {
    if (!mqtt.connected()) return;

    MessageStore::Record rec;
    if (!store.firstPending(rec)) return;

    char line[384];
    snprintf(line, sizeof(line), "%s: %s", MY_DISPLAY_NAME, rec.text);

    JsonDocument doc;
    doc["msg"] = line;

    char payload[512];
    size_t n = serializeJson(doc, payload, sizeof(payload));
    if (n == 0 || n >= sizeof(payload)) return;

    if (!mqtt.publish(channelTopic(rec.channel), payload)) {
        Serial.printf("[queue] id=%lu failed\n", static_cast<unsigned long>(rec.id));
        return;
    }

    rememberEcho(line);
    store.markSent(rec.id);
    ui.markPendingSent(rec.id, timeNow());
    Serial.printf("[queue] id=%lu ch=%u sent\n",
                  static_cast<unsigned long>(rec.id),
                  static_cast<unsigned>(rec.channel));
}

static void loadHistoryToUi() {
    ui.clearMessages();
    uint8_t n = store.count(activeChannel);
    for (uint8_t i = 0; i < n; ++i) {
        const MessageStore::Record& r = store.at(activeChannel, i);
        ui.addMessage(r.text, r.outgoing, r.time, r.pending, r.id);
    }
}

static void selectChannel(uint8_t ch) {
    if (ch >= CH_COUNT) return;
    if (ch == activeChannel) {
        menuMode = false;
        showChatScreen();
        return;
    }

    activeChannel = ch;
    menuMode = false;

    // Do not carry a half-typed message into another person's private chat.
    inputLen = 0;
    input[0] = '\0';
    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;
    ui.setKeypadGroup(0, nullptr, 0);

    loadHistoryToUi();
    showChatScreen();
    Serial.printf("[channel] -> %s\n", channelTitle(activeChannel));
}

// ---------------------------------------------------------------------------
// power mode / PIN lock
// ---------------------------------------------------------------------------

static void enterSleep() {
    if (uiMode == UiMode::SLEEP) return;

    uiMode = UiMode::SLEEP;

    lockArmed = false;
    lockWrong = false;
    lockLen = 0;

    pendingKey = 0;
    pendingChars = nullptr;
    pendingCount = 0;
    chatMode = true;
    menuMode = false;

    ui.sleep();
    WiFi.setSleep(true);
    setCpuFrequencyMhz(80);

    oledDirty = true;
    refreshOled();
    lastOledRefresh = millis();

    Serial.println("[power] low-power mode (SPI off, OLED compact)");
}

static void enterAwake() {
    uiMode = UiMode::AWAKE;

    lockArmed = false;
    lockWrong = false;
    lockLen = 0;

    setCpuFrequencyMhz(240);
    WiFi.setSleep(false);

    ui.wake();
    loadHistoryToUi();
    showChatScreen();
    refreshOled();

    lastActivity = millis();
    lastOledRefresh = millis();

    Serial.println("[power] unlocked, full UI");
}

static void handleSleepDigit(uint8_t digit, const char* source) {
    if (lockWrong) return;   // keep WRONG on screen until it expires

    if (!lockArmed) {
        Serial.printf("[lock] %s ignored, press POWER first\n", source);
        return;
    }

    if (lockLen < 4) {
        lockDigits[lockLen++] = digit;
        lastLockInput = millis();
        oledDirty = true;
        Serial.printf("[lock] digit %u/4 (%s)\n", lockLen, source);
    }
}

static void handleSleepKey(RemoteKey key) {
    if (lockWrong) return;   // keep WRONG on screen until it expires

    if (key == REMOTE_POWER) {
        lockArmed = true;
        lockLen = 0;
        lastLockInput = millis();
        oledDirty = true;
        Serial.println("[lock] armed");
        return;
    }

    if (!lockArmed) {
        Serial.println("[lock] press POWER first");
        return;
    }

    if (key >= REMOTE_0 && key <= REMOTE_9) {
        handleSleepDigit(static_cast<uint8_t>(key - REMOTE_0), "ir");
        return;
    }

    if (key == REMOTE_PLAY) {
        bool ok = (lockLen == 4) &&
                  memcmp(lockDigits, LOCK_CODE, sizeof(LOCK_CODE)) == 0;
        if (ok) {
            Serial.println("[lock] correct PIN");
            enterAwake();
        } else {
            lockWrong = true;
            wrongUntil = millis() + WRONG_SHOW_MS;
            lockLen = 0;
            oledDirty = true;
            Serial.println("[lock] wrong PIN");
        }
        return;
    }

    if (key == REMOTE_C) {
        lockLen = 0;
        lastLockInput = millis();
        oledDirty = true;
        Serial.println("[lock] cleared");
    }
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------

void setup() {
    // Hold the CPU at 80 MHz for the whole boot. At 240 MHz the chip alone
    // adds tens of mA exactly when the pack is weakest; WiFi and the 10 MHz
    // TFT SPI both run fine at 80 MHz.
    setCpuFrequencyMhz(BOOT_CPU_MHZ);

    Serial.begin(115200);
    delay(200);

    esp_reset_reason_t reason = esp_reset_reason();
    if (reason == ESP_RST_POWERON) {
        bootCount = 0;
    } else {
        ++bootCount;
    }
    Serial.printf("[boot] reset=%s count=%lu\n",
                  resetReasonName(reason),
                  static_cast<unsigned long>(bootCount));
    if (reason == ESP_RST_BROWNOUT) {
        Serial.println("[boot] brown-out detected: 5V/3V3 dipped below the "
                       "detector threshold, staged boot active");
    }

    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
    // tone() uses LEDC channel 0; pre-init it so the first beep does not log
    // "LEDC is not initialized" from ledcAttachPin().
    ledcSetup(0, BUZZER_FREQ_HZ, 10);

    Serial.println();
    Serial.println("========================================");
    Serial.println("  暖家 - family terminal");
    Serial.println("========================================");

    panels.begin();
    battery_meter::begin();
    Serial.printf("[boot] stage=oled+ina t=%lu\n",
                  static_cast<unsigned long>(millis()));

    ui.begin(0);
    ui.setWifi(false);
    ui.setMqtt(false);
    ui.setBattery(batteryPct);
    ui.setUnread(0);

    ui.bootScreen();
    ui.bootProgress(15);
    panels.oledBoot();
    delay(150);
    Serial.printf("[boot] stage=tft t=%lu\n",
                  static_cast<unsigned long>(millis()));

    // --- persistent history + offline outbox -----------------------------
    if (!store.begin()) {
        Serial.println("[store] persistence unavailable");
    }
    ui.bootProgress(18);
    Serial.printf("[boot] stage=store t=%lu\n",
                  static_cast<unsigned long>(millis()));

    // The TFT init, the flash mount and the radio are the three current
    // steps in the boot. Give the 5 V rail a moment to recover before the
    // biggest one (WiFi RF calibration) starts.
    Serial.printf("[boot] stage=settle %lums\n",
                  static_cast<unsigned long>(BOOT_SETTLE_MS));
    delay(BOOT_SETTLE_MS);

    // --- WiFi -------------------------------------------------------------
    // Blocking window is capped: if the radio cannot associate in time, the
    // UI still comes up and WifiManager retries in the background.
    Serial.printf("[boot] stage=wifi-start t=%lu\n",
                  static_cast<unsigned long>(millis()));
    wifi.begin(WIFI_SSID, WIFI_PASS);

    // Watch the pack rail while the radio associates. If the INA3221 is not
    // wired, samplePack() is a no-op and the line is skipped.
    float minPack = 0.0f;
    uint32_t start = millis();
    uint8_t pct = 20;
    while (!wifi.connected() && millis() - start < BOOT_WIFI_WINDOW_MS) {
        battery_meter::samplePack();
        float v = battery_meter::packVoltage();
        if (v > 1.0f && (minPack == 0.0f || v < minPack)) minPack = v;

        delay(250);
        uint8_t want = static_cast<uint8_t>(
            20 + (millis() - start) * 65 / BOOT_WIFI_WINDOW_MS);
        if (want > pct && want <= 85) {
            pct = want;
            ui.bootProgress(pct);
        }
    }
    if (minPack > 0.0f) {
        Serial.printf("[power] pack during WiFi start: min %.2fV\n", minPack);
    }

    wifiUp = wifi.connected();
    ui.setWifi(wifiUp);

    if (wifiUp) {
        wifiUpSince = millis();
        Serial.printf("[wifi] connected, IP=%s RSSI=%d dBm\n",
                      wifi.ip().toString().c_str(),
                      static_cast<int>(wifi.rssi()));
        // Let the association burst finish before DNS + SNTP add more TX.
        ntpPending = true;
        ntpDue = millis() + BOOT_NTP_DELAY_MS;
    } else {
        Serial.println("[wifi] not connected yet - retrying in background");
    }

    ui.bootProgress(88);
    delay(150);
    Serial.printf("[boot] stage=wifi-done up=%d t=%lu\n", wifiUp ? 1 : 0,
                  static_cast<unsigned long>(millis()));

    // --- MQTT -------------------------------------------------------------
    mqtt.begin(MQTT_BROKER, MQTT_PORT, buildClientId(), handleMqttMessage,
               CH_TOPICS, CH_COUNT);
    mqtt.update();
    mqttUp = mqtt.connected();
    ui.setMqtt(mqttUp);

    ui.bootProgress(100);
    delay(250);

    remote.begin();
    buttons.begin();

    loadHistoryToUi();
    showChatScreen();
    refreshOled();
    lastOledRefresh = millis();

    Serial.printf("[boot] stage=ui-ready t=%lu\n",
                  static_cast<unsigned long>(millis()));
    Serial.println("[ui] chat ready");
    Serial.println("  MENU : switch channel (group / ZhengYi / ZhengRong)");
    Serial.println("  TEST : open the keypad (again = back to chat)");
    Serial.println("  2-9  : start letter group (1 = symbols)");
    Serial.println("  1-4  : pick letter inside the group");
    Serial.println("  0    : space");
    Serial.println("  C    : clear all");
    Serial.println("  BKSP : cancel group / delete last letter");
    Serial.println("  PLAY : send and return to the chat screen");
    Serial.println("  UP/DN: scroll the chat history");
    Serial.printf("  BUZZ : GPIO%u, one beep per incoming message\n", BUZZER_PIN);

    // 开机自检：听到一声“滴”说明蜂鸣器接线正确。
    beep(120);

    Serial.println("[power] boot -> low-power lock screen");
    enterSleep();
}

void loop() {
    if (uiMode == UiMode::AWAKE) ui.update();
    wifi.update();
    mqtt.update();
    battery_meter::poll();

    if (battery_meter::present()) {
        uint8_t pct = battery_meter::packPercent();
        if (pct != batteryPct) {
            batteryPct = pct;
            ui.setBattery(pct);
            oledDirty = true;
            Serial.printf("[bat] pack %.2fV -> %u%%\n",
                          battery_meter::packVoltage(),
                          static_cast<unsigned>(pct));
        }
    }

    bool w = wifi.connected();
    if (w != wifiUp) {
        wifiUp = w;
        ui.setWifi(w);
        oledDirty = true;
        Serial.printf("[wifi] %s\n", w ? "connected" : "lost");
        if (w) {
            wifiUpSince = millis();
            ntpPending = true;
            ntpDue = millis() + BOOT_NTP_DELAY_MS;
        }
    }

    // Keep DNS/SNTP away from the moment the radio link comes up.
    if (ntpPending && wifiUp &&
        static_cast<int32_t>(millis() - ntpDue) >= 0) {
        ntpPending = false;
        configTzTime("CET-1CEST,M3.5.0,M10.5.0/3",
                     "pool.ntp.org", "time.nist.gov");
        Serial.println("[time] NTP requested");
    }

    // The association ran at reduced TX power; restore the normal level once
    // the link has been up long enough to be out of the boot current peak.
    // If association never succeeds, boost after 30 s anyway so a distant
    // router still gets the full 11 dBm.
    bool txDue = (wifiUp && millis() - wifiUpSince >= BOOT_TX_BOOST_MS) ||
                 (!wifiUp && millis() >= BOOT_TX_FALLBACK_MS);
    if (!wifiTxBoosted && txDue) {
        wifiTxBoosted = true;
        wifi.boostTxPower();
        Serial.println(wifiUp ? "[wifi] link stable - TX power 11 dBm"
                              : "[wifi] no link - TX power 11 dBm for range");
    }

    bool m = mqtt.connected();
    if (m != mqttUp) {
        mqttUp = m;
        ui.setMqtt(m);
        oledDirty = true;
        Serial.printf("[mqtt] %s\n", m ? "connected" : "lost");
        if (uiMode == UiMode::AWAKE) {
            ui.showToast(m ? "群聊在线" : "群聊离线", 1500);
        }
        if (m) lastQueueTry = 0;
    }

    if (m && store.hasPending()) {
        hadPending = true;
        if (millis() - lastQueueTry >= 1000) {
            lastQueueTry = millis();
            flushOnePending();
        }
    } else if (!store.hasPending() && hadPending) {
        hadPending = false;
        if (uiMode == UiMode::AWAKE) ui.showToast("离线消息已发送", 1500);
        Serial.println("[queue] empty");
    }

    // --- low-power housekeeping ------------------------------------------
    if (uiMode == UiMode::SLEEP) {
        if (lockWrong && static_cast<int32_t>(millis() - wrongUntil) >= 0) {
            lockWrong = false;
            oledDirty = true;
        }
        if (lockArmed && !lockWrong &&
            millis() - lastLockInput >= LOCK_ARM_MS) {
            lockArmed = false;
            lockLen = 0;
            oledDirty = true;
            Serial.println("[lock] prompt timed out");
        }
    } else if (millis() - lastActivity >= IDLE_SLEEP_MS) {
        Serial.println("[power] 15 min idle");
        enterSleep();
    }

    // --- physical buttons (GPIO 1/2/4/5, active low) ----------------------
    buttons.update();
    int btn = buttons.getPressedButton();
    if (btn > 0) {
        uint8_t digit = BUTTON_DIGIT[btn - 1];
        lastActivity = millis();
        if (uiMode == UiMode::SLEEP) {
            handleSleepDigit(digit, "gpio");
        } else {
            Serial.printf("[btn] GPIO %u pressed (no action in full UI)\n",
                          digit);
        }
    }

    if (remote.available()) {
        RemoteKey key = remote.getKey();
        uint32_t raw = remote.getRawCode();

        Serial.printf("[ir] %s (0x%08lX)\n", remote.getKeyName(),
                      static_cast<unsigned long>(raw));

        lastActivity = millis();

        if (uiMode == UiMode::SLEEP) {
            handleSleepKey(key);
            remote.resume();
            return;
        }

        if (key == REMOTE_POWER) {
            enterSleep();
            remote.resume();
            return;
        }

        if (key == REMOTE_MENU) {
            if (menuMode) {
                showChatScreen();
            } else {
                showMenuScreen();
            }
            remote.resume();
            return;
        }

        if (menuMode) {
            if (key == REMOTE_FORWARD && menuSelected > 0) {
                --menuSelected;
                ui.showMenu(menuSelected);
                Serial.printf("[menu] selected %u\n",
                              static_cast<unsigned>(menuSelected));
            } else if (key == REMOTE_BACK && menuSelected + 1 < CH_COUNT) {
                ++menuSelected;
                ui.showMenu(menuSelected);
                Serial.printf("[menu] selected %u\n",
                              static_cast<unsigned>(menuSelected));
            } else if (key == REMOTE_START || key == REMOTE_PLAY) {
                selectChannel(menuSelected);
            } else if (key == REMOTE_TEST) {
                showChatScreen();
            } else {
                Serial.println("[menu] key ignored");
            }
            remote.resume();
            return;
        }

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
            // Chat screen: UP / DOWN walk through the stored history.
            if (key == REMOTE_FORWARD) {
                ui.scrollUp();
                Serial.println("[chat] scroll up");
            } else if (key == REMOTE_BACK) {
                ui.scrollDown();
                Serial.println("[chat] scroll down");
            } else {
                Serial.println("[chat] key ignored - press TEST to type");
            }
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

    // static lock screen: only refresh on events, plus a slow 30 s fallback
    uint32_t oledPeriod = (uiMode == UiMode::SLEEP) ? 30000UL : 5000UL;
    if (millis() - lastOledRefresh >= oledPeriod) {
        lastOledRefresh = millis();
        oledDirty = true;
    }
    if (oledDirty) refreshOled();

    delay(5);
}

