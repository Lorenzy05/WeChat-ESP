#include "message_store.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

namespace {

constexpr char PATH[]     = "/chat.jsonl";
constexpr char TMP_PATH[] = "/chat.tmp";
constexpr char BAK_PATH[] = "/chat.bak";
constexpr uint16_t MAX_LINES = 64;

void copyText(char* dst, size_t n, const char* src) {
    snprintf(dst, n, "%s", src ? src : "");
}

}  // namespace

bool MessageStore::begin() {
    _count = 0;
    _nextId = 1;
    _lines = 0;
    _ready = false;

    // Never auto-format here. Formatting is a long, current-hungry flash
    // erase; on a marginal 5 V rail it browns out and reboots in a loop at
    // the "15 % -> 18 %" boot step. A missing filesystem just means RAM-only
    // history until it is repaired from USB (pio run -t uploadfs).
    if (!LittleFS.begin(false)) {
        Serial.println("[store] LittleFS mount failed - RAM-only history");
        Serial.println("[store] repair from USB with: pio run -t uploadfs");
        return false;
    }
    _ready = true;

    // Recover after a power loss during compaction.
    if (!LittleFS.exists(PATH)) {
        if (LittleFS.exists(BAK_PATH)) {
            LittleFS.rename(BAK_PATH, PATH);
        } else if (LittleFS.exists(TMP_PATH)) {
            LittleFS.rename(TMP_PATH, PATH);
        }
    }

    _load();

    uint8_t pending = 0;
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].pending) ++pending;
    }
    Serial.printf("[store] ready: %u records, %u pending, next id %lu\n",
                  _count, pending, static_cast<unsigned long>(_nextId));
    return true;
}

uint32_t MessageStore::append(uint8_t channel, const char* text,
                              const char* timeLabel, bool outgoing,
                              bool pending) {
    if (channel >= CHANNEL_COUNT) channel = 0;
    if (count(channel) >= MAX_PER_CHANNEL) _dropOldest(channel);

    Record& r = _items[_count++];
    r.id = _nextId++;
    r.channel = channel;
    copyText(r.text, sizeof(r.text), text);
    copyText(r.time, sizeof(r.time), timeLabel);
    r.outgoing = outgoing;
    r.pending = pending;

    JsonDocument doc;
    doc["i"] = r.id;
    doc["c"] = r.channel;
    doc["m"] = r.text;
    if (r.time[0]) doc["t"] = r.time;
    doc["o"] = outgoing ? 1 : 0;
    doc["p"] = pending ? 1 : 0;

    char line[512];
    size_t n = serializeJson(doc, line, sizeof(line));
    if (n > 0 && n < sizeof(line)) {
        _appendLine(line);
    } else {
        Serial.println("[store] serialize failed");
    }

    Serial.printf("[store] +id=%lu ch=%u %s%s\n",
                  static_cast<unsigned long>(r.id),
                  static_cast<unsigned>(r.channel),
                  outgoing ? "out" : "in",
                  pending ? " queued" : "");
    return r.id;
}

uint8_t MessageStore::count(uint8_t channel) const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].channel == channel) ++n;
    }
    return n;
}

const MessageStore::Record& MessageStore::at(uint8_t channel,
                                             uint8_t index) const {
    uint8_t seen = 0;
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].channel != channel) continue;
        if (seen == index) return _items[i];
        ++seen;
    }
    return _items[0];   // callers only ask for index < count(channel)
}

bool MessageStore::firstPending(Record& out) const {
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].outgoing && _items[i].pending) {
            out = _items[i];
            return true;
        }
    }
    return false;
}

bool MessageStore::hasPending() const {
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].outgoing && _items[i].pending) return true;
    }
    return false;
}

bool MessageStore::markSent(uint32_t id) {
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].id != id) continue;

        if (!_items[i].pending) return true;
        _items[i].pending = false;

        JsonDocument doc;
        doc["s"] = id;
        char line[32];
        size_t n = serializeJson(doc, line, sizeof(line));
        if (n > 0 && n < sizeof(line)) {
            _appendLine(line);
        }

        Serial.printf("[store] sent id=%lu\n", static_cast<unsigned long>(id));
        return true;
    }
    return false;
}

void MessageStore::_load() {
    if (!_ready) return;

    File f = LittleFS.open(PATH, FILE_READ);
    if (!f) return;

    JsonDocument doc;
    while (f.available()) {
        char line[512];
        size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
        line[n] = '\0';
        ++_lines;

        while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == ' ')) {
            line[--n] = '\0';
        }
        if (n == 0) continue;

        doc.clear();
        if (deserializeJson(doc, line)) {
            Serial.printf("[store] skipping bad line\n");
            continue;
        }

        uint32_t sentId = doc["s"] | 0;
        if (sentId) {
            for (uint8_t i = 0; i < _count; ++i) {
                if (_items[i].id == sentId) {
                    _items[i].pending = false;
                    break;
                }
            }
            continue;
        }

        uint32_t id = doc["i"] | 0;
        if (id == 0) id = _nextId;
        if (id >= _nextId) _nextId = id + 1;

        uint8_t channel = doc["c"] | 0;
        if (channel >= CHANNEL_COUNT) channel = 0;

        const char* text = doc["m"] | "";
        if (!text[0]) continue;

        if (count(channel) >= MAX_PER_CHANNEL) _dropOldest(channel);

        Record& r = _items[_count++];
        r.id = id;
        r.channel = channel;
        copyText(r.text, sizeof(r.text), text);
        copyText(r.time, sizeof(r.time), doc["t"] | "");
        r.outgoing = (doc["o"] | 0) != 0;
        r.pending = (doc["p"] | 0) != 0;
    }
    f.close();

    if (_lines > MAX_LINES) _compact();
}

void MessageStore::_appendLine(const char* line) {
    if (!_ready) return;

    File f = LittleFS.open(PATH, FILE_APPEND);
    if (!f) {
        Serial.println("[store] append open failed");
        return;
    }

    // Prefix a newline so a partial last line from a power loss is terminated
    // instead of swallowing the next record.
    f.write('\n');
    f.print(line);
    f.close();

    ++_lines;
    if (_lines > MAX_LINES) _compact();
}

void MessageStore::_compact() {
    if (!_ready) return;

    File out = LittleFS.open(TMP_PATH, FILE_WRITE);
    if (!out) {
        Serial.println("[store] compact open failed");
        return;
    }

    for (uint8_t i = 0; i < _count; ++i) {
        const Record& r = _items[i];

        JsonDocument doc;
        doc["i"] = r.id;
        doc["c"] = r.channel;
        doc["m"] = r.text;
        if (r.time[0]) doc["t"] = r.time;
        doc["o"] = r.outgoing ? 1 : 0;
        doc["p"] = r.pending ? 1 : 0;

        serializeJson(doc, out);
        out.print('\n');
    }
    out.close();

    LittleFS.remove(BAK_PATH);
    if (LittleFS.exists(PATH) && !LittleFS.rename(PATH, BAK_PATH)) {
        Serial.println("[store] compact backup failed");
        LittleFS.remove(TMP_PATH);
        return;
    }

    if (!LittleFS.rename(TMP_PATH, PATH)) {
        Serial.println("[store] compact rename failed");
        if (LittleFS.exists(BAK_PATH)) LittleFS.rename(BAK_PATH, PATH);
        return;
    }

    LittleFS.remove(BAK_PATH);
    _lines = _count;
    Serial.printf("[store] compacted to %u records\n", _count);
}

void MessageStore::_dropOldest(uint8_t channel) {
    int8_t drop = -1;
    for (uint8_t i = 0; i < _count; ++i) {
        if (_items[i].channel == channel && !_items[i].pending) {
            drop = static_cast<int8_t>(i);
            break;
        }
    }
    if (drop < 0) {
        for (uint8_t i = 0; i < _count; ++i) {
            if (_items[i].channel == channel) {
                drop = static_cast<int8_t>(i);
                break;
            }
        }
    }
    if (drop < 0) return;   // nothing from this channel

    for (uint8_t i = static_cast<uint8_t>(drop) + 1; i < _count; ++i) {
        _items[i - 1] = _items[i];
    }
    --_count;
}
