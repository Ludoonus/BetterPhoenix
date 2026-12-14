// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "menu_surface.hpp"
#include "frame_receiver_test.hpp"

namespace bp::test {
inline HWND menuImage(HWND owner) {
    struct Search { HWND input, found; } match{owner,nullptr};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM data)->BOOL {
        auto& m=*reinterpret_cast<Search*>(data);
        if (GetWindow(w,GW_OWNER)!=m.input || !GetPropW(w,compat::panel::display::menuKey)) return TRUE;
        m.found=w;
        return FALSE;
    },reinterpret_cast<LPARAM>(&match));
    return match.found;
}

inline bool menuInputRegion(HWND input,POINT at,bool expected) {
    const auto region=CreateRectRgn(0,0,0,0);
    if (!region) return false;
    const auto kind=GetWindowRgn(input,region);
    const bool contains=kind==ERROR || PtInRegion(region,at.x,at.y);
    DeleteObject(region);
    return contains==expected;
}

// Verify the client frame, fallback bitmap and interactive window separately.
// No foreground operation or mouse movement is needed.
inline bool menuSurfaceTest(HWND client) {
    using namespace compat::panel;
    FrameReceiver receiver;
    POINT origin{};
    RECT view{};
    if (!receiver.listen(client) || !ClientToScreen(client,&origin) || !GetClientRect(client,&view)) return false;
    struct Owner {
        HWND window=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
            L"Static",L"",WS_POPUP,0,0,0,0,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~Owner(){ if (window) DestroyWindow(window); }
    } owner;
    const auto input=owner.window;
    MenuSurface surface;
    if (!input || !surface.begin(input,client)) return false;
    const auto image=menuImage(input);
    if (!image || image==input || GetPropW(image,display::layerKey)) return false;

    constexpr int width=100,height=60;
    const POINT to{origin.x+16,origin.y+16};
    std::vector<uint8_t> pixels(width*height*4,255);
    // Simulate a child menu that starts 20 pixels below its parent.
    for (int y=0;y<20;++y)
        std::fill_n(pixels.begin()+(y*width+50)*4,50*4,uint8_t{0});
    if (!surface.place(input,client,origin,to,width,height,pixels,true)) return false;
    ShowWindow(input,SW_SHOWNOACTIVATE);
    if (!surface.clip(input,client,{},pixels) || !receiver.capture(client,image) ||
        !menuInputRegion(input,{20,10},true) || !menuInputRegion(input,{80,10},false) ||
        !menuInputRegion(input,{80,30},true) || surface.accepts({80,10}) ||
        surface.accepts({-1,5}) || surface.accepts({width,5}) || surface.accepts({5,height})) return false;
    VisualFrame frame{};
    if (!surface.clip(input,client,{},pixels) ||
        receiver.reader->receive(frame)!=FrameExchange::Result::empty) return false;
    Popovers menu;
    menu.add({26,26,46,46});
    if (!surface.clip(input,client,menu,pixels) || !menuInputRegion(input,{20,20},false) ||
        !menuInputRegion(image,{20,20},false) || !menuInputRegion(input,{80,10},false) ||
        !menuInputRegion(input,{80,30},true) || surface.accepts({20,20}) ||
        receiver.reader->receive(frame)!=FrameExchange::Result::ready || !frame.pixels ||
        frame.info.width!=width || frame.info.height!=height ||
        static_cast<const DWORD*>(frame.pixels)[20*width+20]!=0 ||
        static_cast<const DWORD*>(frame.pixels)[30*width+80]!=0xffffffff) return false;
    if (!surface.clip(input,client,{},pixels) || !menuInputRegion(input,{20,20},true) ||
        !menuInputRegion(input,{80,10},false)) return false;
    std::fill(pixels.begin(),pixels.end(),uint8_t{255});
    if (!surface.place(input,client,origin,to,width,height,pixels,true) ||
        !surface.clip(input,client,{},pixels) || !menuInputRegion(input,{80,10},true)) return false;

    const POINT edge{origin.x+view.right-width/2,to.y};
    if (!surface.place(input,client,origin,edge,width,height,pixels,false) ||
        !surface.clip(input,client,{},pixels) || !receiver.reader->closed() ||
        !IsWindowVisible(image) || GetPropW(image,display::linkKey) ||
        !surface.place(input,client,origin,to,width,height,pixels,false) ||
        !surface.clip(input,client,{},pixels) || !receiver.capture(client,image)) return false;
    surface.reset();
    return !IsWindow(image) && IsWindow(input) && receiver.reader->closed();
}
} // namespace bp::test
