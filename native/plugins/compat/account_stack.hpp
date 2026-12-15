// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "window_event.hpp"
#include "layer_placement.hpp"

namespace bp::compat::panel {
// Each worker owns its windows. Account panels grow up from the account
// row. Notices and unpositioned documents each flow down from their own
// origin. Toasts stay centered on their requested edge. Explicit CSS
// positioning, dialogs and sprites do not participate.
// The first visible panel owns the first slot regardless of focus or z-order.
class PanelStack {
public:
    enum class Slot { account, notice, document, toastTop, toastBottom };
    static constexpr LONG toastInset=40, toastGap=10;
private:
    Slot slot_=Slot::account;
    static constexpr auto extentKey=L"BetterPhoenix.PanelExtent";
    static const wchar_t* key(Slot type) {
        if (type==Slot::toastTop) return L"BetterPhoenix.ToastTopOrder";
        if (type==Slot::toastBottom) return L"BetterPhoenix.ToastBottomOrder";
        if (type==Slot::notice) return L"BetterPhoenix.NoticeOrder";
        if (type==Slot::document) return L"BetterPhoenix.DocumentOrder";
        return L"BetterPhoenix.AccountOrder";
    }
    const wchar_t* key() const { return key(slot_); }
    HWND layer_{},client_{},predecessor_{},notify_{};
    UINT message_{};
    LONG previousHeight_{};
    HANDLE previousExtent_{};
    bool changed_{};
    WindowEvent resized_,removed_;
    ULONG_PTR order(HWND layer) const {
        return reinterpret_cast<ULONG_PTR>(GetPropW(layer,key()));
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
        previousExtent_=GetPropW(peer,extentKey);
        resized_.listen(peer,EVENT_OBJECT_LOCATIONCHANGE,this,[](void* context,LONG object,LONG child) {
            auto* self=static_cast<PanelStack*>(context);
            RECT r{};
            if (object!=OBJID_WINDOW || child!=CHILDID_SELF || !GetWindowRect(self->predecessor_,&r) ||
                r.bottom<=r.top) return;
            // A change below our predecessor can move its far edge without
            // resizing it. Screen coordinates alone also change on every drag.
            const auto extent=GetPropW(self->predecessor_,extentKey);
            if (r.bottom-r.top==self->previousHeight_ && extent==self->previousExtent_) return;
            self->previousExtent_=extent;
            self->previousHeight_=r.bottom-r.top;
            PostMessageW(self->notify_,self->message_,TRUE,0);
        });
        removed_.listen(peer,EVENT_OBJECT_HIDE,this,[](void* context,LONG object,LONG child) {
            auto* self=static_cast<PanelStack*>(context);
            if (object==OBJID_WINDOW && child==CHILDID_SELF) PostMessageW(self->notify_,self->message_,TRUE,0);
        });
    }
public:
    ~PanelStack() { reset(); }
    void reset() {
        watch(nullptr);
        if (layer_ && GetWindowThreadProcessId(layer_,nullptr)==GetCurrentThreadId()) {
            RemovePropW(layer_,key());
            RemovePropW(layer_,extentKey);
        }
        layer_=client_=notify_=nullptr;
        changed_=false;
    }
    void replaceWindow(HWND next) {
        if (!layer_ || !next || layer_==next) return;
        const auto stamp=GetPropW(layer_,key());
        const auto extent=GetPropW(layer_,extentKey);
        if (!stamp || !SetPropW(next,key(),stamp)) { reset(); return; }
        if (extent) SetPropW(next,extentKey,extent);
        RemovePropW(layer_,key());
        RemovePropW(layer_,extentKey);
        layer_=next;
        changed_=true;
    }
    void presented() {
        if (!changed_) return;
        changed_=false;
        WindowEvent::geometryChanged(layer_);
    }
    bool reserve(HWND window,HWND client,HWND notify,UINT message,LONG height,RECT& anchor,Slot slot=Slot::account) {
        auto room=slot==Slot::account ? anchor.top : anchor.bottom-anchor.top;
        const bool toast=slot==Slot::toastTop || slot==Slot::toastBottom;
        const auto otherEdge=slot==Slot::toastTop ? Slot::toastBottom : Slot::toastTop;
        bool shared=false;
        if (!window || !client || height<=0 || height>2048 || room<height) return false;
        if (layer_!=window || client_!=client || slot_!=slot) {
            reset();
            slot_=slot;
            LARGE_INTEGER time{};
            if (GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId() ||
                !QueryPerformanceCounter(&time) || time.QuadPart<=0 ||
                !SetPropW(window,key(),reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(time.QuadPart)))) return false;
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
            auto stamp=order(peer);
            const bool opposite=toast && !stamp;
            if (opposite) stamp=reinterpret_cast<ULONG_PTR>(GetPropW(peer,key(otherEdge)));
            if (!stamp || !earlier(peer,stamp,window,mine) || !IsWindowVisible(peer)) continue;
            RECT frame{};
            if (!GetWindowRect(peer,&frame) || frame.bottom<=frame.top) continue;
            if (frame.bottom-frame.top>2048) return false;
            const auto space=frame.bottom-frame.top+(toast ? toastGap : 0);
            if (opposite) {
                // Earlier rows on the far edge also own their space. Do
                // not push a new stack through them on a short window.
                if (!shared) room-=toastInset;
                shared=true;
                room-=space;
                continue;
            }
            offset+=space;
            if (!nearest || earlier(nearest,last,peer,stamp)) { nearest=peer; last=stamp; }
        }
        if (offset>room-height) return false;
        const auto extent=reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(offset+height));
        if (GetPropW(window,extentKey)!=extent) {
            if (!SetPropW(window,extentKey,extent)) return false;
            changed_=true;
        }
        watch(nearest);
        const bool upwards=slot==Slot::account || slot==Slot::toastBottom;
        OffsetRect(&anchor,0,upwards ? -offset : offset);
        return true;
    }
};
} // namespace bp::compat::panel
