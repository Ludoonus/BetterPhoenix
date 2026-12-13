// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include "account_stack.hpp"
#include "layer_motion.hpp"
#include "panel_occlusion.hpp"
#include <chrono>
#include <cstdio>

namespace bp::test {
// Deliberately do not dispatch WM_TIMER, run JS or request a plugin update.
// A panel that only follows the next tick cannot pass this check.
inline bool followClientMoves(compat::JsCompatRuntime& runtime,HWND client,HWND layer,HWND companion=nullptr) {
    using Clock=std::chrono::steady_clock;
    DWORD pid{};
    if (!GetWindowThreadProcessId(client,&pid) || pid!=GetCurrentProcessId()) return false;
    RECT initial{},panel{},extra{};
    if (!GetWindowRect(client,&initial) || !layer || !IsWindowVisible(layer) || !GetWindowRect(layer,&panel) ||
        (companion && (!IsWindowVisible(companion) || !GetWindowRect(companion,&extra)))) return false;
    const auto before=runtime.framesRendered();
    std::array<double,64> samples{};
    for (size_t i=0;i<=samples.size();++i) {
        const LONG dx=i==samples.size()?0:static_cast<LONG>(320+(i*31)%619);
        const LONG dy=i==samples.size()?0:static_cast<LONG>(457+(i*37)%733);
        const auto start=Clock::now();
        if (!SetWindowPos(client,nullptr,initial.left+dx,initial.top+dy,0,0,
                          SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        auto follows=[&](HWND layerWindow,RECT expected) {
            RECT actual{};
            OffsetRect(&expected,dx,dy);
            return IsWindowVisible(layerWindow) && GetWindowRect(layerWindow,&actual) && EqualRect(&expected,&actual);
        };
        for (;;) {
            // Service WinEvents without consuming queued input or plugin timers.
            MSG msg{};
            PeekMessageW(&msg,nullptr,WM_APP,WM_APP,PM_NOREMOVE);
            if (follows(layer,panel) && (!companion || follows(companion,extra))) break;
            if (Clock::now()-start>std::chrono::milliseconds(500)) return false;
            MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_SENDMESSAGE|QS_POSTMESSAGE,MWMO_INPUTAVAILABLE);
        }
        if (i<samples.size()) samples[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    if (runtime.framesRendered()!=before) return false;
    std::sort(samples.begin(),samples.end());
    std::printf("PASS native movement original panel companion=%d moves=%zu frame_uploads=0 position_p50_ms=%.3f position_p95_ms=%.3f max_ms=%.3f\n",
                companion!=nullptr,samples.size(),samples[31],samples[60],samples.back());
    return true;
}
// Use only offscreen windows owned by this test process. No desktop or
// third-party application needs to be open for the region and order gates.
inline bool windowReservations(HWND client) {
    using namespace bp::compat::panel;
    POINT origin{};
    DWORD pid{};
    if (!GetWindowThreadProcessId(client,&pid) || pid!=GetCurrentProcessId() ||
        !ClientToScreen(client,&origin)) return false;
    struct Surface {
        HWND w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"Static",L"",
            WS_POPUP,-30000,-30000,320,80,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        AccountStack claim;
        ~Surface() { claim.reset(); if (w) DestroyWindow(w); }
    };
    auto place=[&](Surface& item,int top,int height=80) {
        RECT row{8,480,328,540};
        if (!item.w || !SetLayeredWindowAttributes(item.w,0,255,LWA_ALPHA) ||
            !item.claim.reserve(item.w,client,nullptr,0,height,row) || row.top-height!=top) return false;
        return SetWindowPos(item.w,nullptr,0,0,320,height,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER) &&
            placeLayer(item.w,client,{origin.x+row.left,origin.y+top},true,false);
    };
    Surface first;
    if (!place(first,400)) return false;
    Surface second;
    if (!place(second,320)) return false;
    Surface third;
    if (!place(third,240) || !place(first,350,130) || !place(second,270) || !place(third,190)) return false;
    RECT shortRow{8,267,328,327};
    if (third.claim.reserve(third.w,client,nullptr,0,80,shortRow)) return false;
    ShowWindow(second.w,SW_HIDE);
    if (!place(third,270)) return false;
    first.claim.reset();
    if (!place(third,400)) return false;

    LayerOcclusion clip;
    const RECT slot{8,400,328,480};
    Popovers menus;
    menus.add({0,0,40,420});
    menus.add({300,430,400,600});
    menus.add({328,400,700,500}); // adjacent only
    menus.add({0,0,40,420});      // duplicate
    if (menus.count!=3 || !clip.apply(third.w,slot,menus) ||
        !clip.contains({0,0}) || clip.contains({32,20}) || !clip.contains({319,79})) return false;
    HRGN actual=CreateRectRgn(0,0,0,0);
    if (!actual) return false;
    bool ok=GetWindowRgn(third.w,actual)==COMPLEXREGION && !PtInRegion(actual,0,0) &&
        PtInRegion(actual,32,20) && PtInRegion(actual,100,65) && !PtInRegion(actual,319,79);
    // Compare identical clipped windows. GDI initializes a local region
    // cache on first use, so take both counts after a complete cycle.
    ok=ok && clip.apply(third.w,slot,{}) && clip.apply(third.w,slot,menus) &&
        GetWindowRgn(third.w,actual)==COMPLEXREGION;
    GdiFlush();
    const auto before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for (unsigned n=0;n<100 && ok;++n) {
        ok=clip.apply(third.w,slot,{}) && GetWindowRgn(third.w,actual)==ERROR &&
            clip.apply(third.w,slot,menus) && GetWindowRgn(third.w,actual)==COMPLEXREGION;
    }
    GdiFlush();
    const auto after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const RECT narrow{8,400,168,480};
    ok=ok && clip.apply(third.w,narrow,menus) && GetWindowRgn(third.w,actual)==COMPLEXREGION &&
        !PtInRegion(actual,161,40) && PtInRegion(actual,159,40);
    for (LONG i=0;i<18;++i) menus.add({i,450,i+1,460});
    ok=ok && clip.apply(third.w,slot,menus) && GetWindowRgn(third.w,actual)==NULLREGION &&
        clip.apply(third.w,slot,{}) && GetWindowRgn(third.w,actual)==ERROR;
    DeleteObject(actual);
    if (!ok || !before || after>before) {
        std::printf("FAIL native regions valid=%d GDI before=%lu after=%lu\n",ok,before,after);
        return false;
    }
    std::puts("PASS native layer stack resize retirement and 100 menu cutouts without GDI growth");
    return true;
}

// The real client uses a different process. Exercise that code path too,
// with an offscreen peer launched from this exact test executable.
inline int motionClient() {
    const auto w=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"Static",L"",WS_POPUP,
        -24000,-23000,760,790,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!w) return 1;
    ShowWindow(w,SW_SHOWNOACTIVATE);
    const auto stop=GetTickCount64()+15000;
    while (IsWindow(w) && GetTickCount64()<stop) {
        MSG message{};
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,10,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    if (!IsWindow(w)) return 0;
    DestroyWindow(w);
    return 1;
}

inline bool externalMovement() {
    using Clock=std::chrono::steady_clock;
    wchar_t exe[4096]{};
    const auto size=GetModuleFileNameW(nullptr,exe,4096);
    if (!size || size>=4096) return false;
    struct Peer {
        PROCESS_INFORMATION info{};
        HWND window{};
        bool valid() const {
            DWORD pid{};
            return window && WaitForSingleObject(info.hProcess,0)==WAIT_TIMEOUT &&
                GetWindowThreadProcessId(window,&pid)==info.dwThreadId && pid==info.dwProcessId;
        }
        ~Peer() {
            if (valid()) PostMessageW(window,WM_CLOSE,0,0);
            if (info.hThread) CloseHandle(info.hThread);
            if (info.hProcess) CloseHandle(info.hProcess);
        }
    } peer;
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    wchar_t command[]=L"layer-test --motion-client";
    if (!CreateProcessW(exe,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&peer.info))
        return false;
    const auto limit=GetTickCount64()+5000;
    while (!peer.valid() && GetTickCount64()<limit) {
        if (WaitForSingleObject(peer.info.hProcess,10)!=WAIT_TIMEOUT) return false;
        EnumThreadWindows(peer.info.dwThreadId,[](HWND window,LPARAM target)->BOOL {
            if (!IsWindowVisible(window)) return TRUE;
            *reinterpret_cast<HWND*>(target)=window;
            return FALSE;
        },reinterpret_cast<LPARAM>(&peer.window));
    }
    if (!peer.valid()) return false;
    struct TestLayer {
        HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"Static",L"",WS_POPUP,
            -23990,-22380,280,140,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~TestLayer() { if (window) DestroyWindow(window); }
    } layer;
    if (!layer.window) return false;
    ShowWindow(layer.window,SW_SHOWNOACTIVATE);
    compat::panel::LayerMotion motion;
    if (!motion.follow(layer.window,peer.window,{-23990,-22380},{-24000,-23000},{760,790},
                       compat::panel::LayerMotion::Edge::bottom)) return false;
    std::array<double,200> samples{};
    for (int i=0;i<static_cast<int>(samples.size());++i) {
        const int x=-22380+(i*7)%621,y=-23710+(i*5)%788,h=790+i%61;
        if (!peer.valid()) return false;
        const auto start=Clock::now();
        if (!SetWindowPos(peer.window,nullptr,x,y,790,h,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        for (;;) {
            MSG msg{};
            PeekMessageW(&msg,nullptr,WM_APP,WM_APP,PM_NOREMOVE);
            POINT pos{};
            if (ClientToScreen(layer.window,&pos) && pos.x==x+10 && pos.y==y+h-170) break;
            if (Clock::now()-start>std::chrono::milliseconds(500)) return false;
            MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_SENDMESSAGE|QS_POSTMESSAGE,MWMO_INPUTAVAILABLE);
        }
        samples[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    motion.reset();
    DWORD code{};
    if (!peer.valid() || !PostMessageW(peer.window,WM_CLOSE,0,0) ||
        WaitForSingleObject(peer.info.hProcess,3000)!=WAIT_OBJECT_0 ||
        !GetExitCodeProcess(peer.info.hProcess,&code) || code) return false;
    std::sort(samples.begin(),samples.end());
    std::printf("PASS external client moves=200 misses=0 position_p50_ms=%.3f position_p95_ms=%.3f max_ms=%.3f\n",
                samples[99],samples[189],samples.back());
    return true;
}
} // namespace bp::test
