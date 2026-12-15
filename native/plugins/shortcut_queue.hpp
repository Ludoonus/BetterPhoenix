// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp::addon {
// The manager is the sole producer. Each plugin's
// worker is the sole consumer. Keep the front item pending until its JS
// callback has delivered its effects. The indices are shared across the
// two processes and can never be used as unchecked array offsets.
struct ShortcutQueue {
    static constexpr LONG capacity = 8;
    static constexpr LONG slots = capacity + 1;
    volatile LONG head, tail;
    WORD keys[slots];
    LONG tickets[slots]; // Zero for local keys. Only an approved foreground chord gets a ticket.

    static LONG load(volatile LONG& value) { return InterlockedCompareExchange(&value, 0, 0); }
    static bool valid(LONG index) { return index >= 0 && index < slots; }
    bool pending() { return load(head) != load(tail); }
    bool enqueue(WORD key,LONG ticket=0) {
        const LONG write = load(tail), read = load(head);
        if (!key || !valid(write) || !valid(read)) return false;
        const LONG next = (write + 1) % slots;
        if (next == read) return false;
        keys[write] = key;
        tickets[write] = ticket;
        InterlockedExchange(&tail, next);
        return true;
    }
    WORD front() {
        const LONG read = load(head), write = load(tail);
        return valid(read) && valid(write) && read != write ? keys[read] : 0;
    }
    LONG frontTicket() {
        const LONG read = load(head), write = load(tail);
        return valid(read) && valid(write) && read != write ? tickets[read] : 0;
    }
    void complete() {
        const LONG read = load(head);
        if (valid(read) && read != load(tail)) {
            keys[read] = 0;
            tickets[read] = 0;
            InterlockedExchange(&head, (read + 1) % slots);
        }
    }
};
} // namespace bp::addon
