// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <atomic>
#include <exception>
#include <memory>
#include <thread>

namespace bp::shortcuts {
// The manager owns both the permission and the target. Neither HWNDs, UIA
// selectors, coordinates nor arbitrary setting names cross the JS boundary.
struct SettingsAction {
    HWND client{};
    DWORD pid{};
    ULONGLONG deadline{};
    std::atomic<bool> cancelled{};
    enum class Result { working, cancelled, unavailable, invoked };
    std::atomic<Result> result{Result::working};

    bool current() const {
        DWORD actual{};
        return !cancelled.load() && GetTickCount64()<deadline &&
            client && pid && IsWindowVisible(client) && !IsIconic(client) &&
            GetWindowThreadProcessId(client,&actual) && pid==actual && GetForegroundWindow()==client;
    }
    Result open() const {
        using Microsoft::WRL::ComPtr;
        if (!current()) return Result::cancelled;
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return Result::unavailable;
        struct Com { ~Com() { CoUninitialize(); } } com;
        ComPtr<IUIAutomation2> api;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) ||
            !api || FAILED(api->put_ConnectionTimeout(500)) || FAILED(api->put_TransactionTimeout(500)))
            return Result::unavailable;
        if (!current()) return Result::cancelled;
        ComPtr<IUIAutomationElement> root;
        ComPtr<IUIAutomationCondition> kind,id,match;
        VARIANT property{};
        property.vt=VT_I4;
        property.lVal=UIA_ButtonControlTypeId;
        if (FAILED(api->ElementFromHandle(client,&root)) || !root ||
            FAILED(api->CreatePropertyCondition(UIA_ControlTypePropertyId,property,&kind)) || !kind)
            return Result::unavailable;
        property.vt=VT_BSTR;
        property.bstrVal=SysAllocString(L"user-panel-settings");
        if (!property.bstrVal) return Result::unavailable;
        const auto named=api->CreatePropertyCondition(UIA_AutomationIdPropertyId,property,&id);
        VariantClear(&property);
        if (FAILED(named) || !id || FAILED(api->CreateAndCondition(kind.Get(),id.Get(),&match)) || !match)
            return Result::unavailable;
        ComPtr<IUIAutomationElementArray> buttons;
        ComPtr<IUIAutomationElement> button;
        ComPtr<IUIAutomationInvokePattern> invoke;
        int count{},owner{};
        BOOL enabled=FALSE,offscreen=TRUE;
        if (FAILED(root->FindAll(TreeScope_Descendants,match.Get(),&buttons)) || !buttons ||
            FAILED(buttons->get_Length(&count)) || count!=1 ||
            FAILED(buttons->GetElement(0,&button)) || !button ||
            FAILED(button->get_CurrentProcessId(&owner)) || static_cast<DWORD>(owner)!=pid ||
            FAILED(button->GetCurrentPatternAs(UIA_InvokePatternId,IID_PPV_ARGS(&invoke))) || !invoke ||
            FAILED(button->get_CurrentIsEnabled(&enabled)) || !enabled ||
            FAILED(button->get_CurrentIsOffscreen(&offscreen)) || offscreen)
            return Result::unavailable;
        if (!current()) return Result::cancelled;
        return SUCCEEDED(invoke->Invoke()) ? Result::invoked : Result::unavailable;
    }
};

// One bounded lookup at a time. The UI thread never waits on a provider,
// including on quit. The task owns its inputs through COM teardown.
class SettingsLauncher {
    std::shared_ptr<SettingsAction> running_;
public:
    using Result=SettingsAction::Result;
    ~SettingsLauncher() { cancel(); }
    void cancel() { if (running_) running_->cancelled=true; }
    bool busy() const { return running_!=nullptr; }
    bool start(HWND client,DWORD pid,ULONGLONG deadline) {
        if (running_) return false;
        try {
            auto request=std::make_shared<SettingsAction>();
            request->client=client;
            request->pid=pid;
            request->deadline=deadline;
            if (!request->current()) return false;
            std::thread([request] { request->result=request->open(); }).detach();
            running_=std::move(request);
            return true;
        } catch (const std::exception&) { return false; }
    }
    Result poll() {
        if (!running_) return Result::cancelled;
        const auto outcome=running_->result.load();
        if (outcome!=Result::working) running_.reset();
        return outcome;
    }
};
} // namespace bp::shortcuts
