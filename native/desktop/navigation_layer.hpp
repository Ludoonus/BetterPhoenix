// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/account_anchor.hpp"
#include "../plugins/compat/automation_start.hpp"
#include "navigation_bounds.hpp"
#include "navigation_target.hpp"
#include "navigation_surface.hpp"
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace bp::navigation {
// Owned by a single manager on its UI thread. Only the reader thread
// contacts the external accessibility provider. Never pass it a UI object.
class Tracker {
    HWND client_;
    DWORD pid_;
    const bool trackFocus_;
    bool hasFocus_{};
    std::mutex lock_;
    std::condition_variable wake_;
    bool stopping_{}, pending_{}, discover_{true};
    LinkBounds link_;
    std::thread worker_;

    void observe() {
        Reader reader;
        if (!uia::startReader(lock_,wake_,stopping_,[&] {
            reader=Reader{};
            return reader.open(trackFocus_);
        })) return;
        bool cached=false;
        ULONGLONG retry=0;
        for (;;) {
            std::unique_lock guard(lock_);
            wake_.wait(guard,[&]{ return pending_ || stopping_; });
            if (stopping_) return;
            pending_=false;
            const auto now=GetTickCount64();
            const bool search=discover_ && now>=retry;
            if (search) discover_=false;
            if (!cached && !search) continue;
            guard.unlock();

            RECT view{},bounds{},after{};
            const bool open=viewport(client_,pid_,view);
            bool retained=false,focus=false;
            auto* state=trackFocus_ ? &focus : nullptr;
            bool visible=open && cached && reader.refresh(pid_,view,bounds,&retained,state);
            const bool lost=cached && !retained;
            cached=retained;
            if (open && (search || lost)) {
                cached=visible=reader.find(client_,pid_,view,bounds,nullptr,state);
                retry=now+750;
            }
            const bool current=open && viewport(client_,pid_,after);
            guard.lock();
            if (current && sameExtent(view,after) && !EqualRect(&view,&after)) {
                // Discard a query that straddled a move. The prior local
                // rectangle remains valid until a stationary refresh.
                discover_|=search || lost;
                continue;
            }
            hasFocus_=visible && focus;
            if (!cached) discover_=true; // Retry on the existing, rate-limited discovery path.
            if (visible && current && EqualRect(&view,&after)) link_.observe(view,bounds,now);
            else link_.clear();
        }
    }

public:
    Tracker(HWND client,DWORD pid,bool trackFocus) :
        client_(client),pid_(pid),trackFocus_(trackFocus),worker_([this]{
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
        observe();
        CoUninitialize();
    }) {}
    ~Tracker() {
        { std::lock_guard guard(lock_); stopping_=true; }
        wake_.notify_one();
        worker_.join();
    }
    bool tracksFocus() const { return trackFocus_; }
    bool sample(const RECT& view,bool rediscover,bool moving,RECT& bounds,bool& focus) {
        std::lock_guard guard(lock_);
        const bool ready=link_.sample(view,moving && !rediscover,GetTickCount64(),bounds);
        focus=ready && !rediscover && hasFocus_;
        if (moving && !rediscover && ready) return true;
        discover_|=rediscover;
        pending_=true;
        wake_.notify_one();
        return ready;
    }
};

class Layer {
    std::unique_ptr<Tracker> tracker_;
    using MenuObserver=compat::panel::AccountAnchor;
    std::unique_ptr<MenuObserver> menus_;
    OutlineSurface surface_;
    HWND client_{};
    DWORD pid_{};
    HWINEVENTHOOK events_{};
    RECT viewport_{};
    unsigned dpi_{};
    static inline thread_local bool changed_{};
    static void CALLBACK invalidated(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
        // Out-of-context events run on the registering manager thread.
        changed_=true;
    }
public:
    ~Layer() { reset(); }
    void reset() {
        surface_.reset();
        if (events_) UnhookWinEvent(events_);
        events_=nullptr;
        client_=nullptr;
        viewport_={};
        dpi_=0;
        menus_.reset();
        tracker_.reset();
    }
    void update(HWND client,const LinkStyles& styles,HWND notify,UINT updateMessage) {
        DWORD pid{};
        RECT view{};
        if (!styles.active() || !client || !GetWindowThreadProcessId(client,&pid) || !viewport(client,pid,view)) {
            reset();
            return;
        }
        if (client_!=client || pid_!=pid || !tracker_ || tracker_->tracksFocus()!=styles.tracksFocus()) {
            reset();
            client_=client;
            pid_=pid;
            events_=SetWinEventHook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_SELECTIONWITHIN,nullptr,invalidated,
                                    pid_,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
            tracker_=std::make_unique<Tracker>(client,pid,styles.tracksFocus());
            // Wake only on menu and visibility changes. The outline has no
            // need for an account lookup or another periodic timer.
            menus_=std::make_unique<MenuObserver>(client,pid,notify,updateMessage,MenuObserver::Scope::menus);
        }
        RECT bounds{};
        const auto dpi=GetDpiForWindow(client);
        const bool rediscover=changed_ || !sameExtent(view,viewport_) || dpi_!=dpi;
        const bool moving=!EqualRect(&view,&viewport_);
        dpi_=dpi;
        changed_=false;
        viewport_=view;
        bool focus=false;
        if (!tracker_->sample(view,rediscover,moving,bounds,focus)) {
            surface_.hide();
            return;
        }
        const auto menus=menus_->popovers();
        POINT pointer{};
        const bool hover=styles.tracksHover() && GetCursorPos(&pointer) && PtInRect(&bounds,pointer) &&
            !menus.contains({pointer.x-view.left,pointer.y-view.top}) && WindowFromPoint(pointer)==client;
        const auto& style=styles.resolve(hover,focus && GetForegroundWindow()==client);
        if (!style.active() || !surface_.draw(client,bounds,{view.left,view.top},style,dpi,menus)) surface_.hide();
    }
};
} // namespace bp::navigation
