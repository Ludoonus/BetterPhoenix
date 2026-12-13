// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace bp::test {
// Opt-in only. Open and close one native popover in the client while
// this runs. The probe never selects a device, presses a Discord control,
// takes a screenshot or reads menu labels. Region reads are on our layer.
inline void checkNativeMenu(HWND client,HWND layer) {
    using Microsoft::WRL::ComPtr;
    using Clock=std::chrono::steady_clock;
    ComPtr<IUIAutomation> api;
    ComPtr<IUIAutomationElement> root;
    ComPtr<IUIAutomationCondition> menu;
    VARIANT role{};
    role.vt=VT_I4;
    role.lVal=UIA_MenuControlTypeId;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) ||
        FAILED(api->ElementFromHandle(client,&root)) || !root ||
        FAILED(api->CreatePropertyCondition(UIA_ControlTypePropertyId,role,&menu)) || !menu)
        throw std::runtime_error("No native menu provider");
    struct Region {
        HRGN handle=CreateRectRgn(0,0,0,0);
        ~Region() { if (handle) DeleteObject(handle); }
    } actual,expected,hole;
    RECT frame{};
    if (!actual.handle || !expected.handle || !hole.handle || !GetWindowRect(layer,&frame) ||
        GetWindowRgn(layer,actual.handle)!=ERROR)
        throw std::runtime_error("Close any menus covering the panel first");
    const auto start=Clock::now();
    const LONG width=frame.right-frame.left,height=frame.bottom-frame.top;
    bool cut=false;
    std::puts("READY open one native menu over the player, then close it");
    std::fflush(stdout);
    while (Clock::now()-start<std::chrono::seconds(25)) {
        MSG message{};
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        RECT now{};
        if (!IsWindowVisible(layer) || !GetWindowRect(layer,&now) || !EqualRect(&now,&frame))
            throw std::runtime_error("Keep the client and playback stable during the menu check");
        const auto type=GetWindowRgn(layer,actual.handle);
        if (!cut && type!=ERROR) {
            ComPtr<IUIAutomationElement> native;
            RECT bounds{},overlap{};
            if (FAILED(root->FindFirst(TreeScope_Descendants,menu.Get(),&native)) || !native ||
                FAILED(native->get_CurrentBoundingRectangle(&bounds)) || !IntersectRect(&overlap,&frame,&bounds))
                throw std::runtime_error("The cutout did not correspond to a visible menu");
            POINT point{(overlap.left+overlap.right)/2,(overlap.top+overlap.bottom)/2};
            OffsetRect(&overlap,-frame.left,-frame.top);
            if (!SetRectRgn(expected.handle,0,0,width,height) ||
                !SetRectRgn(hole.handle,overlap.left,overlap.top,overlap.right,overlap.bottom) ||
                CombineRgn(expected.handle,expected.handle,hole.handle,RGN_DIFF)==ERROR ||
                !EqualRgn(expected.handle,actual.handle) ||
                SendMessageW(layer,WM_NCHITTEST,0,MAKELPARAM(point.x,point.y))!=HTTRANSPARENT)
                throw std::runtime_error("Native menu overlap still drawn or clickable");
            std::printf("PASS native menu region equals independently measured overlap %ldx%ld, hit transparent\n",
                        overlap.right-overlap.left,overlap.bottom-overlap.top);
            std::fflush(stdout);
            cut=true;
        } else if (cut && type==ERROR) {
            ComPtr<IUIAutomationElement> native;
            if (FAILED(root->FindFirst(TreeScope_Descendants,menu.Get(),&native)) || native)
                throw std::runtime_error("Panel restored while menu was still present");
            std::puts("PASS native menu closed, original panel region restored");
            return;
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,5,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    throw std::runtime_error("Did not see a complete native menu open and close");
}
} // namespace bp::test
