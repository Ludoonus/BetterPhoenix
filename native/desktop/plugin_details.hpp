// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <richedit.h>
#include <uxtheme.h>
#include <string>
#include <vector>

// This control lives only while the inspector is open. It never runs plugin
// code, opens links or loads a file supplied by an add-on.
namespace bp::desktop {
class PluginDetails {
    struct Span { size_t first,last; bool title; };
    HMODULE library_{};
    HWND view_{};
    std::wstring text_;
    std::vector<Span> spans_;

    void piece(std::wstring value) {
        // Preserve the inspector structure when a description contains tabs
        // or newlines. All text is plain Unicode, never add-on RTF or HTML.
        for (auto& c:value) if (c<L' ') c=L' ';
        text_+=value;
    }
    void mark(const std::wstring& label,bool title) {
        const auto first=text_.size();
        piece(label);
        spans_.push_back({first,text_.size(),title});
    }
public:
    PluginDetails()=default;
    PluginDetails(const PluginDetails&)=delete;
    PluginDetails& operator=(const PluginDetails&)=delete;
    ~PluginDetails() {
        if (view_ && IsWindow(view_)) DestroyWindow(view_);
        if (library_) FreeLibrary(library_);
    }
    void heading(const wchar_t* label) {
        if (!text_.empty()) text_+=L'\r';
        mark(label,true);
        text_+=L'\r';
    }
    void note(const std::wstring& value) {
        if (value.empty()) return;
        piece(value); text_+=L'\r';
    }
    void field(const std::wstring& label,const std::wstring& value) {
        if (value.empty()) return;
        mark(label,false);
        text_+=L'\t';
        note(value);
    }
    bool create(HWND owner,int id,HFONT font,COLORREF card,COLORREF text,COLORREF muted,COLORREF accent) {
        library_=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto make=[&](const wchar_t* type,DWORD extra) {
            return CreateWindowExW(0,type,L"",WS_CHILD | WS_TABSTOP | WS_VSCROLL | ES_READONLY |
                ES_MULTILINE | ES_AUTOVSCROLL | extra,0,0,0,0,owner,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        };
        if (library_) view_=make(MSFTEDIT_CLASS,ES_NOOLEDRAGDROP);
        const bool rich=view_!=nullptr;
        if (!view_) view_=make(L"EDIT",0);
        if (!view_) return false;
        SetWindowTheme(view_,L"DarkMode_Explorer",nullptr);
        const auto send=[&](UINT msg,WPARAM w,LPARAM l){return SendMessageW(view_,msg,w,l);};
        send(WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        if (rich) {
            send(EM_SETBKGNDCOLOR,0,card);
            send(EM_AUTOURLDETECT,0,0);
            send(EM_SETUNDOLIMIT,0,0);
            send(EM_EXLIMITTEXT,0,65536);
            // A fixed heading always precedes the first metadata value.
            if (!SetWindowTextW(view_,text_.c_str())) return false;
            CHARFORMAT2W body{};
            body.cbSize=sizeof(body);
            body.dwMask=CFM_COLOR | CFM_BOLD | CFM_SIZE | CFM_FACE;
            body.crTextColor=text;
            body.yHeight=210;
            wcscpy_s(body.szFaceName,L"Segoe UI");
            send(EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&body));
            PARAFORMAT2 paragraph{};
            paragraph.cbSize=sizeof(paragraph);
            paragraph.dwMask=PFM_TABSTOPS | PFM_SPACEAFTER;
            paragraph.cTabCount=1;
            paragraph.rgxTabs[0]=1800;
            paragraph.dySpaceAfter=15;
            send(EM_SETSEL,0,-1);
            send(EM_SETPARAFORMAT,0,reinterpret_cast<LPARAM>(&paragraph));
            for (const auto& part:spans_) {
                send(EM_SETSEL,part.first,static_cast<LPARAM>(part.last));
                body.crTextColor=part.title ? accent : muted;
                body.dwEffects=part.title ? CFE_BOLD : 0;
                send(EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&body));
            }
        } else {
            std::wstring plain;
            for (auto c:text_) { plain+=c; if (c==L'\r') plain+=L'\n'; }
            const int stop=72;
            send(EM_SETTABSTOPS,1,reinterpret_cast<LPARAM>(&stop));
            if (!SetWindowTextW(view_,plain.c_str())) return false;
        }
        text_.clear(); spans_.clear();
        send(EM_SETSEL,0,0);
        send(EM_SCROLLCARET,0,0);
        return true;
    }
    void layout(int x,int y,int width,int height,int inset) const {
        if (!view_) return;
        MoveWindow(view_,x,y,width,height,TRUE);
        RECT box{};
        GetClientRect(view_,&box);
        InflateRect(&box,-inset,-inset);
        SendMessageW(view_,EM_SETRECT,0,reinterpret_cast<LPARAM>(&box));
        ShowWindow(view_,SW_SHOW);
    }
    void focus() const { SetFocus(view_); }
};
} // namespace bp::desktop
