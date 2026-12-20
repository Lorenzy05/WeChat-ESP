#ifndef MESSAGE_STORE_H
#define MESSAGE_STORE_H

#include <Arduino.h>

/**
 * MessageStore - persistent chat history + offline outbox on LittleFS.
 *
 * File: /chat.jsonl
 *   {"i":1,"c":0,"m":"hello","t":"18:02","o":1,"p":1}
 *   {"s":1}                       // id 1 was published successfully
 *
 * Records carry a channel id (0 = family group, 1/2 = the private chats with
 * ZhengYi / ZhengRong).  Up to MAX_PER_CHANNEL messages are kept per channel.
 * The file is compacted when it grows past 64 lines.  A queued (pending)
 * outgoing message survives a reboot and is retried on its own topic when
 * MQTT comes back.
 */
class MessageStore {
public:
    static constexpr uint8_t CHANNEL_COUNT = 3;
    static constexpr uint8_t MAX_PER_CHANNEL = 32;
    static constexpr uint8_t MAX_RECORDS = CHANNEL_COUNT * MAX_PER_CHANNEL;

    struct Record {
        uint32_t id = 0;
        uint8_t channel = 0;
        char text[192] = "";
        char time[6] = "";
        bool outgoing = false;
        bool pending = false;
    };

    bool begin();

    uint8_t count(uint8_t channel) const;
    const Record& at(uint8_t channel, uint8_t index) const;

    uint32_t append(uint8_t channel, const char* text, const char* timeLabel,
                    bool outgoing, bool pending);
    bool firstPending(Record& out) const;
    bool hasPending() const;
    bool markSent(uint32_t id);

private:
    Record _items[MAX_RECORDS];
    uint8_t _count = 0;
    uint32_t _nextId = 1;
    uint16_t _lines = 0;
    bool _ready = false;   // LittleFS mounted; false = RAM-only history

    void _load();
    void _appendLine(const char* line);
    void _compact();
    void _dropOldest(uint8_t channel);
};

#endif  // MESSAGE_STORE_H
