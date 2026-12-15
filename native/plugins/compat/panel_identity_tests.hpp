// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_access.hpp"

namespace bp::test {
// Keep both kinds of reader across a structural update at child index 1.
// A request made through the old button must never reach its replacement.
inline bool retainedPanelAction(HWND client,const fs::path& workspace) {
    const auto source=workspace/L"RetainedButton.plugin.js";
    if (fs::exists(source) || !(std::ofstream(source) << R"JS(/** @name RetainedButton */
        module.exports = {
            start() {
                globalThis.calls=[];
                globalThis.showButton=name=>{
                    const item=BdApi.DOM.createElement("button",{textContent:name});
                    item.addEventListener("click",()=>calls.push(name));
                    document.body.replaceChildren(item);
                };
                showButton("Original");
            },
            stop() { document.body.replaceChildren(); }
        };
    )JS")) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.enableNativePanel();
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return false;
    runtime.tick();
    auto window=runtime.keyboardPanel();
    using Microsoft::WRL::ComPtr;
    ComPtr<IAccessible> old;
    if (!window || FAILED(AccessibleObjectFromWindow(window,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&old))) || !old)
        return false;
    VARIANT first{};
    first.vt=VT_I4;
    first.lVal=1;
    long left{},top{},width{},height{};
    if (old->accLocation(&left,&top,&width,&height,first)!=S_OK || width<=0 || height<=0) return false;
    // A click can be posted before the worker processes the hide. It must
    // not be delivered after the same control is exposed again.
    for (bool alreadyDispatched:{false,true}) {
        if (old->accDoDefaultAction(first)!=S_OK) return false;
        if (alreadyDispatched) {
            // Deliver the panel message only. Pumping all messages here
            // would also activate the button before it was hidden.
            MSG request{};
            constexpr auto action=compat::panel::accessAction;
            if (!PeekMessageW(&request,window,action,action,PM_REMOVE)) return false;
            DispatchMessageW(&request);
        }
        if (runtime.debugRun("calls.length")!="0") return false;
        ShowWindow(window,SW_HIDE);
        ShowWindow(window,SW_SHOWNOACTIVATE);
        pumpFor(std::chrono::milliseconds(15));
        runtime.tick();
        if (runtime.debugRun("calls.length")!="0") {
            std::printf("FAIL deferred action crossed a hide dispatched=%d\n",alreadyDispatched);
            return false;
        }
        old.Reset();
        if (FAILED(AccessibleObjectFromWindow(window,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&old))) || !old)
            return false;
    }
    const auto resume=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!resume) return false;
    std::atomic<unsigned> stage{};
    std::atomic<bool> cancel{},done{};
    std::thread reader([&] {
        if (SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
            const auto test=[&]() {
                ComPtr<IUIAutomation> api;
                if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))))
                    return;
                auto find=[&](const wchar_t* name,ComPtr<IUIAutomationInvokePattern>& invoke) {
                    ComPtr<IUIAutomationElement> root,item;
                    ComPtr<IUIAutomationCondition> condition;
                    VARIANT label{};
                    label.vt=VT_BSTR;
                    label.bstrVal=SysAllocString(name);
                    RECT location{};
                    const bool matched=label.bstrVal && SUCCEEDED(api->ElementFromHandle(window,&root)) && root &&
                        SUCCEEDED(api->CreatePropertyCondition(UIA_NamePropertyId,label,&condition)) && condition &&
                        SUCCEEDED(root->FindFirst(TreeScope_Descendants,condition.Get(),&item)) && item &&
                        SUCCEEDED(item->get_CurrentBoundingRectangle(&location)) &&
                        location.left==left && location.top==top && location.right==left+width &&
                        location.bottom==top+height &&
                        SUCCEEDED(item->GetCurrentPatternAs(UIA_InvokePatternId,IID_PPV_ARGS(&invoke))) && invoke;
                    VariantClear(&label);
                    return matched;
                };
                auto pause=[&](unsigned phase) {
                    stage=phase;
                    return WaitForSingleObject(resume,5000)==WAIT_OBJECT_0 && !cancel.load();
                };
                ComPtr<IUIAutomationInvokePattern> previous,now;
                if (!find(L"Original",previous) || FAILED(previous->Invoke()) || !pause(1)) return;
                // A stale request may be rejected synchronously or simply
                // discarded. The assertion below checks the actual callback.
                previous->Invoke();
                if (!pause(2) || !find(L"Replacement",now) || FAILED(now->Invoke())) return;
                stage=3;
            };
            test();
            CoUninitialize();
        }
        done=true;
    });
    auto read=[&](unsigned expected) {
        auto until=GetTickCount64()+6000;
        while (!done && stage<expected && GetTickCount64()<until)
            pumpFor(std::chrono::milliseconds(10));
        pumpFor(std::chrono::milliseconds(120));
        runtime.tick();
        return stage==expected;
    };
    bool ok=read(1) && runtime.debugRun("calls.join()")=="Original" &&
        runtime.debugRun("document.body.firstChild.textContent='Renamed'; 'ok'")=="ok";
    runtime.tick();
    BSTR name{};
    const bool updated=old->get_accName(first,&name)==S_OK && name && !std::wcscmp(name,L"Renamed");
    SysFreeString(name);
    ok=ok && updated && runtime.debugRun("showButton('Replacement'); 'ok'")=="ok";
    runtime.tick();
    long count{};
    const bool stale=old->get_accChildCount(&count)==S_OK && !count &&
        old->accDoDefaultAction(first)==E_INVALIDARG;
    SetEvent(resume);
    ok=ok && read(2) && runtime.debugRun("calls.join()")=="Original";
    if (!stale || !ok)
        std::printf("FAIL retired control updated=%d retired=%d phase=%u calls=%.120s\n",updated,stale,stage.load(),runtime.debugRun("calls.join()").c_str());
    SetEvent(resume);
    ok=ok && read(3) && runtime.debugRun("calls.join()")=="Original,Replacement";
    cancel=true;
    SetEvent(resume);
    while (!done) pumpFor(std::chrono::milliseconds(10));
    reader.join();
    CloseHandle(resume);
    if (!ok || !stale || !runtime.invokeLifecycle("stop")) {
        std::printf("FAIL retained action phase=%u calls=%.120s\n",stage.load(),runtime.debugRun("calls.join()").c_str());
        return false;
    }
    runtime.stop();
    std::puts("PASS independent UIA and MSAA readers retire a replaced button and only activate the current control");
    return true;
}
} // namespace bp::test
