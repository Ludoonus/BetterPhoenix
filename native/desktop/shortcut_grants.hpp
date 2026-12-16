// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <commctrl.h>
#include <map>
#include <stdexcept>
#include <string>

namespace bp::shortcuts {
struct Grant {
    std::wstring plugin,digest;
    bool selection{}; // Review a selected excerpt instead of dispatching a key.
    bool operator==(const Grant&) const = default;
};
using Grants=std::map<WORD,Grant>;
inline constexpr size_t capacity=32;

// Only explicit chords already supported by the plugin shortcut API.
// F12 is reserved by Windows. Never forward unmodified text or AltGr.
inline bool supported(WORD key) {
    const auto code=LOBYTE(key),mods=HIBYTE(key);
    if (mods & ~(HOTKEYF_SHIFT|HOTKEYF_CONTROL)) return false;
    if (code>=VK_F1 && code<=VK_F24) return code!=VK_F12;
    if (code==VK_OEM_COMMA || code==VK_OEM_PERIOD) return mods==HOTKEYF_CONTROL;
    return mods==(HOTKEYF_SHIFT|HOTKEYF_CONTROL) && code>='A' && code<='Z';
}

inline std::wstring label(WORD key) {
    if (!supported(key)) return {};
    std::wstring out;
    if (HIBYTE(key)&HOTKEYF_CONTROL) out+=L"Ctrl+";
    if (HIBYTE(key)&HOTKEYF_SHIFT) out+=L"Shift+";
    const auto code=LOBYTE(key);
    if (code==VK_OEM_COMMA) out+=L"Comma";
    else if (code==VK_OEM_PERIOD) out+=L"Period";
    else if (code>=VK_F1) out+=L"F"+std::to_wstring(code-VK_F1+1);
    else out+=static_cast<wchar_t>(code);
    return out;
}

inline void validate(const Grants& grants) {
    if (grants.size()>capacity)
        throw std::runtime_error("Remove a shortcut before allowing another one.");
    for (const auto& [word,grant]:grants) {
        if (!supported(word) || grant.plugin.empty() || grant.plugin.size()>256 ||
            grant.plugin.find_first_of(L"\r\n\t")!=grant.plugin.npos || grant.plugin.find(L'\0')!=grant.plugin.npos ||
            grant.digest.size()!=64 || grant.digest.find_first_not_of(L"0123456789abcdef")!=grant.digest.npos)
            throw std::runtime_error("Invalid plugin shortcut permission.");
    }
}
} // namespace bp::shortcuts
