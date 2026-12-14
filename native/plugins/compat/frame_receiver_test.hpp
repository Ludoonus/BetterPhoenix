// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "visual_endpoint.hpp"
#include <memory>

namespace bp::test {
// Exercise the actual plugin renderer with a local receiver. The independent
// two-process composition test verifies presentation, stacking and fallback.
struct FrameReceiver {
    compat::panel::VisualFrame frame{};
    compat::panel::display::Handle discover,changed,mapping;
    std::unique_ptr<compat::panel::FrameExchange> reader;

    bool listen(HWND client) {
        const auto base=compat::panel::display::endpoint(client);
        discover.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".discover").c_str()));
        changed.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".frame").c_str()));
        return discover && changed;
    }
    bool capture(HWND client,HWND layer,HWND input=nullptr) {
        using namespace compat::panel;
        if (!layer) return false;
        const auto tag=reinterpret_cast<UINT_PTR>(GetPropW(layer,display::linkKey));
        if (!tag) return false;
        const auto name=display::address(client,layer,GetCurrentProcessId(),tag);
        reader.reset();
        mapping.reset(OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name.c_str()));
        if (!mapping) return false;
        reader=std::make_unique<FrameExchange>(mapping.value,changed.value,display::capacity(unsigned(tag&3)),false);
        frame={};
        RECT box{};
        POINT origin{};
        if (reader->receive(frame)!=FrameExchange::Result::ready || !frame.pixels ||
            !GetWindowRect(input ? input : layer,&box) || !ClientToScreen(client,&origin) ||
            frame.info.x!=box.left-origin.x || frame.info.y!=box.top-origin.y ||
            frame.info.width!=unsigned(box.right-box.left) || frame.info.height!=unsigned(box.bottom-box.top)) return false;
        const auto pixels=static_cast<const BYTE*>(frame.pixels);
        for (size_t i=3;i<frame.bytes();i+=4) if (pixels[i]) return true;
        return false;
    }
};
} // namespace bp::test
