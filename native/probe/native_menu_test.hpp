// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/account_anchor.hpp"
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
    } actual,expected,hole,covered;
    RECT frame{};
    if (!actual.handle || !expected.handle || !hole.handle || !covered.handle || !GetWindowRect(layer,&frame) ||
        GetWindowRgn(layer,actual.handle)!=ERROR)
        throw std::runtime_error("Close any menus covering the panel first");
    struct Receiver {
        HWND window=CreateWindowExW(0,L"Static",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~Receiver() { if (window) DestroyWindow(window); }
    } receiver;
    DWORD pid{};
    if (!receiver.window || !GetWindowThreadProcessId(client,&pid)) throw std::runtime_error("No menu test client");
    using Observer=compat::panel::AccountAnchor;
    Observer menus(client,pid,receiver.window,WM_APP+3,Observer::Scope::menus);
    RECT menuArea{};
    bool seen=false;
    const auto start=Clock::now();
    const LONG width=frame.right-frame.left,height=frame.bottom-frame.top;
    bool cut=false;
    Clock::time_point settling{};
    std::puts("READY open one native menu over the player, then close it");
    std::fflush(stdout);
    while (Clock::now()-start<std::chrono::seconds(25)) {
        MSG message{};
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        RECT now{};
        const bool exists=IsWindow(layer)!=FALSE,visible=IsWindowVisible(layer)!=FALSE;
        const bool measured=GetWindowRect(layer,&now)!=FALSE;
        if (!visible || !measured || !EqualRect(&now,&frame)) {
            RECT current{};GetWindowRect(client,&current);
            std::printf("At %llu ms menu layer exists=%d visible=%d measured=%d expected=%ld,%ld,%ld,%ld actual=%ld,%ld,%ld,%ld client=%ld,%ld,%ld,%ld\n",
                GetTickCount64(),exists,visible,measured,frame.left,frame.top,frame.right,frame.bottom,
                now.left,now.top,now.right,now.bottom,current.left,current.top,current.right,current.bottom);
            throw std::runtime_error("Keep the client and playback stable during the menu check");
        }
        const auto type=GetWindowRgn(layer,actual.handle);
        if (!cut && settling!=Clock::time_point{} && type==ERROR)
            throw std::runtime_error("Menu cutout vanished before the tooltip cleared");
        if (!cut && type!=ERROR) {
            ComPtr<IUIAutomationElement> native;
            RECT bounds{},overlap{};
            if (FAILED(root->FindFirst(TreeScope_Descendants,menu.Get(),&native)) || !native ||
                FAILED(native->get_CurrentBoundingRectangle(&bounds)) || !IntersectRect(&overlap,&frame,&bounds))
                throw std::runtime_error("The cutout did not correspond to a visible menu");
            POINT origin{};
            if (!ClientToScreen(client,&origin)) throw std::runtime_error("Lost menu test client");
            const auto prior=menuArea;
            menuArea=bounds;
            OffsetRect(&menuArea,-origin.x,-origin.y);
            if (settling!=Clock::time_point{} && !EqualRect(&prior,&menuArea))
                throw std::runtime_error("Native menu moved while checking tooltip dismissal");
            POINT point{(overlap.left+overlap.right)/2,(overlap.top+overlap.bottom)/2};
            OffsetRect(&overlap,-frame.left,-frame.top);
            if (!SetRectRgn(expected.handle,0,0,width,height) ||
                !SetRectRgn(hole.handle,overlap.left,overlap.top,overlap.right,overlap.bottom) ||
                CombineRgn(expected.handle,expected.handle,hole.handle,RGN_DIFF)==ERROR ||
                CombineRgn(covered.handle,actual.handle,hole.handle,RGN_AND)!=NULLREGION)
                throw std::runtime_error("Panel still draws over the native menu");
            if (SendMessageW(layer,WM_NCHITTEST,0,MAKELPARAM(point.x,point.y))!=HTTRANSPARENT)
                throw std::runtime_error("Panel still accepts clicks inside the native menu");
            // The button tooltip can linger beside the menu for its exit
            // animation. Never allow a pixel over the menu itself. Require
            // the exact menu-only region while the same menu is still open.
            if (!EqualRgn(expected.handle,actual.handle)) {
                if (settling==Clock::time_point{}) settling=Clock::now();
                if (Clock::now()-settling>std::chrono::milliseconds(250))
                    throw std::runtime_error("Extra native cutout persisted beside the menu");
                MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                continue;
            }
            std::printf("PASS native menu region equals independently measured overlap %ldx%ld, hit transparent\n",
                        overlap.right-overlap.left,overlap.bottom-overlap.top);
            std::fflush(stdout);
            cut=true;
        }
        const auto passive=menus.popovers();
        if (cut && type!=ERROR) {
            for (unsigned i=0;i<passive.count;++i)
                if (EqualRect(&menuArea,&passive.areas[i])) seen=true;
        }
        if (cut && type==ERROR && passive.empty()) {
            if (!seen) throw std::runtime_error("The standalone layer missed the native menu");
            ComPtr<IUIAutomationElement> native;
            if (FAILED(root->FindFirst(TreeScope_Descendants,menu.Get(),&native)) || native)
                throw std::runtime_error("Panel restored while menu was still present");
            std::puts("PASS standalone popup observer matched native menu bounds and released them");
            std::puts("PASS native menu closed, original panel region restored");
            return;
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,5,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    throw std::runtime_error("Did not see a complete native menu open and close");
}
} // namespace bp::test
