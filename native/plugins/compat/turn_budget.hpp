// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp::compat {
// The normal dispatch deadline stays fixed. At a QuickJS interrupt only,
// distinguish an expensive callback from a worker descheduled by Windows.
class TurnBudget {
    static constexpr ULONGLONG unavailable=~ULONGLONG{0};
    ULONGLONG start_=unavailable;

    static ULONGLONG threadTime() {
        FILETIME created{},exited{},kernel{},user{};
        if (!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)) return unavailable;
        const auto ticks=[](FILETIME t) {
            return (ULONGLONG(t.dwHighDateTime)<<32)|t.dwLowDateTime;
        };
        return ticks(kernel)+ticks(user);
    }
public:
    void begin(DWORD limit) { start_=limit==50 ? threadTime() : unavailable; }
    static constexpr bool exhausted(ULONGLONG late,ULONGLONG start,ULONGLONG current) {
        // FILETIME is in 100 ns units. Even a completely stalled worker
        // receives at most 100 ms grace. Missing or invalid accounting
        // keeps the original wall-clock timeout.
        return late>=100 || start==unavailable || current==unavailable ||
            current<start || current-start>=50*10000;
    }
    bool expired(ULONGLONG now,ULONGLONG deadline) const {
        if (now<deadline) return false;
        return start_==unavailable || exhausted(now-deadline,start_,threadTime());
    }
};
} // namespace bp::compat
