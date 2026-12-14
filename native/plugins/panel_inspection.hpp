// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_limits.hpp"
#include <windows.h>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bp::panel_inspection {
// Only the manager knows the source files and lines. The worker returns
// one bounded count per compiled selector. No DOM contents leave the worker.
inline uint64_t revision(std::string_view sheet) {
    uint64_t value=14695981039346656037ull;
    for (const auto byte:sheet) value=(value^static_cast<unsigned char>(byte))*1099511628211ull;
    return value;
}
struct Snapshot {
    enum State : unsigned { closed, pending, ready };
    unsigned state, size;
    uint64_t sheet;
    std::array<uint16_t,maxPanelSelectors> matches;
};

// A one-shot request has its own slot. It never consumes a settings, log
// or command reply. A new report may replace an abandoned completed reply.
struct Mailbox {
    enum : LONG { idle, requesting, requested, writing, replied };
    volatile LONG state;
    uint64_t ticket;
    Snapshot snapshot;
    bool request(uint64_t number) {
        if (!number) return false;
        if (InterlockedCompareExchange(&state,requesting,idle)!=idle &&
            InterlockedCompareExchange(&state,requesting,replied)!=replied) return false;
        ticket=number;
        InterlockedExchange(&state,requested);
        return true;
    }
    template<class Read> void respond(Read&& read) {
        if (state!=requested || InterlockedCompareExchange(&state,writing,requested)!=requested) return;
        snapshot=read();
        InterlockedExchange(&state,replied);
    }
    bool take(uint64_t number,Snapshot& out) {
        if (InterlockedCompareExchange(&state,requesting,replied)!=replied) return false;
        if (ticket!=number) {
            InterlockedExchange(&state,replied);
            return false;
        }
        out=snapshot;
        InterlockedExchange(&state,idle);
        return true;
    }
};

struct Query {
    uint64_t ticket{},sheet{},expires{};
    unsigned size{},panels{},unavailable{};
    std::vector<std::wstring> waiting;
    std::vector<unsigned> matches;

    bool include(const Snapshot& result) {
        if (result.state==Snapshot::closed) return true;
        if (result.state!=Snapshot::ready || result.sheet!=sheet || !size ||
            size>maxPanelSelectors || result.size!=size || matches.size()!=size) return false;
        for (unsigned n=0;n<size;++n) if (result.matches[n]>2048) return false;
        for (unsigned n=0;n<size;++n) matches[n]+=result.matches[n];
        ++panels;
        return true;
    }
};
} // namespace bp::panel_inspection
