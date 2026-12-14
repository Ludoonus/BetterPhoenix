// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "window_event.hpp"
#include <array>
#include <memory>
#include <thread>

namespace bp::compat::panel {
enum class LayerEdge { origin, bottom, topCenter, bottomCenter, center, fill };

struct LayerAnchor {
    POINT offset{};
    SIZE view{};
    LayerEdge edge{};
    POINT at(POINT origin,RECT bounds) const {
        origin.x+=offset.x;
        origin.y+=offset.y;
        if (edge==LayerEdge::center || edge==LayerEdge::topCenter || edge==LayerEdge::bottomCenter)
            origin.x+=(bounds.right-view.cx)/2;
        if (edge==LayerEdge::bottom || edge==LayerEdge::bottomCenter) origin.y+=bounds.bottom-view.cy;
        if (edge==LayerEdge::center) origin.y+=(bounds.bottom-view.cy)/2;
        return origin;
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
        std::array<Slot,16> slots{};
        unsigned long revision{};
        ~Group() { if (quit) CloseHandle(quit); }

        void move() {
            // Do not hold the slot lock over any window manager call. A frame
            // published during the move wins over an old anchor.
            for (int attempt=0;attempt<2;++attempt) {
                AcquireSRWLockShared(&guard);
                const auto batch=slots;
                const auto version=revision;
                ReleaseSRWLockShared(&guard);
                DWORD current{};
                POINT origin{};
                RECT bounds{};
                if (!GetWindowThreadProcessId(client,&current) || current!=pid ||
                    !IsWindowVisible(client) || IsIconic(client) ||
                    !ClientToScreen(client,&origin) || !GetClientRect(client,&bounds)) return;
                for (const auto& slot:batch) {
                    if (!slot.layer || GetWindowThreadProcessId(slot.layer,nullptr)!=owner ||
                        !IsWindowVisible(slot.layer)) continue;
                    auto to=slot.anchor.at(origin,bounds);
                    RECT r{};
                    if (!GetWindowRect(slot.layer,&r) || (r.left==to.x && r.top==to.y)) continue;
                    // No DC, size, new pixels, input, focus or z-order changes.
                    // The original observer still covers rejected updates.
                    UpdateLayeredWindow(slot.layer,nullptr,&to,nullptr,nullptr,nullptr,0,nullptr,0);
                }
                AcquireSRWLockShared(&guard);
                const bool stable=revision==version;
                ReleaseSRWLockShared(&guard);
                if (stable) break;
            }
        }
        void run() {
            WindowEvent changes;
            if (!changes.listen(client,EVENT_OBJECT_LOCATIONCHANGE,this,[](void* p,LONG object,LONG child) {
                if (object==OBJID_WINDOW && child==CHILDID_SELF) static_cast<Group*>(p)->move();
            })) return;
            move();
            while (MsgWaitForMultipleObjectsEx(1,&quit,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0+1) {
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
    }
    void start(HWND client,DWORD pid,HWND layer) {
        if (pid==GetCurrentProcessId() || !(GetWindowLongPtrW(layer,GWL_EXSTYLE)&WS_EX_LAYERED) ||
            GetLayeredWindowAttributes(layer,nullptr,nullptr,nullptr)) return;
        static thread_local std::weak_ptr<Observer> shared;
        try {
            auto current=shared.lock();
            if (!current || current->group->client!=client || current->group->pid!=pid) {
                current=std::make_shared<Observer>();
                auto group=current->group;
                if (!group->quit) return;
                group->client=client;
                group->pid=pid;
                std::thread([group]{group->run();}).detach();
                shared=current;
            }
            observer_=std::move(current);
        } catch (...) { /* The owner-thread listener remains installed. */ }
    }
    void publish(HWND layer,const LayerAnchor& anchor) {
        if (!observer_) return;
        auto& g=*observer_->group;
        AcquireSRWLockExclusive(&g.guard);
        if (!slot_) for (auto& entry:g.slots)
            if (!entry.layer) { slot_=&entry; break; }
        if (slot_) { *slot_={layer,anchor}; ++g.revision; }
        ReleaseSRWLockExclusive(&g.guard);
    }
};
} // namespace bp::compat::panel
