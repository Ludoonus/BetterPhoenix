// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion.hpp"
#include "account_stack.hpp"
#include "../visual_state.hpp"
#include "client_layer.hpp"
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
    PanelStack slots_;
    LayerOcclusion occlusion_;
    display::ClientLayer display_;
    RECT bounds_{};
    std::vector<uint8_t> frame_;
    bool dirty_{},frameChanged_{};

    void destroy() {
        hide();
        occlusion_.destroyed();
        std::vector<uint8_t>().swap(frame_);
        if (window_) {
            RemovePropW(window_,display::toastKey);
            DestroyWindow(window_);
        }
        window_=nullptr;
    }

    bool ensureWindow(bool top) {
        if (!window_) {
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
                L"STATIC",top ? L"BetterPhoenix.Toast.Top" : L"BetterPhoenix.Toast.Bottom",
                WS_POPUP|WS_DISABLED,0,0,0,0,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_) return false;
        }
        return true;
    }
    bool upload(POINT target) {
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
            std::memcpy(bits,frame_.data(),frame_.size());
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
    void hide(bool keepOrder=false) {
        if (!keepOrder) slots_.reset();
        placement_.reset();
        if (window_ && IsWindowVisible(window_)) ShowWindow(window_,SW_HIDE);
        display_.reset(window_);
    }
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
    bool yieldToNative(Popovers menus) {
        if (!window_ || !IsWindowVisible(window_)) return true;
        menus.focusedRow={};
        if (!occlusion_.apply(window_,bounds_,menus)) return false;
        display_.present(frame_.data(),bounds_,occlusion_.cutouts(),frameChanged_);
        frameChanged_=false;
        return true;
    }
    VisualState visuals(HWND client) const {
        return visibleLayer(window_,client,display::toastKey,display_.active());
    }
    bool active() const { return !JS_IsUndefined(root_); }
    bool update(JSContext* ctx, HWND client, POINT origin, int w, int h, JSValue css, bool top,
                HWND notify, UINT layoutMessage) {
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
            // Both paths display exactly the same rows. Retain only the visible
            // stack for menu changes, reconnection and movement without repaint.
            if (height_==drawn) frame_=std::move(pixels);
            else {
                const auto row=static_cast<size_t>(width_)*4;
                const auto first=pixels.data()+(top ? 0 : drawn-height_)*row;
                frame_.assign(first,first+height_*row);
            }
            frameChanged_=true;
        }
        if (!ensureWindow(top)) return false;
        const LONG inset=std::min<LONG>(PanelStack::toastInset,h-height_);
        RECT lane{0,0,w,h-inset};
        const auto edge=top ? PanelStack::Slot::toastTop : PanelStack::Slot::toastBottom;
        if (!slots_.reserve(window_,client,notify,layoutMessage,height_,lane,edge)) {
            // The first stacks keep their place when space is tight. Cache
            // this one until it fits again or the plugin's timeout expires.
            hide(true);
            return true;
        }
        POINT target{origin.x+(w-width_)/2,origin.y+(top ? lane.top+inset : lane.bottom-height_)};
        if (!LayerMotion::rebase(client,origin,target) || (frameChanged_ && !upload(target)) ||
            !placeLayer(window_,client,target,!frameChanged_ && placement_.moved(target),false,true)) {
            destroy();
            return false;
        }
        const LONG left=target.x-origin.x, y=target.y-origin.y;
        bounds_={left,y,left+width_,y+height_};
        // Keep the passive fallback bitmap up to date. Only cloak it after
        // the compositor has acknowledged its first frame.
        display_.prepare(window_,client,frame_.size(),true,false);
        placement_.follow(window_,client,target,origin,{w,h},top ? LayerMotion::Edge::topCenter : LayerMotion::Edge::bottomCenter);
        slots_.presented();
        return true;
    }
};
} // namespace bp::compat::panel
