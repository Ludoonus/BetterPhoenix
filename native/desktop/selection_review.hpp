// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "selected_text.hpp"
#include <algorithm>
#include <cstddef>
#include <winrt/Windows.Data.Json.h>

namespace bp::selected_text {
inline std::wstring label(std::wstring_view raw) {
    std::wstring value(raw);
    for (auto& c:value) {
        if (c<32 || (c>=0x7f && c<=0x9f) || (c>=0x2028 && c<=0x202e) || (c>=0x2066 && c<=0x2069))
            c=L' ';
    }
    return value;
}

// Two plugins can share a display name. Keep the installed file separate.
// Text supplied by a plugin or a field never becomes part of a prompt.
class Review {
    static constexpr int Recipient=621, Excerpt=622, Source=623;
    struct alignas(DWORD) Template {
        DLGTEMPLATE dialog{WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER|DS_SETFONT,0,0,0,0,300,232};
        WORD menu{},windowClass{},title{},points{9};
        wchar_t face[9]=L"Segoe UI";
    };
    static_assert(offsetof(Template,menu)==sizeof(DLGTEMPLATE));

    bool returning_{};
    HWND client_{},foreground_{};
    std::wstring recipient_,source_,preview_;
    bool prepare(HWND window) const {
        if (!SetWindowTextW(window,returning_ ? L"Review edit" : L"Share selected text")) return false;
        const auto font=SendMessageW(window,WM_GETFONT,0,0);
        const auto add=[&](int id,const wchar_t* type,const wchar_t* text,DWORD style,
                           int x,int y,int width,int height,DWORD ex=0) {
            RECT b{x,y,x+width,y+height};
            if (!MapDialogRect(window,&b)) return false;
            const auto child=CreateWindowExW(ex,type,text,WS_CHILD|WS_VISIBLE|style,
                b.left,b.top,b.right-b.left,b.bottom-b.top,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                GetModuleHandleW(nullptr),nullptr);
            if (!child) return false;
            SendMessageW(child,WM_SETFONT,font,TRUE);
            return true;
        };
        if (!add(-1,L"STATIC",returning_ ? L"Replace selected text in Discord?" :
                 L"Share this selection with the following plugin?",SS_NOPREFIX,10,9,280,13) ||
            !add(Recipient,L"STATIC",recipient_.c_str(),SS_NOPREFIX|SS_ENDELLIPSIS,10,24,280,14) ||
            !add(-1,L"STATIC",L"&File",0,10,43,25,13) ||
            !add(Source,L"EDIT",source_.c_str(),WS_TABSTOP|ES_READONLY|ES_AUTOHSCROLL,35,40,255,16,WS_EX_CLIENTEDGE) ||
            !add(-1,L"STATIC",returning_ ? L"&Replacement" : L"&Selected text",0,10,63,280,11) ||
            !add(Excerpt,L"EDIT",preview_.c_str(),WS_TABSTOP|WS_VSCROLL|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL,
                 10,76,280,87,WS_EX_CLIENTEDGE) ||
            !add(-1,L"STATIC",returning_ ?
                 L"Replaces the entire selected field if it still matches. Nothing will be sent." :
                 L"The plugin can read or save all the text above. Opening a local draft does not post a message.",
                 SS_NOPREFIX,10,171,280,27) ||
            !add(IDYES,L"BUTTON",returning_ ? L"&Replace" : L"&Open draft",WS_TABSTOP|BS_PUSHBUTTON,148,204,72,18) ||
            !add(IDCANCEL,L"BUTTON",L"Cancel",WS_TABSTOP|BS_DEFPUSHBUTTON,225,204,65,18)) return false;
        // A missing or truncated preview must never be confirmable.
        const auto edit=GetDlgItem(window,Excerpt);
        std::wstring displayed(preview_.size()+1,L'\0');
        const auto count=GetWindowTextW(edit,displayed.data(),static_cast<int>(displayed.size()));
        const bool complete=count>0 && count==GetWindowTextLengthW(edit) &&
            std::wstring_view(displayed.data(),static_cast<size_t>(count))==preview_;
        SecureZeroMemory(displayed.data(),displayed.size()*sizeof(wchar_t));
        if (!complete) return false;
        SendMessageW(window,DM_SETDEFID,IDCANCEL,0);
        if (client_) {
            // The settings manager normally lives in the tray. Place consent
            // on the client's monitor without disabling Discord or making
            // a topmost dialog that follows the user to other applications.
            RECT area{},box{};
            MONITORINFO info{sizeof(info)};
            if (!IsWindowVisible(client_) || IsIconic(client_) ||
                !GetWindowRect(client_,&area) || !GetWindowRect(window,&box) ||
                !GetMonitorInfoW(MonitorFromWindow(client_,MONITOR_DEFAULTTONEAREST),&info))
                return false;
            const auto center=[](LONG start,LONG end,LONG extent,LONG low,LONG high) {
                return std::clamp(start+(end-start-extent)/2,low,std::max(low,high-extent));
            };
            const auto& work=info.rcWork;
            const LONG x=center(area.left,area.right,box.right-box.left,work.left,work.right);
            const LONG y=center(area.top,area.bottom,box.bottom-box.top,work.top,work.bottom);
            if (!foreground_ || GetForegroundWindow()!=foreground_ ||
                !SetWindowPos(window,HWND_TOP,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW)) return false;
            if (GetForegroundWindow()==foreground_) SetForegroundWindow(window);
        }
        SetFocus(GetDlgItem(window,IDCANCEL));
        return true;
    }
    static INT_PTR CALLBACK dialog(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        if (message==WM_INITDIALOG) {
            try {
                if (l && reinterpret_cast<const Review*>(l)->prepare(window)) return FALSE;
            } catch (...) {}
            EndDialog(window,IDCANCEL);
            return TRUE;
        }
        if (message==WM_CLOSE || (message==WM_COMMAND && LOWORD(w)==IDCANCEL)) {
            EndDialog(window,IDCANCEL);
            return TRUE;
        }
        if (message==WM_COMMAND && LOWORD(w)==IDYES && HIWORD(w)==BN_CLICKED && l &&
            reinterpret_cast<HWND>(l)==GetDlgItem(window,IDYES) && GetForegroundWindow()==window) {
            EndDialog(window,IDYES);
            return TRUE;
        }
        return FALSE;
    }
public:
    explicit Review(bool returning=false,HWND client=nullptr):returning_(returning),client_(client) {}
    Review(const Review&)=delete;
    Review& operator=(const Review&)=delete;
    ~Review() { if (!preview_.empty()) SecureZeroMemory(preview_.data(),preview_.size()*sizeof(wchar_t)); }
    bool show(HWND owner,std::wstring_view name,std::wstring_view source,std::wstring_view selection) {
        if (!owner || !IsWindow(owner) || name.empty() || source.empty() || selection.empty() ||
            !preview_.empty() || selection.size()>limit) return false;
        foreground_=GetForegroundWindow();
        recipient_=label(name);
        source_=label(source);
        preview_.reserve(selection.size()*2);
        for (const auto c:selection) {
            if (c==L'\n') preview_.push_back(L'\r');
            preview_.push_back(c);
        }
        const Template frame;
        return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&frame.dialog,owner,dialog,
            reinterpret_cast<LPARAM>(this))==IDYES;
    }
};

// The worker never sees the field, an automation object or a cancellation.
// The caller must recheck the grant after the nested dialog message loop.
template<typename Deliver>
bool reviewSelection(HWND owner,std::wstring_view name,std::wstring_view source,
                     const Result& result,Deliver&& deliver,std::uint32_t ticket=0,HWND client=nullptr) {
    if (result.state!=State::available || !Review(false,client).show(owner,name,source,result.text)) return false;
    using namespace winrt::Windows::Data::Json;
    JsonObject payload;
    payload.SetNamedValue(L"openDraft",JsonValue::CreateBooleanValue(true));
    payload.SetNamedValue(L"reviewedText",JsonValue::CreateStringValue(result.text));
    if (ticket && result.target)
        payload.SetNamedValue(L"reviewTicket",JsonValue::CreateNumberValue(ticket));
    auto request=winrt::to_string(payload.Stringify());
    struct Clear {
        std::string& data;
        ~Clear() { SecureZeroMemory(data.data(),data.size()); }
    } clear{request};
    return deliver(std::as_const(request));
}
} // namespace bp::selected_text
