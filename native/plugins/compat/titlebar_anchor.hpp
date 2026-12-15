// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <string_view>
#include <cstdlib>
#include <utility>

namespace bp::compat::panel {
// Derive a trailing control from the actual button row. Empty title-bar
// space can be used for dragging, so claim only a single measured square.
struct TitlebarGeometry {
    RECT inbox{},help{},minimize{};
    std::array<RECT,128> occupied{};
    unsigned count{};
    bool valid=true;

    void add(RECT box,std::wstring_view name={}) {
        if (IsRectEmpty(&box)) return;
        if (count==occupied.size()) { valid=false; return; }
        occupied[count++]=box;
        RECT* match=name==L"Inbox" ? &inbox : name==L"Help" ? &help :
            name==L"Minimize" ? &minimize : nullptr;
        if (!match) return;
        if (!IsRectEmpty(match)) valid=false;
        *match=box;
    }
    bool slot(const RECT& client,UINT dpi,RECT& out) const {
        if (!valid || dpi<96 || dpi>480 || IsRectEmpty(&client) || IsRectEmpty(&inbox) ||
            IsRectEmpty(&help) || IsRectEmpty(&minimize)) return false;
        const auto px=[&](int v){return MulDiv(v,static_cast<int>(dpi),96);};
        const LONG w=inbox.right-inbox.left,h=inbox.bottom-inbox.top;
        const LONG step=help.left-inbox.left;
        if (w<px(16) || w>px(40) || std::abs(w-h)>1 ||
            std::abs((help.right-help.left)-w)>1 || std::abs(inbox.top-help.top)>1 ||
            std::abs(inbox.bottom-help.bottom)>1 || step<w || step>2*w ||
            minimize.left<help.right || minimize.left-help.right>2*w ||
            minimize.top<client.top-1 || minimize.top>client.top+1 ||
            minimize.bottom>client.top+px(56) || minimize.right>client.right ||
            minimize.bottom<help.bottom || help.top<client.top || inbox.top<client.top ||
            client.right-minimize.left>px(240)) return false;
        RECT box=inbox;
        OffsetRect(&box,-step,0);
        if (box.left<client.left+(client.right-client.left)/2 || box.bottom>client.bottom)
            return false;
        RECT overlap{};
        for (unsigned n=0;n<count;++n)
            if (IntersectRect(&overlap,&box,&occupied[n])) return false;
        out=box;
        return true;
    }
};

// All stored rectangles are client-relative. A pure screen translation
// invalidates only a lookup that was in flight, never a cached slot.
struct TitlebarRefresh {
    RECT view{};
    UINT dpi{};
    ULONGLONG time{};
    bool due(ULONGLONG now,const RECT& next,UINT scale,bool found,bool requested) const {
        if (!time || scale!=dpi || !EqualRect(&view,&next)) return true;
        // Bound provider traffic when this client has no matching row.
        const auto delay=found ? (requested ? 150u : 1100u) : (requested ? 1000u : 2500u);
        return now-time>=delay;
    }
};

class TitlebarReader {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    using Element=Ptr<IUIAutomationElement>;
    Ptr<IUIAutomationCondition> all_;
    Ptr<IUIAutomationCacheRequest> fields_;

    bool prepare(IUIAutomation* api) {
        if (fields_) return true;
        Ptr<IUIAutomationCondition> all;
        Ptr<IUIAutomationCacheRequest> fields;
        if (FAILED(api->CreateTrueCondition(&all)) || !all ||
            FAILED(api->CreateCacheRequest(&fields)) || !fields) return false;
        for (auto id : {UIA_BoundingRectanglePropertyId,UIA_ControlTypePropertyId,
                        UIA_IsOffscreenPropertyId,UIA_ProcessIdPropertyId})
            if (FAILED(fields->AddProperty(id))) return false;
        all_=std::move(all);
        fields_=std::move(fields);
        return true;
    }
public:
    Element locate(IUIAutomation* api,HWND client,DWORD pid,RECT view,UINT dpi,RECT& area) {
        Element root,pane,button;
        POINT origin{};
        if (!api || !ClientToScreen(client,&origin) || !prepare(api) ||
            FAILED(api->ElementFromHandle(client,&root)) || !root) return {};
        TitlebarGeometry row;
        // Only look at direct window children and direct children of its
        // full-client pane. Never descend into the message or channel lists.
        for (bool inside : {false,true}) {
            auto* parent=inside ? pane.Get() : root.Get();
            Ptr<IUIAutomationElementArray> children;
            int count{};
            if (!parent || FAILED(parent->FindAllBuildCache(TreeScope_Children,all_.Get(),fields_.Get(),&children)) ||
                !children || FAILED(children->get_Length(&count)) || count<=0 || count>128) return {};
            for (int n=0;n<count;++n) {
                Element item;
                BOOL hidden{};
                RECT box{};
                int process{};
                CONTROLTYPEID role{};
                if (FAILED(children->GetElement(n,&item)) || !item ||
                    FAILED(item->get_CachedIsOffscreen(&hidden))) return {};
                if (hidden) continue;
                if (FAILED(item->get_CachedBoundingRectangle(&box)) ||
                    FAILED(item->get_CachedControlType(&role)) ||
                    FAILED(item->get_CachedProcessId(&process))) return {};
                if (IsRectEmpty(&box)) continue;
                OffsetRect(&box,-origin.x,-origin.y);
                if (static_cast<DWORD>(process)!=pid) { row.add(box); continue; }
                if (!inside && role==UIA_PaneControlTypeId && EqualRect(&box,&view)) {
                    if (pane) return {};
                    pane=std::move(item);
                    continue;
                }
                // Names are read only for local window buttons in the
                // caption area. Nothing from this reader goes to JavaScript.
                if (role!=UIA_ButtonControlTypeId || box.top<view.top-1 ||
                    box.bottom>view.top+MulDiv(56,static_cast<int>(dpi),96) ||
                    box.left<view.left+(view.right-view.left)/2) { row.add(box); continue; }
                BSTR label{};
                const auto status=item->get_CurrentName(&label);
                const std::wstring_view name(label ? label : L"",SysStringLen(label));
                if (SUCCEEDED(status) && (inside ? (name==L"Inbox" || name==L"Help") : name==L"Minimize")) {
                    row.add(box,name);
                    if (name==L"Inbox") button=item;
                } else row.add(box);
                SysFreeString(label);
            }
        }
        if (!button || !row.slot(view,dpi,area)) return {};
        return button;
    }
};
} // namespace bp::compat::panel
