// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <chrono>

namespace bp::compat {
// A frame can measure dozens of short strings. Round once across all
// trusted native measurements, never once per label. This allowance
// cannot be increased by script callbacks or by starting a new font.
class TextTime {
    using Duration=std::chrono::nanoseconds;
    Duration measured_{};
public:
    constexpr ULONGLONG add(Duration elapsed) noexcept {
        using namespace std::chrono;
        constexpr auto cap=duration_cast<Duration>(milliseconds(300));
        if (elapsed<=Duration::zero() || measured_>=cap) return 0;
        const auto prior=duration_cast<milliseconds>(measured_);
        measured_+=elapsed<cap-measured_ ? elapsed : cap-measured_;
        return static_cast<ULONGLONG>((duration_cast<milliseconds>(measured_)-prior).count());
    }
};

// The normal dispatch deadline stays fixed. At a QuickJS interrupt only,
// distinguish an expensive callback from a worker descheduled by Windows.
class TurnBudget {
    static constexpr ULONGLONG unavailable=~ULONGLONG{0};
    ULONGLONG start_=unavailable;
    unsigned polls_{};
    bool dialogLayout_{};

    static ULONGLONG threadTime() {
        FILETIME created{},exited{},kernel{},user{};
        if (!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)) return unavailable;
        const auto ticks=[](FILETIME t) {
            return (ULONGLONG(t.dwHighDateTime)<<32)|t.dwLowDateTime;
        };
        return ticks(kernel)+ticks(user);
    }
public:
    struct Expiration {
        ULONGLONG late{},cpuMs=unavailable;
        unsigned polls{};
        bool dialogLayout{};
        bool measured() const { return cpuMs!=unavailable; }
    };
    void begin(DWORD limit,bool dialogLayout=false) {
        start_=limit==50 ? threadTime() : unavailable;
        polls_=0;
        dialogLayout_=limit==50 && dialogLayout;
    }
    static constexpr bool exhausted(ULONGLONG late,ULONGLONG start,ULONGLONG current,
                                    bool dialogLayout=false,unsigned polls=0) {
        // FILETIME is in 100 ns units. Even a completely stalled worker
        // receives at most 100 ms grace. Missing or invalid accounting
        // keeps the original wall-clock timeout.
        if (late>=100 || start==unavailable || current==unavailable || current<start) return true;
        // A small settings layout can cross a scheduler or collector pause
        // before much of its JS has run. Let it use the existing 100 ms
        // grace for at most 16 engine polls, including polls before the
        // deadline. Never extend event handlers, timers or animations.
        if (dialogLayout && polls<=16) return false;
        return current-start>=50*10000;
    }
    bool expired(ULONGLONG now,ULONGLONG deadline,Expiration& first) {
        ++polls_;
        if (now<deadline) return false;
        const auto current=start_==unavailable ? unavailable : threadTime();
        if (!exhausted(now-deadline,start_,current,dialogLayout_,polls_)) return false;
        first={now-deadline,current!=unavailable && current>=start_ ? (current-start_)/10000 : unavailable,
               polls_,dialogLayout_};
        return true;
    }
};
} // namespace bp::compat
