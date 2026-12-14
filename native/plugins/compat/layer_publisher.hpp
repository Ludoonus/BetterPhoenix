// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_exchange.hpp"
#include "panel_occlusion.hpp"
#include <memory>

namespace bp::compat::panel {
// Share the finished DIB. Avoid a second DOM traversal or a second rasterizer.
// A desktop move changes screen coordinates only, so it never republishes.
class LayerPublisher {
    std::shared_ptr<FrameExchange> output_;
    std::uint64_t sequence_{};
    RECT bounds_{};
    Popovers cuts_{};
    bool active_{};
public:
    explicit LayerPublisher(std::shared_ptr<FrameExchange> output) : output_(std::move(output)) {}
    LayerPublisher(const LayerPublisher&)=delete;
    LayerPublisher& operator=(const LayerPublisher&)=delete;
    ~LayerPublisher() { hide(); }
    void hide() {
        if (active_ && output_->publish({{sequence_+1},nullptr})) {
            ++sequence_;
            active_=false;
        }
    }
    void present(const void* pixels,RECT bounds,const Popovers& cuts,bool dirty) {
        if (!pixels || cuts.full || IsRectEmpty(&bounds)) { hide(); return; }
        if (active_ && !dirty && EqualRect(&bounds,&bounds_) && cuts==cuts_) return;
        const VisualFrame frame{{sequence_+1,bounds.left,bounds.top,
            unsigned(bounds.right-bounds.left),unsigned(bounds.bottom-bounds.top)},pixels};
        if (!output_->publish(frame,cuts.areas.data(),cuts.count)) { hide(); return; }
        ++sequence_;
        bounds_=bounds;
        cuts_=cuts;
        active_=true;
    }
};
} // namespace bp::compat::panel
