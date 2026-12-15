// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "window_event.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

namespace bp::compat::panel {
enum class LayerEdge { origin, bottom, topCenter, bottomCenter, center, fill, topRight };

struct LayerAnchor {
    POINT offset{};
    SIZE view{};
    LayerEdge edge{};
    bool operator==(const LayerAnchor& rhs) const {
        return offset.x==rhs.offset.x && offset.y==rhs.offset.y && view.cx==rhs.view.cx &&
            view.cy==rhs.view.cy && edge==rhs.edge;
    }
    POINT at(POINT origin,RECT bounds) const {
        origin.x+=offset.x;
        origin.y+=offset.y;
        if (edge==LayerEdge::center || edge==LayerEdge::topCenter || edge==LayerEdge::bottomCenter)
            origin.x+=(bounds.right-view.cx)/2;
        if (edge==LayerEdge::topRight) origin.x+=bounds.right-view.cx;
        if (edge==LayerEdge::bottom || edge==LayerEdge::bottomCenter) origin.y+=bounds.bottom-view.cy;
        if (edge==LayerEdge::center) origin.y+=(bounds.bottom-view.cy)/2;
        return origin;
    }
};

// A real drag can pause between moves. Stay responsive through a short
// pause. After that, renew the slower checks only for the exact window
// that is still in a Windows move or resize loop.
class LayerMovementPace {
    using Clock=std::chrono::steady_clock;
    Clock::time_point fastUntil_{},until_{};
public:
    void begin(Clock::time_point now) {
        fastUntil_=now+std::chrono::milliseconds(24);
        until_=now+std::chrono::milliseconds(128);
    }
    template<class StillMoving>
    std::chrono::microseconds next(Clock::time_point now,StillMoving moving) {
        using namespace std::chrono_literals;
        if (now>=until_) {
            if (!moving()) return 0us;
            until_=now+96ms;
        }
        return now<fastUntil_ ? 500us : 2000us;
    }
};

// WinEvents can arrive after the client has already moved. During a
// drag, use a one-shot timer to catch the new bounds between events. The
// observer thread owns this state. Late, duplicate events cannot extend a
// burst. With no timer support the ordinary WinEvent path stays in charge.
class LayerMovementWatch {
    using Clock=std::chrono::steady_clock;
    HANDLE timer_{};
    RECT last_{};
    LayerMovementPace pace_;
    bool armed_{};
    void schedule(Clock::time_point now,HWND window) {
        if (!timer_ || armed_) return;
        const auto interval=pace_.next(now,[&]{return window && moving(window);});
        if (!interval.count()) return;
        LARGE_INTEGER due{};
        due.QuadPart=-10*interval.count(); // Relative 100 ns units.
        armed_=SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE)!=FALSE;
    }
    static bool moving(HWND window) {
        GUITHREADINFO state{};
        state.cbSize=sizeof(state);
        const auto thread=GetWindowThreadProcessId(window,nullptr);
        return thread && GetGUIThreadInfo(thread,&state) && (state.flags&GUI_INMOVESIZE) &&
               state.hwndMoveSize==window;
    }
public:
    LayerMovementWatch()=default;
    LayerMovementWatch(const LayerMovementWatch&)=delete;
    LayerMovementWatch& operator=(const LayerMovementWatch&)=delete;
    ~LayerMovementWatch() { if (timer_) CloseHandle(timer_); }
    HANDLE timer() const { return timer_; }
    bool armed() const { return armed_; }
    void start(HWND window) {
        GetWindowRect(window,&last_);
        if (!timer_) timer_=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
            TIMER_MODIFY_STATE|SYNCHRONIZE);
    }
    void begin() {
        const auto now=Clock::now();
        pace_.begin(now);
        schedule(now,nullptr);
    }
    // A client-area change within a stationary frame still needs the
    // normal notification. A timer tick only acts on changed bounds.
    bool sample(HWND window,bool event) {
        if (!timer_) return event;
        if (!event) armed_=false;
        RECT current{};
        if (!GetWindowRect(window,&current)) return false;
        if (!EqualRect(&last_,&current)) {
            last_=current;
            begin();
            return true;
        }
        if (!event) schedule(Clock::now(),window);
        return event;
    }
};

// Only the follower thread owns this snapshot. On a quiet tick in a drag
// burst, check for a late bitmap write without requerying the client origin,
// process, visibility and layout for every layer. A mismatch always takes
// the full placement path, which rereads the current window identities.
class LayerPositionSnapshot {
public:
    static constexpr size_t capacity=16;
private:
    struct Expected { HWND layer{}; POINT at{}; };
    std::array<Expected,capacity> layers_{};
    size_t count_{};
    unsigned long revision_{};
    bool current_{};
public:
    void reset(unsigned long version) {
        current_=false;
        revision_=version;
        count_=0;
    }
    void add(HWND layer,POINT at) { layers_[count_++]={layer,at}; }
    void commit() { current_=true; }
    bool aligned(unsigned long version) const {
        if (!current_ || revision_!=version) return false;
        for (size_t i=0;i<count_;++i) {
            const auto& expected=layers_[i];
            RECT rect{};
            if (!GetWindowRect(expected.layer,&rect) || rect.left!=expected.at.x || rect.top!=expected.at.y)
                return false;
        }
        return true;
    }
};

// The UI thread may be busy executing a plugin, parsing CSS or painting a
// cover. A position-only layered-window update needs none of those resources.
// Share one sleeping observer across the projected layers of a worker.
class LayerFollower {
    struct Slot { HWND layer{}; LayerAnchor anchor{}; };
    struct Group {
        HWND client{};
        DWORD pid{},owner=GetCurrentThreadId();
        HANDLE quit=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        SRWLOCK guard=SRWLOCK_INIT;
        std::array<Slot,LayerPositionSnapshot::capacity> slots{};
        unsigned long revision{};
        // NOREDIRECTIONBITMAP hit windows must move on their owning thread.
        // A generation lets each such window consume the latest move without
        // posting callbacks into the JS runtime or waiting on its thread.
        std::atomic<unsigned> location{};
        LayerMovementWatch watch;
        LayerPositionSnapshot snapshot;
        ~Group() { if (quit) CloseHandle(quit); }

        void move(bool clientMoved=true) {
            if (clientMoved) location.fetch_add(1,std::memory_order_relaxed);
            // Do not hold the slot lock over any window manager call. A frame
            // published during the move wins over an old anchor.
            for (int attempt=0;attempt<2;++attempt) {
                AcquireSRWLockShared(&guard);
                const auto batch=slots;
                const auto version=revision;
                ReleaseSRWLockShared(&guard);
                if (!clientMoved && snapshot.aligned(version)) return;
                snapshot.reset(version);
                bool pixels=false;
                for (const auto& slot:batch) if (slot.layer) { pixels=true; break; }
                if (!pixels) { snapshot.commit(); return; }
                bool complete=true;
                DWORD current{};
                POINT origin{};
                RECT bounds{};
                if (!GetWindowThreadProcessId(client,&current) || current!=pid ||
                    !IsWindowVisible(client) || IsIconic(client) ||
                    !ClientToScreen(client,&origin) || !GetClientRect(client,&bounds)) return;
                for (const auto& slot:batch) {
                    if (!slot.layer || GetWindowThreadProcessId(slot.layer,nullptr)!=owner ||
                        !IsWindowVisible(slot.layer)) { complete=false; continue; }
                    auto to=slot.anchor.at(origin,bounds);
                    snapshot.add(slot.layer,to);
                    RECT r{};
                    if (!GetWindowRect(slot.layer,&r) || (r.left==to.x && r.top==to.y)) continue;
                    // No DC, size, new pixels, input, focus or z-order changes.
                    // The original observer still covers rejected updates.
                    UpdateLayeredWindow(slot.layer,nullptr,&to,nullptr,nullptr,nullptr,0,nullptr,0);
                }
                AcquireSRWLockShared(&guard);
                const bool stable=revision==version;
                ReleaseSRWLockShared(&guard);
                if (stable) {
                    if (complete) snapshot.commit();
                    break;
                }
            }
        }
        void run() {
            // Keep this position-only thread responsive while the worker
            // is painting. It blocks whenever the client is stationary.
            SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
            WindowEvent changes,drag;
            if (!changes.listen(client,EVENT_OBJECT_LOCATIONCHANGE,this,[](void* p,LONG object,LONG child) {
                auto& group=*static_cast<Group*>(p);
                if (object==OBJID_WINDOW && child==CHILDID_SELF &&
                    group.watch.sample(group.client,true)) group.move();
            })) return;
            // Close the gap between capturing the initial bounds and subscribing.
            // A move in that interval needs the same bounded checks as any drag.
            watch.sample(client,true);
            if (watch.timer()) drag.listen(client,EVENT_SYSTEM_MOVESIZESTART,this,[](void* p,LONG,LONG) {
                static_cast<Group*>(p)->watch.begin();
            });
            move();
            const HANDLE handles[]={quit,watch.timer()};
            const DWORD n=watch.timer()?2:1;
            for (;;) {
                const auto wait=MsgWaitForMultipleObjectsEx(n,handles,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                if (watch.timer() && wait==WAIT_OBJECT_0+1) {
                    // A late upload can restore the previous screen position after
                    // the last move. Verify only our published bitmap anchors during
                    // the existing drag watch. No extra timer or input notification.
                    move(watch.sample(client,false));
                    continue;
                }
                if (wait!=WAIT_OBJECT_0+n) return;
                MSG msg{};
                while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    if (WaitForSingleObject(quit,0)!=WAIT_TIMEOUT) return;
                    DispatchMessageW(&msg);
                }
            }
        }
    };
    struct Observer {
        std::shared_ptr<Group> group=std::make_shared<Group>();
        ~Observer() { if (group->quit) SetEvent(group->quit); }
    };
    std::shared_ptr<Observer> observer_;
    Slot* slot_{};
    bool input_{};
    unsigned observed_{};
public:
    LayerFollower()=default;
    LayerFollower(const LayerFollower&)=delete;
    LayerFollower& operator=(const LayerFollower&)=delete;
    ~LayerFollower() { reset(); }
    void reset() {
        if (!observer_) return;
        auto& g=*observer_->group;
        AcquireSRWLockExclusive(&g.guard);
        if (slot_) { *slot_={}; ++g.revision; }
        slot_=nullptr;
        ReleaseSRWLockExclusive(&g.guard);
        observer_.reset();
        input_=false;
    }
    void start(HWND client,DWORD pid,HWND layer) {
        if (pid==GetCurrentProcessId()) return;
        const auto style=GetWindowLongPtrW(layer,GWL_EXSTYLE);
        const bool input=(style&WS_EX_NOREDIRECTIONBITMAP)!=0;
        if (!input && (!(style&WS_EX_LAYERED) || GetLayeredWindowAttributes(layer,nullptr,nullptr,nullptr))) return;
        static thread_local std::weak_ptr<Observer> shared;
        try {
            auto current=shared.lock();
            if (!current || current->group->client!=client || current->group->pid!=pid) {
                current=std::make_shared<Observer>();
                auto group=current->group;
                if (!group->quit) return;
                group->client=client;
                group->pid=pid;
                group->watch.start(client);
                std::thread([group]{group->run();}).detach();
                shared=current;
            }
            observer_=std::move(current);
            input_=input;
            observed_=observer_->group->location.load(std::memory_order_relaxed);
        } catch (...) { /* The owner-thread listener remains installed. */ }
    }
    bool input() const { return input_; }
    bool takeMove() {
        if (!input_) return false;
        const auto now=observer_->group->location.load(std::memory_order_relaxed);
        const bool changed=now!=observed_;
        observed_=now;
        return changed;
    }
    void publish(HWND layer,const LayerAnchor& anchor) {
        if (!observer_ || input_) return;
        auto& g=*observer_->group;
        AcquireSRWLockExclusive(&g.guard);
        if (!slot_) for (auto& entry:g.slots)
            if (!entry.layer) { slot_=&entry; break; }
        if (slot_ && (slot_->layer!=layer || !(slot_->anchor==anchor))) {
            *slot_={layer,anchor};
            ++g.revision;
        }
        ReleaseSRWLockExclusive(&g.guard);
    }
};
} // namespace bp::compat::panel
