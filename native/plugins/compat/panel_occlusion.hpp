// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <array>

namespace bp::compat::panel {
// Native popovers are drawn inside the Phoenix window. A top-level worker
// surface must leave an actual hole for each overlapping native popup so
// both Windows hit testing and composition reach the original control.
struct Popovers {
    std::array<RECT,16> areas{};
    unsigned count{};
    bool full{};
    RECT focusedRow{};
    // A focused native row belongs to a measured list or tree. Only the
    // part visible above the account controls can obscure a plugin slot.
    void focus(RECT row,RECT list,RECT account) {
        RECT visible{}, column{account.left,list.top,account.right,account.top};
        if (IntersectRect(&visible,&row,&list) &&
            visible.bottom-visible.top<list.bottom-list.top)
            IntersectRect(&focusedRow,&visible,&column);
    }
    void add(RECT area) {
        if (IsRectEmpty(&area)) return;
        for (unsigned i=0;i<count;++i) if (EqualRect(&areas[i],&area)) return;
        if (count==areas.size()) { full=true; return; }
        areas[count++]=area;
    }
    bool empty() const { return !count && !full && IsRectEmpty(&focusedRow); }
    bool contains(POINT point) const {
        for (unsigned i=0;i<count;++i) if (PtInRect(&areas[i],point)) return true;
        return full;
    }
    bool operator==(const Popovers& other) const {
        if (count!=other.count || full!=other.full || !EqualRect(&focusedRow,&other.focusedRow)) return false;
        for (unsigned i=0;i<count;++i)
            if (!EqualRect(&areas[i],&other.areas[i])) return false;
        return true;
    }
    Popovers local(RECT panel) const {
        Popovers cuts;
        // Release the complete overlapping panel while navigating by
        // keyboard. Do not punch a strip through its interactive controls.
        RECT active{};
        cuts.full=full || IntersectRect(&active,&panel,&focusedRow);
        for (unsigned i=0;i<count;++i) {
            RECT overlap{};
            if (!IntersectRect(&overlap,&areas[i],&panel)) continue;
            OffsetRect(&overlap,-panel.left,-panel.top);
            cuts.add(overlap);
        }
        return cuts;
    }
};

class LayerOcclusion {
    Popovers current_{};
    SIZE size_{};
public:
    void destroyed() { current_={}; size_={}; }
    bool contains(POINT p) const { return current_.contains(p); }
    const Popovers& cutouts() const { return current_; }
    // Transient plugin windows can live outside their owner panel. Use their
    // own client-relative bounds and leave list focus to the account slot.
    bool applyAtWindow(HWND layer,HWND client,Popovers popups) {
        if (!layer) return true;
        popups.focusedRow={};
        if (popups.empty()) return current_.empty() || apply(layer,{},popups);
        if (!IsWindowVisible(layer)) return true;
        RECT slot{};
        POINT origin{};
        if (!GetWindowRect(layer,&slot) || !client || !ClientToScreen(client,&origin)) return false;
        OffsetRect(&slot,-origin.x,-origin.y);
        return apply(layer,slot,popups);
    }
    bool apply(HWND layer,RECT slot,const Popovers& popups,HRGN shape=nullptr,bool shapeChanged=false) {
        const auto next=popups.local(slot);
        const LONG w=slot.right-slot.left,h=slot.bottom-slot.top;
        if (!shapeChanged && next.empty() && current_.empty()) return true;
        if (!shapeChanged && next==current_ && size_.cx==w && size_.cy==h) return true;
        if (!layer || GetWindowThreadProcessId(layer,nullptr)!=GetCurrentThreadId()) return false;
        HRGN visible{};
        if (shape || !next.empty()) {
            if (w<=0 || h<=0 || w>2048 || h>2048) return false;
            visible=CreateRectRgn(0,0,next.full?0:w,h);
            if (!visible) return false;
            if (shape && CombineRgn(visible,visible,shape,RGN_AND)==ERROR) {
                DeleteObject(visible);
                return false;
            }
            for (unsigned i=0;i<next.count;++i) {
                const auto cut=CreateRectRgnIndirect(&next.areas[i]);
                const bool ok=cut && CombineRgn(visible,visible,cut,RGN_DIFF)!=ERROR;
                if (cut) DeleteObject(cut);
                if (!ok) { DeleteObject(visible); return false; }
            }
        }
        // SetWindowRgn sends synchronous position messages. Hit tests during
        // those callbacks must already use the region being installed.
        const auto previous=current_;
        const auto previousSize=size_;
        current_=next;
        size_={w,h};
        if (!SetWindowRgn(layer,visible,TRUE)) {
            current_=previous;
            size_=previousSize;
            if (visible) DeleteObject(visible);
            return false;
        }
        return true;
    }
};
} // namespace bp::compat::panel
