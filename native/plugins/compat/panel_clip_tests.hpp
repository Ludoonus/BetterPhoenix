// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "player_frame_test.hpp"
#include <cstring>

namespace bp::test {
inline bool panelOverflow(HWND client,compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="clip-check";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), node=BdApi.React.createElement;
        globalThis.clipHits="";
        globalThis.clearClip=()=>{root.unmount();host.remove();delete globalThis.clearClip;delete globalThis.clipHits;delete globalThis.clipSlider;delete globalThis.clipNested;};
        const at=(left,top,width,height,backgroundColor)=>({position:"absolute",left,top,width,height,
            boxSizing:"border-box",backgroundColor,border:"none",borderRadius:0,margin:0,padding:0});
        const button=(name,style)=>node("button",{onClick:()=>clipHits+=name,"aria-label":name,style});
        globalThis.clipSlider=()=>{
            clipHits="";
            root.render(node("div",{style:{position:"relative",width:180,height:90}},
                button("a",at(0,0,180,90,"#132337")),
                node("div",{style:{...at(40,12,80,36,"#283c58"),overflow:"hidden"}},
                    node("input",{type:"range",min:0,max:100,step:1,value:0,
                        style:at(-60,0,200,30,"#43c899"),onChange:e=>clipHits=String(e.target.valueAsNumber)}))));
        };
        globalThis.clipNested=()=>{
            clipHits="";
            root.render(node("div",{style:{position:"relative",width:180,height:90}},
                button("a",at(0,0,180,90,"#132337")),
                node("div",{style:{...at(20,12,82,52,"#283c58"),border:"4px solid #e37420",overflow:"clip"}},
                    node("div",{className:"nested",style:{...at(10,5,54,31,"#567389"),overflow:"hidden"}},
                        button("b",at(-30,-20,150,72,"#43c899"))),
                    button("x",at(90,4,30,28,"#ffffff")),
                    node("div",{style:{...at(98,0,60,39,"#ffffff"),opacity:0.5}},
                        button("y",at(0,0,50,38,"#8844ee")))),
                button("c",at(134,20,30,36,"#af3156"))));
        };
        root.render(node("div",{style:{position:"relative",width:180,height:90}},
            button("a",at(0,0,180,90,"#132337")),
            node("div",{className:"crop",style:{...at(20,12,76,48,"#283c58"),overflow:"hidden"}},
                button("b",at(36,8,98,58,"#43c899")))));
        return true;
    })())JS")!="true") return false;
    const auto verify=[&](const char* css,bool clipped) {
        probe.setPanelCss(css);
        probe.tick();
        std::vector<uint8_t> frame;
        int w{},h{};
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<90) {
            std::printf("FAIL overflow panel %dx%d\n",w,h);
            return false;
        }
        const auto pixel=[&](int x,int y) {
            uint32_t color{};
            std::memcpy(&color,frame.data()+4*(y*w+x),sizeof color);
            return color;
        };
        const auto inside=pixel(75,32),right=pixel(114,32),bottom=pixel(75,69);
        if (probe.debugRun("clipHits='';true")!="true" ||
            !clickPanel(probe,client,75,32) || !clickPanel(probe,client,114,32) || !clickPanel(probe,client,75,69)) {
            std::puts("FAIL pointer did not reach the controlled overflow fixture");
            return false;
        }
        const auto hits=probe.debugRun("clipHits");
        const uint32_t side=clipped ? 0xff132337u : 0xff43c899u;
        if (inside!=0xff43c899u || right!=side || bottom!=side || hits!=(clipped?"baa":"bbb")) {
            std::printf("FAIL overflow expected clip=%d pixels=%08x,%08x,%08x hits=%s\n",int(clipped),inside,right,bottom,hits.c_str());
            return false;
        }
        return true;
    };
    if (!verify("",true) || !verify("#clip-check .crop{overflow:visible!important}",false) ||
        !verify("#clip-check .crop{overflow:clip!important}",true) ||
        !verify("",true)) return false;
    if (probe.debugRun("clipSlider();true")!="true") return false;
    probe.tick();
    if (!clickPanel(probe,client,70,26) || probe.debugRun("clipHits")!="45" ||
        !clickPanel(probe,client,30,26) || probe.debugRun("clipHits")!="45a") {
        std::printf("FAIL truncated range measured the visible slice instead of the full track: %s\n",
            probe.debugRun("clipHits").c_str());
        return false;
    }
    if (probe.debugRun("clipNested();true")!="true") return false;
    probe.tick();
    {
        int w{},h{};
        std::vector<uint8_t> frame;
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<90) return false;
        const auto at=[&](int x,int y) {
            uint32_t ink{};
            std::memcpy(&ink,frame.data()+4*(y*w+x),sizeof ink);
            return ink;
        };
        const auto center=at(56,38), edge=at(91,38), left=at(29,38), border=at(22,38), beyond=at(111,38), peer=at(145,38);
        if (center!=0xff43c899u || edge!=0xff283c58u || left!=0xff283c58u ||
            border!=0xffe37420u || beyond!=0xff132337u || peer!=0xffaf3156u ||
            !clickPanel(probe,client,56,38) || !clickPanel(probe,client,91,38) ||
            !clickPanel(probe,client,29,38) || !clickPanel(probe,client,111,38) ||
            !clickPanel(probe,client,145,38) || probe.debugRun("clipHits")!="baaac") {
            std::printf("FAIL nested overflow center=%08x edge=%08x left=%08x border=%08x beyond=%08x peer=%08x hits=%s\n",
                center,edge,left,border,beyond,peer,probe.debugRun("clipHits").c_str());
            return false;
        }
        probe.setPanelCss("#clip-check .nested{opacity:0.5}");
        probe.tick();
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<90 ||
            frame.size()<4u*320*90) return false;
        if (at(56,38)!=0xff368279u || at(29,38)!=0xff283c58u || at(111,38)!=0xff132337u ||
            at(145,38)!=0xffaf3156u) {
            std::printf("FAIL clipped opacity pixels=%08x,%08x,%08x,%08x\n",
                at(56,38),at(29,38),at(111,38),at(145,38));
            return false;
        }
        probe.setPanelCss("");
    }
    if (probe.debugRun("clearClip();true")!="true") return false;
    probe.tick();
    std::puts("PASS shared CSS overflow paint pointer and restoration");
    return true;
}
} // namespace bp::test
