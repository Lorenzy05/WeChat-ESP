#include "wifi_manager.h"

#include <WiFi.h>

void WifiManager::begin(const char* ssid, const char* password) {
    _ssid = ssid;
    _password = password;

    WiFi.mode(WIFI_STA);
    // The 4S pack + LM2596 rail is marginal during flash writes and WiFi TX.
    // Start the association at 8.5 dBm; boostTxPower() restores 11 dBm once
    // the link has been up for a while and the rail is out of the boot peak.
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.setHostname("homebuddy-zhengxi");
    // update() owns the retry pacing: the core's auto-reconnect would keep
    // pulsing the radio on a weak rail without any back-off.
    WiFi.setAutoReconnect(false);
    WiFi.persistent(false);
    WiFi.begin(_ssid, _password);

    _lastAttempt = millis();
    _started = true;

    Serial.printf("[wifi] connecting to \"%s\" ...\n", _ssid);
}

void WifiManager::boostTxPower() {
    WiFi.setTxPower(WIFI_POWER_11dBm);
}

void WifiManager::update() {
    if (!_started) return;
    if (WiFi.status() == WL_CONNECTED) {
        _failures = 0;
        return;
    }

    // 10 s, 20 s, 40 s, then 60 s between attempts. On a weak pack every
    // radio start is a current pulse, so do not hammer it every 10 s.
    uint32_t interval = 10000UL;
    for (uint8_t i = 0; i < _failures && interval < 60000UL; ++i) {
        interval *= 2;
    }
    if (interval > 60000UL) interval = 60000UL;

    if (millis() - _lastAttempt >= interval) {
        _lastAttempt = millis();
        if (_failures < 8) ++_failures;
        Serial.printf("[wifi] retry %u\n", static_cast<unsigned>(_failures));
        WiFi.reconnect();
    }
}

bool WifiManager::connected() const {
    return WiFi.status() == WL_CONNECTED;
}

int16_t WifiManager::rssi() const {
    return connected() ? static_cast<int16_t>(WiFi.RSSI()) : 0;
}

IPAddress WifiManager::ip() const {
    return WiFi.localIP();
}
