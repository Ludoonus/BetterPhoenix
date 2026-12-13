// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "window_event.hpp"
#include "layer_placement.hpp"

namespace bp::compat::panel {
// A worker owns one account surface. The first visible surface stays beside
// the account row. Later surfaces reserve the measured height of every older
// one, even across worker processes. Never infer the order from the foreground
// window: focusing a panel must not reorder the layout.
class AccountStack {
    static constexpr auto key=L"BetterPhoenix.AccountOrder";
    HWND layer_{},client_{},predecessor_{},notify_{};
    UINT message_{};
    LONG previousHeight_{};
    WindowEvent resized_,removed_;
    static ULONG_PTR order(HWND layer) {
        return reinterpret_cast<ULONG_PTR>(GetPropW(layer,key));
    }
    static bool earlier(HWND a,ULONG_PTR stamp,HWND b,ULONG_PTR other) {
        return stamp<other || (stamp==other && reinterpret_cast<ULONG_PTR>(a)<reinterpret_cast<ULONG_PTR>(b));
    }
    void watch(HWND peer) {
        if (predecessor_==peer) return;
        resized_.reset();
        removed_.reset();
        predecessor_=peer;
        if (!peer || !notify_) return;
        RECT frame{};
        if (!GetWindowRect(peer,&frame)) return;
        previousHeight_=frame.bottom-frame.top;
        resized_.listen(peer,EVENT_OBJECT_LOCATIONCHANGE,this,[](void* context,LONG object,LONG child) {
            auto* self=static_cast<AccountStack*>(context);
            RECT r{};
            if (object!=OBJID_WINDOW || child!=CHILDID_SELF || !GetWindowRect(self->predecessor_,&r) ||
                r.bottom-r.top==self->previousHeight_) return;
            self->previousHeight_=r.bottom-r.top;
            PostMessageW(self->notify_,self->message_,TRUE,0);
        });
        removed_.listen(peer,EVENT_OBJECT_HIDE,this,[](void* context,LONG object,LONG child) {
            auto* self=static_cast<AccountStack*>(context);
            if (object==OBJID_WINDOW && child==CHILDID_SELF) PostMessageW(self->notify_,self->message_,TRUE,0);
        });
    }
public:
    ~AccountStack() { reset(); }
    void reset() {
        watch(nullptr);
        if (layer_ && GetWindowThreadProcessId(layer_,nullptr)==GetCurrentThreadId()) RemovePropW(layer_,key);
        layer_=client_=notify_=nullptr;
    }
    bool reserve(HWND window,HWND client,HWND notify,UINT message,LONG height,RECT& anchor) {
        if (!window || !client || height<=0 || height>2048 || anchor.top<height) return false;
        if (layer_!=window || client_!=client) {
            reset();
            LARGE_INTEGER time{};
            if (GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId() ||
                !QueryPerformanceCounter(&time) || time.QuadPart<=0 ||
                !SetPropW(window,key,reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(time.QuadPart)))) return false;
            client_=client;
            layer_=window;
            notify_=notify;
            message_=message;
        }
        const auto mine=order(window);
        if (!mine) return false;
        HWND nearest{};
        ULONG_PTR last{};
        LONG offset{};
        HWND peer=GetWindow(client,GW_HWNDPREV);
        for (unsigned i=0;peer && i<64;++i,peer=GetWindow(peer,GW_HWNDPREV)) {
            if (peer==window) continue;
            if (!belongsToClient(peer,client)) break;
            const auto stamp=order(peer);
            if (!stamp || !earlier(peer,stamp,window,mine) || !IsWindowVisible(peer)) continue;
            RECT frame{};
            if (!GetWindowRect(peer,&frame) || frame.bottom<=frame.top) continue;
            if (frame.bottom-frame.top>2048) return false;
            offset+=frame.bottom-frame.top;
            if (!nearest || earlier(nearest,last,peer,stamp)) { nearest=peer; last=stamp; }
        }
        if (offset>anchor.top-height) return false;
        watch(nearest);
        OffsetRect(&anchor,0,-offset);
        return true;
    }
};
} // namespace bp::compat::panel
