// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <commctrl.h>
#include <functional>
#include <optional>
#include "panel_paint.hpp"
#include "panel_date.hpp"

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
    DateField date_;
    bool watchSelection_{}, selectionDirty_{}, includeDraft_{}, fieldMenu_{};
    std::optional<POINT> menuAnchor_;
    bool requestMenu(HWND field,LPARAM position) {
        // Preserve ordinary Windows editing on nonparticipating fields, no
        // selection, and Ctrl + right-click. Only this worker's field is read.
        if (!fieldMenu_ || done_ || GetKeyState(VK_CONTROL)<0 || GetFocus()!=field) return false;
        DWORD start{},end{};
        SendMessageW(field,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
        if (start>=end) return false;
        POINT pt{static_cast<short>(LOWORD(position)),static_cast<short>(HIWORD(position))};
        if (position==-1) {
            if (!GetCaretPos(&pt)) pt={6,6};
            if (!ClientToScreen(field,&pt)) return false;
        }
        const auto parent=GetWindow(field,GW_OWNER);
        if (!parent || !ScreenToClient(parent,&pt)) return false;
        menuAnchor_=pt;
        selectionDirty_=true;
        wake_();
        return true;
    }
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
        case WM_CONTEXTMENU:
            if (self.requestMenu(w,lp)) return 0;
            break;
        case WM_KEYDOWN:
            if (self.date_.kind && IsWindowVisible(DateTime_GetMonthCal(w))) break;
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
            if (self.date_.kind && wp && reinterpret_cast<HWND>(wp)==DateTime_GetMonthCal(w)) break;
            if (self.fieldMenu_ && wp && GetPropW(reinterpret_cast<HWND>(wp),L"BetterPhoenix.PopupOwner")==GetWindow(w,GW_OWNER))
                return 0;
            self.finish(reinterpret_cast<HWND>(wp)==GetWindow(w,GW_OWNER));
            break;
        case WM_CLOSE: self.finish(false); return 0;
        case WM_NCDESTROY:
            RemoveWindowSubclass(w,proc,id);
            RemovePropW(w,L"BetterPhoenix.PopupOwner");
            self.window_=nullptr;
            break;
        }
        const auto result=DefSubclassProc(w,msg,wp,lp);
        if (self.window_==w && self.watchSelection_ && !self.done_ && !self.selectionDirty_) {
            // Read at most once per queued input frame, after Windows has
            // handled input, IME, paste, undo or a programmatic selection.
            switch (msg) {
            case WM_MOUSEMOVE: if (!(wp&MK_LBUTTON)) break; [[fallthrough]];
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
            case WM_KEYDOWN: case WM_CHAR: case WM_IME_COMPOSITION:
            case WM_CUT: case WM_CLEAR: case WM_PASTE: case WM_UNDO:
            case WM_SETTEXT: case EM_SETSEL: case EM_REPLACESEL: case EM_UNDO:
                self.selectionDirty_=true;
                self.wake_();
                break;
            }
        }
        return result;
    }
    std::wstring fieldText() const {
        std::wstring text((multiline_ ? 2 : 1)*limit_+1,L'\0');
        const auto n=GetWindowTextW(window_,text.data(),static_cast<int>(text.size()));
        text.resize(static_cast<size_t>(n));
        return text;
    }
    void normalize(std::wstring& text) const {
        if (!multiline_) return;
        std::erase(text,L'\r');
        if (text.size()>limit_) {
            text.resize(limit_);
            if (IS_HIGH_SURROGATE(text.back())) text.pop_back();
        }
    }
    const HitArea* find(const std::vector<HitArea>& areas) const {
        for (const auto& area:areas)
            if (area.control==control_ && (area.role=="textbox" || area.role=="hotkey")) return &area;
        return nullptr;
    }
    static HFONT fieldFont(const Value& request,float scale) {
        // Use the text run's resolved face, never the placeholder's. This
        // conversion happens once, when a native editor receives focus.
        const auto text=request.at(4);
        if (JS_IsArray(text.v)) {
            const auto face=text.at(1).text();
            const auto size=std::clamp(text.number(0),1.f,128.f)*scale;
            auto* font=panelFont(face=="monospace",text.number(2)>=600,size,
                (text.at(3).u32() ? Gdiplus::FontStyleItalic : Gdiplus::FontStyleRegular) |
                (text.at(4).u32() ? Gdiplus::FontStyleUnderline : Gdiplus::FontStyleRegular),face);
            Gdiplus::Bitmap bitmap(1,1,PixelFormat32bppPARGB);
            Gdiplus::Graphics graphics(&bitmap);
            graphics.SetPageUnit(Gdiplus::UnitPixel);
            LOGFONTW lf{};
            if (font->GetLogFontW(&graphics,&lf)==Gdiplus::Ok) {
                lf.lfQuality=CLEARTYPE_QUALITY;
                if (auto selected=CreateFontIndirectW(&lf)) return selected;
            }
        }
        return CreateFontW(-static_cast<int>(std::round(15*scale)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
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
    uint32_t control() const { return control_; }
    void close() {
        if (watchSelection_) selectionDirty_=true;
        watchSelection_=fieldMenu_=false;
        menuAnchor_.reset();
        done_=true;
        if (window_) DestroyWindow(window_);
        if (font_) DeleteObject(font_);
        window_=nullptr;
        font_=nullptr;
        date_={};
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
        if (!hotkey_) {
            const auto type=request.at(5).u32();
            if (type>DateField::local) return;
            if (type) date_={static_cast<DateField::Kind>(type),request.at(6).u32()!=0,request.at(7).u32()!=0};
        }
        multiline_=!hotkey_ && !date_.kind && request.at(2).u32()!=0;
        limit_=limit;
        // A textarea exposes LF to script. A Win32 multiline EDIT uses
        // CRLF and counts both characters against EM_SETLIMITTEXT.
        std::wstring initial;
        for (auto c : area->value) {
            if (multiline_ && c==L'\n' && (initial.empty() || initial.back()!=L'\r')) initial.push_back(L'\r');
            initial.push_back(c);
        }
        if (hotkey_ || date_.kind) {
            INITCOMMONCONTROLSEX init{sizeof(INITCOMMONCONTROLSEX),static_cast<DWORD>(hotkey_ ? ICC_HOTKEY_CLASS : ICC_DATE_CLASSES)};
            if (!InitCommonControlsEx(&init)) return;
        }
        const DWORD fieldStyle=hotkey_ ? 0 : date_.kind ?
            ((date_.required ? 0 : DTS_SHOWNONE) | (date_.kind==DateField::time ? DTS_TIMEFORMAT : DTS_SHORTDATEFORMAT)) :
            multiline_ ? ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|WS_VSCROLL : ES_AUTOHSCROLL;
        const auto type=hotkey_ ? HOTKEY_CLASSW : date_.kind ? DATETIMEPICK_CLASSW : L"EDIT";
        window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CLIENTEDGE,type,
            hotkey_ || date_.kind ? L"" : initial.c_str(),WS_POPUP|fieldStyle,
            r.left,r.top,r.right-r.left,r.bottom-r.top,
            owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!window_ || !SetWindowSubclass(window_,proc,1,reinterpret_cast<DWORD_PTR>(this)) ||
            !SetPropW(window_,L"BetterPhoenix.PopupOwner",owner)) { close(); return; }
        done_=false;
        const auto mode=hotkey_ || date_.kind ? 0 : request.at(3).u32();
        watchSelection_=mode!=0;
        includeDraft_=(mode & 2u)!=0;
        fieldMenu_=(mode & 4u)!=0;
        font_=fieldFont(request,scale);
        if (font_) SendMessageW(window_,WM_SETFONT,reinterpret_cast<WPARAM>(font_),FALSE);
        if (date_.kind) {
            if (!date_.configure(window_,initial)) { close(); return; }
        } else if (!hotkey_) {
            SendMessageW(window_,EM_SETLIMITTEXT,multiline_ ? 2*limit : limit,0);
            SendMessageW(window_,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(5,5));
        }
        ShowWindow(window_,SW_SHOW);
        SetFocus(window_);
        if (!hotkey_ && !date_.kind) SendMessageW(window_,EM_SETSEL,0,-1);
        // Go through the same selection, focus and popup checks as the
        // keyboard context menu. A failed request leaves the editor open.
        if (mode & 8u) requestMenu(window_,-1);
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
    std::optional<POINT> takeMenu() {
        auto result=menuAnchor_;
        menuAnchor_.reset();
        if (!window_ || done_ || GetFocus()!=window_ || !IsWindowVisible(window_)) return std::nullopt;
        return result;
    }
    struct Selection {
        uint32_t control{},start{};
        std::wstring text;
        std::optional<uint32_t> draftEnd;
    };
    std::optional<Selection> takeSelection() {
        if (!selectionDirty_) return std::nullopt;
        selectionDirty_=false;
        return selection(includeDraft_);
    }
    // Script sees UTF-16 offsets with LF line endings. Translate to the
    // actual in-progress EDIT buffer, which can differ from the last commit.
    std::optional<Selection> setSelection(uint32_t id,uint32_t first,uint32_t last,bool backward) {
        if (!id || id!=control_ || !window_ || !watchSelection_ || done_ || !IsWindowVisible(window_) ||
            GetFocus()!=window_ || !IsWindowEnabled(window_)) return std::nullopt;
        auto text=fieldText();
        const auto nativeOffset=[&](uint32_t position) {
            position=std::min(position,static_cast<uint32_t>(limit_));
            size_t offset=0;
            while (position && offset<text.size()) {
                if (!multiline_ || text[offset]!=L'\r') --position;
                ++offset;
            }
            return static_cast<DWORD>(offset);
        };
        const auto end=nativeOffset(last),start=nativeOffset(std::min(first,last));
        // The control reports its actual range after Windows applies any
        // adjustment. The existing subclass queues one notification frame.
        SendMessageW(window_,EM_SETSEL,backward ? end : start,backward ? start : end);
        return selection(false);
    }
private:
    Selection selection(bool includeDraft) const {
        if (!watchSelection_ || !window_ || done_) return Selection{};
        DWORD a{},b{};
        SendMessageW(window_,EM_GETSEL,reinterpret_cast<WPARAM>(&a),reinterpret_cast<LPARAM>(&b));
        auto text=fieldText();
        if (b<a || b>text.size()) return Selection{};
        // Windows reports UTF-16 offsets in the CRLF buffer. Adjust both
        // endpoints before slicing so a newline outside the range counts too.
        if (multiline_) {
            const auto before=static_cast<DWORD>(std::count(text.begin(),text.begin()+a,L'\r'));
            const auto inside=static_cast<DWORD>(std::count(text.begin()+a,text.begin()+b,L'\r'));
            a-=before;
            b-=before+inside;
        }
        normalize(text);
        a=std::min(a,static_cast<DWORD>(text.size()));
        b=std::min(b,static_cast<DWORD>(text.size()));
        if (includeDraft) return Selection{control_,a,std::move(text),b};
        return Selection{control_,a,text.substr(a,b-a),std::nullopt};
    }
public:
    struct Result { uint32_t control{}; int tab{}; std::wstring value; WORD shortcut{}; };
    Result take(HWND owner) {
        Result out;
        if (!window_ || !done_) return out;
        const bool restore=GetFocus()==window_;
        if (apply_ && hotkey_) {
            auto text=shortcut(window_);
            if (!text.empty()) out={control_,tab_,std::move(text),
                static_cast<WORD>(SendMessageW(window_,HKM_GETHOTKEY,0,0))};
        } else if (apply_ && date_.kind) {
            if (auto text=date_.read(window_)) out={control_,tab_,std::move(*text)};
        } else if (apply_) {
            auto text=fieldText();
            normalize(text);
            out={control_,tab_,std::move(text)};
        }
        close();
        if (restore && IsWindowVisible(owner)) SetFocus(owner);
        return out;
    }
};

} // namespace bp::compat::panel
