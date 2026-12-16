// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/automation_start.hpp"
#include "navigation_bounds.hpp"
#include "navigation_fields.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace bp::navigation {
struct Watch {
    bool link,linkFocus,fields,fieldFocus;
    bool operator==(const Watch&) const=default;
};
using Positions=std::array<Location,1+fieldLimit>;

// Owned by a single manager on its UI thread. Only the reader thread
// contacts the external accessibility provider. Never pass it a UI object.
class Tracker {
    HWND client_;
    DWORD pid_;
    const Watch watch_;
    const HWND notify_;
    const UINT message_;
    ReadSchedule schedule_;
    std::array<bool,1+fieldLimit> hasFocus_{};
    std::mutex lock_;
    std::condition_variable wake_;
    bool stopping_{}, pending_{}, discover_{true};
    std::array<LinkBounds,1+fieldLimit> targets_{};
    std::thread worker_;

    void observe() {
        Reader reader;
        FieldReader fields;
        if (!uia::startReader(lock_,wake_,stopping_,[&] {
            reader=Reader{};
            fields=FieldReader{};
            return (!watch_.link || reader.open(watch_.linkFocus)) &&
                   (!watch_.fields || fields.open(watch_.fieldFocus));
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
            if (search) {
                discover_=false;
                retry=now+750;
            }
            if (!cached && !search && !watch_.fields) continue;
            guard.unlock();

            RECT view{},bounds{},after{};
            const bool open=viewport(client_,pid_,view);
            bool retained=false,focus=false;
            auto* state=watch_.linkFocus ? &focus : nullptr;
            bool visible=open && cached && reader.refresh(pid_,view,bounds,&retained,state);
            const bool lost=cached && !retained;
            cached=retained;
            if (open && watch_.link && (search || lost)) {
                cached=visible=reader.find(client_,pid_,view,bounds,nullptr,state);
                retry=now+750;
            }
            const auto found=open && watch_.fields ? fields.read(client_,pid_,view,search,now) : Fields{};
            const bool current=open && viewport(client_,pid_,after);
            guard.lock();
            if (current && sameExtent(view,after) && !EqualRect(&view,&after)) {
                // Discard a query that straddled a move. The prior local
                // rectangle remains valid until a stationary refresh.
                discover_|=search || lost;
                continue;
            }
            if (watch_.link && !cached) discover_=true;
            const bool stable=current && EqualRect(&view,&after);
            bool changed=false;
            const auto publish=[&](size_t n,const Location& item) {
                const bool focusNow=stable && item.focus;
                if (focusNow!=hasFocus_[n]) changed=true;
                hasFocus_[n]=focusNow;
                if (stable && !IsRectEmpty(&item.area)) changed|=targets_[n].observe(view,item.area,now);
                else changed|=targets_[n].clear();
            };
            publish(0,visible ? Location{bounds,focus} : Location{});
            for (size_t i=0;i<found.size();++i) publish(i+1,found[i]);
            // Deliver a changed cache immediately. A quiet refresh must
            // never post a new request to itself via the manager.
            if (changed && !stopping_ && notify_) PostMessageW(notify_,message_,0,0);
        }
    }

public:
    Tracker(HWND client,DWORD pid,Watch watch,HWND notify,UINT message) :
        client_(client),pid_(pid),watch_(watch),notify_(notify),message_(message),worker_([this]{
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
        observe();
        CoUninitialize();
    }) {}
    ~Tracker() {
        { std::lock_guard guard(lock_); stopping_=true; }
        wake_.notify_one();
        worker_.join();
    }
    Watch watch() const { return watch_; }
    Positions sample(const RECT& view,bool rediscover,bool moving,bool refresh,bool events) {
        std::lock_guard guard(lock_);
        const auto now=GetTickCount64();
        Positions result{};
        bool any=false;
        for (size_t i=0;i<targets_.size();++i) {
            if (!targets_[i].sample(view,moving && !rediscover,now,result[i].area)) continue;
            result[i].focus=!rediscover && hasFocus_[i];
            any=true;
        }
        if (schedule_.due(now,refresh || rediscover,moving && any,events)) {
            discover_|=rediscover;
            pending_=true;
            wake_.notify_one();
        }
        return result;
    }
};
} // namespace bp::navigation
