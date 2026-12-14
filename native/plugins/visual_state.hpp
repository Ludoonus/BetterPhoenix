// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp {
// Only visible panels, sprites, dialogs and toast stacks report a mode.
// A discovered client or an open presentation channel alone proves nothing.
enum class VisualState : DWORD { none, separate, attached, mixed };
constexpr VisualState combineVisuals(VisualState a,VisualState b) {
    return a==VisualState::none ? b : b==VisualState::none || a==b ? a : VisualState::mixed;
}
inline VisualState visibleLayer(HWND window,HWND client,LPCWSTR key,bool attached) {
    if (!window || !client || !IsWindowVisible(window) || GetPropW(window,key)!=client) return VisualState::none;
    return attached ? VisualState::attached : VisualState::separate;
}

// Publish the window identity and its state together so a stale report
// cannot mark a different client as attached after a rescan.
struct VisualReport {
    alignas(8) volatile LONG64 snapshot;
    void publish(HWND client,VisualState state) {
        const auto value=(static_cast<ULONG64>(state)<<32) | HandleToUlong(client);
        InterlockedExchange64(&snapshot,static_cast<LONG64>(value));
    }
    VisualState read(HWND client) {
        const auto value=static_cast<ULONG64>(InterlockedCompareExchange64(&snapshot,0,0));
        const auto state=static_cast<DWORD>(value>>32);
        if (!client || HandleToUlong(client)!=static_cast<DWORD>(value) ||
            state>static_cast<DWORD>(VisualState::mixed)) return VisualState::none;
        return static_cast<VisualState>(state);
    }
};
} // namespace bp
