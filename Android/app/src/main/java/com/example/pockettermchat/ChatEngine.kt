package com.example.pockettermchat

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.eclipse.paho.client.mqttv3.IMqttDeliveryToken
import org.eclipse.paho.client.mqttv3.MqttCallback
import org.eclipse.paho.client.mqttv3.MqttClient
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import org.json.JSONObject
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicLong

class ChatEngine(context: Context) {

    enum class ConnectionState {
        CONNECTING,
        CONNECTED,
        DISCONNECTED
    }

    interface Listener {
        fun onMessagesChanged(messages: List<ChatMessage>)
        fun onConnectionChanged(state: ConnectionState)
    }

    private val store = MessageStore(context.applicationContext)
    private val messageList: MutableList<ChatMessage> = store.load()
    private val idSequence = AtomicLong((messageList.maxOfOrNull { it.id } ?: 0L) + 1)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val listeners = CopyOnWriteArrayList<Listener>()
    private val publishExecutor = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "chat-publish").apply { isDaemon = true }
    }

    @Volatile
    private var running = false

    @Volatile
    private var worker: Thread? = null

    @Volatile
    private var client: MqttClient? = null

    @Volatile
    private var lastRetryAt = 0L

    @Volatile
    var connectionState: ConnectionState = ConnectionState.DISCONNECTED
        private set

    val memberName: String = BuildConfig.MEMBER_NAME
    val channels: List<ChatChannel> = ChannelDirectory.forMember(memberName)

    // A fixed client id makes two devices signed in as the same member kick
    // each other off the broker, so keep one random suffix per app process.
    private val clientId: String =
        "pocketterm-$memberName-${java.util.UUID.randomUUID().toString().take(8)}"

    @Volatile
    var activeChannel: ChatChannel = channels.first()
        private set

    fun channelById(id: String): ChatChannel =
        channels.firstOrNull { it.id == id } ?: channels.first()

    fun setActiveChannel(channel: ChatChannel) {
        val target = channels.firstOrNull { it.id == channel.id } ?: return
        if (target.id == activeChannel.id) return
        activeChannel = target
        val copy = snapshot()
        mainHandler.post {
            listeners.forEach { it.onMessagesChanged(copy) }
        }
    }

    @Synchronized
    fun start() {
        if (running) return
        running = true
        worker = Thread(::mqttLoop, "chat-mqtt").apply {
            isDaemon = true
            start()
        }
    }

    fun addListener(listener: Listener) {
        if (listeners.addIfAbsent(listener)) {
            mainHandler.post {
                listener.onConnectionChanged(connectionState)
                listener.onMessagesChanged(snapshot())
            }
        }
    }

    fun removeListener(listener: Listener) {
        listeners.remove(listener)
    }

    fun snapshot(): List<ChatMessage> = synchronized(messageList) { messageList.toList() }

    fun send(input: String): Boolean {
        val body = input.replace('\n', ' ').trim().take(ChatConfig.MAX_INPUT)
        if (body.isEmpty()) return false

        val now = System.currentTimeMillis()
        val message = ChatMessage(
            id = idSequence.getAndIncrement(),
            sender = memberName,
            text = body,
            timestamp = now,
            time = Clock.time(now),
            day = Clock.day(now),
            outgoing = true,
            device = false,
            pending = true,
            channel = activeChannel.id
        )

        synchronized(messageList) {
            messageList.add(message)
            trimLocked()
        }
        persistAndNotify()

        publishExecutor.execute { publish(message) }
        return true
    }

    private fun mqttLoop() {
        while (running) {
            try {
                val mqtt = ensureClient()
                if (!mqtt.isConnected) {
                    setState(ConnectionState.CONNECTING)
                    val options = MqttConnectOptions().apply {
                        isCleanSession = true
                        isAutomaticReconnect = false
                        connectionTimeout = 10
                        keepAliveInterval = 30
                        userName = memberName
                    }
                    mqtt.connect(options)
                    channels.forEach { channel ->
                        mqtt.subscribe(channel.topic, 1)
                    }
                    Log.i(TAG, "connected as $memberName (${channels.size} channel(s))")
                    setState(ConnectionState.CONNECTED)
                    resendPending(force = true)
                } else {
                    resendPending(force = false)
                }
                Thread.sleep(3000)
            } catch (t: Throwable) {
                Log.w(TAG, "mqtt loop: ${t.message}")
                setState(ConnectionState.DISCONNECTED)
                try {
                    client?.disconnectForcibly(1000, 2000)
                } catch (_: Throwable) {
                }
                client = null
                sleepQuietly(5000)
            }
        }
    }

    @Synchronized
    private fun ensureClient(): MqttClient {
        client?.let { return it }

        val created = MqttClient(
            "tcp://${ChatConfig.HOST}:${ChatConfig.PORT}",
            clientId,
            MemoryPersistence()
        )
        created.setCallback(object : MqttCallback {
            override fun connectionLost(cause: Throwable?) {
                Log.w(TAG, "connection lost: ${cause?.message}")
                setState(ConnectionState.DISCONNECTED)
            }

            override fun messageArrived(topic: String?, message: MqttMessage?) {
                val payload = message?.payload?.toString(Charsets.UTF_8) ?: return
                val channel = channels.firstOrNull { it.topic == topic } ?: return
                handleIncoming(payload, channel.id)
            }

            override fun deliveryComplete(token: IMqttDeliveryToken?) = Unit
        })
        client = created
        return created
    }

    private fun handleIncoming(raw: String, channelId: String) {
        val full = extractMessage(raw)
        if (full.isEmpty()) return

        val (rawSender, body) = splitSender(full)
        if (body.isEmpty()) return

        val sender = rawSender.ifEmpty { "家庭群组" }
        if (sender.equals(memberName, ignoreCase = true)) {
            // 公共 broker 会把自己发的消息回显回来。
            return
        }

        val now = System.currentTimeMillis()
        val message = ChatMessage(
            id = idSequence.getAndIncrement(),
            sender = sender,
            text = body,
            timestamp = now,
            time = Clock.time(now),
            day = Clock.day(now),
            outgoing = false,
            device = MemberDirectory.isDevice(sender),
            pending = false,
            channel = channelId
        )

        synchronized(messageList) {
            messageList.add(message)
            trimLocked()
        }
        persistAndNotify()
    }

    private fun publish(message: ChatMessage) {
        val mqtt = client ?: return
        if (!mqtt.isConnected) return

        try {
            val line = "${message.sender}: ${message.text}"
            val payload = JSONObject().put("msg", line).toString().toByteArray(Charsets.UTF_8)
            val mqttMessage = MqttMessage(payload).apply {
                qos = 1
                isRetained = false
            }
            mqtt.publish(channelById(message.channel).topic, mqttMessage)
            markSent(message.id)
        } catch (t: Throwable) {
            Log.w(TAG, "publish error: ${t.message}")
        }
    }

    private fun resendPending(force: Boolean) {
        val now = System.currentTimeMillis()
        if (!force && now - lastRetryAt < RETRY_INTERVAL_MS) return
        lastRetryAt = now

        val pending = synchronized(messageList) {
            messageList.filter { it.outgoing && it.pending }
        }
        pending.forEach { message ->
            publishExecutor.execute { publish(message) }
        }
    }

    private fun markSent(id: Long) {
        var changed = false
        synchronized(messageList) {
            val index = messageList.indexOfFirst { it.id == id && it.pending }
            if (index >= 0) {
                messageList[index] = messageList[index].copy(pending = false)
                changed = true
            }
        }
        if (changed) persistAndNotify()
    }

    private fun trimLocked() {
        while (messageList.size > ChatConfig.MAX_STORED) {
            val removable = messageList.indexOfFirst { !(it.outgoing && it.pending) }
            if (removable >= 0) {
                messageList.removeAt(removable)
            } else {
                messageList.removeAt(0)
            }
        }
    }

    private fun persistAndNotify() {
        val copy = synchronized(messageList) { messageList.toList() }
        store.save(copy)
        mainHandler.post {
            listeners.forEach { it.onMessagesChanged(copy) }
        }
    }

    private fun setState(state: ConnectionState) {
        if (connectionState == state) return
        connectionState = state
        mainHandler.post {
            listeners.forEach { it.onConnectionChanged(state) }
        }
    }

    private fun extractMessage(raw: String): String {
        val trimmed = raw.trim()
        if (!trimmed.startsWith("{")) return trimmed
        return try {
            JSONObject(trimmed).optString("msg", trimmed).trim()
        } catch (t: Throwable) {
            trimmed
        }
    }

    private fun splitSender(full: String): Pair<String, String> {
        val ascii = full.indexOf(": ")
        if (ascii in 1..24) {
            return full.substring(0, ascii).trim() to full.substring(ascii + 2).trim()
        }
        val chinese = full.indexOf('：')
        if (chinese in 1..24) {
            return full.substring(0, chinese).trim() to full.substring(chinese + 1).trim()
        }
        return "" to full
    }

    private fun sleepQuietly(millis: Long) {
        try {
            Thread.sleep(millis)
        } catch (_: InterruptedException) {
            Thread.currentThread().interrupt()
        }
    }

    private companion object {
        const val TAG = "ChatEngine"
        const val RETRY_INTERVAL_MS = 15_000L
    }
}
