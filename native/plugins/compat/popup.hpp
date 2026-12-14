// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "menu_surface.hpp"
#include "panel_paint.hpp"
#include <commctrl.h>
#include <functional>

namespace bp::compat::panel {

// One focus owner per active menu. Events wait for the worker
// tick so a plugin callback cannot run recursively inside a window procedure.
class Popup {
    static constexpr int columnWidth = 240;
    struct Input { POINT point; const char* type; uint32_t range; };
    std::function<void(bool)> requestFrame_;
    HWND window_ = nullptr;
    JSValue layout_ = JS_UNDEFINED;
    POINT localAnchor_{},offset_{};
    MenuSurface surface_;
    HWND client_{};
    int dpi_=96;
    std::vector<Input> input_;
    std::vector<HitArea> areas_;
    uint32_t activeRange_ = 0;
    std::vector<uint8_t> frame_;
    int width_ = 0, height_ = 0;
    int pressed_ = -1;
    bool dismiss_ = false, requested_ = false, local_ = false;
    HWND foreground_ = nullptr, returnFocus_ = nullptr;

    bool accepts(POINT pt) const {
        return pt.x<width_ && pt.y<height_ && surface_.accepts(pt) && !frame_.empty() &&
            frame_[(size_t(pt.y)*width_+pt.x)*4+3]!=0;
    }
    int hit(POINT pt) const {
        if (!accepts(pt)) return -1;
        for (int i = static_cast<int>(areas_.size())-1; i >= 0; --i)
            if (PtInRect(&areas_[i], pt)) return i;
        return -1;
    }
    void queue(POINT pt, const char* type, uint32_t range = 0) {
        if (input_.size() >= 32) return;
        input_.push_back({pt,type,range});
        requestFrame_(!strcmp(type,"drag"));
    }
    static LRESULT CALLBACK proc(HWND window, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
        auto& self = *reinterpret_cast<Popup*>(data);
        POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        switch (msg) {
        case WM_NCHITTEST:
            return ScreenToClient(window,&pt) && self.accepts(pt) ? HTCLIENT : HTTRANSPARENT;
        case WM_PRINTCLIENT: {
            if (self.frame_.empty()) return 0;
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = self.width_;
            info.bmiHeader.biHeight = -self.height_;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            SetDIBitsToDevice(reinterpret_cast<HDC>(wp),0,0,self.width_,self.height_,0,0,0,self.height_,
                              self.frame_.data(),&info,DIB_RGB_COLORS);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (self.surface_.covered(pt)) return 0;
            if ((wp & MK_LBUTTON) && self.activeRange_) {
                if (!self.input_.empty() && !strcmp(self.input_.back().type, "drag")) self.input_.pop_back();
                self.queue(pt,"drag",self.activeRange_);
                return 0;
            }
            if (!self.input_.empty() && !strcmp(self.input_.back().type, "hover")) self.input_.pop_back();
            self.queue(pt, "hover");
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE: self.queue({-1,-1}, "hover"); return 0;
        case WM_LBUTTONDOWN:
            self.pressed_ = self.hit(pt);
            self.activeRange_ = self.pressed_ >= 0 ? self.areas_[self.pressed_].rangeId : 0;
            if (self.pressed_ >= 0) SetCapture(window);
            return 0;
        case WM_LBUTTONUP:
            if (self.pressed_ >= 0 && !self.surface_.covered(pt) &&
                (self.activeRange_ || self.pressed_ == self.hit(pt)))
                self.queue(pt,"click",self.activeRange_);
            self.activeRange_ = 0;
            if (GetCapture()==window) ReleaseCapture();
            self.pressed_ = -1;
            return 0;
        case WM_CAPTURECHANGED:
            if (self.activeRange_ && !self.input_.empty() && self.input_.back().range == self.activeRange_ &&
                !strcmp(self.input_.back().type,"drag")) self.input_.pop_back();
            self.activeRange_ = 0;
            self.pressed_ = -1;
            return 0;
        case WM_CLOSE: case WM_KILLFOCUS: case WM_CANCELMODE: case WM_RBUTTONUP:
            self.dismiss_ = true; self.requestFrame_(false); return 0;
        case WM_KEYDOWN:
            switch (wp) {
            case VK_ESCAPE: self.dismiss_ = true; self.requestFrame_(false); break;
            case VK_UP: self.queue({}, "up"); break;
            case VK_DOWN: self.queue({}, "down"); break;
            case VK_LEFT: self.queue({}, "left"); break;
            case VK_RIGHT: self.queue({}, "right"); break;
            case VK_SPACE: case VK_RETURN: self.queue({}, "enter"); break;
            }
            return 0;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        case WM_NCDESTROY: RemoveWindowSubclass(window, proc, id); break;
        }
        return DefSubclassProc(window,msg,wp,lp);
    }

    LONG columnPixels() const { return MulDiv(columnWidth,dpi_,96); }
    bool place(HWND client,POINT origin,POINT anchor,bool repaint) {
        POINT target=anchor;
        if (!local_) {
            MONITORINFO monitor{sizeof(monitor)};
            if (!GetMonitorInfoW(MonitorFromPoint(target,MONITOR_DEFAULTTONEAREST),&monitor)) return false;
            const auto& r=monitor.rcWork;
            if (width_>r.right-r.left || height_>r.bottom-r.top) return false;
            if (target.x+columnPixels()>r.right) target.x-=columnPixels();
            target.x-=(std::max)(0L,offset_.x);
            target.y-=(std::max)(0L,offset_.y);
            target.x=std::clamp(target.x,r.left,r.right-width_);
            target.y=std::clamp(target.y,r.top,r.bottom-height_);
        }
        return surface_.place(window_,client,origin,target,width_,height_,frame_,repaint);
    }

    bool present(HWND parent,HWND client,bool connected) {
        POINT origin{},anchor=localAnchor_;
        if (!ClientToScreen(client,&origin) || !ClientToScreen(parent,&anchor)) return false;
        const bool opening=!window_;
        if (opening) {
            const auto style=connected ? WS_EX_NOREDIRECTIONBITMAP : WS_EX_LAYERED;
            window_=CreateWindowExW(style|WS_EX_TOOLWINDOW,L"Static",L"Plugin menu",WS_POPUP,
                anchor.x,anchor.y,width_,height_,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!window_ || !SetWindowSubclass(window_,proc,1,reinterpret_cast<DWORD_PTR>(this)) ||
                !SetPropW(window_,L"BetterPhoenix.PopupOwner",parent) || !surface_.begin(window_,client)) return false;
            client_=client;
        }
        if (!place(client,origin,anchor,true)) return false;
        if (opening) {
            // Only a user-initiated menu above the foreground client takes focus.
            ShowWindow(window_,local_ ? SW_SHOWNOACTIVATE : SW_SHOW);
            if (!local_) {
                SetForegroundWindow(window_);
                SetFocus(window_);
                foreground_=GetForegroundWindow();
            }
        }
        return true;
    }
public:
    explicit Popup(std::function<void(bool)> request) : requestFrame_(std::move(request)) {}
    bool follow(POINT parent,POINT origin) {
        if (!window_) return true;
        return place(client_,origin,{parent.x+localAnchor_.x,parent.y+localAnchor_.y},false);
    }
    bool yieldToNative(const Popovers& menus) {
        if (!window_ || surface_.clip(window_,client_,menus,frame_)) return true;
        dismiss_=true;
        return false;
    }
    bool active() const { return window_ || requested_; }
    void replaceParent(HWND previous,HWND next) {
        if (returnFocus_==previous) returnFocus_=next;
        if (window_ && GetPropW(window_,L"BetterPhoenix.PopupOwner")==previous &&
            !SetPropW(window_,L"BetterPhoenix.PopupOwner",next)) dismiss_=true;
    }
    void request(HWND parent, POINT pt) {
        if (!parent) return;
        localAnchor_=pt;
        returnFocus_ = GetFocus()==parent ? parent : nullptr;
        requested_ = true;
    }
    void close(JSContext* ctx, JSValue global) {
        surface_.reset();
        client_=nullptr;
        if (!active() && JS_IsUndefined(layout_)) return;
        if (window_) {
            const bool restore=returnFocus_ && !local_ && GetForegroundWindow()==window_ && IsWindowVisible(returnFocus_);
            RemovePropW(window_,L"BetterPhoenix.PopupOwner");
            DestroyWindow(window_);
            window_ = nullptr;
            if (restore) {
                SetActiveWindow(returnFocus_);
                SetFocus(returnFocus_);
            }
        }
        returnFocus_=nullptr;
        input_.clear();
        areas_.clear();
        std::vector<uint8_t>().swap(frame_);
        width_ = height_ = 0;
        dpi_=96;
        dismiss_ = requested_ = false;
        pressed_ = -1;
        activeRange_ = 0;
        JS_FreeValue(ctx,layout_);
        layout_ = JS_UNDEFINED;
        Value doc(ctx, JS_GetPropertyStr(ctx,global,"document"));
        auto root = doc.get("popup");
        if (JS_IsObject(root.v)) {
            auto fn = root.get("close");
            if (JS_IsFunction(ctx,fn.v)) {
                Value result(ctx, JS_Call(ctx,fn.v,root.v,0,nullptr));
            }
        }
        if (JS_HasException(ctx)) { Value error(ctx,JS_GetException(ctx)); }
    }

    bool tick(JSContext* ctx, JSValue global, HWND parent, HWND client, const music::Cover* cover,
              JSValue userCss, bool dirty, bool& userAction, UINT dpi,bool connected,bool scaleAnchor) {
        if (!active()) return false;
        DWORD pid{};
        GetWindowThreadProcessId(client,&pid);
        local_ = pid == GetCurrentProcessId();
        if (!parent || !IsWindowVisible(parent) || dismiss_ || (client_ && client_!=client) ||
            (!local_ && window_ && GetForegroundWindow()!=foreground_)) {
            close(ctx,global);
            return true;
        }
        const int nextDpi=static_cast<int>(std::clamp(dpi,96u,480u));
        const bool rescaled=nextDpi!=dpi_;
        if (!requested_ && input_.empty() && !dirty && !rescaled) return false;
        if (rescaled && !requested_ && scaleAnchor) {
            localAnchor_={MulDiv(localAnchor_.x,nextDpi,dpi_),MulDiv(localAnchor_.y,nextDpi,dpi_)};
        }
        const auto eventScale=dpi_/96.0;
        dpi_=nextDpi;
        POINT anchor=localAnchor_;
        if (!ClientToScreen(parent,&anchor)) { close(ctx,global); return true; }
        if (JS_IsUndefined(layout_))
            layout_ = createLayout(ctx,"<popup-layout>");
        if (!JS_IsObject(layout_)) { close(ctx,global); return true; }
        if ((requested_ || rescaled) && !local_) {
            MONITORINFO monitor{};
            monitor.cbSize=sizeof(monitor);
            if (!GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&monitor)) {
                close(ctx,global); return true;
            }
            const auto& r=monitor.rcWork;
            const LONG x=anchor.x+columnPixels()>r.right ? anchor.x-columnPixels() : anchor.x;
            Value viewport(ctx,JS_GetPropertyStr(ctx,layout_,"menuViewport"));
            JS_SetPropertyStr(ctx,viewport.v,"left",JS_NewBool(ctx,x-r.left>r.right-x-columnPixels()));
            JS_SetPropertyStr(ctx,viewport.v,"below",JS_NewInt32(ctx,MulDiv((std::max)(0L,r.bottom-anchor.y),96,dpi_)));
        }
        Value doc(ctx,JS_GetPropertyStr(ctx,global,"document"));
        Value fn(ctx,JS_GetPropertyStr(ctx,layout_,"event"));
        auto events = std::move(input_);
        input_.clear();
        bool changed = requested_ || rescaled;
        for (auto event : events) {
            Value name(ctx, JS_NewString(ctx,event.type));
            JSValue args[]{JS_NewFloat64(ctx,event.point.x/eventScale),JS_NewFloat64(ctx,event.point.y/eventScale),name.v,JS_NewUint32(ctx,event.range)};
            userAction = !strcmp(event.type,"click") || !strcmp(event.type,"enter");
            Value result(ctx, JS_Call(ctx,fn.v,layout_,4,args));
            userAction = false;
            if (JS_IsException(result.v)) { close(ctx,global); return true; }
            if (JS_ToBool(ctx,result.v)) changed = true;
            if (!JS_IsObject(doc.get("popup").v)) break;
        }
        if (!JS_IsObject(doc.get("popup").v)) { close(ctx,global); return true; }
        if (changed || dirty) {
            std::vector<uint8_t> pixels;
            int w{},h{};
            POINT surface{};
            if (!paint(ctx,layout_,columnPixels(),cover,pixels,w,h,areas_,userCss,true,nullptr,nullptr,&surface,JS_UNDEFINED,dpi_/96.f)) {
                close(ctx,global);
                return true;
            }
            if (!requested_ && w==width_ && h==height_ && surface.x==offset_.x && surface.y==offset_.y && pixels==frame_)
                return changed;
            offset_=surface;
            frame_.swap(pixels);
            width_ = w;
            height_ = h;
            if (!present(parent,client,connected)) {
                close(ctx,global);
                return true;
            }
        }
        requested_ = false;
        return changed;
    }
};
} // namespace bp::compat::panel
