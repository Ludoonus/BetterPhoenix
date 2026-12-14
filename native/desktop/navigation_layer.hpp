// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/layer_motion.hpp"
#include "navigation_target.hpp"
#include "navigation_css.hpp"
#include "../plugins/compat/layer_placement.hpp"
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
    std::mutex lock_;
    std::condition_variable wake_;
    bool stopping_{}, pending_{}, discover_{true};
    ULONGLONG timestamp_{};
    RECT view_{},bounds_{};
    std::thread worker_;

    void observe() {
        Reader reader;
        if (!reader.open()) return;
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
            bool retained=false;
            bool visible=open && cached && reader.refresh(pid_,view,bounds,&retained);
            const bool lost=cached && !retained;
            cached=retained;
            if (open && (search || lost)) {
                cached=visible=reader.find(client_,pid_,view,bounds);
                retry=now+750;
            }
            const bool fresh=visible && viewport(client_,pid_,after) && EqualRect(&view,&after);
            guard.lock();
            bounds_=bounds;
            view_=view;
            timestamp_=fresh ? now : 0;
        }
    }

public:
    Tracker(HWND client,DWORD pid) : client_(client),pid_(pid),worker_([this]{
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
        observe();
        CoUninitialize();
    }) {}
    ~Tracker() {
        { std::lock_guard guard(lock_); stopping_=true; }
        wake_.notify_one();
        worker_.join();
    }
    bool sample(const RECT& view,bool rediscover,RECT& bounds) {
        std::lock_guard guard(lock_);
        discover_|=rediscover;
        pending_=true;
        wake_.notify_one();
        if (!timestamp_ || GetTickCount64()-timestamp_>500 || !EqualRect(&view,&view_)) return false;
        bounds=bounds_;
        return true;
    }
};

class Layer {
    std::unique_ptr<Tracker> tracker_;
    compat::panel::LayerMotion placement_;
    HWND client_{},window_{};
    DWORD pid_{};
    HWINEVENTHOOK events_{};
    Outline applied_{};
    RECT previous_{},viewport_{};
    unsigned dpi_{};
    static inline thread_local bool changed_{};
    static void CALLBACK invalidated(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
        // Out-of-context events run on the registering manager thread.
        changed_=true;
    }
    void hide() {
        placement_.reset();
        if (window_ && IsWindowVisible(window_)) ShowWindow(window_,SW_HIDE);
    }
    bool draw(const RECT& area,POINT from,Outline style,UINT dpi) {
        const int w=area.right-area.left,h=area.bottom-area.top;
        const int stroke=MulDiv(static_cast<int>(style.width),static_cast<int>(dpi),96);
        if (stroke<1 || w<=2*stroke || h<=2*stroke || w>4096 || h>512) return false;
        if (!window_) {
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
                L"STATIC",L"BetterPhoenix.CurrentLink",WS_POPUP|WS_DISABLED,0,0,0,0,
                nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_) return false;
        }
        if (previous_.right-previous_.left!=w || previous_.bottom-previous_.top!=h ||
            applied_!=style || dpi_!=dpi) {
            // Premultiplied opaque border and a completely clear interior.
            // The original text and native input bounds stay untouched.
            BITMAPINFO info{};
            info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=w;
            info.bmiHeader.biHeight=-h;
            info.bmiHeader.biPlanes=1;
            info.bmiHeader.biBitCount=32;
            HDC dc=CreateCompatibleDC(nullptr);
            if (!dc) return false;
            void* bits{};
            auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            bool ok=false;
            if (bitmap && bits) {
                const DWORD ink=0xff000000u | (GetRValue(style.color)<<16) | (GetGValue(style.color)<<8) | GetBValue(style.color);
                auto pixels=static_cast<DWORD*>(bits);
                for (int y=0;y<h;y++) for (int x=0;x<w;x++)
                    *pixels++=(x<stroke || y<stroke || x>=w-stroke || y>=h-stroke) ? ink : 0;
                const auto old=SelectObject(dc,bitmap);
                if (old && old!=HGDI_ERROR) {
                    POINT origin{};
                    SIZE size{w,h};
                    BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                    ok=UpdateLayeredWindow(window_,nullptr,nullptr,&size,dc,&origin,0,&blend,ULW_ALPHA)!=FALSE;
                    SelectObject(dc,old);
                }
            }
            if (bitmap) DeleteObject(bitmap);
            DeleteDC(dc);
            if (!ok) return false;
            previous_=area;
            applied_=style;
            dpi_=dpi;
        }
        POINT to{area.left,area.top};
        if (!compat::panel::LayerMotion::rebase(client_,from,to) ||
            !compat::panel::placeLayer(window_,client_,to,placement_.moved(to),false,true)) return false;
        placement_.follow(window_,client_,to,from);
        return true;
    }

public:
    ~Layer() { reset(); }
    void reset() {
        placement_.reset();
        if (events_) UnhookWinEvent(events_);
        events_=nullptr;
        if (window_) DestroyWindow(window_);
        window_=client_=nullptr;
        previous_={};
        tracker_.reset();
    }
    void update(HWND client,Outline style) {
        DWORD pid{};
        RECT view{};
        if (!style.width || !client || !GetWindowThreadProcessId(client,&pid) || !viewport(client,pid,view)) {
            reset();
            return;
        }
        if (client_!=client || pid_!=pid) {
            reset();
            client_=client;
            pid_=pid;
            events_=SetWinEventHook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_SELECTIONWITHIN,nullptr,invalidated,
                                    pid_,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
            tracker_=std::make_unique<Tracker>(client,pid);
        }
        RECT bounds{};
        const bool rediscover=changed_ || !EqualRect(&view,&viewport_);
        changed_=false;
        viewport_=view;
        if (!tracker_->sample(view,rediscover,bounds) || !draw(bounds,{view.left,view.top},style,GetDpiForWindow(client))) hide();
    }
};
} // namespace bp::navigation
