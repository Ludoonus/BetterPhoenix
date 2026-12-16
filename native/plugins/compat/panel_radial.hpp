// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../css_gradient.hpp"
#include <algorithm>
#include <deque>
#include <string>
#include <vector>

namespace bp::compat::panel {
// One cache per script runtime. The key includes CSS size as well as device
// resolution because absolute lengths use CSS pixels. The origin is excluded
// so a drag or relayout can reuse the same premultiplied pixels.
class RadialCache {
public:
    static constexpr unsigned maxPixels=512*512;
    static constexpr unsigned maxEntries=8;
    struct Frame {
        unsigned remaining=maxPixels;
        unsigned layers=1;
    };
    struct Image {
        std::string key;
        float w,h;
        unsigned width,height;
        std::vector<unsigned> pixels;
    };
private:
    std::deque<Image> entries_;
    unsigned held_{};

public:
    Image* image(const std::string& key,const css::Gradient& fill,
                       float w,float h,float scale,Frame& frame) {
        if (fill.count<2 || fill.count>css::Gradient::limit || !(w>0 && h>0 && scale>=1) ||
            w>16384 || h>16384 || scale>5 || key.size()>512) return nullptr;
        // A full-window layer must leave enough work for the following
        // layers, even on a cold cache and in unusually thin boxes.
        const unsigned share=maxPixels/std::clamp(frame.layers,1u,4096u);
        const double density=std::min({double(scale),2048./std::max(w,h),
            std::sqrt(double(share)/(double(w)*h))});
        const auto width=std::clamp(static_cast<unsigned>(w*density),1u,share);
        const auto height=std::clamp(static_cast<unsigned>(h*density),1u,share/width);
        const auto size=width*height;
        const auto match=[&](const Image& entry) {
            return entry.w==w && entry.h==h && entry.width==width && entry.height==height && entry.key==key;
        };
        const auto hit=std::find_if(entries_.begin(),entries_.end(),match);
        if (hit!=entries_.end()) {
            std::rotate(entries_.begin(),hit,hit+1);
            return &entries_.front();
        }
        if (size>frame.remaining || size>maxPixels) return nullptr;
        frame.remaining-=size;
        while (held_+size>maxPixels || entries_.size()>=maxEntries) {
            held_-=static_cast<unsigned>(entries_.back().pixels.size());
            entries_.pop_back();
        }
        Image tile{key,w,h,width,height,std::vector<unsigned>(size)};
        // Repeated linear gradients share the radial cache's pixel budget.
        // Untiled linear gradients still take the direct brush path.
        const double sx=double(w)/width,sy=double(h)/height;
        auto dst=tile.pixels.data();
        const auto raster=[&](auto position) {
            for (unsigned y=0;y<height;++y) for (unsigned x=0;x<width;++x) {
                const auto c=fill.sample(position((x+.5)*sx,(y+.5)*sy));
                const auto premul=[&](unsigned n) { return (n*c.a+127)/255; };
                *dst++=(c.a<<24)|(premul(c.r)<<16)|(premul(c.g)<<8)|premul(c.b);
            }
        };
        if (fill.radial) {
            const auto box=fill.radial->geometry(w,h);
            raster([&](double x,double y) { return box.fraction(x,y); });
        } else {
            const auto [dx,dy]=fill.vector(w,h);
            const auto inverseLengthSquared=1./(dx*dx+dy*dy);
            raster([&](double x,double y) { return .5+((x-w*.5)*dx+(y-h*.5)*dy)*inverseLengthSquared; });
        }
        entries_.push_front(std::move(tile));
        held_+=size;
        return &entries_.front();
    }
};
} // namespace bp::compat::panel
