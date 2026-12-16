// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <cwctype>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace bp::compat {
// A worker can propose plain text. Only the desktop holds the approved
// selection, target identity and permission to ask the user about a change.
inline constexpr size_t draftLimit=2000;
using DraftRequests=std::function<bool(std::uint32_t,std::wstring_view)>;
struct DraftRequest {
    std::uint32_t ticket{};
    std::wstring text;
    DraftRequest()=default;
    DraftRequest(const DraftRequest&)=delete;
    DraftRequest& operator=(const DraftRequest&)=delete;
    DraftRequest(DraftRequest&&)=default;
    DraftRequest& operator=(DraftRequest&&)=delete;
    ~DraftRequest() { if (!text.empty()) SecureZeroMemory(text.data(),text.size()*sizeof(wchar_t)); }
};
inline bool draftLine(std::wstring_view text) {
    if (text.empty() || text.size()>draftLimit) return false;
    bool visible=false;
    for (size_t i=0;i<text.size();++i) {
        const auto ch=text[i];
        // A replacement consists of printable characters only. Never
        // interpret an edit as a keystroke, a submit or a navigation.
        if (ch<32 || (ch>=0x7f && ch<=0x9f) || (ch>=0x2028 && ch<=0x202e) ||
            (ch>=0x2066 && ch<=0x2069) || ch==0xfffe || ch==0xffff) return false;
        if (ch>=0xd800 && ch<=0xdbff) {
            if (++i>=text.size() || text[i]<0xdc00 || text[i]>0xdfff) return false;
        } else if (ch>=0xdc00 && ch<=0xdfff) return false;
        if (!std::iswspace(ch)) visible=true;
    }
    return visible;
}
} // namespace bp::compat
