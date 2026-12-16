// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include "visual_endpoint.hpp"

namespace bp::compat::panel {
inline bool belongsToClient(HWND window,HWND client) {
    return GetPropW(window,L"BetterPhoenix.LayerClient")==client ||
        GetPropW(window,L"BetterPhoenix.ToastClient")==client ||
        GetPropW(window,display::navigationKey)==client ||
        GetPropW(window,display::dialogKey)==client ||
        GetPropW(window,L"BetterPhoenix.DialogClient")==client;
}
inline bool placeLayer(HWND overlay, HWND client, POINT target, bool moved, bool keyboard, bool passive=false, bool front=false) {
    // Keep sibling layers together without reordering them on every tick.
    // Input routing looks up LayerClient. A passive window may share the
    // z-order group but must never be mistaken for a keyboard or mouse target.
    const auto key=!passive ? display::layerKey :
        GetPropW(overlay,display::navigationKey)==client ? display::navigationKey : display::toastKey;
    if (GetPropW(overlay,key)!=client && !SetPropW(overlay,key,client)) return false;
    HWND before = GetWindow(client, GW_HWNDPREV);
    HWND sibling = before;
    for (unsigned n = 0; sibling && (front || sibling != overlay) && n < 64; ++n) {
        // A hidden tool window between workers neither occupies a slot
        // nor sets a promotion boundary. Keep the first visible outsider
        // above every layer, including a newly opened modal.
        if (IsWindowVisible(sibling) && !belongsToClient(sibling,client)) break;
        sibling = GetWindow(sibling, GW_HWNDPREV);
    }
    // Promote once on open, only within this client's contiguous group.
    // An unrelated application above the client stays above the dialog.
    if (front && sibling!=overlay) before=sibling;
    const bool reorder = sibling != overlay && !(keyboard && GetForegroundWindow()==overlay);
    if (!reorder && !moved && IsWindowVisible(overlay)) return true;
    if (!before || (GetWindowLongPtrW(before, GWL_EXSTYLE) & WS_EX_TOPMOST)) before = HWND_TOP;
    const UINT flags = SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSIZE |
        (moved ? 0u : SWP_NOMOVE) | (reorder ? 0u : SWP_NOZORDER);
    if (!SetWindowPos(overlay, before, target.x, target.y, 0, 0, flags)) return false;
    return true;
}
} // namespace bp::compat::panel
