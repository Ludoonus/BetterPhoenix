// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "client_layer.hpp"
#include "layer_motion.hpp"

namespace bp::compat::panel {
// Keep the keyboard and field owner alive for the entire modal session.
// The owned bitmap is never focusable. Only its pixels switch between the
// desktop and the compositor, including when the renderer disconnects.
class DialogFrame {
    HWND bitmap_{};
    LayerMotion placement_;
    display::ClientLayer output_;
public:
    DialogFrame()=default;
    DialogFrame(const DialogFrame&)=delete;
    DialogFrame& operator=(const DialogFrame&)=delete;
    ~DialogFrame() { close(); }
    bool active() const { return output_.active(); }
    void close() {
        placement_.reset();
        if (!bitmap_) return;
        ShowWindow(bitmap_,SW_HIDE);
        output_.reset(bitmap_);
        RemovePropW(bitmap_,display::dialogKey);
        DestroyWindow(bitmap_);
        bitmap_=nullptr;
    }
    bool present(HWND panel,HWND client,POINT target,POINT origin,SIZE view,RECT bounds,
                 HDC source,const void* pixels,bool upload,const Popovers& cuts) {
        const LONG width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
        if (width<=0 || height<=0 || !source || !pixels) return false;
        if (bitmap_ && (GetWindow(bitmap_,GW_OWNER)!=panel || GetPropW(bitmap_,display::dialogKey)!=client))
            close();
        if (!bitmap_) {
            bitmap_=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TRANSPARENT,
                L"Static",L"",WS_POPUP|WS_DISABLED,0,0,width,height,panel,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!bitmap_ || !SetPropW(bitmap_,display::dialogKey,client)) return false;
            upload=true;
        }
        const bool restored=output_.prepare(bitmap_,client,size_t(width)*height*4,true,false);
        if (upload || restored) {
            POINT zero{};
            SIZE size{width,height};
            BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
            if (!UpdateLayeredWindow(bitmap_,nullptr,&target,&size,source,&zero,0,&blend,ULW_ALPHA)) return false;
        } else if (placement_.moved(target) && !SetWindowPos(bitmap_,nullptr,target.x,target.y,0,0,
                     SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER)) return false;
        placement_.follow(bitmap_,client,target,origin,view,LayerMotion::Edge::center);
        if (!IsWindowVisible(bitmap_)) ShowWindow(bitmap_,SW_SHOWNOACTIVATE);
        output_.present(pixels,bounds,cuts,upload);
        return true;
    }
};
} // namespace bp::compat::panel
