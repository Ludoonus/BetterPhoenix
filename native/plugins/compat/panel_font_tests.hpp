// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "player_frame_test.hpp"
#include <algorithm>
#include <cstdio>

namespace bp::test {
inline bool panelFonts(HWND client, compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="font-test";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host);
        const el=BdApi.React.createElement;
        globalThis.fontHits="";
        const button=(label,bg,width)=>el("button",{
            style:{display:"inline-block",width,height:"32px",background:bg,color:"#fff"},
            onClick:()=>{fontHits+=label[0]}
        },label);
        root.render(el("div",{style:{fontSize:"20px"}},
            button("iiiiiiiiiiii","#532151"),button("B","#124173","40px")));
        globalThis.clearFontTest=()=>{root.unmount();host.remove()};
        return true;
    })())JS")!="true") return false;
    const auto frame=[&](const std::string& css) {
        probe.setPanelCss(css);
        probe.tick();
        int w{}, h{};
        std::vector<uint8_t> pixels;
        if (!probe.paintCompositorSurface(pixels,w,h) || w!=320 || h<32) pixels.clear();
        return pixels;
    };
    const auto boundary=[](const auto& frame) {
        if (frame.empty()) return -1;
        for (int x=1;x<320;++x) {
            const auto* p=frame.data()+4*(320*2+x);
            if (p[0]==0x73 && p[1]==0x41 && p[2]==0x12 && p[3]==255) return x;
        }
        return -1;
    };
    const auto normal=frame("");
    const auto mono=frame("#font-test{font-family:monospace}");
    const auto stack=frame(":root{--choice:'Missing Test Font',\"Consolas\",serif}#font-test{font-family:var(--choice)}");
    const int left=boundary(normal), right=boundary(mono);
    if (left<1 || right<left+16 || stack!=mono) {
        std::printf("FAIL font stack width default=%d monospace=%d list=%d\n",left,right,boundary(stack)); return false;
    }
    if (!clickPanel(probe,client,left+8,14) || probe.debugRun("fontHits")!="i") return false;
    if (frame("#font-test{font-family:'Missing Test Font',system-ui,Consolas}")!=normal ||
        !clickPanel(probe,client,left+8,14) || probe.debugRun("fontHits")!="iB") return false;
    const auto named=frame("#font-test{font-family:Arial}");
    const auto inherited=frame(":root{--font-primary:'Missing Test Font','Arial',monospace}");
    const auto italic=frame("#font-test{font-family:Arial;font-style:italic}");
    // The first 32 rows belong to our buttons. The second plugin below them
    // must only inherit the root font, never the scoped declaration.
    constexpr size_t rowBytes=320*32*4;
    if (named.size()<=rowBytes || named.size()!=normal.size() || inherited.size()!=named.size() ||
        named==normal || named==mono || italic==named || boundary(named)<1 || boundary(italic)<1 ||
        !std::equal(named.begin(),named.begin()+rowBytes,inherited.begin()) ||
        !std::equal(named.begin()+rowBytes,named.end(),normal.begin()+rowBytes) ||
        std::equal(named.begin()+rowBytes,named.end(),inherited.begin()+rowBytes) ||
        frame("")!=normal) {
        std::puts("FAIL installed family, inherited default, scope, italic face or cache reset"); return false;
    }
    if (probe.debugRun(R"JS((() => {
        const parent=document.getElementById("font-test");
        const heading=document.createElement("h2");
        heading.textContent="WWiiii Heading";
        parent.insertBefore(heading,parent.firstChild);
        return true;
    })())JS")!="true") return false;
    const auto headingDefault=frame("");
    const auto headingExplicit=frame("#font-test h2{font-family:Consolas}");
    if (headingDefault.empty() || headingExplicit.empty() || headingDefault==headingExplicit ||
        frame(":root{--font-display:'Missing Test Font',monospace}")!=headingExplicit ||
        frame(":root{--font-display:monospace}#font-test h2{font-family:inherit}")!=headingDefault ||
        frame("")!=headingDefault) {
        std::puts("FAIL display font, heading scope, explicit inherit or reset");
        return false;
    }
    std::puts("PASS native display fonts on headings with local fallback, inheritance and reset");
    if (probe.debugRun("clearFontTest(); true")!="true") return false;
    probe.tick();
    std::printf("PASS native plugin fonts named families fallback italic measurement and click reflow %d to %d\n",left,right);
    return true;
}
} // namespace bp::test
