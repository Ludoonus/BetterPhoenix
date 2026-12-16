// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp::compat {
// Keep the last delivered sample inside this worker. Only local coordinates
// and motion deltas reach JavaScript. Losing the target breaks the sequence.
class ViewportPointer {
    HWND client_{};
    POINT screen_{}, local_{};
public:
    struct Sample { POINT local{}, movement{}; };
    void reset() noexcept { client_=nullptr; }
    bool observe(HWND client, HWND layer, HWND top, POINT desktop, POINT point,
                 int width, int height, Sample& sample) noexcept {
        if (!client || !top || (top!=client && top!=layer) ||
            point.x<0 || point.y<0 || point.x>=width || point.y>=height) {
            reset();
            return false;
        }
        const bool continuing=client_==client;
        const bool moved=!continuing || point.x!=local_.x || point.y!=local_.y;
        sample.local=point;
        sample.movement=continuing ? POINT{desktop.x-screen_.x,desktop.y-screen_.y} : POINT{};
        client_=client;
        screen_=desktop;
        local_=point;
        return moved;
    }
    bool read(HWND client, HWND layer, int width, int height, Sample& sample) noexcept {
        POINT desktop{};
        if (!client || !GetCursorPos(&desktop)) { reset(); return false; }
        POINT point=desktop;
        if (!ScreenToClient(client,&point)) { reset(); return false; }
        const HWND top=point.x>=0 && point.y>=0 && point.x<width && point.y<height ?
            GetAncestor(WindowFromPoint(desktop),GA_ROOT) : nullptr;
        return observe(client,layer,top,desktop,point,width,height,sample);
    }
};
} // namespace bp::compat
