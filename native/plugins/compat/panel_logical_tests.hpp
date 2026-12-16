// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool logicalBoxes(HWND client,compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="axes";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), el=BdApi.React.createElement;
        globalThis.axesHits="";
        globalThis.clearAxes=()=>{
            root.unmount();host.remove();delete globalThis.clearAxes;delete globalThis.axesHits;
        };
        const cell=(id,style={})=>el("div",{className:id,style});
        root.render(el("div",{className:"box",style:{width:192,height:128,position:"relative"}},
            el("button",{className:"target",onClick:()=>axesHits+="a"}),
            cell("pinned"),cell("badge"),
            el("div",{className:"row"},cell("first"),cell("second")),
            el("div",{className:"grid"},cell("third"),cell("fourth")),
            el("div",{className:"pad"},cell("inside")),
            el("div",{className:"independent",dir:"rtl",
                style:{position:"absolute",insetInlineStart:6,insetBlockEnd:2,inlineSize:16,blockSize:12}})));
        return true;
    })())JS")!="true") return false;
    const char* rules=R"CSS(
        #axes .box{background:#151515;--pad:8px 16px;--colors:#ff0000 #0000ff}
        #axes .target{position:absolute;margin:0;padding:0;box-sizing:border-box;
            inset:4px auto auto;left:auto;right:auto;inset-inline-start:10px;
            background:#335577;inline-size:60px;block-size:24px;
            border:0;border-inline:4px solid;border-inline-color:var(--colors);
            border-block-start:2px solid #00ff00;border-radius:0;border-start-start-radius:8px}
        #axes .pinned{position:absolute;inset:32px 2px auto;inset-inline:var(--pad);
            left:12px!important;block-size:12px;background:#ff00ff}
        #axes .badge{position:absolute;inset:48px 0 auto;height:12px}
        #axes .badge::after{content:"";position:absolute;inset-inline-start:6px;
            inset-block:0;inline-size:12px;background:#ffff00}
        #axes .row,#axes .grid{position:absolute;left:0;width:100%;height:16px;gap:4px}
        #axes .row{top:64px;display:flex;justify-content:start}
        #axes .grid{top:84px;display:grid;grid-template-columns:1fr 1fr}
        #axes .row>div{width:20px;height:16px}
        #axes .grid>div{height:16px}
        #axes .first,#axes .third{background:#ff0000}
        #axes .second,#axes .fourth{background:#0000ff}
        #axes .pad{position:absolute;inset:104px 0 auto;height:20px;
            box-sizing:border-box;padding-inline:var(--pad);padding-block:2px}
        #axes .inside{margin-inline-start:4px;margin-inline-end:2px;height:4px;background:#008888}
        #axes .independent{background:#cc00cc}
    )CSS";
    std::vector<uint8_t> frame;
    int w{},h{};
    const auto paint=[&](const std::string& css) {
        probe.setPanelCss(css);
        probe.tick();
        return probe.paintCompositorSurface(frame,w,h) && w==320 && h>=128 && frame.size()>=320u*128*4;
    };
    const auto pixel=[&](int x,int y,uint32_t expected) {
        uint32_t color{};
        std::memcpy(&color,frame.data()+4*(y*w+x),4);
        if (color==expected) return true;
        std::printf("FAIL logical boxes at (%d,%d) expected %08x saw %08x\n",x,y,expected,color);
        return false;
    };
    const auto bounds=[&] {
        return probe.debugRun(R"JS(JSON.stringify(Array.from(document.getElementById('axes').querySelectorAll('div,button'),
            n=>{const r=n.getBoundingClientRect();return [n.className,r.left,r.top,r.width,r.height]})))JS");
    };
    for (const bool rtl:{false,true}) {
        const std::string css=std::string(rules)+(rtl ? "#axes .box{direction:rtl}" : "");
        if (!paint(css)) return false;
        const auto sample=[&](int x,int y,uint32_t value){return pixel(rtl ? 191-x : x,y,value);};
        if (!sample(10,4,0xff151515) || !sample(67,4,0xff00ff00) ||
            !sample(11,16,0xffff0000) || !sample(40,16,0xff335577) || !sample(68,16,0xff0000ff) ||
            !pixel(11,35,0xff151515) || !pixel(12,35,0xffff00ff) || !sample(7,55,0xffffff00) ||
            !sample(10,68,0xffff0000) || !sample(34,68,0xff0000ff) ||
            !sample(8,90,0xffff0000) || !sample(108,90,0xff0000ff) ||
            !sample(11,107,0xff151515) || !sample(12,107,0xff008888) ||
            !pixel(181,120,0xffcc00cc)) {
            std::printf("Direction %d %.600s\n",rtl,bounds().c_str());
            return false;
        }
        if (!clickPanel(probe,client,rtl ? 150 : 40,16) ||
            probe.debugRun("axesHits")!=(rtl ? "aa" : "a")) return false;
    }
    // Direction on the same element can be declared later than an inline
    // offset. A physical override keeps its cascade priority in either flow.
    if (!paint(std::string(rules)+"#axes .target{inset-inline-start:22px;direction:rtl}") ||
        !pixel(110,16,0xff0000ff) || !pixel(168,16,0xffff0000) ||
        !paint(std::string(rules)+"#axes .box{direction:rtl}#axes .target{right:42px!important}") ||
        !pixel(148,16,0xffff0000) || !pixel(164,16,0xff151515)) return false;
    // Automatic margins consume free space before alignment, once per
    // flex line. An element with four definite offsets can center itself.
    if (!paint(std::string(rules)+R"CSS(
        #axes .row{justify-content:center}
        #axes .second{margin-inline-start:auto}
        #axes .pinned{inset:32px 0 auto;left:0!important;width:40px;margin-inline:auto}
        #axes .grid .third{width:30px;margin:0 auto}
        #axes .inside{width:60px;margin-inline:auto}
    )CSS") ||
        !pixel(12,70,0xffff0000) || !pixel(183,70,0xff0000ff) || !pixel(42,70,0xff151515) ||
        !pixel(75,36,0xff151515) || !pixel(76,36,0xffff00ff) || !pixel(115,36,0xffff00ff) ||
        !pixel(116,36,0xff151515) || !pixel(31,90,0xff151515) || !pixel(32,90,0xffff0000) ||
        !pixel(61,107,0xff151515) || !pixel(62,107,0xff008888)) return false;
    if (!paint(std::string(rules)+R"CSS(
        #axes .box{direction:rtl}
        #axes .row{justify-content:center}
        #axes .second{margin-inline-start:auto}
        #axes .grid{display:flex;flex-direction:column;gap:0}
        #axes .grid>div{height:4px;width:100%}
        #axes .grid .fourth{margin-block-start:auto}
    )CSS") ||
        !pixel(182,68,0xffff0000) || !pixel(6,68,0xff0000ff) || !pixel(152,68,0xff151515) ||
        !pixel(60,86,0xffff0000) || !pixel(60,92,0xff151515) || !pixel(60,98,0xff0000ff))
        return false;
    probe.setPanelCss("");
    if (probe.debugRun("clearAxes();true")!="true") return false;
    probe.tick();
    std::puts("PASS logical borders, corners, offsets, direction, generated boxes, grid, flex and input");
    return true;
}
} // namespace bp::test
