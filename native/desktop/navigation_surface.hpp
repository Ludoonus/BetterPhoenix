// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/client_layer.hpp"
#include "../plugins/compat/layer_motion.hpp"
#include "../plugins/compat/layer_placement.hpp"
#include "navigation_css.hpp"

namespace bp::navigation {
// Keep one premultiplied bitmap for both the disconnected fallback and the
// client compositor. Once acknowledged the fallback is cloaked and idle.
class OutlineSurface {
    compat::panel::LayerMotion placement_;
    compat::panel::display::ClientLayer display_;
    compat::panel::LayerOcclusion occlusion_;
    HWND window_{};
    HBITMAP bitmap_{};
    const void* pixels_{};
    Outline applied_{};
    RECT previous_{};
    unsigned dpi_{};
public:
    ~OutlineSurface() { reset(); }
    void hide() {
        placement_.reset();
        if (window_ && IsWindowVisible(window_)) ShowWindow(window_,SW_HIDE);
        display_.reset(window_);
    }
    void reset() {
        hide();
        if (window_) {
            RemovePropW(window_,compat::panel::display::navigationKey);
            DestroyWindow(window_);
        }
        if (bitmap_) DeleteObject(bitmap_);
        occlusion_.destroyed();
        window_=nullptr;
        bitmap_=nullptr;
        pixels_=nullptr;
        previous_={};
    }
    bool draw(HWND client,const RECT& area,POINT from,Outline style,UINT dpi,compat::panel::Popovers menus={},
              bool field=false) {
        const int w=area.right-area.left,h=area.bottom-area.top;
        const int stroke=MulDiv(static_cast<int>(style.width),static_cast<int>(dpi),96);
        if (!style.active() || stroke<0 || w>4096 || h>512) return false;
        int edge[4]{};
        for (size_t i=0;i<4;++i)
            edge[i]=MulDiv(static_cast<int>(style.edges[i].width),static_cast<int>(dpi),96);
        if (w<=2*stroke+edge[1]+edge[3] || h<=2*stroke+edge[0]+edge[2]) return false;
        if (!window_) {
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
                L"STATIC",field ? L"BetterPhoenix.TextField" : L"BetterPhoenix.CurrentLink",WS_POPUP|WS_DISABLED,0,0,0,0,
                nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_ || !SetPropW(window_,compat::panel::display::navigationKey,client)) {
                reset();
                return false;
            }
        }
        const bool dirty=!bitmap_ || previous_.right-previous_.left!=w || previous_.bottom-previous_.top!=h ||
            applied_!=style || dpi_!=dpi;
        if (dirty) {
            // Premultiplied opaque border and a completely clear interior.
            // The original text and native input bounds stay untouched.
            BITMAPINFO info{};
            info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=w;
            info.bmiHeader.biHeight=-h;
            info.bmiHeader.biPlanes=1;
            info.bmiHeader.biBitCount=32;
            HDC dc=CreateCompatibleDC(nullptr);
            if (!dc) return false;
            void* bits{};
            auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            bool ok=false;
            if (bitmap && bits) {
                const auto ink=[](COLORREF color) -> DWORD {
                    return 0xff000000u | (GetRValue(color)<<16) | (GetGValue(color)<<8) | GetBValue(color);
                };
                const DWORD outline=ink(style.color);
                DWORD colors[4]{};
                for (size_t i=0;i<4;++i) colors[i]=ink(style.edges[i].color);
                auto pixels=static_cast<DWORD*>(bits);
                for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
                    if (x<stroke || y<stroke || x>=w-stroke || y>=h-stroke) {
                        *pixels++=outline;
                        continue;
                    }
                    // Join adjacent colors on the diagonal at each corner.
                    const int depth[]{y-stroke,w-stroke-1-x,h-stroke-1-y,x-stroke};
                    int nearest=-1;
                    for (int i=0;i<4;++i) if (depth[i]<edge[i] &&
                            (nearest<0 || (2*depth[i]+1)*edge[nearest]<(2*depth[nearest]+1)*edge[i]))
                        nearest=i;
                    *pixels++=nearest<0 ? 0 : colors[nearest];
                }
                const auto old=SelectObject(dc,bitmap);
                if (old && old!=HGDI_ERROR) {
                    POINT origin{};
                    SIZE size{w,h};
                    BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                    ok=UpdateLayeredWindow(window_,nullptr,nullptr,&size,dc,&origin,0,&blend,ULW_ALPHA)!=FALSE;
                    SelectObject(dc,old);
                }
            }
            DeleteDC(dc);
            if (!ok) {
                if (bitmap) DeleteObject(bitmap);
                return false;
            }
            if (bitmap_) DeleteObject(bitmap_);
            bitmap_=bitmap;
            pixels_=bits;
            previous_=area;
            applied_=style;
            dpi_=dpi;
        }
        const LONG x=area.left-from.x,y=area.top-from.y;
        POINT to{area.left,area.top};
        if (!compat::panel::LayerMotion::rebase(client,from,to)) return false;
        const RECT slot{x,y,x+w,y+h};
        menus.focusedRow={};
        if (!occlusion_.apply(window_,slot,menus)) return false;
        if (!display_.active() &&
            !compat::panel::placeLayer(window_,client,to,placement_.moved(to),false,true)) return false;
        // Movement alone does not change this rectangle or publish pixels.
        if (display_.prepare(window_,client,size_t(w)*h*sizeof(DWORD),w<=2048,false) &&
            !compat::panel::placeLayer(window_,client,to,true,false,true)) return false;
        display_.present(pixels_,slot,occlusion_.cutouts(),dirty);
        if (display_.active()) placement_.reset();
        else placement_.follow(window_,client,to,from);
        return true;
    }
};
} // namespace bp::navigation
