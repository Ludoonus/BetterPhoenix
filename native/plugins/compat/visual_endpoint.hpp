// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_exchange.hpp"
#include <string>

namespace bp::compat::panel::display {
// A connection is scoped to the current Windows session, client process,
// client window, worker process and a single lifetime of its presentation HWND.
inline constexpr wchar_t linkKey[]=L"BetterPhoenix.Frame.v1";
inline constexpr wchar_t layerKey[]=L"BetterPhoenix.LayerClient";
// Optional notification to the worker's own message window. No new
// handle, timer or shared-memory field is needed for older peers.
inline constexpr wchar_t firstFrameTarget[]=L"BetterPhoenix.FirstFrame.v1";
inline constexpr wchar_t workerClass[]=L"BetterPhoenixJsCompat";
inline constexpr UINT firstFrameMessage=WM_APP+0x127;
inline constexpr wchar_t navigationKey[]=L"BetterPhoenix.NavigationClient";
inline constexpr wchar_t toastKey[]=L"BetterPhoenix.ToastClient";
inline constexpr wchar_t tooltipKey[]=L"BetterPhoenix.TooltipClient";
inline constexpr wchar_t menuKey[]=L"BetterPhoenix.MenuVisualClient";
inline constexpr wchar_t dialogKey[]=L"BetterPhoenix.DialogVisualClient";
inline constexpr BYTE dialogShade=135;
inline const wchar_t* passiveOwnerKey(HWND layer,HWND client) {
    if (GetPropW(layer,dialogKey)==client) return dialogKey;
    if (GetPropW(layer,menuKey)==client) return menuKey;
    if (GetPropW(layer,tooltipKey)==client) return tooltipKey;
    if (GetPropW(layer,navigationKey)==client) return navigationKey;
    if (GetPropW(layer,toastKey)==client) return toastKey;
    return nullptr;
}
inline std::wstring endpoint(HWND client) {
    DWORD pid{};
    GetWindowThreadProcessId(client,&pid);
    return L"Local\\BetterPhoenix.Frame.v1."+std::to_wstring(pid)+L"."+
        std::to_wstring(reinterpret_cast<UINT_PTR>(client));
}
inline std::wstring address(HWND client,HWND layer,DWORD worker,UINT_PTR generation) {
    return endpoint(client)+L"."+std::to_wstring(worker)+L"."+
        std::to_wstring(reinterpret_cast<UINT_PTR>(layer))+L"."+std::to_wstring(generation);
}
struct Handle {
    HANDLE value{};
    Handle()=default;
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle(){ reset(); }
    void reset(HANDLE h=nullptr) { if (value) CloseHandle(value); value=h; }
    explicit operator bool() const { return value!=nullptr; }
};
inline bool available(HWND client) {
    if (!client) return false;
    Handle event;
    event.reset(OpenEventW(EVENT_MODIFY_STATE,FALSE,(endpoint(client)+L".discover").c_str()));
    return static_cast<bool>(event);
}
inline size_t capacity(unsigned tier) {
    constexpr size_t limits[]{64*1024,512*1024,2*1024*1024,4*1024*1024};
    return tier<4 ? limits[tier] : 0;
}
} // namespace bp::compat::panel::display
