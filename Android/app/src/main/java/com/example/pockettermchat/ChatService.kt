package com.example.pockettermchat

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat

class ChatService : Service(), ChatEngine.Listener {

    private lateinit var chat: ChatEngine
    private lateinit var notificationManager: NotificationManager
    private var lastSeenId = 0L
    private var connectionText = "正在连接家庭群组…"

    override fun onCreate() {
        super.onCreate()
        chat = (application as PocketTermApp).chat
        notificationManager = getSystemService(NotificationManager::class.java)
        createChannels()

        lastSeenId = chat.snapshot().maxOfOrNull { it.id } ?: 0L
        startInForeground(connectionText)
        chat.addListener(this)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int = START_STICKY

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onConnectionChanged(state: ChatEngine.ConnectionState) {
        connectionText = when (state) {
            ChatEngine.ConnectionState.CONNECTING -> "正在连接家庭群组…"
            ChatEngine.ConnectionState.CONNECTED -> "家庭群组已连接"
            ChatEngine.ConnectionState.DISCONNECTED -> "连接已断开，正在重试…"
        }
        if (canNotify()) {
            notificationManager.notify(FG_ID, buildServiceNotification(connectionText))
        }
    }

    @SuppressLint("MissingPermission")
    override fun onMessagesChanged(messages: List<ChatMessage>) {
        val newest = messages.maxOfOrNull { it.id } ?: return
        val fresh = messages.filter { it.id > lastSeenId && !it.outgoing }
        lastSeenId = maxOf(lastSeenId, newest)

        val visible = (application as PocketTermApp).appVisible
        if (visible) {
            cancelMessageNotification(this)
            return
        }

        val latest = fresh.lastOrNull() ?: return
        if (!canNotify()) return

        val profile = MemberDirectory.profile(latest.sender)
        val channel = chat.channelById(latest.channel)
        val title = when {
            !channel.isGroup -> ChatConfig.DEVICE_ID
            latest.device -> ChatConfig.DEVICE_LABEL
            else -> profile.label
        }
        val place = if (channel.isGroup) ChatConfig.GROUP_TITLE else "私聊"
        val notification = NotificationCompat.Builder(this, CHANNEL_MESSAGES)
            .setSmallIcon(R.drawable.ic_stat_chat)
            .setContentTitle(title)
            .setContentText(latest.text)
            .setStyle(NotificationCompat.BigTextStyle().bigText(latest.text))
            .setSubText(if (fresh.size > 1) "$place · ${fresh.size} 条新消息" else place)
            .setContentIntent(openAppIntent(latest.channel))
            .setCategory(NotificationCompat.CATEGORY_MESSAGE)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setAutoCancel(true)
            .setWhen(latest.timestamp)
            .setShowWhen(true)
            .build()

        NotificationManagerCompat.from(this).notify(MSG_ID, notification)
    }

    override fun onDestroy() {
        chat.removeListener(this)
        super.onDestroy()
    }

    private fun startInForeground(text: String) {
        val notification = buildServiceNotification(text)
        if (Build.VERSION.SDK_INT >= 34) {
            startForeground(FG_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_REMOTE_MESSAGING)
        } else {
            startForeground(FG_ID, notification)
        }
    }

    private fun buildServiceNotification(text: String): Notification {
        return NotificationCompat.Builder(this, CHANNEL_SERVICE)
            .setSmallIcon(R.drawable.ic_stat_chat)
            .setContentTitle("暖家")
            .setContentText(text)
            .setContentIntent(openAppIntent(requestCode = REQUEST_SERVICE))
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setShowWhen(false)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .build()
    }

    private fun openAppIntent(channelId: String = "", requestCode: Int = REQUEST_MESSAGE): PendingIntent {
        val intent = Intent(this, MainActivity::class.java).apply {
            flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
            putExtra(EXTRA_CHANNEL, channelId)
        }
        return PendingIntent.getActivity(
            this,
            requestCode,
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
    }

    private fun createChannels() {
        if (Build.VERSION.SDK_INT < 26) return

        val serviceChannel = NotificationChannel(
            CHANNEL_SERVICE,
            "家庭群聊连接",
            NotificationManager.IMPORTANCE_LOW
        ).apply {
            description = "保持家庭群聊在线"
            setShowBadge(false)
        }

        val messageChannel = NotificationChannel(
            CHANNEL_MESSAGES,
            "家庭消息",
            NotificationManager.IMPORTANCE_HIGH
        ).apply {
            description = "家人和客厅终端发来的新消息"
            enableVibration(true)
            lightColor = 0xFFE86A33.toInt()
            enableLights(true)
        }

        notificationManager.createNotificationChannels(listOf(serviceChannel, messageChannel))
    }

    private fun canNotify(): Boolean {
        if (Build.VERSION.SDK_INT < 33) return true
        return checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED
    }

    companion object {
        const val EXTRA_CHANNEL = "extra_channel"

        private const val CHANNEL_SERVICE = "family_service"
        private const val CHANNEL_MESSAGES = "family_messages"
        private const val FG_ID = 1000
        private const val MSG_ID = 2001
        private const val REQUEST_SERVICE = 1
        private const val REQUEST_MESSAGE = 0

        fun cancelMessageNotification(context: Context) {
            NotificationManagerCompat.from(context).cancel(MSG_ID)
        }
    }
}
