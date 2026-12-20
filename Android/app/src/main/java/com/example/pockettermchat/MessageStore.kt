package com.example.pockettermchat

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject

class MessageStore(context: Context) {
    private val prefs = context.getSharedPreferences("pocketterm_chat", Context.MODE_PRIVATE)

    fun load(): MutableList<ChatMessage> {
        val raw = prefs.getString(KEY_MESSAGES, null) ?: return mutableListOf()
        return try {
            val array = JSONArray(raw)
            val result = mutableListOf<ChatMessage>()
            for (i in 0 until array.length()) {
                val item = array.optJSONObject(i) ?: continue
                val text = item.optString("text")
                if (text.isEmpty()) continue
                val timestamp = item.optLong("ts", System.currentTimeMillis())
                result.add(
                    ChatMessage(
                        id = item.optLong("id", i.toLong()),
                        sender = item.optString("sender", "家庭群组"),
                        text = text,
                        timestamp = timestamp,
                        time = item.optString("time", Clock.time(timestamp)),
                        day = item.optString("day", Clock.day(timestamp)),
                        outgoing = item.optBoolean("out", false),
                        device = item.optBoolean("device", false),
                        pending = item.optBoolean("pending", false),
                        channel = item.optString("channel", ChannelDirectory.ID_GROUP)
                    )
                )
            }
            result.takeLast(ChatConfig.MAX_STORED).toMutableList()
        } catch (t: Throwable) {
            mutableListOf()
        }
    }

    fun save(messages: List<ChatMessage>) {
        val array = JSONArray()
        messages.takeLast(ChatConfig.MAX_STORED).forEach { message ->
            array.put(
                JSONObject()
                    .put("id", message.id)
                    .put("sender", message.sender)
                    .put("text", message.text)
                    .put("ts", message.timestamp)
                    .put("time", message.time)
                    .put("day", message.day)
                    .put("out", message.outgoing)
                    .put("device", message.device)
                    .put("pending", message.pending)
                    .put("channel", message.channel)
            )
        }
        prefs.edit().putString(KEY_MESSAGES, array.toString()).apply()
    }

    private companion object {
        const val KEY_MESSAGES = "messages_v1"
    }
}
