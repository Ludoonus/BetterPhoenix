// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <string_view>
#pragma comment(lib, "uiautomationcore.lib")

namespace bp::navigation {
inline bool currentPage(std::wstring_view state) {
    bool current=false;
    while (!state.empty()) {
        const auto end=state.find(L';');
        const auto entry=state.substr(0,end);
        if (entry.starts_with(L"current=")) {
            if (current || entry!=L"current=page") return false;
            current=true;
        }
        if (end==state.npos) break;
        state.remove_prefix(end+1);
    }
    return current;
}

inline bool contained(const RECT& outer,const RECT& inner) {
    return inner.right>inner.left && inner.bottom>inner.top &&
        inner.left>=outer.left && inner.top>=outer.top &&
        inner.right<=outer.right && inner.bottom<=outer.bottom;
}
inline bool viewport(HWND client,DWORD pid,RECT& area) {
    DWORD owner{};
    POINT pt{};
    return GetWindowThreadProcessId(client,&owner) && owner==pid && IsWindowVisible(client) &&
        !IsIconic(client) && GetClientRect(client,&area) && ClientToScreen(client,&pt) &&
        OffsetRect(&area,pt.x,pt.y);
}

// MTA only. Read roles, state and bounds, never names, destinations or text.
// A current page is a navigation link. It is not necessarily a channel.
class Reader {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    using Element=Ptr<IUIAutomationElement>;
    Ptr<IUIAutomation> api_;
    Ptr<IUIAutomationCondition> links_;
    Ptr<IUIAutomationCacheRequest> cache_;
    Ptr<IUIAutomationTreeWalker> walker_;
    Element current_;

public:
    static bool visible(IUIAutomationElement* item,DWORD pid,const RECT& view,RECT& bounds) {
        int owner{};
        BOOL hidden{};
        return SUCCEEDED(item->get_CachedProcessId(&owner)) && static_cast<DWORD>(owner)==pid &&
            SUCCEEDED(item->get_CachedIsOffscreen(&hidden)) && !hidden &&
            SUCCEEDED(item->get_CachedBoundingRectangle(&bounds)) && contained(view,bounds);
    }
    static bool keyboardFocus(IUIAutomationElement* item) {
        BOOL value{};
        return SUCCEEDED(item->get_CachedHasKeyboardFocus(&value)) && value;
    }
private:
    static bool selected(IUIAutomationElement* item) {
        BSTR state{};
        if (FAILED(item->get_CachedAriaProperties(&state)) || !state) return false;
        const bool match=currentPage({state,SysStringLen(state)});
        SysFreeString(state);
        return match;
    }
    Element parent(IUIAutomationElement* item,CONTROLTYPEID expected) const {
        Element result;
        CONTROLTYPEID type{};
        if (item && SUCCEEDED(walker_->GetParentElement(item,&result)) && result &&
            SUCCEEDED(result->get_CurrentControlType(&type)) && type==expected) return result;
        return {};
    }
    Element listOf(IUIAutomationElement* item,const RECT& bounds) const {
        const auto row=parent(item,UIA_ListItemControlTypeId);
        auto list=parent(row.Get(),UIA_ListControlTypeId);
        RECT clip{};
        if (!list || FAILED(list->get_CurrentBoundingRectangle(&clip)) || !contained(clip,bounds)) return {};
        return list;
    }
public:
    bool open(bool trackFocus=false) {
        VARIANT id{};
        id.vt=VT_I4;
        id.lVal=UIA_HyperlinkControlTypeId;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api_))) || !api_ ||
            FAILED(api_->get_ControlViewWalker(&walker_)) || !walker_ ||
            FAILED(api_->CreatePropertyCondition(UIA_ControlTypePropertyId,id,&links_)) || !links_ ||
            FAILED(api_->CreateCacheRequest(&cache_)) || !cache_) return false;
        for (auto key:{UIA_AriaPropertiesPropertyId,UIA_IsOffscreenPropertyId,
                       UIA_ProcessIdPropertyId,UIA_BoundingRectanglePropertyId,UIA_ControlTypePropertyId})
            if (FAILED(cache_->AddProperty(key))) return false;
        return !trackFocus || SUCCEEDED(cache_->AddProperty(UIA_HasKeyboardFocusPropertyId));
    }

    // Full discovery is limited to attachment or invalidation. Peer lookup
    // is used only by the independent visible-output check.
    bool find(HWND client,DWORD pid,const RECT& view,RECT& bounds,RECT* peer=nullptr,bool* focus=nullptr) {
        if (focus) *focus=false;
        current_.Reset();
        Element root,found,list;
        Ptr<IUIAutomationElementArray> items;
        int count{};
        if (FAILED(api_->ElementFromHandle(client,&root)) || !root ||
            FAILED(root->FindAllBuildCache(TreeScope_Descendants,links_.Get(),cache_.Get(),&items)) ||
            !items || FAILED(items->get_Length(&count)) || count<1 || count>1024) return false;
        for (int i=0;i<count;i++) {
            Element item;
            RECT candidate{};
            if (FAILED(items->GetElement(i,&item)) || !item || !selected(item.Get()) ||
                !visible(item.Get(),pid,view,candidate)) continue;
            auto owner=listOf(item.Get(),candidate);
            if (!owner) continue;
            if (found) return false;
            found=item;
            list=owner;
            bounds=candidate;
        }
        if (!found) return false;
        current_=found;
        if (focus) *focus=keyboardFocus(found.Get());
        if (!peer) return true;
        for (int i=0;i<count;i++) {
            Element item;
            RECT candidate{},overlap{};
            if (FAILED(items->GetElement(i,&item)) || !item || selected(item.Get()) ||
                !visible(item.Get(),pid,view,candidate) || IntersectRect(&overlap,&bounds,&candidate)) continue;
            const auto owner=listOf(item.Get(),candidate);
            BOOL same{};
            if (owner && SUCCEEDED(api_->CompareElements(list.Get(),owner.Get(),&same)) && same) {
                *peer=candidate;
                return true;
            }
        }
        return false;
    }

    bool refresh(DWORD pid,const RECT& view,RECT& bounds,bool* retained=nullptr,bool* focus=nullptr) {
        if (focus) *focus=false;
        if (retained) *retained=false;
        Element item;
        CONTROLTYPEID type{};
        if (current_ && SUCCEEDED(current_->BuildUpdatedCache(cache_.Get(),&item)) && item &&
            SUCCEEDED(item->get_CachedControlType(&type)) && type==UIA_HyperlinkControlTypeId &&
            selected(item.Get())) {
            // Scrolling can temporarily clip a still-current link. Recheck
            // only this element until it returns or its identity changes.
            if (retained) *retained=true;
            if (focus) *focus=keyboardFocus(item.Get());
            return visible(item.Get(),pid,view,bounds) && listOf(item.Get(),bounds);
        }
        current_.Reset();
        return false;
    }
};
} // namespace bp::navigation
