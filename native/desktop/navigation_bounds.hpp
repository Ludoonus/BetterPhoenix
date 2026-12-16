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
    bool observe(RECT view, RECT bounds, ULONGLONG now) {
        OffsetRect(&bounds,-view.left,-view.top);
        const bool changed=!observed_ || now-observed_>500 || !sameExtent(view_,view) ||
                           !EqualRect(&local_,&bounds);
        local_=bounds;
        view_=view;
        observed_=now;
        return changed;
    }
    bool clear() {
        const bool changed=observed_!=0;
        observed_=0;
        return changed;
    }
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

// Separate pointer refreshes from provider queries. Reading every other
// stationary tick leaves time for a retry before the position expires.
class ReadSchedule {
    ULONGLONG next_{};
public:
    bool due(ULONGLONG now,bool requested,bool translating,bool eventSource=true) {
        if (!requested && (translating || now<next_)) return false;
        next_=now+(eventSource ? 220 : 110);
        return true;
    }
};

class HoverSchedule {
    POINT previous_{};
    ULONGLONG until_{};
    bool active_{};
public:
    void observe(bool inWindow,POINT cursor,ULONGLONG now) {
        if (inWindow && (!active_ || cursor.x!=previous_.x || cursor.y!=previous_.y)) until_=now+250;
        active_=inWindow;
        previous_=cursor;
    }
    UINT interval(ULONGLONG now) const { return active_ && now<until_ ? 24 : 125; }
};
} // namespace bp::navigation
