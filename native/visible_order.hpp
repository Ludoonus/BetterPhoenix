// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp::window_order {
// Hidden tool windows can enter the global z-order between two calls.
// They cannot draw over a dialog or receive a click. Stop at the first
// visible window, even if it belongs to another application. Bound the
// walk in case the list changes while GetWindow traverses it.
inline bool directlyBehind(HWND upper,HWND lower) noexcept {
    if (!upper || !lower || upper==lower || !IsWindowVisible(upper)) return false;
    HWND current=upper;
    for (unsigned i=0;i<64;++i) {
        const auto next=GetWindow(current,GW_HWNDNEXT);
        if (!next || next==current || next==upper) return false;
        if (IsWindowVisible(next)) return next==lower;
        current=next;
    }
    return false;
}
} // namespace bp::window_order
