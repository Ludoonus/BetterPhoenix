// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_paint.hpp"

namespace bp::compat::panel {
inline bool placeLayer(HWND overlay, HWND client, POINT target, bool moved, bool keyboard, bool passive=false) {
    // Keep sibling layers together without reordering them on every tick.
    // Input routing looks up LayerClient. A passive window may share the
    // z-order group but must never be mistaken for a keyboard or mouse target.
    const auto key=passive ? L"BetterPhoenix.ToastClient" : L"BetterPhoenix.LayerClient";
    if (GetPropW(overlay,key)!=client && !SetPropW(overlay,key,client)) return false;
    HWND before = GetWindow(client, GW_HWNDPREV);
    HWND sibling = before;
    for (unsigned n = 0; sibling && sibling != overlay && n < 64; ++n) {
        if (GetPropW(sibling,L"BetterPhoenix.LayerClient")!=client &&
            GetPropW(sibling,L"BetterPhoenix.ToastClient")!=client) break;
        sibling = GetWindow(sibling, GW_HWNDPREV);
    }
    const bool reorder = sibling != overlay && !(keyboard && GetForegroundWindow()==overlay);
    if (!reorder && !moved && IsWindowVisible(overlay)) return true;
    if (!before || (GetWindowLongPtrW(before, GWL_EXSTYLE) & WS_EX_TOPMOST)) before = HWND_TOP;
    const UINT flags = SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSIZE |
        (reorder ? 0u : SWP_NOZORDER);
    if (!SetWindowPos(overlay, before, target.x, target.y, 0, 0, flags)) return false;
    return true;
}

// Passive feedback has its own bitmap, so showing a toast neither moves an
// account panel nor captures clicks. A worker can have one stack per edge.
class ToastLayer {
    HWND window_{};
    JSValue root_=JS_UNDEFINED, renderer_=JS_UNDEFINED;
    int width_{}, height_{}, viewportHeight_{};
    POINT last_{};
    bool dirty_{};

    void destroy() {
        if (window_) {
            RemovePropW(window_,L"BetterPhoenix.ToastClient");
            DestroyWindow(window_);
        }
        window_=nullptr;
    }

    bool upload(POINT target, const std::vector<uint8_t>& image, int h, bool top) {
        if (!window_) {
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
                L"STATIC",top ? L"BetterPhoenix.Toast.Top" : L"BetterPhoenix.Toast.Bottom",
                WS_POPUP|WS_DISABLED,0,0,0,0,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_) return false;
        }
        HDC dc=CreateCompatibleDC(nullptr);
        if (!dc) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width_;
        info.bmiHeader.biHeight=-height_;
        info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;
        void* bits{};
        auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        bool ok=false;
        if (bitmap && bits) {
            const auto row=static_cast<size_t>(width_)*4;
            std::memcpy(bits,image.data()+(top ? 0 : h-height_)*row,height_*row);
            auto previous=SelectObject(dc,bitmap);
            if (previous && previous!=HGDI_ERROR) {
                POINT origin{};
                SIZE size{width_,height_};
                BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                ok=UpdateLayeredWindow(window_,nullptr,&target,&size,dc,&origin,0,&blend,ULW_ALPHA)!=FALSE;
                SelectObject(dc,previous);
            }
        }
        if (bitmap) DeleteObject(bitmap);
        DeleteDC(dc);
        return ok;
    }
public:
    ToastLayer()=default;
    ToastLayer(const ToastLayer&)=delete;
    ToastLayer& operator=(const ToastLayer&)=delete;
    ~ToastLayer() { destroy(); }
    void hide() { if (window_) ShowWindow(window_,SW_HIDE); }
    void invalidate() { dirty_=true; }
    void reset(JSContext* ctx) {
        destroy();
        JS_FreeValue(ctx,root_);
        JS_FreeValue(ctx,renderer_);
        root_=renderer_=JS_UNDEFINED;
    }
    void change(JSContext* ctx, JSValueConst root) {
        JS_FreeValue(ctx,root_);
        root_=JS_DupValue(ctx,root);
        dirty_=true;
    }
    bool active() const { return !JS_IsUndefined(root_); }
    bool update(JSContext* ctx, HWND client, POINT origin, int w, int h, JSValue css, bool top) {
        if (!JS_IsObject(root_)) { reset(ctx); return true; }
        if (w<48 || h<48) { hide(); return true; }
        const int available=std::min(480,w-16);
        const bool refresh=dirty_ || !window_ || available!=width_ || viewportHeight_!=h;
        std::vector<uint8_t> pixels;
        int drawn{};
        if (refresh) {
            dirty_=false;
            if (JS_IsUndefined(renderer_)) renderer_=createLayout(ctx,"<toast-layout>");
            Value snapshot(ctx,JS_DupValue(ctx,root_));
            std::vector<HitArea> ignored;
            if (!JS_IsObject(renderer_) || !paint(ctx,renderer_,available,nullptr,pixels,width_,drawn,
                ignored,css,false,nullptr,nullptr,nullptr,snapshot.v) || width_!=available ||
                pixels.size()!=static_cast<size_t>(width_)*drawn*4) {
                destroy();
                return false;
            }
            height_=std::min(drawn,h);
            viewportHeight_=h;
        }
        const int inset=std::min(40,h-height_);
        POINT target{origin.x+(w-width_)/2,origin.y+(top ? inset : h-inset-height_)};
        if ((refresh && !upload(target,pixels,drawn,top)) ||
            !placeLayer(window_,client,target,last_.x!=target.x || last_.y!=target.y,false,true)) {
            destroy();
            return false;
        }
        last_=target;
        return true;
    }
};
} // namespace bp::compat::panel
