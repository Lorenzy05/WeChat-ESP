package com.example.pockettermchat

data class MemberProfile(
    val id: String,
    val label: String,
    val initials: String,
    val background: Int,
    val foreground: Int
)

object MemberDirectory {
    private val profiles = listOf(
        MemberProfile("ZhengYi", "ZhengYi", "ZY", 0xFFF5C7A8.toInt(), 0xFF8A3A13.toInt()),
        MemberProfile("ZhengRong", "ZhengRong", "ZR", 0xFFF3D9A4.toInt(), 0xFF7A5212.toInt()),
        MemberProfile("XiangChen", "XiangChen", "XC", 0xFFD9C8F5.toInt(), 0xFF4E3A85.toInt()),
        MemberProfile("WeiChen", "WeiChen", "WC", 0xFFC6DCF2.toInt(), 0xFF2F5275.toInt()),
        MemberProfile(ChatConfig.DEVICE_ID, ChatConfig.DEVICE_LABEL, "HB", 0xFF2E2924.toInt(), 0xFFF2C879.toInt())
    )

    private val fallbackBackgrounds = intArrayOf(
        0xFFF5C7A8.toInt(),
        0xFFF3D9A4.toInt(),
        0xFFD9C8F5.toInt(),
        0xFFC6DCF2.toInt(),
        0xFFCDE8D8.toInt()
    )

    fun profile(sender: String): MemberProfile {
        profiles.firstOrNull { it.id.equals(sender, ignoreCase = true) }?.let { return it }
        val clean = sender.trim().ifEmpty { "家庭群组" }
        val index = (clean.hashCode() and Int.MAX_VALUE) % fallbackBackgrounds.size
        return MemberProfile(clean, clean, initials(clean), fallbackBackgrounds[index], 0xFF4A3F35.toInt())
    }

    fun isDevice(sender: String): Boolean =
        sender.equals(ChatConfig.DEVICE_ID, ignoreCase = true) ||
            sender == ChatConfig.DEVICE_LABEL

    fun initials(name: String): String {
        val upper = name.filter { it.isUpperCase() }
        if (upper.length >= 2) return upper.take(2)
        val compact = name.filterNot { it.isWhitespace() }
        return compact.take(2).ifEmpty { "家" }
    }
}
