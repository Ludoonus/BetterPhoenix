// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "player_frame_test.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace bp::test {
inline bool panelVectorPaint(HWND, compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="ink-fixture";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), el=BdApi.React.createElement;
        root.render(el("div",null,
            el("svg",{viewBox:"0 0 112 32",width:224,height:64,fill:"#112244",stroke:"#aa7700",strokeWidth:2},
                el("g",{id:"ink-group",color:"#807000"},
                    el("path",{d:"M4 6H20V26H4Z M9 10H15V22H9Z"}),
                    el("rect",{x:26,y:6,width:18,height:20,rx:3,fill:"#774422"}),
                    el("circle",{cx:58,cy:16,r:9}),
                    el("line",{x1:74,y1:8,x2:74,y2:24,strokeLinecap:"round"}),
                    el("polygon",{points:"80,24 86,6 92,24"}),
                    el("ellipse",{cx:101,cy:16,rx:7,ry:9}))),
            el("div",{style:{width:"220px",height:"32px",fontSize:"20px",color:"#ffffff"}},
                el("div",{id:"ink-label"},"Abcd"))));
        globalThis.clearInkTest=()=>{root.unmount();host.remove()};
        return true;
    })())JS")!="true") return false;
    const auto frame=[&](const std::string& css) {
        probe.setPanelCss(css);
        probe.tick();
        int w{},h{};
        std::vector<uint8_t> pixels;
        if (!probe.paintCompositorSurface(pixels,w,h) || w!=320 || h<96) pixels.clear();
        return pixels;
    };
    const auto ink=[](const auto& f,int x,int y=32) {
        uint32_t value{};
        if (!f.empty()) std::memcpy(&value,f.data()+4*(320*y+x),4);
        return value;
    };
    const auto normal=frame("");
    const auto changed=frame(R"CSS(
        #ink-fixture{--icon-ink:#22aa66;--line-weight:4;text-align:right;text-transform:uppercase}
        #ink-group{fill:var(--icon-ink);stroke:currentColor;stroke-width:var(--line-weight,2px);color:#314271}
        #ink-group path{fill-rule:evenodd}
        #ink-group rect{fill:none}
        #ink-group line{stroke-linecap:butt}
        #ink-group circle{opacity:0.5}
        #ink-group polygon{fill-opacity:50%;stroke:none}
        #ink-group ellipse{stroke-opacity:0.5}
    )CSS");
    if (normal.empty() || normal.size()!=changed.size() || ink(normal,24)!=0xff112244 ||
        ink(normal,8)!=0xffaa7700 || ink(normal,70)!=0xff774422 || ink(normal,148)!=0xffaa7700 ||
        ink(normal,148,15)!=0xffaa7700 || ink(changed,24)!=0 || ink(changed,13)!=0xff22aa66 ||
        ink(changed,8)!=0xff314271 || ink(changed,70)!=0 || ink(changed,52)!=0xff314271 ||
        ink(changed,148)!=0xff314271 || ink(changed,148,14)!=0 || ink(changed,151)!=0xff314271 ||
        ink(changed,116)!=0x80115533 || ink(changed,99)>>24!=128 ||
        ink(changed,172)!=0x80115533 || ink(changed,202)!=0xff22aa66 || ink(changed,186)>>24!=128) {
        std::puts("FAIL SVG group paint, override, width, opacity, winding or caps");
        for (const auto* f : {&normal,&changed}) {
            for (int x : {8,13,24,52,70,99,116,148,151,172,186,202}) std::printf(" %d=%08x",x,ink(*f,x));
            std::printf(" cap=%08x/%08x\n",ink(*f,148,14),ink(*f,148,15));
        }
        return false;
    }
    const auto lower=frame("#ink-fixture{text-transform:lowercase;text-align:right}");
    const auto left=frame("#ink-fixture{text-transform:lowercase;text-align:left}");
    const auto equalLabel=[](const auto& a,const auto& b) {
        return a.size()==b.size() && !a.empty() &&
            std::equal(a.begin()+320*64*4,a.begin()+320*96*4,b.begin()+320*64*4);
    };
    const auto glyphs=[&](const auto& f,int from,int to) {
        for (int y=64;y<96;++y) for (int x=from;x<to;++x) if (ink(f,x,y)>>24) return true;
        return false;
    };
    if (lower.empty() || left.empty() || equalLabel(lower,changed) || equalLabel(left,normal) ||
        !glyphs(lower,150,220) || glyphs(lower,0,70) || !glyphs(left,0,70) || glyphs(left,150,220) ||
        probe.debugRun("document.getElementById('ink-label').textContent")!="Abcd" || frame("")!=normal) {
        std::puts("FAIL inherited label transform, alignment, source text or CSS removal");
        return false;
    }
    if (probe.debugRun("clearInkTest(); true")!="true") return false;
    probe.tick();
    std::puts("PASS native SVG paint inherited stroke scale fill rule opacity labels and removal");
    return true;
}
} // namespace bp::test
