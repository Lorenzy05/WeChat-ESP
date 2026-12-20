package com.example.pockettermchat

object ChatConfig {
    // Broker and topics are injected from local.properties by app/build.gradle.kts.
    // The defaults are a public demo namespace; change them for real use.
    const val HOST = BuildConfig.MQTT_HOST
    const val PORT = BuildConfig.MQTT_PORT

    const val TOPIC_GROUP = BuildConfig.TOPIC_GROUP
    const val TOPIC_PRIVATE_YI = BuildConfig.TOPIC_PRIVATE_YI
    const val TOPIC_PRIVATE_RONG = BuildConfig.TOPIC_PRIVATE_RONG

    const val GROUP_TITLE = "家庭群聊"
    const val GROUP_SUBTITLE = "5 位家人 · 客厅终端"

    const val DEVICE_ID = "HomeBuddy"
    const val DEVICE_LABEL = "客厅终端"

    const val MAX_INPUT = 100
    const val MAX_STORED = 400
}
