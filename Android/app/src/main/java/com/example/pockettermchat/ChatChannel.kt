package com.example.pockettermchat

data class ChatChannel(
    val id: String,
    val title: String,
    val subtitle: String,
    val topic: String
) {
    val isGroup: Boolean
        get() = id == ChannelDirectory.ID_GROUP
}

object ChannelDirectory {
    const val ID_GROUP = "group"
    const val ID_PRIVATE = "private"

    /**
     * Everyone shares the family group.  Only ZhengYi and ZhengRong have a
     * second, private channel with the living-room terminal (HomeBuddy).
     */
    fun forMember(member: String): List<ChatChannel> {
        val channels = mutableListOf(
            ChatChannel(
                ID_GROUP,
                ChatConfig.GROUP_TITLE,
                ChatConfig.GROUP_SUBTITLE,
                ChatConfig.TOPIC_GROUP
            )
        )

        val privateTopic = when (member.lowercase()) {
            "zhengyi" -> ChatConfig.TOPIC_PRIVATE_YI
            "zhengrong" -> ChatConfig.TOPIC_PRIVATE_RONG
            else -> null
        }

        if (privateTopic != null) {
            channels.add(
                ChatChannel(
                    ID_PRIVATE,
                    ChatConfig.DEVICE_ID,
                    "客厅终端 · 私聊",
                    privateTopic
                )
            )
        }
        return channels
    }
}
