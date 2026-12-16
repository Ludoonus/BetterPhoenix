// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include "account_stack.hpp"
#include "../../visible_order.hpp"
#include "account_anchor.hpp"
#include "layer_motion.hpp"
#include "panel_occlusion.hpp"
#include <chrono>
#include <cstdio>

namespace bp::test {
// Check only our test windows. Do not synthesize or forward any client
// input. The physical pointer never needs to enter this offscreen fixture.
inline bool accountListAccess(HWND panel) {
    RECT area{};
    POINT cursor{};
    if (!panel || !GetWindowRect(panel,&area) || (GetCursorPos(&cursor) && PtInRect(&area,cursor))) return false;
    const auto padding=MAKELPARAM(area.left+1,area.top+1);
    const auto control=MAKELPARAM(area.left+160,area.top+127);
    auto hit=[&](LPARAM point){ return SendMessageW(panel,WM_NCHITTEST,0,point); };
    if (hit(padding)!=HTCLIENT || hit(control)!=HTCLIENT) return false;
    SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,-WHEEL_DELTA),padding);
    SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),MAKELPARAM(area.right+1,area.bottom+1));
    if (hit(padding)!=HTCLIENT) return false;
    SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,30),padding);
    auto empty=CreateRectRgn(0,0,0,0);
    if (!empty) return false;
    const auto kind=GetWindowRgn(panel,empty);
    DeleteObject(empty);
    if (kind!=NULLREGION || hit(padding)!=HTTRANSPARENT || hit(control)!=HTTRANSPARENT ||
        !IsWindowVisible(panel)) return false;
    const auto until=GetTickCount64()+600;
    while (GetTickCount64()<until && hit(control)!=HTCLIENT) {
        MSG msg{};
        while (PeekMessageW(&msg,panel,WM_TIMER,WM_TIMER,PM_REMOVE)) DispatchMessageW(&msg);
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_TIMER,0);
    }
    RECT restored{};
    if (hit(padding)!=HTCLIENT || hit(control)!=HTCLIENT || !GetWindowRect(panel,&restored) ||
        !EqualRect(&area,&restored)) return false;
    std::puts("PASS account padding blocks hidden clicks, wheel reveals list, same window and restored hits");
    return true;
}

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
inline bool accountFreshness() {
    compat::panel::AccountFreshness age;
    const RECT original{10,720,330,780},shifted{5,685,325,745};
    RECT slot=original;
    if (age.usable(1,true)) return false;
    age.confirm(100);
    if (!age.usable(2100,false) || age.usable(2101,true)) return false;
    age.confirm(100);
    for (ULONGLONG now=150;now<=5100;now+=50)
        if (age.translated(now,true,slot,shifted) || !age.usable(now,true) || !EqualRect(&original,&slot))
            return false;
    // Neither the 5 px horizontal drift nor the 3 px vertical drift from
    // this reply should be applied to the anchored client coordinates.
    const RECT expanded{10,620,330,780};
    if (!age.translated(5150,true,slot,{15,623,335,783}) || !EqualRect(&expanded,&slot) ||
        !age.translated(5200,true,slot,shifted) || !EqualRect(&original,&slot)) return false;
    // The short extension cannot cross DPI or viewport changes, outlive a
    // stalled provider, or renew a position whose verification expired.
    if (age.usable(5200,false) || !age.usable(5450,true) || age.usable(5451,true) ||
        !age.translated(5500,true,slot,shifted) || age.usable(5500,true) || !IsRectEmpty(&slot)) return false;
    for (bool same:{false,true}) {
        slot=original;
        age.confirm(100);
        age.translated(2050,true,slot,shifted);
        if (!age.usable(2200,true) || age.translated(2201,same,slot,same ? RECT{} : shifted) ||
            age.usable(2201,true)) return false;
    }
    for (const auto& changed:{RECT{10,620,345,780},RECT{10,20,330,880}}) {
        slot=original;
        age.confirm(200);
        if (!age.translated(250,true,slot,changed) || age.usable(250,true) || !IsRectEmpty(&slot)) return false;
        age.confirm(300);
        if (!age.usable(300,true)) return false;
    }
    age.confirm(100);
    age.beforeMenus(700,true,original,original);
    if (!age.usable(2400,true) || !age.usable(2700,true) || age.usable(2701,true)) return false;
    age.confirm(100);
    age.beforeMenus(700,false,original,original);
    age.beforeMenus(800,true,original,expanded);
    age.beforeMenus(900,true,original,shifted);
    age.beforeMenus(1000,true,{},{});
    if (age.usable(2101,true)) return false;
    // Only an expansion of the same identified strip may be sent ahead
    // of a pending menu result. Never free space on an early contraction.
    age.confirm(100);
    slot=original;
    if (age.protectGrowth(180,false,slot,expanded) ||
        age.protectGrowth(181,true,slot,{11,620,331,780}) ||
        age.protectGrowth(182,true,slot,{10,620,330,781}) ||
        age.protectGrowth(183,true,slot,{10,-1,330,780}) ||
        age.protectGrowth(184,true,slot,{10,620,345,780}) ||
        age.protectGrowth(2101,true,slot,expanded) || !EqualRect(&slot,&original)) return false;
    age.confirm(2200);
    if (!age.protectGrowth(2300,true,slot,expanded) || !EqualRect(&slot,&expanded) ||
        age.protectGrowth(2400,true,slot,original) || !EqualRect(&slot,&expanded) ||
        !age.usable(4300,true) || age.usable(4301,true)) return false;
    std::puts("PASS account growth preserves cutouts across contractions and rejects stale or shifted bounds");
    std::puts("PASS independent account measurement before slow popups with strict geometry and age checks");
    std::puts("PASS sustained account movement expiry resize changed controls and recovery");
    return true;
}

inline bool windowReservations(HWND client) {
    if (!accountFreshness()) return false;
    using namespace bp::compat::panel;
    POINT origin{};
    DWORD pid{};
    if (!GetWindowThreadProcessId(client,&pid) || pid!=GetCurrentProcessId() ||
        !ClientToScreen(client,&origin)) return false;
    struct Surface {
        HWND w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"Static",L"",
            WS_POPUP,-30000,-30000,320,80,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        PanelStack claim;
        ~Surface() { claim.reset(); if (w) DestroyWindow(w); }
    };
    using Slot=PanelStack::Slot;
    auto place=[&](Surface& item,int top,int height=80,Slot slot=Slot::account) {
        RECT row{8,480,328,540};
        if (!item.w || !SetLayeredWindowAttributes(item.w,0,255,LWA_ALPHA) ||
            !item.claim.reserve(item.w,client,nullptr,0,height,row,slot) || row.top-height!=top) return false;
        return SetWindowPos(item.w,nullptr,0,0,320,height,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER) &&
            placeLayer(item.w,client,{origin.x+row.left,origin.y+top},true,false);
    };
    Surface first;
    if (!place(first,400)) return false;
    Surface second;
    // Other processes can create hidden windows between workers. They
    // must neither break the reservation nor make a settled row reorder.
    {
        Surface gap;
        constexpr UINT stable=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
        if (!gap.w || !SetLayeredWindowAttributes(gap.w,0,255,LWA_ALPHA) ||
            !SetWindowPos(gap.w,first.w,0,0,0,0,stable|SWP_HIDEWINDOW) ||
            GetWindow(first.w,GW_HWNDNEXT)!=gap.w || IsWindowVisible(gap.w)) return false;
        if (!place(second,320)) {
            std::puts("FAIL hidden neighbor discarded the first reservation");
            return false;
        }
        if (!place(first,400) || GetWindow(first.w,GW_HWNDNEXT)!=gap.w) {
            std::puts("FAIL hidden neighbor reordered a settled row");
            return false;
        }
        // When the same unrelated window is visible, promotion may not
        // cross it. The existing layer must move behind it.
        if (!SetWindowPos(gap.w,first.w,0,0,0,0,stable|SWP_SHOWWINDOW) || !IsWindowVisible(gap.w) ||
            !placeLayer(first.w,client,{},false,false,false,true) ||
            !window_order::directlyBehind(gap.w,first.w)) return false;
    }
    std::puts("PASS shared reservations span hidden windows and stay below visible neighbors");
    Surface third;
    if (!place(third,240) || !place(first,350,130) || !place(second,270) || !place(third,190)) return false;
    RECT shortRow{8,267,328,327};
    if (third.claim.reserve(third.w,client,nullptr,0,80,shortRow)) return false;
    ShowWindow(second.w,SW_HIDE);
    if (!place(third,270)) return false;
    first.claim.reset();
    if (!place(third,400)) return false;

    // A size change at the beginning must also reach a third panel when
    // the second panel merely moved. Notification order is independent
    // from z-order, and a separate notice stack consumes its own space.
    constexpr UINT changed=WM_APP+0x5f0;
    const auto flow=[&](Surface& item,LONG top,LONG h=36,Slot type=Slot::document) {
        RECT area{20,20,340,350};
        if (!item.w || !SetLayeredWindowAttributes(item.w,0,255,LWA_ALPHA) ||
            !item.claim.reserve(item.w,client,item.w,changed,h,area,type) || area.top!=top) return false;
        return SetWindowPos(item.w,nullptr,0,0,320,h,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER) &&
            placeLayer(item.w,client,{origin.x+area.left,origin.y+area.top},true,false);
    };
    const auto notified=[](Surface& item) {
        MSG msg{};
        bool found=false;
        while (PeekMessageW(&msg,item.w,changed,changed,PM_REMOVE)) found=true;
        return found;
    };
    Surface firstDoc,nextDoc,finalDoc,notice,nextNotice;
    if (!flow(firstDoc,20) || !flow(nextDoc,56) || !flow(finalDoc,92) ||
        !flow(notice,20,36,Slot::notice) || !flow(nextNotice,56,36,Slot::notice) ||
        !flow(firstDoc,20,64) || !notified(nextDoc) ||
        !flow(nextDoc,84) || !notified(finalDoc) || !flow(finalDoc,120) ||
        notified(nextNotice) || !place(third,400)) return false;
    ShowWindow(nextDoc.w,SW_HIDE);
    if (!notified(finalDoc) || !flow(finalDoc,84)) return false;
    firstDoc.claim.reset();
    if (!flow(finalDoc,20)) return false;
    std::puts("PASS independent panel stacks, resize, chained movement and hide notification");
    // The player is already visible when a voice connection opens. Later
    // status lines go next to the active call, even with multiple players.
    {
        Surface player,status,secondStatus;
        if (!place(player,300,100) || !place(status,458,22,Slot::voice) ||
            !place(third,378) || !place(player,278,100) ||
            !place(secondStatus,430,28,Slot::voice) || !place(third,350) || !place(player,250,100) ||
            !place(status,446,34,Slot::voice) || !place(secondStatus,418,28,Slot::voice) ||
            !place(third,338) || !place(player,238,100)) return false;
        ShowWindow(status.w,SW_HIDE);
        if (!place(secondStatus,452,28,Slot::voice) || !place(third,372) || !place(player,272,100)) return false;
        secondStatus.claim.reset();
        if (!place(third,400) || !place(player,300,100)) return false;
        std::puts("PASS later voice rows precede account panels, grow, hide and release their space");
    }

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
    // A focus change should affect only the slot that actually covers
    // the visible row. Moving to a peer must restore the original cutouts.
    const RECT list{65,60,330,524},account{8,480,328,538};
    auto focused=menus;
    focused.focus({80,425,268,450},list,account);
    ok=ok && !(menus==focused) && focused.local(slot).full &&
        !focused.local({8,320,328,400}).full &&
        clip.apply(third.w,slot,focused) && GetWindowRgn(third.w,actual)==NULLREGION &&
        clip.contains({128,32}) && clip.apply(third.w,slot,menus) &&
        GetWindowRgn(third.w,actual)==COMPLEXREGION && !clip.contains({128,32});
    Popovers unrelated;
    unrelated.focus({80,12,268,60},list,account);
    unrelated.focus({80,490,268,510},list,account);
    unrelated.focus({420,420,711,465},{360,60,760,524},account);
    unrelated.focus(list,list,account);
    if (!ok || !unrelated.empty()) { DeleteObject(actual); return false; }
    std::puts("PASS native focused row yields only the overlapping slot and preserves menu cutouts");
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
inline constexpr UINT testVoiceControl=WM_APP+0x2a1;
inline int motionClient(bool withAccount=false) {
    const auto w=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"Static",L"",WS_POPUP,
        -24000,-23000,760,790,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!w) return 1;
    if (withAccount) {
        auto group=CreateWindowExW(0,L"Button",L"Account",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,
            10,720,320,60,w,reinterpret_cast<HMENU>(UINT_PTR{77}),GetModuleHandleW(nullptr),nullptr);
        if (!group) return 2;
        int x=5;
        for (auto* name:{L"Mute",L"Deafen",L"User Settings"}) {
            if (!CreateWindowExW(0,L"Button",name,WS_CHILD|WS_VISIBLE,x,15,96,36,group,
                    nullptr,GetModuleHandleW(nullptr),nullptr)) return 3;
            x+=100;
        }
    }
    ShowWindow(w,SW_SHOWNOACTIVATE);
    const auto stop=GetTickCount64()+20000;
    while (IsWindow(w) && GetTickCount64()<stop) {
        MSG message{};
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            if (withAccount && message.hwnd==w && message.message==testVoiceControl) {
                const auto group=GetDlgItem(w,77);
                if (!group) return 4;
                // A real native provider supplies the role, visibility and
                // scope. No user interaction or Discord process is involved.
                for (auto owner:{group,w}) {
                    if (auto prev=GetDlgItem(owner,78)) DestroyWindow(prev);
                }
                const auto mode=message.wParam;
                if (mode) {
                    const auto name=mode==2 ? L"Leave Voice" : mode==3 ? L"Leave Call" :
                        mode==4 ? L"Disconnect device" : L"Disconnect";
                    if (!CreateWindowExW(0,mode==6 ? L"Static" : L"Button",name,
                            WS_CHILD|(mode==7 ? 0 : WS_VISIBLE)|(mode==8 ? WS_DISABLED : 0),
                            8,2,98,13,mode==5 ? w : group,
                            reinterpret_cast<HMENU>(UINT_PTR{78}),GetModuleHandleW(nullptr),nullptr)) return 5;
                }
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,10,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    if (!IsWindow(w)) return 0;
    DestroyWindow(w);
    return 1;
}

// Use a genuine per-pixel layer. A plain HWND or a constant-alpha window
// cannot take the position-only UpdateLayeredWindow path.
inline bool prepareMotionLayer(HWND window) {
    auto dc=CreateCompatibleDC(nullptr);
    if (!dc) return false;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),280,-140,1,32,BI_RGB,0,0,0,0,0};
    void* pixels{};
    auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    bool ok=false;
    if (bitmap && pixels) {
        auto old=SelectObject(dc,bitmap);
        std::fill_n(static_cast<DWORD*>(pixels),280*140,0xff397698u);
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        POINT zero{};
        SIZE size{280,140};
        ok=UpdateLayeredWindow(window,nullptr,nullptr,&size,dc,&zero,0,&blend,ULW_ALPHA)!=FALSE;
        SelectObject(dc,old);
    }
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(dc);
    return ok;
}

// Do not pump the plugin UI thread at all between moves. Rectangle queries
// only inspect the result. A timer or the original UI listener cannot help.
inline bool busyMovement(HWND client,HWND panel,HWND sprite,POINT local) {
    for (int n=0;n<24;++n) {
        const int x=-23900+n*7,y=-22950-n*3,h=790+n;
        if (!SetWindowPos(client,nullptr,x,y,760,h,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        const auto until=GetTickCount64()+500;
        for (;;) {
            RECT a{},b{};
            if (GetWindowRect(panel,&a) && a.left==x+10 && a.top==y+h-170 &&
                a.right-a.left==280 && a.bottom-a.top==140 &&
                (!sprite || (GetWindowRect(sprite,&b) && b.left==x+local.x && b.top==y+local.y))) break;
            if (GetTickCount64()>until) return false;
            Sleep(1);
        }
    }
    std::printf("PASS busy plugin thread 24 moves without pumping messages, layers=%d\n",sprite ? 2 : 1);
    return true;
}

struct MotionPeer {
    PROCESS_INFORMATION info{};
    HWND window{};
    bool valid() const {
        DWORD pid{};
        return window && WaitForSingleObject(info.hProcess,0)==WAIT_TIMEOUT &&
            GetWindowThreadProcessId(window,&pid)==info.dwThreadId && pid==info.dwProcessId;
    }
    ~MotionPeer() {
        if (valid()) PostMessageW(window,WM_CLOSE,0,0);
        if (info.hThread) CloseHandle(info.hThread);
        if (info.hProcess) CloseHandle(info.hProcess);
    }
    bool start(bool withAccount=false) {
        wchar_t exe[4096]{};
        const auto size=GetModuleFileNameW(nullptr,exe,4096);
        if (!size || size>=4096) return false;
        STARTUPINFOW startup{};
        startup.cb=sizeof(startup);
        wchar_t movement[]=L"layer-test --motion-client",account[]=L"layer-test --account-client";
        auto* command=withAccount ? account : movement;
        if (!CreateProcessW(exe,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&info))
            return false;
        const auto limit=GetTickCount64()+5000;
        while (!valid() && GetTickCount64()<limit) {
            if (WaitForSingleObject(info.hProcess,10)!=WAIT_TIMEOUT) return false;
            EnumThreadWindows(info.dwThreadId,[](HWND candidate,LPARAM target)->BOOL {
                if (!IsWindowVisible(candidate)) return TRUE;
                *reinterpret_cast<HWND*>(target)=candidate;
                return FALSE;
            },reinterpret_cast<LPARAM>(&window));
        }
        return valid();
    }
    bool close() {
        DWORD code{};
        if (!valid() || !PostMessageW(window,WM_CLOSE,0,0) ||
            WaitForSingleObject(info.hProcess,3000)!=WAIT_OBJECT_0 ||
            !GetExitCodeProcess(info.hProcess,&code) || code) return false;
        return true;
    }
};

// Connected panels and menus use pixel-free hit windows. While QuickJS
// is running, no ordinary messages are pumped on this worker's thread.
// Exercise an account panel and a menu together, then retire just one.
inline bool busyInputMotion(HWND client,compat::JsCompatRuntime& runtime) {
    using Motion=compat::panel::LayerMotion;
    using Clock=std::chrono::steady_clock;
    struct Surface {
        HWND w=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_NOREDIRECTIONBITMAP,
            L"Static",L"",WS_POPUP|SS_NOTIFY,-23000,-22000,60,35,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        Motion motion;
        ~Surface() { motion.reset(); if (w) DestroyWindow(w); }
    } panel,menu;
    if (!panel.w || !menu.w) return false;
    const auto place=[&](Surface& s,LONG x,LONG y,Motion::Edge edge) {
        ShowWindow(s.w,SW_SHOWNOACTIVATE);
        return s.motion.follow(s.w,client,{x,y},{0,0},{760,790},edge);
    };
    if (!place(panel,17,720,Motion::Edge::bottom) || !place(menu,231,310,Motion::Edge::center)) return false;
    constexpr UINT sentinel=WM_APP+0x2d1;
    if (!PostMessageW(panel.w,sentinel,0,0)) return false;
    const auto frames=runtime.framesRendered();
    std::array<double,24> samples{};
    RECT retired{};
    for (size_t n=0;n<samples.size();++n) {
        const int i=static_cast<int>(n);
        if (i==8) {
            // Replacing a non-tail slot must not lose the surviving input.
            panel.motion.reset();
            if (!place(panel,17,720,Motion::Edge::bottom)) return false;
        }
        if (i==16) {
            menu.motion.reset();
            if (!GetWindowRect(menu.w,&retired)) return false;
        }
        const int x=-24500+9*i,y=-21800-5*i,w=760+2*i,h=790+4*i;
        const auto start=Clock::now();
        if (!SetWindowPos(client,nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        for (;;) {
            // Repeatedly cross the engine's interrupt interval. The only
            // place that services a pending move is the runtime checkpoint.
            if (runtime.debugRun("(()=>{let n=0;while(n<10000)++n;return n;})()")!="10000")
                return false;
            RECT a{},b{};
            if (!GetWindowRect(panel.w,&a) || !GetWindowRect(menu.w,&b)) return false;
            const bool moved=i<16 ? b.left==x+231+i && b.top==y+310+2*i : !!EqualRect(&retired,&b);
            if (moved && a.left==x+17 && a.top==y+h-70 && a.right==a.left+60 && a.bottom==a.top+35) break;
            if (Clock::now()-start>std::chrono::milliseconds(500)) {
                std::printf("FAIL input motion step %d panel offset %ld,%ld menu offset %ld,%ld\n",
                    i,a.left-x,a.top-y,b.left-x,b.top-y);
                return false;
            }
        }
        samples[n]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    MSG queued{};
    if (runtime.framesRendered()!=frames || !PeekMessageW(&queued,panel.w,sentinel,sentinel,PM_REMOVE)) return false;
    std::sort(samples.begin(),samples.end());
    std::printf("PASS busy script input motion panel=24 menu=16 retired=8 uploads=0 p50_ms=%.3f p95_ms=%.3f max_ms=%.3f\n",
        samples[11],samples[22],samples.back());
    return true;
}

// Exercise the polling boundary on the offscreen process. Withhold its
// location event, then replay duplicates after the last genuine change.
inline bool boundedMovementWatch(HWND client) {
    // Hold the observer clock still. No timer jitter or desktop input is
    // required to exercise the boundary that used to drop a paused drag.
    using namespace std::chrono_literals;
    compat::panel::LayerMovementPace pace;
    const auto start=std::chrono::steady_clock::now();
    unsigned calls=0;
    bool moving=true;
    const auto interval=[&](auto elapsed) {
        return pace.next(start+elapsed,[&]{++calls;return moving;});
    };
    pace.begin(start);
    if (interval(0ms)!=500us || interval(23ms)!=500us || interval(24ms)!=2000us ||
        interval(77ms)!=2000us || interval(127ms)!=2000us || calls!=0) return false;
    if (interval(128ms)!=2000us || interval(223ms)!=2000us || calls!=1) return false;
    moving=false;
    if (interval(224ms)!=0us || calls!=2) return false;
    pace.begin(start+300ms);
    if (interval(301ms)!=500us || interval(428ms)!=0us || calls!=3) return false;
    std::puts("PASS drag observer pauses resume throttling exact move loop renewal and retirement");
    compat::panel::LayerMovementWatch watch;
    watch.start(client);
    if (watch.armed() || !watch.sample(client,true) || watch.armed()) return false;
    if (!watch.timer()) {
        std::puts("PASS bounded movement observer event-only fallback");
        return true;
    }
    if (WaitForSingleObject(watch.timer(),0)!=WAIT_TIMEOUT) return false;
    RECT original{};
    if (!GetWindowRect(client,&original)) return false;
    constexpr UINT flags=SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER;
    watch.begin();
    if (!watch.armed() || !SetWindowPos(client,nullptr,original.left+10,original.top,0,0,flags) ||
        WaitForSingleObject(watch.timer(),500)!=WAIT_OBJECT_0 || !watch.sample(client,false)) return false;
    if (!SetWindowPos(client,nullptr,original.left,original.top,0,0,flags) ||
        !watch.sample(client,true)) return false;
    const auto until=GetTickCount64()+1000;
    unsigned ticks{};
    while (watch.armed() && GetTickCount64()<until) {
        if (WaitForSingleObject(watch.timer(),500)!=WAIT_OBJECT_0 ||
            watch.sample(client,false) || !watch.sample(client,true)) return false;
        ++ticks;
    }
    if (!ticks || watch.armed() || WaitForSingleObject(watch.timer(),64)!=WAIT_TIMEOUT) return false;
    std::printf("PASS bounded movement observer resampled a missed move and stopped after %u ticks\n",ticks);
    return true;
}

// A frame sampled before the last drag notification can finish after the
// observer has positioned the layer. Leave the worker blocked between that
// stale commit and the readback. A subsequent client move cannot help.
inline bool lateDuringDrag(HWND client,HWND layer,const char* phase) {
    compat::panel::LayerMovementWatch support;
    support.start(client);
    if (!support.timer()) {
        std::puts("SKIP late drag commit without a movement timer");
        return true;
    }
    RECT clientBefore{},layerBefore{};
    if (!GetWindowRect(client,&clientBefore) || !GetWindowRect(layer,&layerBefore)) return false;
    constexpr int dx=47,dy=-19;
    RECT expected=layerBefore;
    OffsetRect(&expected,dx,dy);
    const auto arrived=[&] {
        const auto limit=GetTickCount64()+500;
        do {
            RECT r{};
            if (GetWindowRect(layer,&r) && EqualRect(&r,&expected)) return true;
            Sleep(1);
        } while (GetTickCount64()<limit);
        return false;
    };
    if (!SetWindowPos(client,nullptr,clientBefore.left+dx,clientBefore.top+dy,0,0,
        SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) || !arrived()) return false;
    Sleep(5);
    POINT stale{layerBefore.left,layerBefore.top};
    if (!UpdateLayeredWindow(layer,nullptr,&stale,nullptr,nullptr,nullptr,0,nullptr,0) || !arrived()) return false;
    std::printf("PASS stale drag commit at %s recovered without another client move or worker tick\n",phase);
    return true;
}

inline bool externalMovement(compat::JsCompatRuntime* sprite=nullptr) {
    using Clock=std::chrono::steady_clock;
    MotionPeer peer;
    if (!peer.start() || !boundedMovementWatch(peer.window)) return false;
    struct TestLayer {
        HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,L"Static",L"",WS_POPUP,
            -23990,-22380,280,140,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~TestLayer() { if (window) DestroyWindow(window); }
    } layer;
    if (!layer.window || !prepareMotionLayer(layer.window)) return false;
    ShowWindow(layer.window,SW_SHOWNOACTIVATE);
    // Even with no new client event, an old bitmap position invalidates
    // the fast path. A worker publishing a new anchor invalidates it too.
    {
        compat::panel::LayerPositionSnapshot positions;
        RECT initial{};
        if (!GetWindowRect(layer.window,&initial) || positions.aligned(0)) return false;
        POINT original{initial.left,initial.top};
        positions.reset(1);
        positions.add(layer.window,original);
        if (positions.aligned(1)) return false;
        positions.commit();
        if (!positions.aligned(1) || positions.aligned(2)) return false;
        POINT stale{original.x+18,original.y-3};
        if (!UpdateLayeredWindow(layer.window,nullptr,&stale,nullptr,nullptr,nullptr,0,nullptr,0) ||
            positions.aligned(1) ||
            !UpdateLayeredWindow(layer.window,nullptr,&original,nullptr,nullptr,nullptr,0,nullptr,0) ||
            !positions.aligned(1)) return false;
        const compat::panel::LayerAnchor base{{0,1},{200,100},compat::panel::LayerEdge::bottom};
        auto offset=base,view=base,edge=base;
        offset.offset.x++; view.view.cy++; edge.edge=compat::panel::LayerEdge::origin;
        if (!(base==base) || base==offset || base==view || base==edge) return false;
        std::puts("PASS drag snapshot invalidated on anchor revision and late bitmap displacement");
    }
    compat::panel::LayerMotion motion;
    if (!motion.follow(layer.window,peer.window,{-23990,-22380},{-24000,-23000},{760,790},
                       compat::panel::LayerMotion::Edge::bottom)) return false;
    if (!lateDuringDrag(peer.window,layer.window,"startup")) return false;
    // Optionally exercise an actual loaded sprite alongside the bottom panel.
    // Only the client from this fixture is moved, never a real client.
    struct SpriteWindow { HWND client{},window{}; } active{peer.window};
    POINT local{};
    if (sprite) {
        sprite->setClientWindowResolver([w=peer.window] { return w; });
        sprite->tick();
        EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM context)->BOOL {
            auto& s=*reinterpret_cast<SpriteWindow*>(context);
            if (!IsWindowVisible(w) || GetPropW(w,L"BetterPhoenix.LayerClient")!=s.client) return TRUE;
            s.window=w;
            return FALSE;
        },reinterpret_cast<LPARAM>(&active));
        if (!active.window || !ClientToScreen(active.window,&local) || !ScreenToClient(peer.window,&local)) return false;
    }
    const auto uploads=sprite ? sprite->framesRendered() : 0;
    if (!busyMovement(peer.window,layer.window,active.window,local)) return false;
    if (!lateDuringDrag(peer.window,layer.window,"settle")) return false;
    if (sprite && !busyInputMotion(peer.window,*sprite)) return false;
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
            POINT point{};
            const bool aligned=!sprite || (ClientToScreen(active.window,&point) && point.x==x+local.x && point.y==y+local.y);
            if (aligned && ClientToScreen(layer.window,&pos) && pos.x==x+10 && pos.y==y+h-170) break;
            if (Clock::now()-start>std::chrono::milliseconds(500)) return false;
            MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_SENDMESSAGE|QS_POSTMESSAGE,MWMO_INPUTAVAILABLE);
        }
        samples[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    motion.reset();
    if (sprite) {
        RECT before{},after{};
        if (!GetWindowRect(layer.window,&before) ||
            !SetWindowPos(peer.window,nullptr,-22320,-22700,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        const auto deadline=GetTickCount64()+500;
        for (;;) {
            RECT r{};
            if (GetWindowRect(active.window,&r) && r.left==-22320+local.x && r.top==-22700+local.y) break;
            if (GetTickCount64()>deadline) return false;
            Sleep(1);
        }
        if (!GetWindowRect(layer.window,&after) || !EqualRect(&before,&after)) return false;
        std::puts("PASS retired layer stayed still while surviving sprite followed");
    }
    if (sprite && sprite->framesRendered()!=uploads) return false;
    if (sprite) std::puts("PASS original sprite and panel tracked 200 external moves without frame uploads");
    // The final client move happened before subscription. There will be no
    // further move or timer notification to correct a late frame.
    POINT at{},src{-24000,-23000},dst{-23990,-22380};
    RECT view{};
    if (!ClientToScreen(peer.window,&at) || !GetClientRect(peer.window,&view) ||
        !compat::panel::LayerMotion::rebase(peer.window,src,dst) ||
        src.x!=at.x || src.y!=at.y || dst.x!=at.x+10 || dst.y!=at.y+620 ||
        !SetWindowPos(layer.window,nullptr,-23990,-22380,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) ||
        !motion.follow(layer.window,peer.window,{-23990,-22380},{-24000,-23000},{760,790},
                       compat::panel::LayerMotion::Edge::bottom)) return false;
    POINT actual{};
    if (!ClientToScreen(layer.window,&actual) || actual.x!=at.x+10 || actual.y!=at.y+view.bottom-170)
        return false;
    motion.reset();
    std::puts("PASS late frame uses current origin and final move before subscription is retained");
    if (!peer.close()) return false;
    std::sort(samples.begin(),samples.end());
    std::printf("PASS external client moves=200 misses=0 position_p50_ms=%.3f position_p95_ms=%.3f max_ms=%.3f\n",
                samples[99],samples[189],samples.back());
    return true;
}
} // namespace bp::test
