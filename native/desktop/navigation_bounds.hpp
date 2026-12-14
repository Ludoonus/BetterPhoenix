// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>

namespace bp::navigation {
inline bool sameExtent(RECT a, RECT b) {
    return a.right-a.left==b.right-b.left && a.bottom-a.top==b.bottom-b.top;
}

// UI Automation returns desktop coordinates. Keep the last good link in
// client coordinates so dragging the window requires no accessibility calls.
class LinkBounds {
    RECT local_{},view_{};
    ULONGLONG observed_{};
public:
    void observe(RECT view, RECT bounds, ULONGLONG now) {
        OffsetRect(&bounds,-view.left,-view.top);
        local_=bounds;
        view_=view;
        observed_=now;
    }
    void clear() { observed_=0; }
    bool sample(RECT view, bool translating, ULONGLONG now, RECT& bounds) {
        if (!observed_ || !sameExtent(view_,view) || now-observed_>500) return false;
        // Active translations extend the cache only while the UI thread
        // keeps sampling. A stopped reader or a pause still times out.
        if (translating) observed_=now;
        bounds=local_;
        OffsetRect(&bounds,view.left,view.top);
        return true;
    }
};
} // namespace bp::navigation
