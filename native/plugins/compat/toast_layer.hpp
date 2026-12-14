// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion.hpp"
#include "panel_occlusion.hpp"
#include "panel_paint.hpp"

#include "layer_placement.hpp"

namespace bp::compat::panel {
// Passive feedback has its own bitmap, so showing a toast neither moves an
// account panel nor captures clicks. A worker can have one stack per edge.
class ToastLayer {
    HWND window_{};
    JSValue root_=JS_UNDEFINED, renderer_=JS_UNDEFINED;
    int width_{}, height_{}, viewportHeight_{};
    LayerMotion placement_;
    LayerOcclusion occlusion_;
    bool dirty_{};

    void destroy() {
        placement_.reset();
        occlusion_.destroyed();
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
    void hide() { placement_.reset(); if (window_) ShowWindow(window_,SW_HIDE); }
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
    bool yieldToNative(HWND client,const Popovers& menus) {
        return occlusion_.applyAtWindow(window_,client,menus);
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
        if (!LayerMotion::rebase(client,origin,target) || (refresh && !upload(target,pixels,drawn,top)) ||
            !placeLayer(window_,client,target,!refresh && placement_.moved(target),false,true)) {
            destroy();
            return false;
        }
        placement_.follow(window_,client,target,origin,{w,h},top ? LayerMotion::Edge::topCenter : LayerMotion::Edge::bottomCenter);
        return true;
    }
};
} // namespace bp::compat::panel
