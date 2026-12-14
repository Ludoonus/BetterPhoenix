// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <cstdio>

namespace bp::test {
// Three independent React roots in three workers. Do not pump the periodic
// JavaScript timers to make a stale position look correct.
inline bool documentFlow(HWND client,const std::filesystem::path& source,compat::JsCompatRuntime& first) {
    using Worker=compat::JsCompatRuntime;
    Worker second(client,{},source),third(client,{},source);
    for (auto* worker:{&second,&third}) {
        worker->enableNativePanel();
        if (!worker->start() || !worker->invokeLifecycle("start")) return false;
        worker->tick();
    }
    const auto a=first.keyboardPanel(), b=second.keyboardPanel(), c=third.keyboardPanel();
    if (!a || !b || !c || a==b || a==c || b==c) return false;
    const auto frames=third.framesRendered();
    const auto stacked=[&](LONG height,bool two=false) {
        RECT top{},mid{},end{};
        const auto deadline=GetTickCount64()+500;
        do {
            if (!GetWindowRect(a,&top) || (!two && !GetWindowRect(b,&mid)) || !GetWindowRect(c,&end)) return false;
            if (top.bottom-top.top==height && top.left==end.left &&
                (two ? top.bottom==end.top : top.bottom==mid.top && mid.bottom==end.top)) return true;
            MSG message{};
            for (int i=0;i<256 && PeekMessageW(&message,nullptr,WM_APP,0xbfff,PM_REMOVE);++i)
                DispatchMessageW(&message);
            MsgWaitForMultipleObjectsEx(0,nullptr,2,QS_SENDMESSAGE|QS_POSTMESSAGE,0);
        } while (GetTickCount64()<deadline);
        std::printf("FAIL flow height=%ld y=%ld,%ld,%ld,%ld,%ld,%ld\n",height,
                    top.top,top.bottom,mid.top,mid.bottom,end.top,end.bottom);
        return false;
    };
    if (!stacked(60)) return false;
    first.setPanelCss(".counter{height:60px!important;}");
    first.tick();
    if (!stacked(82) || !second.invokeLifecycle("stop")) return false;
    second.stop();
    if (IsWindow(b) || !stacked(82,true)) return false;
    first.setPanelCss("");
    first.tick();
    if (!stacked(60,true) || third.framesRendered()!=frames || !third.invokeLifecycle("stop")) return false;
    third.stop();
    if (IsWindow(c) || first.keyboardPanel()!=a) return false;
    std::puts("PASS BetterDiscord three independent documents resize, removal and restoration without sibling uploads");
    // Fractional dimensions must not erode either inset. Use the real
    // layered window, not the stylesheet's unrounded dimensions.
    RECT viewport{},item{};
    POINT origin{};
    if (!GetClientRect(client,&viewport) || !ClientToScreen(client,&origin)) return false;
    first.setPanelCss("#counter-root + div{display:none!important}"
                      "#counter-root{position:fixed;right:17px;bottom:21px;width:150.25px;height:71.25px}");
    first.tick();
    if (first.keyboardPanel()!=a || !GetWindowRect(a,&item) ||
        item.right-item.left!=151 || item.bottom-item.top!=72 ||
        item.right!=origin.x+viewport.right-17 || item.bottom!=origin.y+viewport.bottom-21) {
        std::printf("FAIL fractional frame %ldx%ld insets %ld,%ld\n",
                    item.right-item.left,item.bottom-item.top,
                    origin.x+viewport.right-item.right,origin.y+viewport.bottom-item.bottom);
        return false;
    }
    first.setPanelCss("");
    first.tick();
    if (first.keyboardPanel()!=a || !GetWindowRect(a,&item) ||
        item.right-item.left!=320 || item.bottom-item.top!=60) return false;
    std::puts("PASS BetterDiscord fractional viewport insets and return to flow");
    return true;
}
} // namespace bp::test
