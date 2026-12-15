// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "phoenix_shortcuts.hpp"
#include <cstdio>

namespace bp::test {
// This optional interactive test takes focus only for its own two small
// offscreen windows. Reserve F24 and test the Windows registration by trying
// the same key from the other window. No actual keyboard input is generated.
inline bool foregroundShortcuts() {
    const auto before=GetForegroundWindow();
    struct Windows {
        HWND prior,first{},second{};
        ~Windows() {
            const auto active=GetForegroundWindow();
            if (prior && (active==first || active==second)) SetForegroundWindow(prior);
            if (second) DestroyWindow(second);
            if (first) DestroyWindow(first);
        }
    } windows{before};
    const auto make=[] {
        return CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"BetterPhoenix shortcut test",
            WS_POPUP|WS_VISIBLE,-30000,-30000,40,40,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    };
    const auto first=windows.first=make();
    const auto other=windows.second=make();
    if (!first || !other) return false;
    const auto wait=[](auto check) {
        const auto stop=GetTickCount64()+2000;
        do {
            MSG message{};
            while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&message);
            if (check()) return true;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
        } while (GetTickCount64()<stop);
        return false;
    };
    const auto active=[&](HWND target) {
        if (GetForegroundWindow()!=target && !SetForegroundWindow(target)) return false;
        return wait([&]{ return GetForegroundWindow()==target; });
    };
    const auto free=[&] {
        if (!RegisterHotKey(other,13,MOD_NOREPEAT,VK_F24)) return false;
        return UnregisterHotKey(other,13)!=FALSE;
    };
    shortcuts::Router router;
    const auto pid=GetCurrentProcessId();
    const shortcuts::Grants selected{{VK_F24,{L"test",std::wstring(64,L'0')}}};
    if (!active(other) || !free() || !router.watch(other,first,pid,selected) || !free()) return false;
    if (!active(first) || !wait([&]{return !!router.registered(VK_F24);}) || free()) return false;
    const int id=router.registered(VK_F24);
    const auto chord=MAKELPARAM(0,VK_F24);
    if (!id || router.resolve(id,chord)!=VK_F24 || router.resolve(id,MAKELPARAM(MOD_SHIFT,VK_F24)) ||
        router.resolve(id,MAKELPARAM(0,VK_F23)) || router.resolve(0,chord)) return false;
    if (!active(other) || !wait([&]{return !router.registered(VK_F24);}) || !free() ||
        router.resolve(id,chord)) return false;
    if (!active(first) || !wait([&]{return !!router.registered(VK_F24);}) ||
        router.resolve(id,chord) || router.registered(VK_F24)==id) return false;
    if (!router.watch(other,first,pid+1,selected) || !free()) return false;
    if (!RegisterHotKey(other,13,MOD_NOREPEAT,VK_F24)) return false;
    if (!router.watch(other,first,pid,selected) || router.registered(VK_F24) || !router.unavailable(VK_F24) ||
        !UnregisterHotKey(other,13)) return false;
    if (!router.watch(other,first,pid,selected) || !router.registered(VK_F24)) return false;
    router.clear();
    if (!free() || router.resolve(id,chord)) return false;
    std::puts("PASS foreground shortcut registration, ownership, conflicts, stale messages, inactive release and cleanup");
    return true;
}
} // namespace bp::test
