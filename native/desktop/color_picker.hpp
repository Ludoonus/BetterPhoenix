// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <commdlg.h>
#include <ColorDlg.h>
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string_view>

namespace bp::color_picker {
inline std::optional<COLORREF> parse(std::wstring_view input) noexcept {
    constexpr auto spaces=L" \t\r\n";
    const auto start=input.find_first_not_of(spaces);
    if (start==input.npos) return {};
    input=input.substr(start,input.find_last_not_of(spaces)-start+1);
    if (input.starts_with(L'#')) input.remove_prefix(1);
    if (input.size()!=3 && input.size()!=6) return {};
    unsigned rgb=0;
    for (wchar_t c:input) {
        unsigned n;
        if (c>=L'0' && c<=L'9') n=c-L'0';
        else if (c>=L'a' && c<=L'f') n=c-L'a'+10;
        else if (c>=L'A' && c<=L'F') n=c-L'A'+10;
        else return {};
        rgb=input.size()==3 ? (rgb<<8)|(n*17) : (rgb<<4)|n;
    }
    return RGB(rgb>>16,rgb>>8,rgb);
}

// Extend only our own synchronous ChooseColor dialog. Keep the standard RGB,
// HSL, swatches, keyboard and cancel behavior, even if the extra row won't fit.
struct Editor {
    static constexpr int hexId=4710, hintId=4711, labelId=4712;
    static constexpr auto property=L"BetterPhoenix.ColorEditor";
    static constexpr auto help=L"Example #FA7 or #FFAA77";
    UINT setRgb=RegisterWindowMessageW(SETRGBSTRING);
    HWND edit{}, hint{};
    bool busy{}, valid{true};

    void display(COLORREF color) noexcept {
        wchar_t code[8]{};
        swprintf_s(code,L"#%02X%02X%02X",GetRValue(color),GetGValue(color),GetBValue(color));
        SetWindowTextW(edit,code);
    }
    void install(HWND dialog,COLORREF color) noexcept {
        HWND ok=GetDlgItem(dialog,IDOK);
        RECT area{},frame{},field{},units{7,4,120,0};
        if (!ok || !setRgb || GetDlgItem(dialog,hexId) || !GetDlgItem(dialog,COLOR_RED) ||
            !GetDlgItem(dialog,COLOR_GREEN) || !GetDlgItem(dialog,COLOR_BLUE) ||
            !GetClientRect(dialog,&area) || !GetWindowRect(dialog,&frame) ||
            !GetWindowRect(GetDlgItem(dialog,COLOR_RED),&field) || !MapDialogRect(dialog,&units)) return;
        const int margin=units.left, top=area.bottom+units.top, width=units.right, height=field.bottom-field.top;
        const int row=height+2*units.top;
        MONITORINFO screen{sizeof(screen)};
        if (!GetMonitorInfoW(MonitorFromWindow(dialog,MONITOR_DEFAULTTONEAREST),&screen) ||
            frame.bottom-frame.top+row>screen.rcWork.bottom-screen.rcWork.top || area.right<2*width+margin) return;
        const auto font=SendMessageW(ok,WM_GETFONT,0,0);
        const auto add=[&](int id,LPCWSTR type,LPCWSTR text,int x,int w,DWORD style) {
            auto child=CreateWindowExW(id==hexId?WS_EX_CLIENTEDGE:0,type,text,WS_CHILD|style,x,top,w,height,dialog,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if (child && font) SendMessageW(child,WM_SETFONT,font,FALSE);
            return child;
        };
        auto label=add(labelId,L"STATIC",L"He&x color",margin,width/3,SS_CENTERIMAGE);
        edit=add(hexId,L"EDIT",L"",margin+width/3,width/2,WS_TABSTOP|ES_AUTOHSCROLL);
        const auto left=2*margin+width/3+width/2;
        hint=add(hintId,L"STATIC",help,left,area.right-left-margin,SS_CENTERIMAGE|SS_NOPREFIX);
        const int y=(std::min)(frame.top,screen.rcWork.bottom-(frame.bottom-frame.top)-row);
        if (!label || !edit || !hint || !SetPropW(dialog,property,this) ||
            !SetWindowPos(dialog,nullptr,frame.left,y,frame.right-frame.left,frame.bottom-frame.top+row,
                          SWP_NOZORDER|SWP_NOACTIVATE)) {
            RemovePropW(dialog,property);
            if (label) DestroyWindow(label);
            if (edit) DestroyWindow(edit);
            if (hint) DestroyWindow(hint);
            return;
        }
        busy=true;
        SendMessageW(edit,EM_SETLIMITTEXT,48,0);
        display(color);
        ShowWindow(label,SW_SHOWNA);
        ShowWindow(edit,SW_SHOWNA);
        ShowWindow(hint,SW_SHOWNA);
        busy=false;
    }
    void validate(HWND dialog,bool accepted) noexcept {
        if (valid==accepted) return;
        valid=accepted;
        EnableWindow(GetDlgItem(dialog,IDOK),accepted);
        SetWindowTextW(hint,accepted ? help : L"Use 3 or 6 hex digits");
    }
    void change(HWND dialog,int id) noexcept {
        if (busy) return;
        busy=true;
        if (id==hexId) {
            wchar_t text[49]{};
            GetWindowTextW(edit,text,49);
            const auto value=GetWindowTextLengthW(edit)>48 ? std::nullopt : parse(text);
            validate(dialog,value.has_value());
            if (value) SendMessageW(dialog,setRgb,0,*value);
        } else if (id==COLOR_RED || id==COLOR_GREEN || id==COLOR_BLUE) {
            BOOL r{},g{},b{};
            const auto red=GetDlgItemInt(dialog,COLOR_RED,&r,FALSE);
            const auto green=GetDlgItemInt(dialog,COLOR_GREEN,&g,FALSE);
            const auto blue=GetDlgItemInt(dialog,COLOR_BLUE,&b,FALSE);
            if (r && g && b && red<=255 && green<=255 && blue<=255) {
                validate(dialog,true);
                display(RGB(red,green,blue));
            }
        }
        busy=false;
    }
    static UINT_PTR CALLBACK hook(HWND dialog,UINT message,WPARAM w,LPARAM l) noexcept {
        if (message==WM_INITDIALOG) {
            const auto& cc=*reinterpret_cast<const CHOOSECOLORW*>(l);
            reinterpret_cast<Editor*>(cc.lCustData)->install(dialog,cc.rgbResult);
        } else if (message==WM_NCDESTROY) {
            RemovePropW(dialog,property);
        } else if (message==WM_COMMAND) {
            if (auto self=static_cast<Editor*>(GetPropW(dialog,property))) {
                if (HIWORD(w)==EN_CHANGE) self->change(dialog,LOWORD(w));
                if (LOWORD(w)==IDOK && !self->valid) { SetFocus(self->edit); return TRUE; }
            }
        }
        return 0;
    }
};

inline std::optional<COLORREF> choose(HWND owner,COLORREF current) {
    static COLORREF custom[16]{};
    Editor editor;
    CHOOSECOLORW picker{};
    picker.lStructSize=sizeof(picker);
    picker.hwndOwner=owner;
    picker.rgbResult=current;
    picker.lpCustColors=custom;
    picker.Flags=CC_FULLOPEN|CC_RGBINIT|CC_ENABLEHOOK;
    picker.lpfnHook=Editor::hook;
    picker.lCustData=reinterpret_cast<LPARAM>(&editor);
    if (!ChooseColorW(&picker)) return {};
    return picker.rgbResult;
}
} // namespace bp::color_picker
