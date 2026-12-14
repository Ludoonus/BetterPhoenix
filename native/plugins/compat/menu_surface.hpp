// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "client_layer.hpp"
#include "layer_motion.hpp"
#include "panel_occlusion.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace bp::compat::panel {
// The input HWND holds focus and capture for the entire menu lifetime. In a
// connected session a click-through, owned bitmap is available until the first
// client commit and whenever a submenu extends beyond the client rectangle.
class MenuSurface {
    HWND image_{};
    display::ClientLayer display_;
    LayerMotion inputMotion_,imageMotion_;
    LayerOcclusion inputCuts_,imageCuts_;
    RECT bounds_{};
    HRGN shape_{};
    bool shapeChanged_{},frameChanged_{};

    // A no-redirection input window has no alpha channel of its own. Match the
    // nontransparent pixels of the original menu, including submenu gaps.
    bool shape(const uint8_t* pixels,int width,int height) {
        std::vector<RECT> spans;
        RECT cover{};
        for (int y=0;y<height;++y) {
            const auto* row=pixels+size_t(y)*width*4;
            int x=0;
            while (x<width) {
                while (x<width && !row[4*x+3]) ++x;
                const int start=x;
                while (x<width && row[4*x+3]) ++x;
                if (start==x) break;
                // Bound both the temporary storage and the Windows region.
                if (spans.size()>=65536) return false;
                spans.push_back({start,y,x,y+1});
                UnionRect(&cover,&cover,&spans.back());
            }
        }
        HRGN next{};
        if (spans.empty()) {
            next=CreateRectRgn(0,0,0,0);
            if (!next) return false;
        } else if (spans.size()!=size_t(height) || std::any_of(spans.begin(),spans.end(),
                   [width](RECT r){ return r.left!=0 || r.right!=width; })) {
            const DWORD length=DWORD(spans.size()*sizeof(RECT));
            const DWORD bytes=sizeof(RGNDATAHEADER)+length;
            auto buffer=std::make_unique<BYTE[]>(bytes);
            auto* data=reinterpret_cast<RGNDATA*>(buffer.get());
            data->rdh={sizeof(RGNDATAHEADER),RDH_RECTANGLES,DWORD(spans.size()),length,cover};
            std::memcpy(data->Buffer,spans.data(),length);
            next=ExtCreateRegion(nullptr,bytes,data);
            if (!next) return false;
        }
        if (shape_ && next && EqualRgn(shape_,next)) {
            DeleteObject(next);
        } else if (shape_ || next) {
            if (shape_) DeleteObject(shape_);
            shape_=next;
            shapeChanged_=true;
        }
        return true;
    }

    static bool upload(HWND window,const uint8_t* pixels,int w,int h,POINT target) {
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        HDC dc=CreateCompatibleDC(nullptr);
        if (!dc) return false;
        void* bits{};
        const auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        bool ok=false;
        if (bitmap && bits) {
            const auto previous=SelectObject(dc,bitmap);
            if (previous && previous!=HGDI_ERROR) {
                std::memcpy(bits,pixels,size_t(w)*h*4);
                SIZE size{w,h};
                POINT source{};
                BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                ok=UpdateLayeredWindow(window,nullptr,&target,&size,dc,&source,0,&blend,ULW_ALPHA)!=FALSE;
                SelectObject(dc,previous);
            }
        }
        if (bitmap) DeleteObject(bitmap);
        DeleteDC(dc);
        return ok;
    }

public:
    MenuSurface()=default;
    MenuSurface(const MenuSurface&)=delete;
    MenuSurface& operator=(const MenuSurface&)=delete;
    ~MenuSurface() { reset(); }

    void reset() {
        inputMotion_.reset();
        imageMotion_.reset();
        if (image_) {
            ShowWindow(image_,SW_HIDE);
            display_.reset(image_);
            RemovePropW(image_,display::menuKey);
            DestroyWindow(image_);
            image_=nullptr;
        }
        if (shape_) DeleteObject(shape_);
        shape_=nullptr;
        shapeChanged_=frameChanged_=false;
        inputCuts_.destroyed();
        imageCuts_.destroyed();
        bounds_={};
    }

    bool begin(HWND input,HWND client) {
        if (!(GetWindowLongPtrW(input,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)) return true;
        image_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
            L"Static",L"",WS_POPUP|WS_DISABLED,0,0,0,0,input,nullptr,GetModuleHandleW(nullptr),nullptr);
        return image_ && SetPropW(image_,display::menuKey,client);
    }

    bool covered(POINT point) const { return inputCuts_.contains(point); }
    bool accepts(POINT point) const {
        return point.x>=0 && point.y>=0 && point.x<bounds_.right-bounds_.left &&
            point.y<bounds_.bottom-bounds_.top && !covered(point) &&
            (!shape_ || PtInRegion(shape_,point.x,point.y));
    }

    bool place(HWND input,HWND client,POINT origin,POINT target,int width,int height,
               const std::vector<uint8_t>& pixels,bool repaint) {
        if (width<=0 || height<=0 || width>2048 || height>2048 ||
            pixels.size()!=size_t(width)*height*4) return false;
        const LONG x=target.x-origin.x,y=target.y-origin.y;
        RECT next{x,y,x+width,y+height};
        if (!repaint && EqualRect(&next,&bounds_)) return true;
        if (image_ && repaint && !shape(pixels.data(),width,height)) return false;
        if (!LayerMotion::rebase(client,origin,target)) return false;
        constexpr UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOZORDER;
        const HWND bitmap=image_ ? image_ : input;
        if (repaint) {
            if (!upload(bitmap,pixels.data(),width,height,target)) return false;
            frameChanged_=true;
        } else if (!SetWindowPos(bitmap,nullptr,target.x,target.y,0,0,flags|SWP_NOSIZE)) return false;
        if (image_) {
            if (!SetWindowPos(input,nullptr,target.x,target.y,width,height,flags)) return false;
            imageMotion_.follow(image_,client,target,origin);
            if (!IsWindowVisible(image_)) ShowWindow(image_,SW_SHOWNOACTIVATE);
        }
        inputMotion_.follow(input,client,target,origin);
        bounds_=next;
        return true;
    }

    bool clip(HWND input,HWND client,Popovers menus,const std::vector<uint8_t>& pixels) {
        menus.focusedRow={};
        if (!inputCuts_.apply(input,bounds_,menus,shape_,shapeChanged_)) return false;
        shapeChanged_=false;
        if (!image_) return true;
        if (!imageCuts_.apply(image_,bounds_,menus)) return false;
        RECT view{};
        if (!client || !GetClientRect(client,&view) || bounds_.left<0 || bounds_.top<0 ||
            bounds_.right>view.right || bounds_.bottom>view.bottom) {
            display_.reset(image_);
        } else {
            display_.prepare(image_,client,pixels.size(),true,false);
            display_.present(pixels.data(),bounds_,inputCuts_.cutouts(),frameChanged_);
        }
        frameChanged_=false;
        return true;
    }
};
} // namespace bp::compat::panel
