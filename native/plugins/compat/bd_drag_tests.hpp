// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <fstream>

namespace bp::test {
// A direct DOM package exercises the same gesture path as React, including
// overlap, a clickable handle and drops on a descendant of the receiver.
inline bool panelDrag(HWND client,const fs::path& workspace) {
    const auto source=workspace/L"LocalDrag.plugin.js";
    std::ofstream(source)<<R"JS(/** @name LocalDrag */
        module.exports = {
            start() {
                const el=(parent,css)=>{
                    const node=document.createElement("div");
                    Object.assign(node.style,css);
                    parent.appendChild(node);
                    return node;
                };
                const stage=el(document.body,{position:"relative",height:"120px"});
                const row={position:"absolute",left:"12px",right:"20px",height:"40px"};
                const source=el(stage,{...row,top:"8px",backgroundColor:"#10203a",zIndex:"2"});
                source.draggable=true;
                const handle=el(source,{height:"32px"});
                handle.onclick=()=>events.push("click");
                const back=el(stage,{...row,top:"8px",backgroundColor:"#991122"});
                back.onclick=()=>events.push("back");
                const sink=el(stage,{...row,bottom:"8px",backgroundColor:"#234578"});
                const child=el(sink,{height:"36px"});
                Object.assign(globalThis,{source,sink,child,stage,events:[],allow:true,preventStart:false});
                source.addEventListener("dragstart",e=>{
                    const t=globalThis.transfer=e.dataTransfer;
                    t.setData("Text","inside");
                    t.setData("URL","temporary");
                    t.clearData("text/uri-list");
                    let limit=false;
                    try { t.setData("large","x".repeat(8193)); } catch { limit=true; }
                    events.push(limit && e.target===source && e.currentTarget===source &&
                        t.getData("text/plain")==="inside" && t.types.join()==="text/plain" ? "start" : "bad");
                    if (preventStart) e.preventDefault();
                });
                for (const type of ["dragenter","dragleave","dragover","drop"])
                    sink.addEventListener(type,e=>{
                        if (e.target!==child || e.currentTarget!==sink || e.dataTransfer!==transfer)
                            events.push("target");
                        if (type==="dragover") {
                            transfer.setData("text","wrong");
                            events.push([type,e.clientX,e.clientY,transfer.getData("text")].join("/"));
                            if (allow) e.preventDefault();
                        } else if (type==="drop") {
                            e.preventDefault();
                            e.stopPropagation();
                            events.push(transfer.getData("TEXT"));
                        } else events.push(type);
                    });
                stage.ondrop=()=>events.push("unexpected");
                source.ondragend=e=>events.push("end/"+e.dataTransfer.dropEffect);
            },
            stop() { document.body.replaceChildren(); }
        };
    )JS";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime probe(client,{},source);
    probe.setPanelDpiResolver([](HWND){return 144u;});
    probe.enableNativePanel();
    if (!probe.start() || !probe.invokeLifecycle("start")) {
        std::printf("FAIL direct DOM drag start %.180ls %.180ls\n",probe.error().c_str(),probe.lastError().c_str());
        return false;
    }
    // Anchor this package in a DPI-aware slot. Free-floating DOM overlays
    // keep their native-pixel coordinate system for pointer-following UI.
    probe.debugRun("stage.slot='accountPanel'");
    probe.tick();
    const auto panel=panelFor(client);
    const auto check=[&](const char* js,const char* expected) {
        const auto result=probe.debugRun(js);
        if (result==expected) return true;
        std::printf("FAIL direct DOM drag expected %.190s got %.190s\n",expected,result.c_str());
        return false;
    };
    if (!panel) {
        std::printf("FAIL direct DOM drag missing panel at 150%% DPI %.180ls %.180ls\n",
            probe.error().c_str(),probe.lastError().c_str());
        return false;
    }
    if (!check(R"JS((()=>{
        const a=source.getBoundingClientRect(),b=sink.getClientRects()[0];
        const r=DOMRect.fromRect({x:8,y:3,width:-6,height:1});
        return [a.left,a.top,a.width,a.height,b.right,b.bottom,sink.offsetWidth,
            sink.clientHeight,r.left,r.right,JSON.parse(JSON.stringify(b)).top].join();
    })())JS","12,8,288,40,300,112,288,40,2,8,72")) return false;
    std::vector<uint8_t> pixels;
    int w{},h{};
    if (!probe.paintCompositorSurface(pixels,w,h) || w!=480 || h!=180 ||
        pixels[(30*w+60)*4]!=0x3a || pixels[(123*w+60)*4]!=0x78) {
        std::printf("FAIL direct DOM drag stacking %dx%d\n",w,h);
        return false;
    }
    const auto down=[&]{SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(60,30));};
    const auto move=[&](int x,int y){SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,y));};
    const auto up=[&](int y){SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(60,y));probe.tick();};
    const auto over=[&]{
        down();
        for (int i=0;i<256;++i) move(60+i%13,120+i%8);
        move(60,123);
        probe.tick();
    };
    const auto events=[&](const char* expected){return check("events.splice(0).join()",expected);};
    down(); move(61,30); up(30);
    if (!events("click")) return false;
    over(); up(123);
    if (!events("start,dragenter,dragover/40/82/,inside,end/move") ||
        !check("transfer.types.length===0 && transfer.getData('text')===''","true")) return false;
    over();
    ReleaseCapture();
    up(123);
    if (!events("start,dragenter,dragover/40/82/,dragleave,end/none")) return false;
    probe.debugRun("allow=false");
    over(); up(123);
    if (!events("start,dragenter,dragover/40/82/,dragleave,end/none")) return false;
    probe.debugRun("allow=true; preventStart=true");
    over(); up(123);
    if (!events("start")) return false;
    probe.debugRun("preventStart=false");
    over();
    probe.debugRun("source.remove()");
    up(123);
    if (!events("start,dragenter,dragover/40/82/,dragleave,end/none") ||
        !check("source.getClientRects().length===0 && source.getBoundingClientRect().width===0","true"))
        return false;
    probe.debugRun("sink.style.display='none'");
    probe.tick();
    if (!check("sink.getClientRects().length===0 && child.offsetHeight===0","true") ||
        !probe.invokeLifecycle("stop")) {
        std::printf("FAIL direct DOM drag cleanup %.180ls\n",probe.lastError().c_str());
        return false;
    }
    std::puts("PASS direct DOM drag nested capture, CSS geometry, stacking, coalescing, cancellation and teardown at 150%");
    return true;
}
} // namespace bp::test
