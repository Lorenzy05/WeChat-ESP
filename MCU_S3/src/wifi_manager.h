#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <IPAddress.h>

/**
 * WifiManager - non-blocking station connection with auto reconnect.
 *
 * begin() starts the first connection; update() retries with a growing
 * back-off (10/20/40/60 s) if the link drops. Nothing in here blocks for
 * longer than the WiFi driver's own connect attempt.
 */
class WifiManager {
public:
    void begin(const char* ssid, const char* password);
    void update();

    // Boot starts the radio at reduced TX power to lower the association
    // current peak. Call once the link has been stable for a while.
    void boostTxPower();

    bool connected() const;
    int16_t rssi() const;              // dBm while connected, 0 otherwise
    IPAddress ip() const;

private:
    const char* _ssid = nullptr;
    const char* _password = nullptr;
    uint32_t _lastAttempt = 0;
    uint8_t _failures = 0;             // drives the reconnect back-off
    bool _started = false;
};

#endif  // WIFI_MANAGER_H
