// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion.hpp"
#include "visual_endpoint.hpp"
#include "../../visible_order.hpp"

#include <windows.h>
#include <commctrl.h>
#include <functional>
#include <utility>

namespace bp::compat::panel {
// A uniform alpha window keeps the client dim without copying its pixels
// or allocating a client-sized compositing surface in each plugin.
class DialogBackdrop {
    HWND window_{},tint_{};
    HWND panel_{};
    LayerMotion placement_,tintPlacement_;
    std::function<void()> dismiss_;

    // SS_BLACKRECT follows the system shadow color, which can be gray.
    // Use true black to match the premultiplied compositor backdrop.
    static LRESULT CALLBACK paint(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
        if (message==WM_ERASEBKGND) return 1;
        if (message==WM_PAINT) {
            PAINTSTRUCT ps{};
            if (const auto dc=BeginPaint(window,&ps)) {
                FillRect(dc,&ps.rcPaint,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                EndPaint(window,&ps);
            }
            return 0;
        }
        return DefSubclassProc(window,message,w,l);
    }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto& self=*reinterpret_cast<DialogBackdrop*>(data);
        switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr,IDC_ARROW));
            return TRUE;
        case WM_LBUTTONDOWN:
            SetCapture(window);
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture()==window) {
                ReleaseCapture();
                RECT panel{}, client{};
                POINT point{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};
                if (ClientToScreen(window,&point) && GetWindowRect(window,&client) &&
                    GetWindowRect(self.panel_,&panel) && PtInRect(&client,point) && !PtInRect(&panel,point))
                    self.dismiss_();
            }
            return 0;
        }
        return DefSubclassProc(window,message,w,l);
    }
public:
    explicit DialogBackdrop(std::function<void()> dismiss) : dismiss_(std::move(dismiss)) {}
    DialogBackdrop(const DialogBackdrop&)=delete;
    DialogBackdrop& operator=(const DialogBackdrop&)=delete;
    ~DialogBackdrop() { close(); }
    void close() {
        tintPlacement_.reset();
        if (tint_) {
            RemovePropW(tint_,L"BetterPhoenix.DialogClient");
            DestroyWindow(tint_);
            tint_=nullptr;
        }
        placement_.reset();
        if (!window_) return;
        if (GetCapture()==window_) ReleaseCapture();
        RemovePropW(window_,L"BetterPhoenix.DialogClient");
        DestroyWindow(window_);
        window_=nullptr;
        panel_=nullptr;
    }
    bool present(HWND panel,HWND client,POINT origin,int width,int height,bool separate=false,bool composed=false) {
        constexpr DWORD base=WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE;
        if (!window_) {
            window_=CreateWindowExW(base|(separate ? WS_EX_NOREDIRECTIONBITMAP : WS_EX_LAYERED),
                L"Static",L"BetterPhoenix.Backdrop",WS_POPUP|SS_BLACKRECT|SS_NOTIFY,
                0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_ || !SetWindowSubclass(window_,procedure,1,reinterpret_cast<DWORD_PTR>(this)) ||
                (!separate && (!SetWindowSubclass(window_,paint,2,0) ||
                    !SetLayeredWindowAttributes(window_,0,display::dialogShade,LWA_ALPHA)))) {
                close();
                return false;
            }
        }
        panel_=panel;
        const auto place=[&](HWND window,HWND above,LayerMotion& motion) {
            if (GetPropW(window,L"BetterPhoenix.DialogClient")!=client &&
                !SetPropW(window,L"BetterPhoenix.DialogClient",client)) return false;
            RECT old{};
            if (window_order::directlyBehind(above,window) && GetWindowRect(window,&old) &&
                old.left==origin.x && old.top==origin.y && old.right-old.left==width && old.bottom-old.top==height)
                return true;
            if (!SetWindowPos(window,above,origin.x,origin.y,width,height,
                SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)) return false;
            motion.follow(window,client,origin,origin,{width,height},LayerMotion::Edge::fill);
            return true;
        };
        if (!place(window_,panel,placement_)) return false;
        // In the connected path the dismissal window never changes or loses
        // capture. A passive shade is only needed until a frame is committed.
        if (separate && !composed) {
            if (!tint_) {
                tint_=CreateWindowExW(base|WS_EX_LAYERED|WS_EX_TRANSPARENT,L"Static",L"",
                    WS_POPUP|WS_DISABLED|SS_BLACKRECT,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
                if (!tint_ || !SetWindowSubclass(tint_,paint,2,0) ||
                    !SetLayeredWindowAttributes(tint_,0,display::dialogShade,LWA_ALPHA)) return false;
            }
            return place(tint_,window_,tintPlacement_);
        }
        if (tint_ && IsWindowVisible(tint_)) {
            tintPlacement_.reset();
            ShowWindow(tint_,SW_HIDE);
        }
        return true;
    }
};
} // namespace bp::compat::panel
