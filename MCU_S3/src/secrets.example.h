#ifndef SECRETS_H
#define SECRETS_H

// Copy this file to secrets.h and fill in your own values.
// secrets.h is listed in .gitignore and must never be committed.

#define WIFI_SSID        "your-wifi-ssid"
#define WIFI_PASS        "your-wifi-password"

// Any MQTT 3.1.1 broker reachable from the device works.
// broker.emqx.io is a public test broker; do not use it for private data.
#define MQTT_BROKER      "broker.emqx.io"
#define MQTT_PORT        1883

// One topic per channel. All family devices must use the same three topics.
// The Android app defaults to the same demo values (see Android/README.md).
#define TOPIC_GROUP        "homebuddy/demo/all"
#define TOPIC_PRIVATE_YI   "homebuddy/demo/private-a"
#define TOPIC_PRIVATE_RONG "homebuddy/demo/private-b"

#define MY_NAME          "HomeBuddy"       // MQTT client id prefix, must be unique
#define MY_DISPLAY_NAME  "HomeBuddy"       // prefix used inside the group

#endif  // SECRETS_H
