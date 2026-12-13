// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion.hpp"

#include <windows.h>
#include <commctrl.h>
#include <functional>
#include <utility>

namespace bp::compat::panel {
// A uniform alpha window keeps the client dim without copying its pixels
// or allocating a client-sized compositing surface in each plugin.
class DialogBackdrop {
    HWND window_{};
    HWND panel_{};
    LayerMotion placement_;
    std::function<void()> dismiss_;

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
        placement_.reset();
        if (!window_) return;
        if (GetCapture()==window_) ReleaseCapture();
        RemovePropW(window_,L"BetterPhoenix.DialogClient");
        DestroyWindow(window_);
        window_=nullptr;
        panel_=nullptr;
    }
    bool present(HWND panel, HWND client, POINT origin, int width, int height) {
        if (!window_) {
            window_=CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                L"Static", L"BetterPhoenix.Backdrop", WS_POPUP | SS_BLACKRECT | SS_NOTIFY,
                0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_ || !SetWindowSubclass(window_,procedure,1,reinterpret_cast<DWORD_PTR>(this)) ||
                !SetLayeredWindowAttributes(window_,0,135,LWA_ALPHA)) {
                close();
                return false;
            }
        }
        panel_=panel;
        if (GetPropW(window_,L"BetterPhoenix.DialogClient")!=client &&
            !SetPropW(window_,L"BetterPhoenix.DialogClient",client)) return false;
        RECT old{};
        if (GetWindow(panel,GW_HWNDNEXT)==window_ && IsWindowVisible(window_) && GetWindowRect(window_,&old) &&
            old.left==origin.x && old.top==origin.y && old.right-old.left==width && old.bottom-old.top==height)
            return true;
        if (!SetWindowPos(window_,panel,origin.x,origin.y,width,height,
            SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)) return false;
        placement_.follow(window_,client,origin,origin,{width,height},LayerMotion::Edge::fill);
        return true;
    }
};
} // namespace bp::compat::panel
