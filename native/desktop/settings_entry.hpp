// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "settings_target.hpp"
#include "settings_palette.hpp"
#include "../plugins/compat/layer_motion.hpp"

namespace bp::settings {
// When Discord is behind another app, keep both pieces of Settings directly
// above their owner. Opening an already visible page must not raise Discord
// or cover an unrelated foreground window.
inline HWND aboveClient(HWND client,HWND layer) {
    auto previous=GetWindow(client,GW_HWNDPREV);
    if (previous==layer) previous=GetWindow(layer,GW_HWNDPREV);
    return previous && !(GetWindowLongPtrW(previous,GWL_EXSTYLE)&WS_EX_TOPMOST) ? previous : HWND_TOP;
}

// Phoenix paints its GPU surface above ordinary GDI children. An owned native
// button keeps Windows hit testing, accessibility and z-order without editing
// the client's window procedure or reserving a global keyboard shortcut.
class Entry {
    using Paint=void(*)(const DRAWITEMSTRUCT&,UINT,bool,const Palette&);
    Palette palette_{};
    HWND window_{},button_{},manager_{};
    HWND client_{};
    compat::panel::LayerMotion motion_;
    UINT message_{},dpi_{};
    Paint paint_{};
    bool selected_{};
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Entry*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self=static_cast<Entry*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (self) switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_COMMAND:
            if (LOWORD(wp)==1 && HIWORD(wp)==BN_CLICKED && reinterpret_cast<HWND>(lp)==self->button_)
                PostMessageW(self->manager_,self->message_,0,0);
            return 0;
        case WM_DRAWITEM:
            if (wp==1 && lp && self->paint_) {
                self->paint_(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp),self->dpi_,self->selected_,self->palette_);
                return TRUE;
            }
            break;
        case WM_CLOSE: return 0;
        case WM_NCDESTROY:
            self->button_=self->window_=nullptr;
            SetWindowLongPtrW(w,GWLP_USERDATA,0);
            break;
        }
        return DefWindowProcW(w,msg,wp,lp);
    }

public:
    Entry()=default;
    Entry(const Entry&)=delete;
    ~Entry() { reset(); }
    HWND handle() const { return window_; }
    void setPalette(const Palette& value) {
        palette_=value;
        if (button_) InvalidateRect(button_,nullptr,FALSE);
    }
    void reset() {
        motion_.reset();
        if (window_) DestroyWindow(window_);
        button_=window_=client_=nullptr;
    }
    bool place(HWND manager,UINT message,const Frame& frame,bool selected,Paint paint) {
        if (!frame.valid()) { reset(); return false; }
        if (client_!=frame.client) reset();
        POINT origin{};
        if (!ClientToScreen(frame.client,&origin)) return false;
        auto area=frame.entry;
        OffsetRect(&area,origin.x,origin.y);
        const auto w=area.right-area.left,h=area.bottom-area.top;
        const bool changed=selected_!=selected || dpi_!=frame.dpi;
        manager_=manager; message_=message; paint_=paint; dpi_=frame.dpi; selected_=selected;
        const auto caption=selected ? L"Back to Discord" : L"BetterPhoenix";
        if (!window_) {
            WNDCLASSW c{};
            c.hInstance=GetModuleHandleW(nullptr); c.lpfnWndProc=dispatch;
            c.lpszClassName=L"BetterPhoenix.SettingsEntry";
            c.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            if (!RegisterClassW(&c) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return false;
            client_=frame.client;
            window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,c.lpszClassName,L"BetterPhoenix",
                WS_POPUP|WS_CLIPCHILDREN,area.left,area.top,w,h,client_,nullptr,c.hInstance,this);
            if (!window_) return false;
            button_=CreateWindowExW(0,L"BUTTON",caption,WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,
                0,0,w,h,window_,reinterpret_cast<HMENU>(1),c.hInstance,nullptr);
            if (!button_) { reset(); return false; }
        }
        RECT now{};
        if (!GetWindowRect(window_,&now) || !EqualRect(&now,&area) || !IsWindowVisible(window_) || changed) {
            if (!SetWindowPos(window_,aboveClient(client_,window_),area.left,area.top,w,h,
                SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOOWNERZORDER)) { reset(); return false; }
            const auto radius=MulDiv(13,static_cast<int>(dpi_),96);
            const auto region=CreateRoundRectRgn(0,0,w+1,h+1,radius,radius);
            if (region && !SetWindowRgn(window_,region,TRUE)) DeleteObject(region);
            MoveWindow(button_,0,0,w,h,TRUE);
            SetWindowTextW(button_,caption);
            InvalidateRect(button_,nullptr,TRUE);
            motion_.follow(window_,client_,{area.left,area.top},origin);
        }
        return true;
    }
};
} // namespace bp::settings
