// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_exchange_test.hpp"
#include "player_frame_test.hpp"
#include <cstdio>
#include <fstream>

namespace bp::test {
// Exercise the real DOM, Windows layer and pixel publisher on an offscreen
// client. The two corners prevent a tight crop from hiding a size failure.
inline bool passiveViewport(HWND client,const std::filesystem::path& workspace) {
    const auto source=workspace/L"Viewport.plugin.js";
    std::ofstream(source) << R"JS(/** @name Viewport */
        module.exports = {
            start() {
                const layer=document.createElement("div");
                layer.style.cssText="position:fixed;pointer-events:none";
                const glyph=(at,color)=>{
                    const el=document.createElement("div");
                    el.style.cssText="position:absolute;width:28px;height:28px;font-size:18px;"+at+";color:"+color;
                    el.textContent="W";
                    layer.appendChild(el);
                    return el;
                };
                glyph("left:6px;top:6px","#ff0000");
                glyph("right:6px;bottom:6px","#0000ff");
                glyph("left:330px;top:70px","#0000ff");
                const middle=glyph("left:72px;top:70px","#00ff00");
                globalThis.shiftInk=x=>{
                    middle.style.left=x+"px";
                    middle.style.transform=x===320 ? "rotate(37deg)" : "none";
                    middle.style.background=x===477 ? "#330000" : "transparent";
                    return "ok";
                };
                document.body.appendChild(layer);
                this.root=layer;
            },
            stop() {this.root.remove();}
        };
    )JS";
    RECT prior{};
    if (!GetWindowRect(client,&prior)) return false;
    const auto resize=[&](int w,int h) {
        return !!SetWindowPos(client,nullptr,0,0,w,h,SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER);
    };
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime probe(client,{},source);
    probe.enableNativePanel();
    if (!probe.start() || !probe.invokeLifecycle("start")) return false;
    std::vector<uint8_t> pixels;
    const auto check=[&](int width,int height,int mark) {
        if (!resize(width,height)) return false;
        const auto script="shiftInk("+std::to_string(mark)+")";
        if (probe.debugRun(script.c_str())!="ok") return false;
        probe.tick();
        auto layer=panelFor(client);
        RECT actual{};
        int w{},h{};
        if (!layer || !GetWindowRect(layer,&actual) || actual.left!=prior.left || actual.top!=prior.top ||
            actual.right-actual.left!=width || actual.bottom-actual.top!=height ||
            !(GetWindowLongPtrW(layer,GWL_EXSTYLE)&WS_EX_TRANSPARENT) ||
            !probe.paintCompositorSurface(pixels,w,h) || w!=width || h!=height ||
            pixels.size()!=size_t(w)*h*4 || !probe.lastError().empty()) {
            std::printf("FAIL passive viewport %dx%d got %ldx%ld, paint %dx%d, %ls\n",
                width,height,actual.right-actual.left,actual.bottom-actual.top,w,h,probe.lastError().c_str());
            return false;
        }
        const auto ink=[&](int left,int top,int channel) {
            for (int y=top;y<top+42;++y)
                for (int x=left;x<left+42;++x)
                    if (pixels[4*(size_t(y)*w+x)+channel]>72) return true;
            return false;
        };
        return ink(0,0,2) && ink(mark,70,1) && ink(w-42,h-42,0) && !ink(185,150,3);
    };
    {
        PublishedFrames frames(probe,800*600*4);
        for (int mark:{72,320,72,477,72})
            if (!check(800,600,mark) || !frames.next(800,600,pixels.data())) {
                std::printf("FAIL passive moving ink at %d\n",mark);
                return false;
            }
        if (!check(800,600,72) || !frames.idle()) return false;
    }
    if (!check(2560,1440,344) || !check(3840,2160,732) || !check(2160,3840,316)) return false;
    if (!resize(4096,3072)) return false;
    probe.tick();
    if (panelFor(client) || !check(800,600,202) || !probe.invokeLifecycle("stop")) return false;
    probe.tick();
    if (panelFor(client)) return false;
    probe.stop();
    ShowWindow(client,SW_HIDE);
    if (!resize(prior.right-prior.left,prior.bottom-prior.top)) return false;
    std::puts("PASS passive decoration 1440p, 4K landscape and portrait, bounded overflow, restore, pixel identity and cleanup");
    return true;
}
} // namespace bp::test
