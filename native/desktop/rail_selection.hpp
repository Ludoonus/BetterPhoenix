// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <UIAutomation.h>
#include <wrl.h>
#include <functional>
#include <string_view>
#include <utility>

namespace bp::settings {
// The manager's existing accessibility thread owns all UIA references. The
// event handler only wakes that thread. No item names or IDs go to a worker.
class RailSelection {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    using Element=Ptr<IUIAutomationElement>;
    using Condition=Ptr<IUIAutomationCondition>;
    class Changed final : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
        IUIAutomationEventHandler,IUIAutomationPropertyChangedEventHandler> {
        std::function<void()> signal_;
    public:
        explicit Changed(std::function<void()> signal):signal_(std::move(signal)) {}
        HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement*,EVENTID event) override {
            if (event==UIA_SelectionItem_ElementSelectedEventId) signal_();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*,PROPERTYID property,VARIANT) override {
            if (property==UIA_SelectionItemIsSelectedPropertyId) signal_();
            return S_OK;
        }
    };
    IUIAutomation* api_;
    DWORD pid_{};
    Element rail_,previous_;
    Ptr<IUIAutomationSelectionPattern> selected_;
    Ptr<Changed> handler_;
    bool event_{},property_{};

    bool owned(IUIAutomationElement* item,CONTROLTYPEID kind) const {
        int pid{},type{};
        return item && SUCCEEDED(item->get_CurrentProcessId(&pid)) && static_cast<DWORD>(pid)==pid_ &&
            SUCCEEDED(item->get_CurrentControlType(&type)) && type==kind;
    }
    Condition condition(PROPERTYID property,int code) const {
        Condition result;
        VARIANT value{}; value.vt=VT_I4; value.lVal=code;
        if (FAILED(api_->CreatePropertyCondition(property,value,&result))) return {};
        return result;
    }
    static bool children(const Element& parent,const Condition& kind,int limit,const auto& visit) {
        Ptr<IUIAutomationElementArray> items;
        int count{};
        if (!parent || !kind || FAILED(parent->FindAll(TreeScope_Children,kind.Get(),&items)) || !items ||
            FAILED(items->get_Length(&count)) || count<0 || count>limit) return false;
        for (int index=0;index<count;++index) {
            Element node;
            if (FAILED(items->GetElement(index,&node)) || !node || !visit(node)) return false;
        }
        return true;
    }
    Element locate(HWND client) const {
        Element root,found;
        if (FAILED(api_->ElementFromHandle(client,&root)) || !root) return {};
        const auto pane=condition(UIA_ControlTypePropertyId,UIA_PaneControlTypeId);
        const auto group=condition(UIA_ControlTypePropertyId,UIA_GroupControlTypeId);
        const auto tree=condition(UIA_ControlTypePropertyId,UIA_TreeControlTypeId);
        Condition home;
        VARIANT marker{}; marker.vt=VT_BSTR; marker.bstrVal=SysAllocString(L"rail-home");
        if (!marker.bstrVal) return {};
        const auto code=api_->CreatePropertyCondition(UIA_AutomationIdPropertyId,marker,&home);
        VariantClear(&marker);
        if (FAILED(code) || !home) return {};
        // Match the shallow, verified Phoenix shell, never a search result,
        // nested folder, plugin tree or generic selected list row.
        const bool ok=children(root,pane,4,[&](const Element& page) {
            return children(page,group,24,[&](const Element& region) {
                return children(region,tree,4,[&](const Element& candidate) {
                    Element anchor;
                    if (FAILED(candidate->FindFirst(TreeScope_Children,home.Get(),&anchor))) return false;
                    if (!anchor) return true;
                    if (found || !owned(candidate.Get(),UIA_TreeControlTypeId) ||
                        !owned(anchor.Get(),UIA_TreeItemControlTypeId)) return false;
                    found=candidate;
                    return true;
                });
            });
        });
        return ok ? found : Element{};
    }
    Element selection() const {
        Ptr<IUIAutomationElementArray> result;
        int count{};
        Element item;
        if (!selected_ || FAILED(selected_->GetCurrentSelection(&result)) || !result ||
            FAILED(result->get_Length(&count)) || count!=1 || FAILED(result->GetElement(0,&item)) ||
            !owned(item.Get(),UIA_TreeItemControlTypeId)) return {};
        BSTR marker{};
        if (FAILED(item->get_CurrentAutomationId(&marker)) || !marker) return {};
        const bool supported=navigable({marker,SysStringLen(marker)});
        SysFreeString(marker);
        return supported ? item : Element{};
    }
public:
    static bool navigable(std::wstring_view marker) {
        return marker==L"rail-home" || marker==L"rail-guild" || marker==L"rail-discover";
    }
    explicit RailSelection(IUIAutomation* api):api_(api) {}
    RailSelection(const RailSelection&)=delete;
    ~RailSelection() { reset(); }
    void reset() {
        if (property_) api_->RemovePropertyChangedEventHandler(rail_.Get(),handler_.Get());
        if (event_) api_->RemoveAutomationEventHandler(UIA_SelectionItem_ElementSelectedEventId,rail_.Get(),handler_.Get());
        property_=event_=false;
        handler_.Reset(); previous_.Reset(); selected_.Reset(); rail_.Reset(); pid_=0;
    }
    bool bind(HWND client,DWORD pid,std::function<void()> wake) {
        reset();
        DWORD owner{};
        if (!api_ || !pid || !GetWindowThreadProcessId(client,&owner) || owner!=pid) return false;
        pid_=pid;
        rail_=locate(client);
        if (!rail_ || FAILED(rail_->GetCurrentPatternAs(UIA_SelectionPatternId,IID_PPV_ARGS(&selected_))) ||
            !selected_) return false;
        handler_=Microsoft::WRL::Make<Changed>(std::move(wake));
        if (!handler_) return false;
        event_=SUCCEEDED(api_->AddAutomationEventHandler(UIA_SelectionItem_ElementSelectedEventId,
            rail_.Get(),TreeScope_Subtree,nullptr,handler_.Get()));
        PROPERTYID prop=UIA_SelectionItemIsSelectedPropertyId;
        property_=SUCCEEDED(api_->AddPropertyChangedEventHandlerNativeArray(
            rail_.Get(),TreeScope_Subtree,nullptr,handler_.Get(),&prop,1));
        if (!event_ && !property_) { reset(); return false; }
        previous_=selection();
        return true;
    }
    bool changed() {
        auto now=selection();
        if (!now) return false;
        auto prior=std::exchange(previous_,now);
        BOOL same=TRUE;
        return prior && SUCCEEDED(api_->CompareElements(prior.Get(),now.Get(),&same)) && !same;
    }
};
} // namespace bp::settings
