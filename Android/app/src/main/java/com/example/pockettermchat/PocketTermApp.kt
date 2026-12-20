package com.example.pockettermchat

import android.app.Application

class PocketTermApp : Application() {
    lateinit var chat: ChatEngine
        private set

    @Volatile
    var appVisible: Boolean = false

    override fun onCreate() {
        super.onCreate()
        chat = ChatEngine(this)
        chat.start()
    }
}
