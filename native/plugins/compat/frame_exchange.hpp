// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace bp::compat::panel {
// A single producer and a single consumer share an anonymous mapping. Each
// endpoint keeps its own slot and exchanges it with the pending slot. This
// lets a blocked worker and a busy renderer make progress independently.
// A new worker gets a fresh, zero-filled mapping and notification event.
struct VisualFrame {
    struct Header {
        std::uint64_t sequence{};
        LONG x{}, y{};
        unsigned width{}, height{};
    } info;
    const void* pixels{}; // Premultiplied top-down BGRA, valid until the next receive.
    bool valid(size_t capacity) const {
        if (!info.sequence) return false;
        if (!info.width && !info.height) return !pixels;
        return info.width && info.height && info.width<=2048 && info.height<=2048 &&
            info.x>=-32768 && info.x<=32768 && info.y>=-32768 && info.y<=32768 &&
            pixels && bytes()<=capacity;
    }
    size_t bytes() const { return size_t(info.width)*info.height*4; }
};

class FrameExchange {
    static constexpr LONG dirty=4;
    struct State {
        volatile LONG pending,closed;
        volatile LONG64 committedAt;
        BYTE padding[48];
    };
    static_assert(sizeof(State)==64);
    struct Metadata { VisualFrame::Header info; BYTE padding[64-sizeof(VisualFrame::Header)]; };
    State* state_{};
    size_t stride_{},capacity_{};
    LONG slot_{};
    HANDLE event_{};
    bool producer_{};
    Metadata* slot() const {
        return reinterpret_cast<Metadata*>(reinterpret_cast<BYTE*>(state_)+sizeof(State)+size_t(slot_)*stride_);
    }
public:
    static constexpr size_t maxBytes=2048*2048*4;
    static size_t mappingBytes(size_t capacity) {
        if (!capacity || capacity>maxBytes) return 0;
        return sizeof(State)+3*(sizeof(Metadata)+((capacity+63)&~size_t(63)));
    }
    // Handles are borrowed. The channel owner signals retirement separately
    // on worker exit, even if the worker never published an empty frame.
    FrameExchange(HANDLE mapping,HANDLE event,size_t capacity,bool producer)
        : slot_(producer?1:2),event_(event),producer_(producer) {
        const auto size=mappingBytes(capacity);
        if (!size || !event || !mapping) return;
        capacity_=capacity;
        stride_=(size-sizeof(State))/3;
        state_=static_cast<State*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,size));
    }
    ~FrameExchange() { if (state_) UnmapViewOfFile(state_); }
    FrameExchange(const FrameExchange&)=delete;
    FrameExchange& operator=(const FrameExchange&)=delete;
    explicit operator bool() const { return state_!=nullptr; }
    // Only the first committed frame of this mapping needs a wakeup.
    bool acknowledge(ULONGLONG when) {
        if (!state_ || producer_) return false;
        const auto prior=InterlockedExchange64(&state_->committedAt,static_cast<LONG64>(when));
        return when && !prior;
    }
    bool live(ULONGLONG now) const {
        if (!state_) return false;
        const auto stamp=static_cast<ULONGLONG>(InterlockedCompareExchange64(&state_->committedAt,0,0));
        // The compositor can acknowledge between the caller sampling the
        // clock and this atomic load. Allow two timer ticks of forward skew.
        return stamp && (stamp>now ? stamp-now<=32 : now-stamp<=1600);
    }
    void disconnect() {
        if (!producer_ || !state_) return;
        InterlockedExchange(&state_->closed,1);
        SetEvent(event_);
    }
    bool closed() const { return !state_ || InterlockedCompareExchange(&state_->closed,0,0)!=0; }
    bool publish(const VisualFrame& frame,const RECT* holes=nullptr,unsigned count=0) {
        if (!state_ || !producer_ || !frame.valid(capacity_) || (count && (!frame.pixels || !holes))) return false;
        auto* next=slot();
        next->info=frame.info;
        auto* out=reinterpret_cast<BYTE*>(next+1);
        if (frame.pixels) std::memcpy(out,frame.pixels,frame.bytes());
        const RECT area{0,0,LONG(frame.info.width),LONG(frame.info.height)};
        for (unsigned i=0;i<count;++i) {
            RECT cut{};
            if (IntersectRect(&cut,&area,holes+i)) {
                for (LONG y=cut.top;y<cut.bottom;++y)
                    std::memset(out+(size_t(y)*frame.info.width+cut.left)*4,0,size_t(cut.right-cut.left)*4);
            }
        }
        const auto old=InterlockedExchange(&state_->pending,slot_|dirty);
        slot_=old&~dirty;
        if (slot_<0 || slot_>=3) { UnmapViewOfFile(state_); state_=nullptr; return false; }
        return SetEvent(event_)!=FALSE;
    }
    enum class Result { empty, ready, invalid };
    Result receive(VisualFrame& frame) {
        if (!state_ || producer_) return Result::invalid;
        if (!(InterlockedCompareExchange(&state_->pending,0,0)&dirty)) return Result::empty;
        const auto next=InterlockedExchange(&state_->pending,slot_);
        if (next<dirty || next>=dirty+3) return Result::invalid;
        slot_=next&~dirty;
        auto* current=slot();
        frame.info=current->info;
        frame.pixels=frame.info.width ? current+1 : nullptr;
        return frame.valid(capacity_) ? Result::ready : Result::invalid;
    }
};
} // namespace bp::compat::panel
