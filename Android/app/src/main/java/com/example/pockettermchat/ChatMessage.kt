package com.example.pockettermchat

import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

data class ChatMessage(
    val id: Long,
    val sender: String,
    val text: String,
    val timestamp: Long,
    val time: String,
    val day: String,
    val outgoing: Boolean,
    val device: Boolean,
    val pending: Boolean,
    val channel: String = ChannelDirectory.ID_GROUP
)

object Clock {
    fun time(timestamp: Long): String =
        SimpleDateFormat("HH:mm", Locale.CHINA).format(Date(timestamp))

    fun day(timestamp: Long): String =
        SimpleDateFormat("yyyy-MM-dd", Locale.US).format(Date(timestamp))
}
