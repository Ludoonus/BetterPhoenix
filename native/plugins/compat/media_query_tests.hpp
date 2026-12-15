// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <cstdio>
#include <cstring>

namespace bp::test {
inline bool responsivePanel(HWND client, compat::JsCompatRuntime& probe) {
    RECT bounds{};
    DWORD pid{};
    GetWindowThreadProcessId(client,&pid);
    if (pid!=GetCurrentProcessId() || !GetWindowRect(client,&bounds)) return false;
    const int x=bounds.left,y=bounds.top,w=bounds.right-x,h=bounds.bottom-y;
    if (w<640 || h<120) return false;
    const auto fail=[&](const char* step) {
        std::printf("FAIL responsive panel %s %ls %.120s\n",step,probe.lastError().c_str(),
            probe.debugRun("String(globalThis.queryProbe?.events)").c_str());
        return false;
    };
    probe.setMotionPreference([] { return false; });
    if (probe.debugRun(R"JS((()=>{
        const host=document.createElement("div");
        document.body.insertBefore(host,document.body.firstChild);
        host.id="query-preview";
        const condition="(min-width: "+window.innerWidth+"px) and (prefers-reduced-motion: no-preference)";
        const query=window.matchMedia(condition), events=[];
        BdApi.DOM.addStyle("query-test","#query-preview{height:24px;background:#112233}"+
            "@media screen and "+condition+"{#query-preview{background:#abcdef}}");
        const size=e=>events.push(e.target===window? "resize" : "bad");
        const effect=e=>events.push(e.target===query ? e.matches : "bad");
        window.addEventListener("resize",size);
        query.addListener(effect);
        globalThis.queryProbe={events,remove(){
            window.removeEventListener("resize",size);
            query.removeListener(effect);
            BdApi.DOM.removeStyle("query-test");
            host.remove();
        }};
        return query.matches;
    })())JS")!="true") return fail("attach");
    const auto paint=[&](int left,int width,uint32_t expected,const char* changes) {
        if (!SetWindowPos(client,nullptr,left,y,width,h,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        probe.tick();
        probe.tick();
        std::vector<uint8_t> pixels;
        int widthOut{},heightOut{};
        if (!probe.paintCompositorSurface(pixels,widthOut,heightOut) || widthOut<16 || heightOut<16 ||
            pixels.size()<static_cast<size_t>(widthOut)*16*4) return false;
        uint32_t color{};
        std::memcpy(&color,pixels.data()+4*(widthOut*8+8),4);
        if (color!=expected) std::printf("FAIL responsive color %08x expected %08x\n",color,expected);
        return color==expected && probe.debugRun("queryProbe.events.join(',')")==changes;
    };
    if (!paint(x+5,w,0xffabcdef,"")) return fail("move");
    if (!paint(x+5,w-16,0xff112233,"false,resize")) return fail("shrink");
    probe.setMotionPreference([] { return true; });
    if (!paint(x,w,0xff112233,"false,resize,resize")) return fail("size and preference");
    probe.setMotionPreference([] { return false; });
    if (!paint(x,w,0xffabcdef,"false,resize,resize,true")) return fail("motion");
    if (probe.debugRun("queryProbe.remove(); true")!="true") return fail("remove");
    probe.setMotionPreference({});
    for (const int width : {w+8,w}) {
        if (!SetWindowPos(client,nullptr,x,y,width,h,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
        probe.tick();
    }
    if (probe.debugRun("queryProbe.events.join(',')")!="false,resize,resize,true") return fail("unsubscribe");
    probe.debugRun("delete globalThis.queryProbe");
    std::puts("PASS responsive panel shared CSS and media events resize move motion and cleanup");
    return true;
}
} // namespace bp::test
