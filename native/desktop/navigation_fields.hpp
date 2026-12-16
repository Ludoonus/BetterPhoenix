// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "navigation_target.hpp"
#include <array>

namespace bp::navigation {
struct Location {
    RECT area{};
    bool focus{};
};
inline constexpr size_t fieldLimit=4;
using Fields=std::array<Location,fieldLimit>;

// Selectors describe edit geometry only. Keep the cache independent from
// the foreground selection command. No text, names, values or ranges.
class FieldReader {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    using Element=Ptr<IUIAutomationElement>;
    Ptr<IUIAutomation> api_;
    Ptr<IUIAutomationCondition> edits_;
    Ptr<IUIAutomationCacheRequest> cache_;
    std::array<Element,fieldLimit> targets_{};
    bool focus_{};
    ULONGLONG nextSearch_{};
    bool refresh_{true};

    bool position(IUIAutomationElement* item,DWORD pid,const RECT& view,Location& location) const {
        CONTROLTYPEID type{};
        BOOL enabled{};
        RECT area{};
        if (!item || FAILED(item->get_CachedControlType(&type)) || type!=UIA_EditControlTypeId ||
            FAILED(item->get_CachedIsEnabled(&enabled)) || !enabled ||
            !Reader::visible(item,pid,view,area)) return false;
        VARIANT password{};
        const bool readable=SUCCEEDED(item->GetCachedPropertyValueEx(UIA_IsPasswordPropertyId,TRUE,&password)) &&
            password.vt==VT_BOOL && password.boolVal==VARIANT_FALSE;
        VariantClear(&password);
        if (!readable) return false;
        location={area,focus_ && Reader::keyboardFocus(item)};
        return true;
    }
    void find(HWND client,DWORD pid,const RECT& view,Fields& result) {
        targets_={};
        Element root;
        Ptr<IUIAutomationElementArray> items;
        int count{};
        if (FAILED(api_->ElementFromHandle(client,&root)) || !root ||
            FAILED(root->FindAllBuildCache(TreeScope_Descendants,edits_.Get(),cache_.Get(),&items)) ||
            !items || FAILED(items->get_Length(&count)) || count<1 || count>32) return;
        size_t n=0;
        for (int i=0;i<count;++i) {
            Element item;
            Location at;
            if (FAILED(items->GetElement(i,&item)) || !position(item.Get(),pid,view,at)) continue;
            // Avoid choosing arbitrary fields in a large form.
            if (n==targets_.size()) {
                targets_={};
                result={};
                return;
            }
            targets_[n]=item;
            result[n++]=at;
        }
    }
public:
    bool open(bool trackFocus=false) {
        focus_=trackFocus;
        VARIANT id{};
        id.vt=VT_I4;
        id.lVal=UIA_EditControlTypeId;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api_))) || !api_ ||
            FAILED(api_->CreatePropertyCondition(UIA_ControlTypePropertyId,id,&edits_)) || !edits_ ||
            FAILED(api_->CreateCacheRequest(&cache_)) || !cache_) return false;
        for (auto key:{UIA_IsPasswordPropertyId,UIA_IsOffscreenPropertyId,UIA_IsEnabledPropertyId,
                       UIA_ProcessIdPropertyId,UIA_BoundingRectanglePropertyId,UIA_ControlTypePropertyId})
            if (FAILED(cache_->AddProperty(key))) return false;
        return !focus_ || SUCCEEDED(cache_->AddProperty(UIA_HasKeyboardFocusPropertyId));
    }
    Fields read(HWND client,DWORD pid,const RECT& view,bool changed,ULONGLONG now) {
        Fields result{};
        refresh_|=changed;
        if (refresh_ && now>=nextSearch_) {
            refresh_=false;
            nextSearch_=now+750;
            find(client,pid,view,result);
            return result;
        }
        for (size_t i=0;i<targets_.size();++i) {
            if (!targets_[i]) continue;
            Element item;
            if (FAILED(targets_[i]->BuildUpdatedCache(cache_.Get(),&item)) ||
                !position(item.Get(),pid,view,result[i])) {
                targets_[i].Reset();
                refresh_=true;
            }
        }
        return result;
    }
};
} // namespace bp::navigation
