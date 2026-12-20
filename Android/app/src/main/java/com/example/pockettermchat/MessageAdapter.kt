package com.example.pockettermchat

import android.graphics.drawable.GradientDrawable
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import androidx.recyclerview.widget.RecyclerView

sealed class ChatRow {
    data class Day(val label: String) : ChatRow()
    data class Message(val message: ChatMessage) : ChatRow()
}

class MessageAdapter : RecyclerView.Adapter<RecyclerView.ViewHolder>() {

    private var rows: List<ChatRow> = emptyList()

    fun submit(newRows: List<ChatRow>) {
        rows = newRows
        notifyDataSetChanged()
    }

    override fun getItemCount(): Int = rows.size

    override fun getItemViewType(position: Int): Int {
        return when (val row = rows[position]) {
            is ChatRow.Day -> TYPE_DAY
            is ChatRow.Message -> when {
                row.message.device -> TYPE_DEVICE
                row.message.outgoing -> TYPE_OUT
                else -> TYPE_IN
            }
        }
    }

    override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): RecyclerView.ViewHolder {
        val inflater = LayoutInflater.from(parent.context)
        return when (viewType) {
            TYPE_DAY -> DayHolder(inflater.inflate(R.layout.item_day, parent, false))
            TYPE_OUT -> OutgoingHolder(inflater.inflate(R.layout.item_message_out, parent, false))
            TYPE_DEVICE -> IncomingHolder(inflater.inflate(R.layout.item_message_device, parent, false))
            else -> IncomingHolder(inflater.inflate(R.layout.item_message_in, parent, false))
        }
    }

    override fun onBindViewHolder(holder: RecyclerView.ViewHolder, position: Int) {
        when (val row = rows[position]) {
            is ChatRow.Day -> (holder as DayHolder).bind(row.label)
            is ChatRow.Message -> when (holder) {
                is OutgoingHolder -> holder.bind(row.message)
                is IncomingHolder -> holder.bind(row.message)
            }
        }
    }

    private class DayHolder(view: View) : RecyclerView.ViewHolder(view) {
        private val label: TextView = view.findViewById(R.id.dayLabel)

        fun bind(text: String) {
            label.text = text
        }
    }

    private class IncomingHolder(view: View) : RecyclerView.ViewHolder(view) {
        private val avatar: TextView = view.findViewById(R.id.avatar)
        private val sender: TextView = view.findViewById(R.id.sender)
        private val time: TextView = view.findViewById(R.id.time)
        private val deviceTag: TextView = view.findViewById(R.id.deviceTag)
        private val bubble: TextView = view.findViewById(R.id.bubble)

        fun bind(message: ChatMessage) {
            val profile = MemberDirectory.profile(message.sender)
            avatar.text = profile.initials
            avatar.setTextColor(profile.foreground)
            avatar.background = GradientDrawable().apply {
                shape = GradientDrawable.OVAL
                setColor(profile.background)
            }
            sender.text = if (message.device) ChatConfig.DEVICE_LABEL else profile.label
            time.text = " · ${message.time}"
            deviceTag.visibility = if (message.device) View.VISIBLE else View.GONE
            bubble.text = message.text
        }
    }

    private class OutgoingHolder(view: View) : RecyclerView.ViewHolder(view) {
        private val pending: TextView = view.findViewById(R.id.pending)
        private val time: TextView = view.findViewById(R.id.time)
        private val bubble: TextView = view.findViewById(R.id.bubble)

        fun bind(message: ChatMessage) {
            pending.visibility = if (message.pending) View.VISIBLE else View.GONE
            time.text = "我 · ${message.time}"
            bubble.text = message.text
        }
    }

    private companion object {
        const val TYPE_DAY = 0
        const val TYPE_IN = 1
        const val TYPE_OUT = 2
        const val TYPE_DEVICE = 3
    }
}
