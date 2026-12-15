// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <cstdio>
#include <cstring>

namespace bp::test {
// A 64 by 32 RGBA PNG with red, green, blue and transparent vertical bars.
// Render through the same React tree, layout and GDI+ code as a package.
inline bool localImages(compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const data="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEAAAAAgCAYAAACinX6EAAAAUUlEQVR42u3QMQ0AIBAEwbeAA1pqtCAfDUgAEdeR2WQNTN1eN7ntGT3Wia40AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA4H+AB2aAVMQ1MlpvAAAAAElFTkSuQmCC";
        const bytes=Uint8Array.fromBase64(data.slice(data.indexOf(",")+1));
        const url=URL.createObjectURL(new Blob([bytes],{type:"image/png"}));
        const host=document.createElement("div");
        host.id="local-images";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), el=BdApi.React.createElement;
        const paint=src=>root.render(el("div",{style:{width:80,height:80,backgroundColor:"#223344"}},
            el("img",{width:80,height:80,alt:"Local preview",src})));
        globalThis.imageProbe={
            data:()=>paint(data), revoke:()=>URL.revokeObjectURL(url),
            broken:()=>paint("data:image/png;base64,AAAA"),
            path:()=>paint("file:///missing-preview.png"),
            clear:()=>{root.unmount();host.remove();delete globalThis.imageProbe}
        };
        paint(url);
        return true;
    })())JS")!="true") return false;
    std::vector<uint8_t> frame;
    const auto show=[&](const std::string& css) {
        probe.setPanelCss(css.empty() ? "" : "#local-images img{"+css+"}");
        probe.tick();
        int w{},h{};
        return probe.paintCompositorSurface(frame,w,h) && w==320 && h>=80 &&
            frame.size()>=4u*320*80;
    };
    const auto at=[&](int x,int y,uint32_t expected) {
        uint32_t actual{};
        std::memcpy(&actual,frame.data()+4*(y*320+x),4);
        if (expected==actual) return true;
        std::printf("FAIL local image pixel %d,%d expected=%08x read=%08x\n",x,y,expected,actual);
        return false;
    };
    constexpr uint32_t bg=0xff223344,red=0xffff2000,green=0xff11dd33,blue=0xff2955ef;
    // At this scale the entire upper-left arc samples opaque green.
    // A binary clipping region leaves stair steps and no blended pixels.
    const auto smoothArc=[&] {
        unsigned mixed{};
        for (int x=14;x<34;++x) for (int y=0;y<13;++y) {
            uint32_t color{};
            std::memcpy(&color,frame.data()+4*(y*320+x),4);
            const auto g=(color>>8)&255;
            if ((color>>24)==255 && g>0x33 && g<0xdd) ++mixed;
        }
        if (mixed<6) std::printf("FAIL local image rounded corner has %u blended pixels\n",mixed);
        return mixed>=6;
    };
    if (!show("") || !at(10,10,red) || !at(30,30,green) || !at(50,55,blue) || !at(70,40,bg) ||
        !show("object-fit:contain") || !at(10,10,bg) || !at(10,30,red) || !at(50,30,blue) ||
        !show("object-fit:cover;border-radius:50%") || !at(1,1,bg) || !at(10,40,green) || !at(70,40,blue) || !smoothArc() ||
        !show("object-fit:cover;object-position:left") || !at(15,40,red) || !at(55,40,green) ||
        !show("object-fit:cover;object-position:100% 50%;border-radius:25%") ||
        !at(1,1,bg) || !at(15,40,blue) || !at(55,40,bg) ||
        !show("object-fit:contain;object-position:bottom") || !at(10,30,bg) || !at(10,70,red) ||
        !show("object-fit:none;object-position:bottom 2px right 4px") ||
        !at(10,50,bg) || !at(16,50,red) || !at(16,79,bg) ||
        !show("object-fit:fill;object-position:100px 0") || !at(10,40,bg) ||
        !show("object-fit:none") || !at(10,22,bg) || !at(36,32,green) ||
        !show("object-fit:scale-down") || !at(10,22,bg) || !at(36,32,green)) return false;
    if (probe.debugRun("imageProbe.revoke();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.data();true")!="true" || !show("") || !at(30,40,green) ||
        probe.debugRun("imageProbe.broken();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.path();true")!="true" || !show("") || !at(30,40,bg) ||
        probe.debugRun("imageProbe.clear();true")!="true") return false;
    probe.tick();
    std::puts("PASS local image pixels object URL revoke data URI aspect ratio clipping alpha and removal");
    return true;
}
} // namespace bp::test
