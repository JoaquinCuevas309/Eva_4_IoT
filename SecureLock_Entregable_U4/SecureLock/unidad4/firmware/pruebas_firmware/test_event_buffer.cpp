#include "../event_buffer.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace EventBuffer;

Item make(Kind kind, const char* user, uint32_t at) {
    Item item;
    fill(item, kind, user, at);
    return item;
}

void test_fifo_order() {
    Buffer<4> buffer;
    buffer.push(make(KIND_APP, "a", 1));
    buffer.push(make(KIND_RFID, "b", 2));
    assert(buffer.size() == 2);
    assert(buffer.front()->atMs == 1);
    buffer.pop();
    assert(buffer.front()->atMs == 2);
    buffer.pop();
    assert(buffer.size() == 0);
    assert(buffer.front() == nullptr);
}

void test_overflow_drops_oldest() {
    Buffer<3> buffer;
    assert(!buffer.push(make(KIND_APP, "a", 1)));
    assert(!buffer.push(make(KIND_APP, "b", 2)));
    assert(!buffer.push(make(KIND_APP, "c", 3)));
    assert(buffer.push(make(KIND_APP, "d", 4)));
    assert(buffer.size() == 3);
    assert(buffer.dropped() == 1);
    assert(buffer.front()->atMs == 2);
    buffer.pop();
    buffer.pop();
    assert(buffer.front()->atMs == 4);
}

void test_pop_on_empty_is_safe() {
    Buffer<2> buffer;
    buffer.pop();
    assert(buffer.size() == 0);
    buffer.push(make(KIND_CLOSED, "", 9));
    assert(buffer.front()->atMs == 9);
}

void test_front_can_be_edited_in_place() {
    Buffer<2> buffer;
    buffer.push(make(KIND_APP, "a", 1));
    buffer.front()->historyPosted = true;
    assert(buffer.front()->historyPosted);
}

void test_fill_truncates_long_user() {
    char longUser[100];
    memset(longUser, 'x', sizeof(longUser) - 1);
    longUser[sizeof(longUser) - 1] = '\0';
    Item item = make(KIND_APP, longUser, 0);
    assert(strlen(item.user) == sizeof(item.user) - 1);
    assert(!item.historyPosted);
}

void test_epoch_of_delayed_event() {
    assert(eventEpochMs(1700000100000LL, 50000, 20000) == 1700000070000LL);
}

void test_epoch_without_valid_time_is_zero() {
    assert(eventEpochMs(0, 50000, 20000) == 0);
}

void test_epoch_survives_millis_wraparound() {
    uint32_t atMs = 0xFFFFFF00u;
    uint32_t nowMs = 0x00000100u;
    assert(eventEpochMs(1700000000000LL, nowMs, atMs) == 1700000000000LL - 512);
}

int main() {
    test_fifo_order();
    test_overflow_drops_oldest();
    test_pop_on_empty_is_safe();
    test_front_can_be_edited_in_place();
    test_fill_truncates_long_user();
    test_epoch_of_delayed_event();
    test_epoch_without_valid_time_is_zero();
    test_epoch_survives_millis_wraparound();
    printf("event_buffer: 8 pruebas OK\n");
    return 0;
}
