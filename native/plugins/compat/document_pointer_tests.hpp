// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "viewport_pointer.hpp"
#include "js_compat.hpp"
#include <cstdio>
#include <fstream>

namespace bp::test {
inline bool pointerSamples(HWND client) {
    compat::ViewportPointer tracker;
    compat::ViewportPointer::Sample event;
    const auto peer=GetDesktopWindow();
    const auto update=[&](HWND window, HWND target, POINT screen, POINT point) {
        return tracker.observe(window,nullptr,target,screen,point,800,600,event);
    };
    const auto zero=[&] { return event.movement.x==0 && event.movement.y==0; };
    const POINT start{-200,180},inside{30,50};
    if (client==peer || !update(client,client,start,inside) || !zero()) return false;
    for (int i=0;i<1000;++i)
        if (update(client,client,start,inside)) return false;
    // Moving the client under a stationary pointer changes its local
    // position. Physical movement stays zero for that sample.
    if (!update(client,client,start,{14,23}) || !zero() ||
        event.local.x!=14 || event.local.y!=23 ||
        !update(client,client,{-191,178},{23,21}) ||
        event.movement.x!=9 || event.movement.y!=-2) return false;
    // Moving the screen and window together preserves local coordinates.
    if (update(client,client,{-101,200},{23,21}) ||
        !update(client,client,{-100,201},{24,22}) ||
        event.movement.x!=1 || event.movement.y!=1) return false;
    for (const POINT point : {POINT{-1,0},POINT{0,-1},POINT{800,0},POINT{0,600}}) {
        if (update(client,client,{5,6},point) ||
            !update(client,client,start,inside) || !zero()) return false;
    }
    if (update(client,peer,start,{4,6}) || !update(client,client,start,inside) || !zero() ||
        update(nullptr,nullptr,start,inside) || !update(client,client,start,inside) || !zero() ||
        !update(peer,peer,start,inside) || !zero()) return false;
    tracker.reset();
    if (!tracker.observe(client,peer,peer,start,inside,800,600,event) || !zero()) return false;
    return true;
}
inline bool documentPointer(HWND client,const fs::path& workspace) {
    if (!pointerSamples(client)) { std::puts("FAIL viewport pointer samples"); return false; }
    const auto source=workspace/L"DocumentPointer.plugin.js";
    std::ofstream(source) << R"JS(/** @name DocumentPointer */
        module.exports={start(){},stop(){}};
    )JS";
    compat::JsCompatRuntime probe(client,{},source);
    probe.enableNativePanel();
    if (!probe.start() || !probe.invokeLifecycle("start")) return false;
    const auto outcome=probe.debugRun(R"JS((()=>{
        const seen=[];
        const signal=new AbortController();
        const mark=e=>seen.push(e.currentTarget===window ? "win" : "doc");
        const options={clientX:11,clientY:27,movementX:-3,movementY:4,bubbles:true,cancelable:true};
        window.addEventListener("mousemove",mark,true);
        window.addEventListener("mousemove",mark,{capture:true});
        window.addEventListener("mousemove",mark);
        document.addEventListener("mousemove",mark,{capture:true,once:true});
        document.addEventListener("mousemove",mark,{signal:signal.signal});
        document.onmousemove=e=>seen.push(e.x+","+e.y);
        const ev=new window.MouseEvent("mousemove",options);
        if (!(ev instanceof Event) || ev.clientX!==11 || ev.pageX!==11 ||
            ev.clientY!==27 || ev.pageY!==27 || ev.movementX!==-3 || ev.movementY!==4 ||
            ev.screenX!==0 || ev.screenY!==0 || ev.isTrusted) return "shape";
        document.dispatchEvent(ev);
        if (seen.join("/")!=="win/doc/11,27/doc/win" || ev.currentTarget || ev.target!==document)
            return "dispatch "+seen.join("/");
        seen.length=0;
        signal.abort();
        window.removeEventListener("mousemove",mark,false);
        document.onmousemove=null;
        document.dispatchEvent(new MouseEvent("mousemove",options));
        window.removeEventListener("mousemove",mark,true);
        document.dispatchEvent(new MouseEvent("mousemove",options));
        if (seen.join("/")!=="win") return "removal";
        seen.length=0;
        const pointer=new PointerEvent("pointermove",{...options,pointerId:3,pointerType:"mouse",isPrimary:true});
        if (!(pointer instanceof MouseEvent) || !(pointer instanceof window.PointerEvent) ||
            pointer.pointerId!==3 || pointer.pointerType!=="mouse" || !pointer.isPrimary) return "pointer";
        document.addEventListener("pointermove",e=>{e.preventDefault();seen.push(e.pointerId)},{once:true});
        window.onpointermove=mark;
        if (document.dispatchEvent(pointer) || seen.join("/")!=="3/win") return "cancel";
        window.onpointermove=null;
        document.dispatchEvent(new PointerEvent("pointermove",options));
        if (seen.join("/")!=="3/win") return "once";
        return "ok";
    })())JS");
    if (outcome!="ok") { std::printf("FAIL document pointer %s\n",outcome.c_str()); return false; }
    probe.stop();
    std::puts("PASS document pointer movement, stationary suppression, occlusion, deltas, capture, once and abort");
    return true;
}
// Interactive test only. The pointer never moves. Two temporary, nonactivating
// windows move under it. Abort on user activity or a foreground change.
inline bool liveDocumentPointer(HWND client,const fs::path& root) {
    if (!fs::is_regular_file(root/L"portable.flag")) return false;
    const auto source=root/L"SampleMovement.plugin.js";
    if (fs::exists(source)) return false;
    std::ofstream(source) << R"JS(/** @name SampleMovement */
        module.exports={start(){
            globalThis.s=[];
            document.onpointermove=e=>s.push("p"+e.pointerId+"-"+e.pointerType);
            window.addEventListener("mousemove",e=>s.push([
                e.type,e.clientX,e.clientY,e.movementX,e.movementY,e.screenX,e.screenY,
                e.target===document,e.currentTarget===window,e instanceof MouseEvent
            ].join(",")),true);
        },stop(){}};
    )JS";
    compat::JsCompatRuntime probe(client,{},source);
    probe.enableNativePanel();
    if (!probe.start() || !probe.invokeLifecycle("start")) {
        std::printf("FAIL pointer fixture startup %ls %ls\n",probe.error().c_str(),probe.lastError().c_str());
        return false;
    }
    HWND foreground=GetForegroundWindow();
    POINT cursor{};
    LASTINPUTINFO input{sizeof(input)};
    if (!GetLastInputInfo(&input) || GetTickCount()-input.dwTime<60000 || !GetCursorPos(&cursor)) {
        std::puts("SKIP pointer fixture requires a stationary cursor and 60 seconds of idle input");
        return false;
    }
    const auto ready=[&] {
        LASTINPUTINFO now{sizeof(now)};
        POINT position{};
        return GetLastInputInfo(&now) && now.dwTime==input.dwTime && GetCursorPos(&position) &&
            cursor.x==position.x && cursor.y==position.y && foreground==GetForegroundWindow();
    };
    const auto place=[&](HWND window,int x,int y) {
        if (!ready()) { std::puts("FAIL pointer fixture interrupted"); return false; }
        const bool placed=SetWindowPos(window,HWND_TOPMOST,cursor.x-x,cursor.y-y,48,48,
            SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER)!=FALSE;
        if (!placed || GetAncestor(WindowFromPoint(cursor),GA_ROOT)!=window) {
            std::printf("FAIL pointer fixture placement client=%d placed=%d visible=%d\n",
                int(window==client),int(placed),int(IsWindowVisible(window)));
            return false;
        }
        return true;
    };
    const auto poll=[&](const char* expected,int count=1) {
        for (int n=0;n<count;++n) probe.tick();
        const auto delivered=probe.debugRun("s.splice(0).join('/')");
        if (ready() && delivered==expected) return true;
        std::printf("FAIL unexpected document movement %s\n",delivered.c_str());
        return false;
    };
    constexpr char initial[]="p1-mouse/mousemove,21,24,0,0,0,0,true,true,true";
    constexpr char moved[]="p1-mouse/mousemove,11,18,0,0,0,0,true,true,true";
    if (!place(client,21,24) || !poll(initial) || !poll("",100) ||
        !place(client,11,18) || !poll(moved) || !poll("")) return false;
    // WindowFromPoint deliberately looks through static text controls.
    // Reuse the registered client class so the cover really owns the hit.
    const auto type=static_cast<ATOM>(GetClassLongW(client,GCW_ATOM));
    if (!type) return false;
    HWND cover=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,MAKEINTATOM(type),L"",WS_POPUP,
        0,0,48,48,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!cover) return false;
    const bool covered=place(cover,11,18) && poll("",10);
    DestroyWindow(cover);
    if (!covered || !place(client,11,18) || !poll(moved)) return false;
    ShowWindow(client,SW_HIDE);
    if (!poll("",10) || !place(client,11,18) || !poll(moved)) return false;
    if (probe.debugRun("document.onpointermove=null; s.length=0; 'ok'")!="ok" ||
        !place(client,21,24) || !poll("mousemove,21,24,0,0,0,0,true,true,true")) return false;
    ShowWindow(client,SW_HIDE);
    probe.stop();
    std::puts("PASS live document capture, pointer and mouse order, idle, covered, hidden and re-entry");
    return ready();
}
} // namespace bp::test
