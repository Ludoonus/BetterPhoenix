// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "player_frame_test.hpp"
#include <cstring>

namespace bp::test {
inline bool panelPress(HWND client,compat::JsCompatRuntime& probe) {
    if (probe.debugRun(R"JS((() => {
        const host=document.createElement("div");
        host.id="held-check";
        document.body.insertBefore(host,document.body.firstChild);
        const root=BdApi.ReactDOM.createRoot(host), node=BdApi.React.createElement;
        globalThis.heldCalls="";
        globalThis.mountHeld=key=>root.render(node("div",{className:"parent",style:{width:180,height:60}},
            node("button",{key,className:"held","aria-label":key,
                onClick:()=>{heldCalls+=document.querySelector(".held:active")?"wrong":key;},
                style:{width:80,height:40,padding:0,border:"none",backgroundColor:"#102030"}})));
        globalThis.clearHeld=()=>{root.unmount();host.remove();delete globalThis.mountHeld;delete globalThis.heldCalls;delete globalThis.clearHeld;};
        mountHeld("a");
        return true;
    })())JS")!="true") return false;
    probe.setPanelCss("#held-check .parent:active > button:active{background-color:#18e47a!important}");
    probe.tick();
    const auto panel=panelFor(client);
    if (!panel) return false;
    const auto state=[&](bool held) {
        probe.tick();
        std::vector<uint8_t> frame;
        int w{},h{};
        if (!probe.paintCompositorSurface(frame,w,h) || w!=320 || h<60) return false;
        uint32_t color{};
        std::memcpy(&color,frame.data()+4*(20*w+20),4);
        const auto query=probe.debugRun("!!document.querySelector('#held-check:active .parent:active .held:active')");
        if (color!=(held?0xff18e47au:0xff102030u) || query!=(held?"true":"false")) {
            std::printf("FAIL pressed=%d pixel=%08x query=%s\n",int(held),color,query.c_str());
            return false;
        }
        return true;
    };
    const auto down=[&]{
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(20,20));
        return state(true);
    };
    const auto up=[&](int x){
        SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(x,20));
        return state(false);
    };
    if (!state(false) || !down() || !up(120) || probe.debugRun("heldCalls")!="") return false;
    if (!down()) return false;
    SendMessageW(panel,WM_CANCELMODE,0,0);
    if (!state(false) || !up(20) || probe.debugRun("heldCalls")!="") return false;
    if (!down() || !ReleaseCapture() || !state(false)) return false;
    SendMessageW(panel,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(20,20));
    if (!state(false)) return false;
    SendMessageW(panel,WM_CANCELMODE,0,0);
    // The array position and rectangle stay identical while React replaces
    // the button. Neither element should inherit the pending activation.
    if (!down() || probe.debugRun("mountHeld('b');true")!="true" || !state(false) ||
        !up(20) || probe.debugRun("heldCalls")!="" || !down() || !up(20) ||
        probe.debugRun("heldCalls")!="b" || !clickPanel(probe,client,20,20) ||
        probe.debugRun("heldCalls")!="bb") return false;
    probe.setPanelCss("");
    if (probe.debugRun("clearHeld();true")!="true") return false;
    probe.tick();
    std::puts("PASS active button pixels, ancestor query, capture loss, cancel, replacement and single click");
    return true;
}

inline bool heldMenu(compat::JsCompatRuntime& probe,HWND menu) {
    // Read the popup's own frame, including when a connected compositor
    // owns its pixels. Test the identified row without sampling the screen.
    RECT r{};
    if (!GetClientRect(menu,&r) || r.right<50 || r.bottom<20 || r.right>1024 || r.bottom>2048)
        return false;
    const auto marker=[&](COLORREF expected) {
        HDC dc=CreateCompatibleDC(nullptr);
        HBITMAP bitmap=CreateBitmap(r.right,r.bottom,1,32,nullptr);
        int first=-1,last=-1;
        if (bitmap && dc) {
            const auto old=SelectObject(dc,bitmap);
            SendMessageW(menu,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
            for (int y=0;y<r.bottom;++y) if (GetPixel(dc,r.right*3/4,y)==expected) {
                if (first<0) first=y;
                last=y;
            }
            SelectObject(dc,old);
        }
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        return last-first>8 ? (first+last)/2 : -1;
    };
    const auto at=marker(RGB(11,76,123));
    if (at<0) return false;
    const auto point=MAKELPARAM(r.right*3/4,at);
    SendMessageW(menu,WM_LBUTTONDOWN,MK_LBUTTON,point);
    probe.tick();
    if (marker(RGB(203,38,144))!=at || !ReleaseCapture()) return false;
    probe.tick();
    if (marker(RGB(11,76,123))!=at) return false;
    SendMessageW(menu,WM_LBUTTONUP,0,point);
    probe.tick();
    if (!IsWindow(menu) || probe.debugRun("typeof globalThis.result")!="undefined") return false;
    std::puts("PASS active popup pixels, lost capture, restoration and no stray menu action");
    return true;
}
} // namespace bp::test
