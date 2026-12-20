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
#define TOPIC_GROUP        "your_family_chat/all"
#define TOPIC_PRIVATE_YI   "your_family_chat/yi"
#define TOPIC_PRIVATE_RONG "your_family_chat/rong"

#define MY_NAME          "YourName"        // MQTT client id prefix, must be unique
#define MY_DISPLAY_NAME  "Your Name"       // prefix used inside the group

#endif  // SECRETS_H
