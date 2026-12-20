#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFiClient.h>

/**
 * MqttClient - small PubSubClient wrapper for the family channels.
 *
 * update() must be called from loop(). It keeps the TCP link alive and
 * retries every 5 s while WiFi is up. The incoming handler receives the
 * topic and the raw payload (not null-terminated).
 */
class MqttClient {
public:
    using MessageHandler = void (*)(const char* topic, const char* payload,
                                    unsigned int length);

    MqttClient();

    void begin(const char* host, uint16_t port, const char* clientId,
               MessageHandler handler, const char* const* topics,
               uint8_t topicCount);
    void update();

    bool connected();
    bool publish(const char* topic, const char* payload);

private:
    WiFiClient _net;
    PubSubClient _client;

    const char* const* _topics = nullptr;
    uint8_t _topicCount = 0;
    const char* _clientId = nullptr;
    MessageHandler _handler = nullptr;

    uint32_t _lastAttempt = 0;

    bool _tryConnect();
};

#endif  // MQTT_CLIENT_H
