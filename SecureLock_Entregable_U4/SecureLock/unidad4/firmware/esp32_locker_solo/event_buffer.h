#pragma once
#include <stdint.h>
#include <string.h>

namespace EventBuffer {

enum Kind : uint8_t { KIND_APP, KIND_RFID, KIND_ALARM, KIND_CLOSED };

struct Item {
    Kind kind;
    char user[48];
    uint32_t atMs;
    bool historyPosted;
};

inline void fill(Item& item, Kind kind, const char* user, uint32_t atMs) {
    item.kind = kind;
    strncpy(item.user, user, sizeof(item.user) - 1);
    item.user[sizeof(item.user) - 1] = '\0';
    item.atMs = atMs;
    item.historyPosted = false;
}

inline long long eventEpochMs(long long nowEpochMs, uint32_t nowMs, uint32_t atMs) {
    if (nowEpochMs <= 0) return 0;
    uint32_t age = nowMs - atMs;
    return nowEpochMs - (long long)age;
}

// ISO/IEC 27001:2022 A.8.15 Registro de eventos: buffer circular que guarda los eventos mientras no hay conexion.
template <int CAPACITY>
class Buffer {
public:
    bool push(const Item& item) {
        bool droppedOldest = false;
        if (count_ == CAPACITY) {
            head_ = (head_ + 1) % CAPACITY;
            count_--;
            dropped_++;
            droppedOldest = true;
        }
        items_[(head_ + count_) % CAPACITY] = item;
        count_++;
        return droppedOldest;
    }

    Item* front() { return count_ > 0 ? &items_[head_] : nullptr; }

    void pop() {
        if (count_ == 0) return;
        head_ = (head_ + 1) % CAPACITY;
        count_--;
    }

    int size() const { return count_; }
    uint32_t dropped() const { return dropped_; }

private:
    Item items_[CAPACITY];
    int head_ = 0;
    int count_ = 0;
    uint32_t dropped_ = 0;
};

}
