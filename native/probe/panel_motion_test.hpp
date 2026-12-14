// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

namespace bp::test {
// Only enumerate windows created by this test thread. The bound
// click-through layer is optional and owned by a second runtime.
inline HWND motionSprite(HWND client) {
    struct Result { HWND client,found; unsigned count; } out{client,nullptr,0};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND hwnd,LPARAM data)->BOOL {
        auto& result=*reinterpret_cast<Result*>(data);
        if (GetPropW(hwnd,L"BetterPhoenix.LayerClient")==result.client && IsWindowVisible(hwnd) &&
            (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TRANSPARENT)) {
            result.found=hwnd;
            ++result.count;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&out));
    return out.count==1 ? out.found : nullptr;
}

// Opt-in live measurement. The test owns the layer, never samples desktop
// pixels, and never sends input or changes foreground/z order. In particular
// it does not pump the worker during motion. Report window geometry, not
// display latency. The ordinary portable and CI suites never move Discord.
inline bool measurePanelMotion(HWND client,DWORD pid,HWND layer,const RECT& initialLayer,HWND sprite=nullptr) {
    using Clock=std::chrono::steady_clock;
    constexpr UINT flags=SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER;
    constexpr size_t count=96;
    RECT initial{};
    MONITORINFO monitor{};
    monitor.cbSize=sizeof(monitor);
    LASTINPUTINFO idle{sizeof(LASTINPUTINFO),0};
    DWORD worker{};
    if (!GetWindowRect(client,&initial) || !GetLastInputInfo(&idle) || GetTickCount()-idle.dwTime<60000 ||
        !GetMonitorInfoW(MonitorFromWindow(client,MONITOR_DEFAULTTONULL),&monitor) ||
        !GetWindowThreadProcessId(layer,&worker) || worker!=GetCurrentProcessId() ||
        GetPropW(layer,L"BetterPhoenix.LayerClient")!=client) return false;
    DWORD cloaked{};
    if (FAILED(DwmGetWindowAttribute(layer,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) || cloaked) return false;
    RECT initialSprite{};
    const auto passive=[&] {
        if (!sprite) return true;
        DWORD owner{},hidden{};
        return sprite!=layer && GetWindowThreadProcessId(sprite,&owner)==GetCurrentThreadId() &&
            owner==GetCurrentProcessId() && IsWindowVisible(sprite) &&
            GetPropW(sprite,L"BetterPhoenix.LayerClient")==client &&
            (GetWindowLongPtrW(sprite,GWL_EXSTYLE)&WS_EX_TRANSPARENT) &&
            SUCCEEDED(DwmGetWindowAttribute(sprite,DWMWA_CLOAKED,&hidden,sizeof(hidden))) && !hidden;
    };
    if (!passive() || (sprite && (!GetWindowRect(sprite,&initialSprite) || IsRectEmpty(&initialSprite)))) return false;
    RECT travel=initial;
    InflateRect(&travel,80,24);
    RECT inside{};
    if (!IntersectRect(&inside,&travel,&monitor.rcMonitor) || !EqualRect(&inside,&travel)) return false;
    const auto clientAt=[&](const RECT& expected) {
        DWORD current{};
        RECT seen{};
        return GetWindowThreadProcessId(client,&current) && current==pid &&
            !IsIconic(client) && !IsZoomed(client) && IsWindowVisible(client) &&
            GetWindowRect(client,&seen) && EqualRect(&seen,&expected);
    };
    const auto unoccupied=[&] {
        LASTINPUTINFO input{sizeof(LASTINPUTINFO),0};
        return GetLastInputInfo(&input) && input.dwTime==idle.dwTime &&
            GetForegroundWindow()==client && IsWindowVisible(layer) && passive() &&
            GetPropW(layer,L"BetterPhoenix.LayerClient")==client;
    };
    // SetWindowPos can spend a frame inside the target process. Observe on
    // an independent thread so that this interval stays in the measurement.
    // The driver publishes one immutable request and does not reuse it
    // until the observer has completed both deadlines.
    struct Request { RECT client, panel, sprite; Clock::time_point start; } request{};
    std::array<double,count> first{},positionTime{},clientTime{},trailing{};
    std::atomic<size_t> requested{},completed{};
    std::atomic<bool> ready{};
    size_t early{},late{},spriteEarly{},spriteLate{},panelEarly{},panelLate{},seen{},stable{},following7{},following16{};
    double slowestRead{},largestGap{};
    const auto aligned=[](HWND hwnd,const RECT& expected) {
        RECT r{};
        return GetWindowRect(hwnd,&r) && EqualRect(&r,&expected);
    };
    std::jthread observer([&](std::stop_token stop) {
        ready.store(true);
        for (size_t i=0;i<count;++i) {
            while (requested.load()<=i) {
                if (stop.stop_requested()) return;
                std::this_thread::yield();
            }
            const auto target=request;
            const auto elapsed=[&] {return std::chrono::duration<double,std::milli>(Clock::now()-target.start).count();};
            double lastRead{},arrival=-1,matched=-1;
            bool held=true;
            unsigned requestPhase{},clientPhase{};
            // Always sample the command deadlines, then keep observing until
            // 16 ms after the client itself has moved. A late client is not
            // counted as a timely move, even if both layers catch it at once.
            while (clientPhase<2 && lastRead<128) {
                const bool moved=aligned(client,target.client);
                const bool panelOk=aligned(layer,target.panel);
                const bool spriteOk=!sprite || aligned(sprite,target.sprite);
                const auto at=elapsed();
                largestGap=std::max(largestGap,at-lastRead);
                lastRead=at;
                if (moved && arrival<0) arrival=at;
                const bool together=moved && panelOk && spriteOk;
                if (together) {
                    if (matched<0) matched=at;
                } else if (matched>=0) held=false;
                const double commandDeadline=requestPhase==0 ? 7.0 : 16.0;
                if (requestPhase<2 && at>=commandDeadline) {
                    slowestRead=std::max(slowestRead,at-commandDeadline);
                    if (panelOk && moved) ++(requestPhase==0 ? panelEarly : panelLate);
                    if (sprite && spriteOk && moved) ++(requestPhase==0 ? spriteEarly : spriteLate);
                    if (together && matched<=commandDeadline) ++(requestPhase==0 ? early : late);
                    ++requestPhase;
                }
                const double hostDeadline=arrival+(clientPhase==0 ? 7.0 : 16.0);
                if (arrival>=0 && at>=hostDeadline) {
                    slowestRead=std::max(slowestRead,at-hostDeadline);
                    if (together && matched<=hostDeadline) ++(clientPhase==0 ? following7 : following16);
                    ++clientPhase;
                }
                if (clientPhase<2) std::this_thread::yield();
            }
            if (arrival>=0) ++seen;
            if (matched>=0 && held && clientPhase==2) ++stable;
            first[i]=matched<0 ? lastRead : matched;
            clientTime[i]=arrival<0 ? lastRead : arrival;
            trailing[i]=first[i]-clientTime[i];
            if (matched<0 || matched>7 || !held || clientPhase<2)
                std::printf("Phoenix motion step=%zu client=%.3f together=%.3f observed=%.3f stable=%d\n",
                    i,arrival,matched,lastRead,held);
            completed.store(i+1);
            completed.notify_one();
        }
    });
    while (!ready.load()) std::this_thread::yield();
    RECT last=initial;
    size_t moved{};
    const auto position=[&](const RECT& rect) {
        return SetWindowPos(client,nullptr,rect.left,rect.top,0,0,flags);
    };
    for (size_t i=0;i<count;++i) {
        if (!unoccupied() || !clientAt(last)) {
            LASTINPUTINFO sample{sizeof(LASTINPUTINFO),0};
            const bool unchanged=GetLastInputInfo(&sample) && sample.dwTime==idle.dwTime;
            std::printf("Phoenix motion stopped before %zu idle=%d foreground=%d visible=%d attached=%d expected_bounds=%d\n",
                i,unchanged,GetForegroundWindow()==client,IsWindowVisible(layer)!=FALSE,
                GetPropW(layer,L"BetterPhoenix.LayerClient")==client,clientAt(last));
            break;
        }
        const int step=static_cast<int>((i+1)%32);
        const int dx=step<=8 ? step : step<=24 ? 16-step : step-32;
        RECT next=initial, target=initialLayer, decoration=initialSprite;
        OffsetRect(&next,dx*10,dx*3);
        OffsetRect(&target,dx*10,dx*3);
        OffsetRect(&decoration,dx*10,dx*3);
        request={next,target,decoration,Clock::now()};
        requested.store(i+1);
        const bool ok=position(next)!=FALSE;
        const auto error=ok ? 0 : GetLastError();
        positionTime[i]=std::chrono::duration<double,std::milli>(Clock::now()-request.start).count();
        completed.wait(i);
        if (!ok) {
            std::printf("Phoenix motion SetWindowPos failed step=%zu code=%lu\n",i,error);
            break;
        }
        last=next;
        ++moved;
    }
    observer.request_stop();
    observer.join();
    // Stop on user input or a new placement. Never overwrite a move or
    // resize made by the user, a window manager or another process.
    if (clientAt(last) && !EqualRect(&last,&initial)) position(initial);
    const bool restored=clientAt(initial);
    for (auto* times : {&first,&positionTime,&clientTime,&trailing}) std::sort(times->begin(),times->begin()+moved);
    const auto p95=moved*95/100, peak=moved ? moved-1 : 0;
    std::printf("Phoenix motion observed=%zu stable=%zu client_ms p95=%.3f max=%.3f largest_observer_gap_ms=%.3f\n",
        seen,stable,clientTime[p95],clientTime[peak],largestGap);
    std::printf("Phoenix motion after_client_7ms=%zu after_client_16ms=%zu\n",following7,following16);
    std::printf("Phoenix motion position_call_ms p95=%.3f max=%.3f after_client_ms p95=%.3f max=%.3f\n",
        positionTime[p95],positionTime[peak],trailing[p95],trailing[peak]);
    if (sprite) std::printf("Phoenix motion panel_7ms=%zu panel_16ms=%zu sprite_7ms=%zu sprite_16ms=%zu sprite_size=%ldx%ld\n",
        panelEarly,panelLate,spriteEarly,spriteLate,initialSprite.right-initialSprite.left,initialSprite.bottom-initialSprite.top);
    std::printf("Phoenix motion steps=%zu aligned_7ms=%zu aligned_16ms=%zu first_match_ms p50=%.3f p95=%.3f max=%.3f max_sample_lateness_ms=%.3f restored=%d\n",
        moved,early,late,first[moved/2],first[p95],first[peak],slowestRead,restored);
    return moved==count && seen==count && stable==count && slowestRead<=1.0 &&
        following7==count && following16==count &&
        early==count && late==count && first[peak]<=7.0 && restored && unoccupied() &&
        SUCCEEDED(DwmGetWindowAttribute(layer,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) && !cloaked;
}
} // namespace bp::test
