#include "mqtt_client.h"

#include <WiFi.h>

MqttClient::MqttClient() : _client(_net) {}

void MqttClient::begin(const char* host, uint16_t port, const char* clientId,
                       MessageHandler handler, const char* const* topics,
                       uint8_t topicCount) {
    _topics = topics;
    _topicCount = topicCount;
    _clientId = clientId;
    _handler = handler;

    _client.setServer(host, port);
    _client.setBufferSize(512);
    _client.setKeepAlive(15);
    _client.setSocketTimeout(2);
    _client.setCallback([this](char* topic, uint8_t* payload, unsigned int length) {
        if (_handler) {
            _handler(topic,
                     reinterpret_cast<const char*>(payload), length);
        }
    });

    // Let the first update() connect immediately instead of waiting 5 s.
    _lastAttempt = millis() - 5000;

    Serial.printf("[mqtt] broker %s:%u, %u topic(s)\n",
                  host, port, static_cast<unsigned>(topicCount));
    for (uint8_t i = 0; i < topicCount; ++i) {
        Serial.printf("[mqtt]   \"%s\"\n", topics[i]);
    }
}

void MqttClient::update() {
    if (_client.connected()) {
        _client.loop();
        return;
    }

    if (WiFi.status() != WL_CONNECTED) return;

    if (millis() - _lastAttempt >= 5000) {
        _lastAttempt = millis();
        _tryConnect();
    }
}

bool MqttClient::connected() {
    return _client.connected();
}

bool MqttClient::publish(const char* topic, const char* payload) {
    if (!_client.connected() || !topic) return false;

    bool ok = _client.publish(topic, payload);
    Serial.printf("[mqtt] tx %s -> %s: %s\n", ok ? "ok" : "FAIL", topic, payload);
    return ok;
}

bool MqttClient::_tryConnect() {
    Serial.printf("[mqtt] connecting as %s ...\n", _clientId);

    if (!_client.connect(_clientId)) {
        Serial.printf("[mqtt] connect failed, rc=%d\n", _client.state());
        return false;
    }

    Serial.println("[mqtt] connected");
    for (uint8_t i = 0; i < _topicCount; ++i) {
        if (_client.subscribe(_topics[i])) {
            Serial.printf("[mqtt] subscribed \"%s\"\n", _topics[i]);
        } else {
            Serial.printf("[mqtt] subscribe failed \"%s\"\n", _topics[i]);
        }
    }
    return true;
}
