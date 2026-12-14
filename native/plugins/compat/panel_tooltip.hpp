// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion.hpp"
#include "client_layer.hpp"
#include "panel_occlusion.hpp"
#include <algorithm>
#include <string>
#include <windows.h>
#include <commctrl.h>

namespace bp::compat::panel {
struct Hint {
    RECT area{};
    std::wstring text;
    std::string side, style;
    bool fixed = false, delayed = false;
    DWORD foreground{}, background{};
    bool range=false;
};

// An owned, click-through window, painted only when the content changes.
// Delayed titles use the worker's existing idle tick. No extra polling.
class Tooltip {
    HWND window{};
    LayerMotion placement;
    LayerOcclusion occlusion_;
    display::ClientLayer display_;
    HBITMAP bitmap{};
    DWORD* pixels{};
    RECT bounds{};
    HFONT font{};
    Hint shown;
    POINT origin{},clientOrigin{};
    UINT dpi{};
    ULONGLONG due{};
    bool dirty{};
    static constexpr UINT format = DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS;

    static COLORREF rgb(DWORD argb) {
        return RGB((argb>>16)&255,(argb>>8)&255,argb&255);
    }
    COLORREF background() const {
        if ((shown.background>>24)==255) return rgb(shown.background);
        if (shown.style=="info") return RGB(66,80,198);
        if (shown.style=="success") return RGB(27,116,76);
        if (shown.style=="warn") return RGB(144,86,16);
        if (shown.style=="danger") return RGB(180,45,53);
        return RGB(24,24,28);
    }
    int px(int value) const { return MulDiv(value,static_cast<int>(dpi),96); }
    void paint(HDC dc) const {
        RECT r{0,0,measured.cx,measured.cy};
        SetDCBrushColor(dc,background());
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        InflateRect(&r,-px(10),-px(7));
        auto previous=SelectObject(dc,font);
        SetTextColor(dc,(shown.foreground>>24)==255 ? rgb(shown.foreground) : RGB(249,249,251));
        SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,shown.text.c_str(),-1,&r,format);
        SelectObject(dc,previous);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
        auto& self=*reinterpret_cast<Tooltip*>(data);
        if (msg==WM_NCHITTEST) return HTTRANSPARENT;
        if (msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg==WM_ERASEBKGND) return 1;
        if (msg==WM_PRINTCLIENT) { self.paint(reinterpret_cast<HDC>(wp)); return 0; }
        if (msg==WM_PAINT) {
            PAINTSTRUCT ps{};
            BeginPaint(w,&ps);
            EndPaint(w,&ps);
            return 0;
        }
        if (msg==WM_NCDESTROY) {
            self.display_.close();
            RemovePropW(w,display::tooltipKey);
            RemoveWindowSubclass(w,proc,id);
            self.window=nullptr;
        }
        return DefSubclassProc(w,msg,wp,lp);
    }
    SIZE measured{};
    bool rasterize(bool resized) {
        const auto [width,height]=measured;
        if (width<1 || height<1 || width>2048 || height>2048) return false;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        HDC dc=CreateCompatibleDC(nullptr);
        if (!dc) return false;
        if (resized && bitmap) {
            DeleteObject(bitmap);
            bitmap=nullptr;
            pixels=nullptr;
        }
        void* bits=pixels;
        if (!bitmap) bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        const auto previous=bitmap ? SelectObject(dc,bitmap) : nullptr;
        const int radius=px(12);
        const auto shape=CreateRoundRectRgn(0,0,width+1,height+1,radius,radius);
        bool ok=false;
        if (bits && previous && previous!=HGDI_ERROR && shape && SelectClipRgn(dc,shape)!=ERROR) {
            pixels=static_cast<DWORD*>(bits);
            const size_t count=size_t(width)*height;
            std::fill_n(pixels,count,0u);
            paint(dc);
            SelectClipRgn(dc,nullptr);
            if (GdiFlush()) {
                // Black is a valid CSS color. Only the actual rounded
                // corners are transparent, regardless of the text color.
                for (LONG y=0;y<height;++y) for (LONG x=0;x<width;++x)
                    if ((x>=radius && x<width-radius) || (y>=radius && y<height-radius) ||
                        PtInRegion(shape,x,y)) pixels[y*width+x]|=0xff000000;
                POINT zero{};
                BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                ok=UpdateLayeredWindow(window,nullptr,nullptr,&measured,dc,&zero,0,&blend,ULW_ALPHA)!=FALSE;
            }
        }
        if (shape) DeleteObject(shape);
        if (previous && previous!=HGDI_ERROR) SelectObject(dc,previous);
        DeleteDC(dc);
        dirty=ok;
        return ok;
    }
    bool create(HWND owner,HWND client) {
        font=CreateFontW(-px(14),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if (!font) return false;
        window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
            L"Static",shown.text.c_str(),WS_POPUP,0,0,0,0,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!window || !SetWindowSubclass(window,proc,1,reinterpret_cast<DWORD_PTR>(this)) ||
            !SetPropW(window,display::tooltipKey,client)) return false;
        return redraw();
    }
    bool redraw() {
        HDC dc=GetDC(window);
        if (!dc) return false;
        const auto previous=SelectObject(dc,font);
        RECT box{0,0,px(300),0};
        DrawTextW(dc,shown.text.c_str(),-1,&box,DT_WORDBREAK|DT_NOPREFIX|DT_CALCRECT);
        SelectObject(dc,previous);
        ReleaseDC(window,dc);
        const LONG width=std::min<LONG>(box.right,px(300))+px(20);
        const LONG height=std::min<LONG>(box.bottom,px(156))+px(14);
        const bool resized=width!=measured.cx || height!=measured.cy;
        measured={width,height};
        return rasterize(resized);
    }
    bool place(HWND client,POINT from) {
        const auto [width,height]=measured;
        RECT a=shown.area;
        OffsetRect(&a,origin.x,origin.y);
        const auto gap=px(7);
        LONG x=(a.left+a.right-width)/2, y=(a.top+a.bottom-height)/2;
        const bool horizontal=shown.side=="left" || shown.side=="right";
        const bool before=shown.side=="left" || shown.side=="top";
        const LONG nearEdge=horizontal ? a.left-gap-width : a.top-gap-height;
        const LONG farEdge=horizontal ? a.right+gap : a.bottom+gap;
        auto& pos=horizontal ? x : y;
        pos=before ? nearEdge : farEdge;
        MONITORINFO info{sizeof(info)};
        if (GetMonitorInfoW(MonitorFromRect(&a,MONITOR_DEFAULTTONULL),&info)) {
            const auto& r=info.rcWork;
            if (!shown.fixed) {
                if (before && pos<(horizontal?r.left:r.top)) pos=farEdge;
                if (!before && pos+(horizontal?width:height)>(horizontal?r.right:r.bottom)) pos=nearEdge;
            }
            x=std::clamp(x,r.left,std::max(r.left,r.right-width));
            y=std::clamp(y,r.top,std::max(r.top,r.bottom-height));
        }
        bounds={x-from.x,y-from.y,x-from.x+width,y-from.y+height};
        POINT to{x,y};
        if (!LayerMotion::rebase(client,from,to)) return false;
        if ((!IsWindowVisible(window) || placement.moved(to)) &&
            !SetWindowPos(window,HWND_TOP,to.x,to.y,0,0,SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOOWNERZORDER))
            return false;
        placement.follow(window,client,to,from);
        return true;
    }
    void release() {
        placement.reset();
        occlusion_.destroyed();
        if (window) DestroyWindow(window);
        if (bitmap) DeleteObject(bitmap);
        bitmap=nullptr;
        pixels=nullptr;
        window=nullptr;
        if (font) DeleteObject(font);
        font=nullptr;
    }
public:
    bool yieldToNative(Popovers menus) {
        if (!window) return true;
        menus.focusedRow={};
        if (!occlusion_.apply(window,bounds,menus)) return false;
        display_.present(pixels,bounds,occlusion_.cutouts(),dirty);
        dirty=false;
        return true;
    }
    Tooltip() = default;
    Tooltip(const Tooltip&)=delete;
    Tooltip& operator=(const Tooltip&)=delete;
    ~Tooltip() { release(); }
    void close() { release(); shown={}; }
    void update(HWND owner,POINT target,const Hint& next,HWND client,POINT from,SIZE view) {
        if (next.text.empty()) { if (!shown.text.empty()) close(); return; }
        const auto now=GetTickCount64();
        const bool content=shown.text!=next.text || shown.foreground!=next.foreground ||
            shown.background!=next.background;
        if (shown.range!=next.range || shown.delayed!=next.delayed || shown.side!=next.side ||
            shown.style!=next.style ||
            shown.fixed!=next.fixed || (content && next.delayed)) {
            release();
            shown=next;
            // Brief crossings never need an HWND. Reuse the worker's next
            // normal tick. Changes within one range do not restart the delay.
            due=now+(next.delayed ? 450 : next.range ? 40 : 0);
        } else if (content) {
            shown=next;
            if (window && (!SetWindowTextW(window,shown.text.c_str()) || !redraw())) { close(); return; }
        }
        if (now<due) return;
        const auto scale=GetDpiForWindow(owner);
        // Replacing the input window also destroys its owned tooltip.
        if (!window && font) release();
        if (window && (dpi!=scale || GetWindow(window,GW_OWNER)!=owner ||
            GetPropW(window,display::tooltipKey)!=client)) release();
        if (content || !window || origin.x!=target.x || origin.y!=target.y ||
            clientOrigin.x!=from.x || clientOrigin.y!=from.y || !EqualRect(&shown.area,&next.area)) {
            shown.area=next.area;
            origin=target;
            clientOrigin=from;
            dpi=scale?scale:96;
            if ((!window && !create(owner,client)) || !place(client,from)) { close(); return; }
        }
        // A client visual would crop a label that crosses the window edge.
        if (bounds.left<0 || bounds.top<0 || bounds.right>view.cx || bounds.bottom>view.cy)
            display_.reset(window);
        else
            display_.prepare(window,client,size_t(measured.cx)*measured.cy*4,true,false);
    }
};
} // namespace bp::compat::panel
