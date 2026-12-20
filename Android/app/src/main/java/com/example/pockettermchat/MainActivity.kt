package com.example.pockettermchat

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.inputmethod.EditorInfo
import android.widget.EditText
import android.widget.ImageButton
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.updatePadding
import androidx.core.widget.doAfterTextChanged
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

class MainActivity : AppCompatActivity(), ChatEngine.Listener {

    private lateinit var chat: ChatEngine
    private lateinit var adapter: MessageAdapter

    private lateinit var messageList: RecyclerView
    private lateinit var emptyState: TextView
    private lateinit var connectionBanner: TextView
    private lateinit var input: EditText
    private lateinit var sendButton: ImageButton
    private lateinit var deviceMeta: TextView
    private lateinit var devicePill: TextView
    private lateinit var deviceDot: View
    private lateinit var scrollRail: View
    private lateinit var scrollUpButton: TextView
    private lateinit var scrollDownButton: TextView
    private lateinit var groupTitle: TextView
    private lateinit var groupSubtitle: TextView
    private lateinit var channelBar: LinearLayout

    private val channelTabs = mutableMapOf<String, TextView>()
    private val seenIds = mutableMapOf<String, Long>()
    private var unreadReady = false

    private val notificationPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContentView(R.layout.activity_main)

        WindowCompat.getInsetsController(window, window.decorView).apply {
            isAppearanceLightStatusBars = true
            isAppearanceLightNavigationBars = true
        }

        chat = (application as PocketTermApp).chat
        bindViews()
        setupInsets()
        setupChannelBar()
        setupMessageList()
        setupInputBar()

        applyChannelHeader(chat.activeChannel)
        chat.addListener(this)
        onConnectionChanged(chat.connectionState)
        onMessagesChanged(chat.snapshot())
        handleChannelIntent(intent)

        ContextCompat.startForegroundService(this, Intent(this, ChatService::class.java))
        requestNotificationPermission()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        handleChannelIntent(intent)
    }

    private fun handleChannelIntent(intent: Intent?) {
        val id = intent?.getStringExtra(ChatService.EXTRA_CHANNEL).orEmpty()
        if (id.isEmpty()) return
        val channel = chat.channels.firstOrNull { it.id == id } ?: return
        switchChannel(channel)
    }

    private fun bindViews() {
        messageList = findViewById(R.id.messageList)
        emptyState = findViewById(R.id.emptyState)
        connectionBanner = findViewById(R.id.connectionBanner)
        input = findViewById(R.id.input)
        sendButton = findViewById(R.id.sendButton)
        deviceMeta = findViewById(R.id.deviceMeta)
        devicePill = findViewById(R.id.devicePill)
        deviceDot = findViewById(R.id.deviceDot)
        scrollRail = findViewById(R.id.scrollRail)
        scrollUpButton = findViewById(R.id.scrollUpButton)
        scrollDownButton = findViewById(R.id.scrollDownButton)
        groupTitle = findViewById(R.id.groupTitle)
        groupSubtitle = findViewById(R.id.groupSubtitle)
        channelBar = findViewById(R.id.channelBar)
    }

    private fun setupChannelBar() {
        channelBar.removeAllViews()
        channelTabs.clear()

        if (chat.channels.size <= 1) {
            channelBar.visibility = View.GONE
            return
        }

        channelBar.visibility = View.VISIBLE
        chat.channels.forEach { channel ->
            val tab = TextView(this).apply {
                text = channel.title
                textSize = 12.5f
                gravity = Gravity.CENTER
                setPadding(dp(15), dp(6), dp(15), dp(6))
                setOnClickListener { switchChannel(channel) }
            }
            val params = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                marginEnd = dp(8)
            }
            channelBar.addView(tab, params)
            channelTabs[channel.id] = tab
        }
        updateChannelTabs()
    }

    private fun switchChannel(channel: ChatChannel) {
        if (chat.activeChannel.id == channel.id) return

        chat.setActiveChannel(channel)
        applyChannelHeader(channel)
        updateChannelTabs()

        messageList.post {
            if (adapter.itemCount > 0) {
                messageList.scrollToPosition(adapter.itemCount - 1)
            }
            updateScrollButtons()
        }
    }

    private fun applyChannelHeader(channel: ChatChannel) {
        groupTitle.text = channel.title
        groupSubtitle.text = channel.subtitle
    }

    private fun updateChannelTabs() {
        chat.channels.forEach { channel ->
            val tab = channelTabs[channel.id] ?: return@forEach
            val active = channel.id == chat.activeChannel.id
            tab.setBackgroundResource(
                if (active) R.drawable.bg_channel_tab_active else R.drawable.bg_channel_tab
            )
            tab.setTextColor(
                if (active) 0xFFFFFFFF.toInt() else 0xFF7C6F63.toInt()
            )
        }
    }

    private fun updateUnreadTabs(messages: List<ChatMessage>) {
        if (chat.channels.size <= 1) return

        if (!unreadReady) {
            chat.channels.forEach { channel ->
                seenIds[channel.id] = messages
                    .filter { it.channel == channel.id }
                    .maxOfOrNull { it.id } ?: 0L
            }
            unreadReady = true
        }

        seenIds[chat.activeChannel.id] = messages
            .filter { it.channel == chat.activeChannel.id }
            .maxOfOrNull { it.id } ?: 0L

        chat.channels.forEach { channel ->
            val tab = channelTabs[channel.id] ?: return@forEach
            val unread = if (channel.id == chat.activeChannel.id) {
                0
            } else {
                val seen = seenIds[channel.id] ?: 0L
                messages.count { it.channel == channel.id && it.id > seen && !it.outgoing }
            }
            tab.text = if (unread > 0) "${channel.title} $unread" else channel.title
        }
    }

    private fun dp(value: Int): Int =
        (value * resources.displayMetrics.density).toInt()

    private fun setupInsets() {
        val root = findViewById<View>(R.id.root)
        val topBar = findViewById<View>(R.id.topBar)
        val inputBar = findViewById<View>(R.id.inputBar)
        val baseTop = topBar.paddingTop
        val baseBottom = inputBar.paddingBottom

        ViewCompat.setOnApplyWindowInsetsListener(root) { _, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
            val ime = insets.getInsets(WindowInsetsCompat.Type.ime())
            topBar.updatePadding(top = baseTop + bars.top)
            inputBar.updatePadding(bottom = baseBottom + maxOf(bars.bottom, ime.bottom))
            insets
        }
        ViewCompat.requestApplyInsets(root)
    }

    private fun setupMessageList() {
        adapter = MessageAdapter()
        messageList.layoutManager = LinearLayoutManager(this)
        messageList.itemAnimator = null
        messageList.adapter = adapter
        messageList.addOnScrollListener(object : RecyclerView.OnScrollListener() {
            override fun onScrolled(recyclerView: RecyclerView, dx: Int, dy: Int) {
                updateScrollButtons()
            }
        })

        scrollUpButton.setOnClickListener { scrollChat(direction = -1) }
        scrollDownButton.setOnClickListener { scrollChat(direction = 1) }
        scrollUpButton.setOnLongClickListener {
            messageList.smoothScrollToPosition(0)
            true
        }
        scrollDownButton.setOnLongClickListener {
            if (adapter.itemCount > 0) {
                messageList.smoothScrollToPosition(adapter.itemCount - 1)
            }
            true
        }
    }

    private fun scrollChat(direction: Int) {
        if (adapter.itemCount == 0) return
        val step = (messageList.height * 0.72f).toInt().coerceIn(300, 1400)
        messageList.smoothScrollBy(0, direction * step)
    }

    private fun updateScrollButtons() {
        val canUp = messageList.canScrollVertically(-1)
        val canDown = messageList.canScrollVertically(1)
        scrollUpButton.alpha = if (canUp) 1f else 0.4f
        scrollDownButton.alpha = if (canDown) 1f else 0.4f
    }

    private fun setupInputBar() {
        sendButton.isEnabled = false
        sendButton.alpha = 0.55f

        input.doAfterTextChanged { text ->
            val enabled = !text.isNullOrBlank()
            sendButton.isEnabled = enabled
            sendButton.alpha = if (enabled) 1f else 0.55f
        }

        sendButton.setOnClickListener { submitMessage() }
        input.setOnEditorActionListener { _, actionId, _ ->
            if (actionId == EditorInfo.IME_ACTION_SEND) {
                submitMessage()
                true
            } else {
                false
            }
        }

        findViewById<View>(R.id.addButton).setOnClickListener {
            Toast.makeText(this, "图片和表情以后再加", Toast.LENGTH_SHORT).show()
        }
        findViewById<View>(R.id.moreButton).setOnClickListener {
            Toast.makeText(this, "当前账号：${chat.memberName}", Toast.LENGTH_SHORT).show()
        }
    }

    private fun submitMessage() {
        val text = input.text?.toString().orEmpty()
        if (chat.send(text)) {
            input.setText("")
            messageList.post {
                if (adapter.itemCount > 0) {
                    messageList.scrollToPosition(adapter.itemCount - 1)
                }
            }
        }
    }

    override fun onMessagesChanged(messages: List<ChatMessage>) {
        val visible = messages.filter { it.channel == chat.activeChannel.id }
        val stickToBottom = isNearBottom() || visible.lastOrNull()?.outgoing == true
        val rows = buildRows(visible)

        adapter.submit(rows)
        val hasMessages = visible.isNotEmpty()
        emptyState.visibility = if (hasMessages) View.GONE else View.VISIBLE
        scrollRail.visibility = if (hasMessages) View.VISIBLE else View.GONE
        updateDeviceCard(messages)
        updateUnreadTabs(messages)

        if (stickToBottom && rows.isNotEmpty()) {
            messageList.post { messageList.scrollToPosition(rows.size - 1) }
        }
        messageList.post { updateScrollButtons() }
    }

    override fun onConnectionChanged(state: ChatEngine.ConnectionState) {
        when (state) {
            ChatEngine.ConnectionState.CONNECTED -> {
                connectionBanner.visibility = View.GONE
            }

            ChatEngine.ConnectionState.CONNECTING -> {
                connectionBanner.visibility = View.VISIBLE
                connectionBanner.text = "正在连接家庭群组…"
            }

            ChatEngine.ConnectionState.DISCONNECTED -> {
                connectionBanner.visibility = View.VISIBLE
                connectionBanner.text = "连接已断开，正在重试…"
            }
        }
    }

    private fun updateDeviceCard(messages: List<ChatMessage>) {
        val lastDevice = messages.lastOrNull { it.device }
        val active = lastDevice != null &&
            System.currentTimeMillis() - lastDevice.timestamp < DEVICE_ACTIVE_WINDOW_MS

        deviceMeta.text = if (lastDevice != null) {
            "ESP32-S3 · 最近 ${lastDevice.time}"
        } else {
            "ESP32-S3 · 等待消息"
        }
        devicePill.text = if (active) "活跃" else "待机"
        devicePill.setBackgroundResource(
            if (active) R.drawable.bg_pill_active else R.drawable.bg_pill_idle
        )
        devicePill.setTextColor(
            if (active) 0xFF2E7D4F.toInt() else 0xFF8E8174.toInt()
        )
        deviceDot.setBackgroundResource(
            if (active) R.drawable.bg_dot_green else R.drawable.bg_dot_gray
        )
    }

    private fun buildRows(messages: List<ChatMessage>): List<ChatRow> {
        val rows = ArrayList<ChatRow>(messages.size + 4)
        var currentDay: String? = null
        messages.forEach { message ->
            if (message.day != currentDay) {
                rows.add(ChatRow.Day(dayLabel(message.day)))
                currentDay = message.day
            }
            rows.add(ChatRow.Message(message))
        }
        return rows
    }

    private fun dayLabel(day: String): String {
        if (day == Clock.day(System.currentTimeMillis())) return "今天"
        if (day == Clock.day(System.currentTimeMillis() - DAY_MS)) return "昨天"

        return try {
            val date = SimpleDateFormat("yyyy-MM-dd", Locale.US).parse(day)
            if (date != null) {
                SimpleDateFormat("M月d日", Locale.CHINA).format(date)
            } else {
                day
            }
        } catch (t: Throwable) {
            day
        }
    }

    private fun isNearBottom(): Boolean {
        if (adapter.itemCount == 0) return true
        val manager = messageList.layoutManager as? LinearLayoutManager ?: return true
        val lastVisible = manager.findLastVisibleItemPosition()
        return lastVisible >= adapter.itemCount - 3
    }

    private fun requestNotificationPermission() {
        if (Build.VERSION.SDK_INT < 33) return
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
            != PackageManager.PERMISSION_GRANTED
        ) {
            notificationPermissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }

    override fun onStart() {
        super.onStart()
        (application as PocketTermApp).appVisible = true
        ChatService.cancelMessageNotification(this)
    }

    override fun onStop() {
        (application as PocketTermApp).appVisible = false
        super.onStop()
    }

    override fun onDestroy() {
        chat.removeListener(this)
        super.onDestroy()
    }

    private companion object {
        const val DAY_MS = 24L * 60L * 60L * 1000L
        const val DEVICE_ACTIVE_WINDOW_MS = 15L * 60L * 1000L
    }
}
