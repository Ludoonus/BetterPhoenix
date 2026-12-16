// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "player_frame_test.hpp"
#include "panel_shadow.hpp"
#include <array>
#include <cstring>

namespace bp::test {
inline bool shadowEdges() {
    using namespace compat::panel::shadow;
    // Compare a single long edge with a discrete Gaussian at the correct
    // sigma. Keep the sample range clear of the opposite edge.
    for (float blur:{.5f,.75f,1.f,1.5f,2.f,3.f,4.f,5.5f,8.f,16.f,40.f,128.f}) {
        Frame blurred;
        const Box edge{600.f,-1000.f,1000.f,2000.f,0.f};
        if (!blurred.filter(edge,Kernel(blur),0,0,1200,1)) return false;
        double total=0,expected=0;
        const auto weight=[blur](int x){return std::exp(-2.*x*x/(blur*blur));};
        for (int x=-570;x<=570;++x) total+=weight(x);
        for (int x=-570;x<=300;++x) {
            expected+=weight(x)/total;
            if (x>=-300 && std::abs(blurred.mask[600+x]-expected)>.001) return false;
        }
    }
    Radii corners;
    corners.corner[0]={80,32};
    corners.corner[1]={20,12};
    const Box fitted{0,0,50,48,corners};
    const auto& first=fitted.radii.corner[0];
    const auto& second=fitted.radii.corner[1];
    if (first.x!=40 || first.y!=16 || second.x!=10 || second.y!=6 ||
        fitted.row(0).left<=20 || fitted.row(20).left!=0 || fitted.row(47).right!=50) return false;
    const auto spread=fitted.cast(0,0,4);
    if (spread.radii.corner[3].x!=0 || spread.row(49).left!=-4) return false;
    Frame frame;
    std::array<uint8_t,32*32*4> scratch{};
    frame.layer(scratch.data(),32,{0,0,32,32},{8,8,12,12,4},0x80402010,0,0,0,3,false);
    const auto p=(13*32+7)*4;
    if (scratch[p]!=8 || scratch[p+1]!=16 || scratch[p+2]!=32 || scratch[p+3]!=128 ||
        scratch[p+7]!=0 || scratch[0]!=0 || !frame.mask.empty()) return false;
    const auto before=scratch;
    frame.remaining=1;
    frame.layer(scratch.data(),32,{0,0,32,32},{0,0,32,32,0},0xffffffff,1,1,640,8000,false);
    if (!frame.mask.empty() || scratch!=before) return false;
    return true;
}

inline bool panelTextShadows(HWND client,compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="glyph-check";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), node=BdApi.React.createElement;
        globalThis.glyphHits="";
        globalThis.clearGlyph=()=>{root.unmount();host.remove();delete globalThis.clearGlyph;delete globalThis.glyphHits;};
        const at=(left,top,width,height,backgroundColor)=>({position:"absolute",left,top,width,height,
            boxSizing:"border-box",backgroundColor,border:"none",borderRadius:0,margin:0,padding:0});
        root.render(node("div",{style:{position:"relative",width:224,height:96}},
            node("button",{"aria-label":"base",onClick:()=>glyphHits+="a",style:at(0,0,224,96,"#000000")}),
            node("div",{className:"holder",style:{...at(16,8,80,80,"transparent"),fontSize:16}},
                node("button",{className:"glyph",onClick:()=>glyphHits+="b",
                    style:{...at(0,0,80,80,"transparent"),fontSize:24,color:"#ffffff",textAlign:"center"}},"Hi"))));
        return true;
    })())JS")!="true") return false;
    std::vector<uint8_t> frame;
    int w{},h{},height{};
    const auto paint=[&](const char* css) {
        probe.setPanelCss(css);
        probe.tick();
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<96 || frame.size()<4u*320*96) return false;
        if (!height) height=h;
        return height==h;
    };
    const auto fail=[](const char* why){std::printf("FAIL text shadow %s\n",why);return false;};
    if (!paint("")) return fail("layout");
    const auto original=frame;
    if (!paint("#glyph-check .holder{--glow:6em 0 #ff0000;text-shadow:var(--glow)}"))
        return fail("inherit");
    // Compare every source pixel to a tinted copy. This detects drawing a
    // rectangle behind the label or resolving the em against its child.
    int covered{},px{},py{};
    for (int y=8;y<88;y++) for (int x=16;x<96;x++) {
        const auto src=4*(y*w+x),dst=src+4*96;
        if (original[src]>200) { ++covered; px=x; py=y; }
        if (frame[src]!=original[src] || frame[dst] || frame[dst+1] ||
            std::abs(int(frame[dst+2])-original[src])>1 || frame[dst+3]!=255)
            return fail("glyph coverage");
    }
    if (covered<16) return fail("empty glyph");
    if (!clickPanel(probe,client,px+96,py) || !clickPanel(probe,client,px,py) ||
        probe.debugRun("glyphHits")!="ab") return fail("shadow intercepted input");
    if (!paint("#glyph-check .holder{text-shadow:96px 0 red;overflow:hidden}") || frame!=original ||
        !paint("#glyph-check .holder{text-shadow:96px 0 red}#glyph-check .glyph{text-shadow:none}") || frame!=original)
        return fail("inherited reset or clipping");
    const auto p=4*(py*w+px+96);
    if (!paint("#glyph-check .glyph{text-shadow:96px 0 currentColor, 96px 0 #f00;opacity:.5}") ||
        frame[p]<96 || frame[p]>129 || frame[p+1]!=frame[p] || frame[p+2]<frame[p] || frame[p+2]>129)
        return fail("group opacity and order");
    if (!paint("#glyph-check .glyph{text-shadow:96px 0 4px rgba(0,255,0,.7)}"))
        return fail("blur");
    int spread=0;
    for (int y=8;y<88;y++) for (int x=16;x<96;x++) {
        const auto src=4*(y*w+x),dst=src+4*96;
        if (!original[src] && frame[dst+1]>3) ++spread;
        if (frame[dst] || frame[dst+2] || frame[dst+1]>179) return fail("blur tint");
    }
    if (spread<16 || !paint("") || frame!=original || probe.debugRun("clearGlyph();true")!="true")
        return fail("Gaussian spread or cleanup");
    probe.tick();
    std::puts("PASS text shadows on native glyphs, inheritance, stacked alpha, clipping, blur, click-through and reset");
    return true;
}

inline bool panelShadows(HWND client,compat::JsCompatRuntime& probe) {
    if (!shadowEdges()) { std::puts("FAIL Gaussian response, alpha or shadow budget"); return false; }
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="shadow-check";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), node=BdApi.React.createElement;
        globalThis.shadowHits="";
        globalThis.clearShadows=()=>{root.unmount();host.remove();delete globalThis.clearShadows;delete globalThis.shadowHits;};
        const at=(left,top,width,height,backgroundColor)=>({position:"absolute",left,top,width,height,
            boxSizing:"border-box",backgroundColor,border:"none",borderRadius:0,margin:0,padding:0});
        root.render(node("div",{style:{position:"relative",width:192,height:96}},
            node("button",{"aria-label":"base",onClick:()=>shadowHits+="a",style:at(0,0,192,96,"#101010")}),
            node("div",{className:"clip",style:at(44,8,120,80,"transparent")},
                node("button",{className:"tile","aria-label":"tile",onClick:()=>shadowHits+="b",
                    style:{...at(4,16,96,48,"#334455"),border:"2px solid #ffffff",borderRadius:8}}))));
        return true;
    })())JS")!="true") return false;
    std::vector<uint8_t> frame;
    int w{},h{},first{};
    const auto paint=[&](const char* css){
        probe.setPanelCss(css);
        probe.tick();
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<96 || frame.size()<4u*320*96) return false;
        if (!first) first=h;
        return first==h;
    };
    const auto pixel=[&](int x,int y){
        uint32_t color{};
        std::memcpy(&color,frame.data()+4*(y*w+x),4);
        return color;
    };
    if (!paint("")) return false;
    const auto original=frame;
    if (!paint("#shadow-check .tile{border-radius:32px 0 / 16px 0!important;box-shadow:0 0 0 2px #00ff00}") ||
        pixel(49,25)!=0xff101010 || pixel(142,70)!=0xff101010 || pixel(143,24)!=0xffffffff ||
        pixel(48,71)!=0xffffffff || pixel(145,24)!=0xff00ff00 || pixel(52,67)!=0xff334455) {
        std::printf("FAIL corner clipping %08x %08x %08x %08x %08x %08x\n",
            pixel(49,25),pixel(142,70),pixel(143,24),pixel(48,71),pixel(145,24),pixel(52,67));
        return false;
    }
    if (!paint("#shadow-check{--ring:0 0 0 3px #07ef88}"
               "#shadow-check .tile{box-shadow:var(--ring),0 0 0 6px #e342af,inset 0 0 0 4px #2255d0}")) return false;
    if (pixel(41,48)!=0xff101010 || pixel(42,48)!=0xffe342af || pixel(46,48)!=0xff07ef88 ||
        pixel(48,48)!=0xffffffff || pixel(50,48)!=0xff2255d0 || pixel(56,48)!=0xff334455 ||
        pixel(42,18)!=0xff101010) {
        std::printf("FAIL shadow layering %08x %08x %08x %08x %08x %08x %08x\n",
            pixel(41,48),pixel(42,48),pixel(46,48),pixel(48,48),pixel(50,48),pixel(56,48),pixel(42,18));
        return false;
    }
    if (!clickPanel(probe,client,42,48) || !clickPanel(probe,client,50,48) ||
        probe.debugRun("shadowHits")!="ab") return false;
    if (!paint("#shadow-check .clip{overflow:hidden}#shadow-check .tile{box-shadow:0 0 0 8px #f03050;opacity:.5}") ||
        pixel(43,48)!=0xff101010 || pixel(44,48)!=0xff802030 || pixel(150,48)!=0xff802030) {
        std::printf("FAIL clipped shadow opacity %08x %08x %08x\n",pixel(43,48),pixel(44,48),pixel(150,48));
        return false;
    }
    if (!paint("#shadow-check .tile{box-shadow:inset 0 0 0 100vmax #10ea68, 0 0 8px #ffffff}") ||
        pixel(94,48)!=0xff10ea68 || pixel(48,48)!=0xffffffff ||
        !(pixel(47,48)>pixel(44,48) && pixel(44,48)>pixel(39,48) && pixel(39,48)>=0xff101010)) {
        std::printf("FAIL shadow blur or inset %08x %08x %08x %08x\n",
            pixel(94,48),pixel(47,48),pixel(44,48),pixel(39,48));
        return false;
    }
    if (!paint("") || original!=frame || probe.debugRun("clearShadows();true")!="true") return false;
    probe.tick();
    std::puts("PASS box shadows order corners Gaussian edges premultiplied alpha inset clip opacity input and reset");
    return true;
}
} // namespace bp::test
