// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_tooltip.hpp"
#include "frame_receiver_test.hpp"
#include "player_frame_test.hpp"

namespace bp::test {
inline bool tooltipClipping(HWND client) {
    using namespace compat::panel;
    FrameReceiver receiver;
    POINT from{};
    RECT viewport{};
    if (!receiver.listen(client) || !ClientToScreen(client,&from) || !GetClientRect(client,&viewport)) return false;
    const SIZE view{viewport.right,viewport.bottom};
    Hint hint{{220,120,380,170},L"Sample title","bottom","info"};
    Tooltip label;
    auto update=[&](SIZE size) {
        label.update(client,from,hint,client,from,size);
        return label.yieldToNative({});
    };
    if (!update(view)) return false;
    const auto window=tooltipFor(client);
    if (!receiver.capture(client,window)) return false;
    const auto info=receiver.frame.info;
    const auto middle=(size_t(info.height)/2)*info.width+info.width/2;
    const auto original=static_cast<const DWORD*>(receiver.frame.pixels)[middle];
    if (!original) return false;
    const LONG x=LONG(info.width/2),y=LONG(info.height/2);
    Popovers menu;
    menu.add({info.x+x-4,info.y+y-4,info.x+x+4,info.y+y+4});
    const auto region=CreateRectRgn(0,0,0,0);
    if (!region) return false;
    const bool clipped=label.yieldToNative(menu) && GetWindowRgn(window,region)!=ERROR &&
        !PtInRegion(region,x,y) && PtInRegion(region,x+8,y);
    DeleteObject(region);
    VisualFrame frame{};
    const auto received=[&] {
        return receiver.reader->receive(frame)==FrameExchange::Result::ready && frame.pixels &&
            frame.info.width==info.width && frame.info.height==info.height;
    };
    if (!clipped || !received() ||
        static_cast<const DWORD*>(frame.pixels)[middle]!=0 || !label.yieldToNative({}) ||
        !received() ||
        static_cast<const DWORD*>(frame.pixels)[middle]!=original) return false;
    // A partial client viewport must never crop the fallback label.
    if (!update({info.x+x,view.cy}) || !receiver.reader->closed() || !IsWindowVisible(window) ||
        GetPropW(window,display::linkKey) || !update(view) || !receiver.capture(client,window)) return false;
    label.close();
    return !IsWindow(window) && receiver.reader->closed();
}
} // namespace bp::test
