// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "phoenix_shortcuts.hpp"
#include "phoenix_actions.hpp"
#include "../probe/test_row.hpp"
#include <cstdio>

namespace bp::test {
// This optional interactive test takes focus only for its own two small
// offscreen windows. Reserve F24 and test the Windows registration by trying
// the same key from the other window. No actual keyboard input is generated.
inline bool foregroundShortcuts() {
    const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized!=RPC_E_CHANGED_MODE) return false;
    struct Com { bool initialized; ~Com() { if (initialized) CoUninitialize(); } } com{SUCCEEDED(initialized)};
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
    // Use a real Invoke provider without opening a user's settings or sending input.
    using Button=focus::Row;
    using Action=shortcuts::SettingsLauncher;
    using State=Action::Result;
    if (!Button::registerClass()) return false;
    auto* settings=Button::make(first,UIA_ButtonControlTypeId,0,0,12,12,L"user-panel-settings");
    auto* neighbor=Button::make(first,UIA_ButtonControlTypeId,14,0,12,12,L"another-button");
    if (!settings || !neighbor) return false;
    settings->invokable=neighbor->invokable=true;
    Action action;
    if (action.start(other,pid,GetTickCount64()+750) || action.start(first,pid+1,GetTickCount64()+750) ||
        action.start(first,pid,GetTickCount64())) return false;
    const auto attempt=[&](State expected,bool cancel=false) {
        const auto limit=GetTickCount64()+750;
        if (!action.start(first,pid,limit) || action.start(first,pid,limit)) return false;
        if (cancel) action.cancel();
        State result{};
        if (!wait([&]{result=action.poll();return result!=State::working;}) ||
            result!=expected || action.busy() || neighbor->invoked) {
            std::printf("FAIL settings request expected=%d result=%d invoked=%u peer=%u\n",
                int(expected),int(result),settings->invoked.load(),neighbor->invoked.load());
            return false;
        }
        return true;
    };
    if (!attempt(State::invoked) || settings->invoked!=1 || !attempt(State::cancelled,true)) return false;
    settings->enabled=false;
    if (!attempt(State::unavailable)) return false;
    settings->enabled=true;
    settings->offscreen=true;
    if (!attempt(State::unavailable)) return false;
    settings->offscreen=false;
    settings->invokable=false;
    if (!attempt(State::unavailable)) return false;
    settings->invokable=true;
    const auto duplicate=Button::make(first,UIA_ButtonControlTypeId,28,0,10,12,L"user-panel-settings");
    if (!duplicate || !attempt(State::unavailable) || settings->invoked!=1 ||
        !DestroyWindow(duplicate->window) || !attempt(State::invoked) || settings->invoked!=2) return false;
    std::puts("PASS native settings shortcut foreground, PID, expiry, single invocation, cancellation, disabled, hidden, missing pattern, duplicate and recovery");
    std::puts("PASS foreground shortcut registration, ownership, conflicts, stale messages, inactive release and cleanup");
    return true;
}
} // namespace bp::test
