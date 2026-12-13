// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <commctrl.h>
#include <functional>
#include "panel_paint.hpp"

namespace bp::compat::panel {

// A Windows edit exists only while the user edits a visible field on the
// worker's own dialog. Let Windows handle selection, Unicode input and IME.
// Deliver one completed edit on the worker tick, never from a window procedure.
class InlineEdit {
    HWND window_{};
    HFONT font_{};
    uint32_t control_{};
    bool done_{}, apply_{};
    int tab_{};
    bool hotkey_{}, multiline_{};
    size_t limit_{};
    static std::wstring shortcut(HWND field) {
        const auto value=SendMessageW(field,HKM_GETHOTKEY,0,0);
        const auto vk=LOBYTE(value), flags=HIBYTE(value);
        if (!vk) return {};
        std::wstring key;
        if ((vk>=L'A' && vk<=L'Z') || (vk>=L'0' && vk<=L'9')) key=static_cast<wchar_t>(vk);
        else if (vk>=VK_F1 && vk<=VK_F24) key=L"F"+std::to_wstring(vk-VK_F1+1);
        else {
            switch (vk) {
                case VK_LEFT: key=L"ArrowLeft"; break;
                case VK_RIGHT: key=L"ArrowRight"; break;
                case VK_DOWN: key=L"ArrowDown"; break;
                case VK_UP: key=L"ArrowUp"; break;
                case VK_PRIOR: key=L"PageUp"; break;
                case VK_NEXT: key=L"PageDown"; break;
                case VK_HOME: key=L"Home"; break;
                case VK_END: key=L"End"; break;
                case VK_INSERT: key=L"Insert"; break;
                case VK_DELETE: key=L"Delete"; break;
                default: {
                    const auto c=MapVirtualKeyW(vk,MAPVK_VK_TO_CHAR);
                    if (!c || c>0xffff || c==L'+') return {};
                    key=static_cast<wchar_t>(c);
                }
            }
        }
        std::wstring out;
        if (flags&HOTKEYF_CONTROL) out+=L"Control + ";
        if (flags&HOTKEYF_ALT) out+=L"Alt + ";
        if (flags&HOTKEYF_SHIFT) out+=L"Shift + ";
        return out+key;
    }
    std::function<void()> wake_;

    void finish(bool apply, int tab=0) {
        if (done_) return;
        done_=true;
        apply_=apply;
        tab_=tab;
        wake_();
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ptr) {
        auto& self=*reinterpret_cast<InlineEdit*>(ptr);
        switch (msg) {
        case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
        case WM_KEYDOWN:
            if (self.multiline_ && wp==VK_RETURN && GetKeyState(VK_CONTROL)>=0) break;
            if (wp==VK_RETURN || wp==VK_ESCAPE || wp==VK_TAB) {
                self.finish(wp!=VK_ESCAPE,wp==VK_TAB ? (GetKeyState(VK_SHIFT)<0 ? -1 : 1) : 0);
                return 0;
            }
            break;
        case WM_CHAR:
            if (self.multiline_ && !self.done_ && wp==VK_RETURN) break;
            if (wp==VK_RETURN || wp==VK_ESCAPE || wp==VK_TAB) return 0;
            break;
        case WM_KILLFOCUS:
            self.finish(reinterpret_cast<HWND>(wp)==GetWindow(w,GW_OWNER));
            break;
        case WM_CLOSE: self.finish(false); return 0;
        case WM_NCDESTROY:
            RemoveWindowSubclass(w,proc,id);
            RemovePropW(w,L"BetterPhoenix.PopupOwner");
            self.window_=nullptr;
            break;
        }
        return DefSubclassProc(w,msg,wp,lp);
    }
    const HitArea* find(const std::vector<HitArea>& areas) const {
        for (const auto& area:areas)
            if (area.control==control_ && (area.role=="textbox" || area.role=="hotkey")) return &area;
        return nullptr;
    }
    static bool position(HWND owner,const HitArea& r,RECT& pos) {
        RECT panel{};
        if (!IsWindowVisible(owner) || !GetWindowRect(owner,&panel) ||
            r.left<0 || r.top<0 || r.right>panel.right-panel.left || r.bottom>panel.bottom-panel.top ||
            r.right-r.left<24 || r.bottom-r.top<12) return false;
        pos=r;
        OffsetRect(&pos,panel.left,panel.top);
        return true;
    }
public:
    explicit InlineEdit(std::function<void()> wake):wake_(std::move(wake)) {}
    InlineEdit(const InlineEdit&)=delete;
    InlineEdit& operator=(const InlineEdit&)=delete;
    ~InlineEdit() { close(); }
    HWND window() const { return window_; }
    void close() {
        done_=true;
        if (window_) DestroyWindow(window_);
        if (font_) DeleteObject(font_);
        window_=nullptr;
        font_=nullptr;
        control_=0;
        tab_=0;
        apply_=false;
    }
    void open(HWND owner,const std::vector<HitArea>& areas,const Value& request,float scale) {
        if (window_ || !JS_IsArray(request.v)) return;
        close();
        control_=request.at(0).u32();
        const auto limit=std::clamp(request.at(1).u32(),1u,4096u);
        const auto* area=find(areas);
        RECT r{};
        if (!control_ || !area || area->value.size()>limit || !position(owner,*area,r)) return;
        hotkey_=area->role=="hotkey";
        multiline_=!hotkey_ && request.at(2).u32()!=0;
        limit_=limit;
        // A textarea exposes LF to script. A Win32 multiline EDIT uses
        // CRLF and counts both characters against EM_SETLIMITTEXT.
        std::wstring initial;
        for (auto c : area->value) {
            if (multiline_ && c==L'\n' && (initial.empty() || initial.back()!=L'\r')) initial.push_back(L'\r');
            initial.push_back(c);
        }
        if (hotkey_) {
            INITCOMMONCONTROLSEX init{sizeof(INITCOMMONCONTROLSEX),ICC_HOTKEY_CLASS};
            if (!InitCommonControlsEx(&init)) return;
        }
        window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CLIENTEDGE,hotkey_ ? HOTKEY_CLASSW : L"EDIT",
            hotkey_ ? L"" : initial.c_str(),WS_POPUP|(hotkey_ ? 0 : multiline_
                ? ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL : ES_AUTOHSCROLL),
            r.left,r.top,r.right-r.left,r.bottom-r.top,
            owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!window_ || !SetWindowSubclass(window_,proc,1,reinterpret_cast<DWORD_PTR>(this)) ||
            !SetPropW(window_,L"BetterPhoenix.PopupOwner",owner)) { close(); return; }
        done_=false;
        font_=CreateFontW(-static_cast<int>(std::round(15*scale)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if (font_) SendMessageW(window_,WM_SETFONT,reinterpret_cast<WPARAM>(font_),FALSE);
        if (!hotkey_) {
            SendMessageW(window_,EM_SETLIMITTEXT,multiline_ ? 2*limit : limit,0);
            SendMessageW(window_,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(5,5));
        }
        ShowWindow(window_,SW_SHOW);
        SetFocus(window_);
        if (!hotkey_) SendMessageW(window_,EM_SETSEL,0,-1);
    }
    void place(HWND owner,const std::vector<HitArea>& areas) {
        if (!window_) return;
        const auto* area=find(areas);
        RECT dest{},now{};
        if (!area || !position(owner,*area,dest) || !GetWindowRect(window_,&now)) { close(); return; }
        if (!EqualRect(&dest,&now))
            SetWindowPos(window_,nullptr,dest.left,dest.top,dest.right-dest.left,dest.bottom-dest.top,
                SWP_NOZORDER|SWP_NOACTIVATE);
    }
    struct Result { uint32_t control{}; int tab{}; std::wstring value; WORD shortcut{}; };
    Result take(HWND owner) {
        Result out;
        if (!window_ || !done_) return out;
        const bool restore=GetFocus()==window_;
        if (apply_ && hotkey_) {
            auto text=shortcut(window_);
            if (!text.empty()) out={control_,tab_,std::move(text),
                static_cast<WORD>(SendMessageW(window_,HKM_GETHOTKEY,0,0))};
        } else if (apply_) {
            std::wstring text((multiline_ ? 2 : 1)*limit_+1,L'\0');
            const auto n=GetWindowTextW(window_,text.data(),static_cast<int>(text.size()));
            text.resize(static_cast<size_t>(n));
            if (multiline_) {
                std::erase(text,L'\r');
                if (text.size()>limit_) {
                    text.resize(limit_);
                    if (IS_HIGH_SURROGATE(text.back())) text.pop_back();
                }
            }
            out={control_,tab_,std::move(text)};
        }
        close();
        if (restore && IsWindowVisible(owner)) SetFocus(owner);
        return out;
    }
};

} // namespace bp::compat::panel
