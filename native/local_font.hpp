// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_font.hpp"
#include <windows.h>
#include <gdiplus.h>
#include <string>

namespace bp::css::fonts {
// Shared by the Win32 settings pane and the worker paint path. Only try
// installed regular families in source order. Never load a font file.
// The empty result selects Segoe UI. The monospace token selects Consolas.
inline std::string installed(const Families& list) {
    std::string selected;
    for (size_t i=0;i<list.count;++i) {
        const auto& family=list.names[i];
        if (family.text.empty()) continue;
        std::string name;
        bool space=false;
        for (char c:family.text) {
            if (!family.quoted && (c==' ' || c=='\r' || c=='\n' || c=='\t' || c=='\f')) {
                space=true;
                continue;
            }
            if (space) name+=' ';
            name+=c;
            space=false;
        }
        if (!family.quoted) {
            if (!_stricmp(name.c_str(),"system-ui") || !_stricmp(name.c_str(),"sans-serif") ||
                !_stricmp(name.c_str(),"ui-sans-serif")) break;
            if (!_stricmp(name.c_str(),"monospace") || !_stricmp(name.c_str(),"ui-monospace")) {
                selected="monospace";
                break;
            }
            if (!_stricmp(name.c_str(),"serif") || !_stricmp(name.c_str(),"ui-serif")) name="Times New Roman";
        }
        wchar_t face[LF_FACESIZE]{};
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.c_str(),-1,face,LF_FACESIZE)) continue;
        Gdiplus::FontFamily installed(face);
        if (installed.GetLastStatus()!=Gdiplus::Ok ||
            !installed.IsStyleAvailable(Gdiplus::FontStyleRegular)) continue;
        if (!_wcsicmp(face,L"Consolas")) selected="monospace";
        else if (_wcsicmp(face,L"Segoe UI")) selected=std::move(name);
        break;
    }
    return selected;
}
} // namespace bp::css::fonts
