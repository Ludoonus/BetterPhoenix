// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bp::compat::panel::shadow {
// Device-space geometry. Edges are half-open, like CSS box edges.
struct Box {
    float x{},y{},w{},h{},r{};
    bool empty() const { return !(w>0 && h>0); }
    float radius() const { return std::max(0.f,std::min({r,w*.5f,h*.5f})); }
    Box cast(float dx,float dy,float spread) const {
        float corner=radius(), adjustment=spread;
        // The CSS spread adjustment preserves a square corner and avoids
        // turning a narrow radius into a semicircle on a large focus ring.
        if (spread>corner) {
            const auto k=corner/spread-1.f;
            adjustment*=1.f+k*k*k;
        }
        return {x+dx-spread,y+dy-spread,w+2*spread,h+2*spread,std::max(0.f,corner+adjustment)};
    }
    struct Span {
        float left{},right{},height{};
        float at(int column) const {
            const float a=static_cast<float>(column);
            return height*std::max(0.f,std::min(a+1,right)-std::max(a,left));
        }
    };
    Span row(int line) const {
        const float b=static_cast<float>(line),top=std::max(b,y),bottom=std::min(b+1,y+h);
        if (top>=bottom || w<=0) return {};
        const float mid=(top+bottom)*.5f,corner=radius();
        const float dy=corner-std::min(mid-y,y+h-mid);
        const float edge=dy<=0 ? 0.f : corner-std::sqrt(std::max(0.f,corner*corner-dy*dy));
        return {x+edge,x+w-edge,bottom-top};
    }
};

// For a long flat edge, summing the Gaussian over a whole interval takes
// two lookups. Interpolate the two edge pixels for fractional coordinates.
// The finite support extends to four standard deviations on each side.
struct Kernel {
    int pad;
    std::vector<float> sums;
    explicit Kernel(float blur):pad(static_cast<int>(std::ceil(2*blur))) {
        if (!pad) return;
        sums.reserve(2*pad+1);
        double total=0;
        for (int i=-pad;i<=pad;++i) {
            total+=std::exp(-2.*i*i/(static_cast<double>(blur)*blur));
            sums.push_back(static_cast<float>(total));
        }
        const auto inverse=1.f/sums.back();
        for (auto& v:sums) v*=inverse;
    }
    float integral(float x) const {
        const float i=x+static_cast<float>(pad);
        if (i<=-1) return 0;
        if (i<0) return sums[0]*(i+1);
        if (i>=static_cast<float>(2*pad)) return 1;
        const auto k=static_cast<int>(i);
        return sums[k]+(sums[k+1]-sums[k])*(i-static_cast<float>(k));
    }
    float span(int at,float first,float last) const {
        const float center=static_cast<float>(at);
        return integral(center-first)-integral(center-last);
    }
};

struct Clip { int left,top,right,bottom; };

// The frame owns all scratch space. Sharp shadows need no image buffers,
// and large viewport spreads never allocate outside the clipped frame.
// Stop drawing decorative layers at the budget. Keep the actual controls.
struct Frame {
    size_t remaining=2*1024*1024;
    size_t operations=8*1024*1024;
    std::vector<float> mask,row;
    // A rounded rectangle is one full-width middle strip and short rows
    // at its corners. Convolve the strips directly into the visible tile.
    // No allocation scales with the offset, spread or blur radius.
    bool filter(Box source,const Kernel& kernel,int l,int t,int r,int b) {
        const auto area=static_cast<size_t>(r-l)*(b-t);
        if (area>512*1024) return false;
        mask.assign(area,0.f);
        row.resize(r-l);
        const float corner=source.radius();
        const int flatTop=static_cast<int>(std::ceil(source.y+corner));
        const int flatBottom=static_cast<int>(std::floor(source.y+source.h-corner));
        const int end=std::min(b+kernel.pad,static_cast<int>(std::ceil(source.y+source.h)));
        int start=std::max(t-kernel.pad,static_cast<int>(std::floor(source.y)));
        while (start<end) {
            const int next=start>=flatTop && start<flatBottom ? std::min(end,flatBottom) : start+1;
            const auto strip=source.row(start);
            const int top=std::max(t,start-kernel.pad),bottom=std::min(b,next+kernel.pad);
            const size_t effort=static_cast<size_t>(r-l)*(1+bottom-top);
            if (effort>operations) return false;
            operations-=effort;
            for (int x=l;x<r;++x) row[x-l]=kernel.span(x,strip.left,strip.right);
            for (int y=top;y<bottom;++y) {
                const float a=strip.height*kernel.span(y,static_cast<float>(start),static_cast<float>(next));
                auto* target=mask.data()+(y-t)*(r-l);
                for (int x=0;x<r-l;++x) target[x]+=a*row[x];
            }
            start=next;
        }
        return true;
    }

    static void over(uint8_t* pixel,uint32_t ink,float coverage) {
        const auto alpha=static_cast<unsigned>(std::clamp(coverage,0.f,1.f)*
                                             static_cast<float>(ink>>24)+.5f);
        if (!alpha) return;
        for (unsigned c=0;c<4;++c) {
            const unsigned value=c==3 ? 255u : (ink>>(8*c))&255u;
            pixel[c]=static_cast<uint8_t>((value*alpha+pixel[c]*(255-alpha)+127)/255);
        }
    }
    void layer(uint8_t* dst,int width,Clip clip,Box box,uint32_t ink,
               float dx,float dy,float blur,float spread,bool inset) {
        if (!remaining || box.empty() || !(ink>>24) || blur<0 || blur>1024) return;
        if (!blur && !dx && !dy && spread<=0) return;
        const auto source=box.cast(dx,dy,inset ? -spread : spread);
        if (source.empty() && !inset) return;
        const Kernel kernel(source.empty() ? 0.f : blur);
        const int pad=kernel.pad;
        const Box bounds=inset ? box : source;
        const int extra=inset ? 0 : pad;
        const int l=std::max(clip.left,static_cast<int>(std::floor(bounds.x))-extra);
        const int t=std::max(clip.top,static_cast<int>(std::floor(bounds.y))-extra);
        const int r=std::min(clip.right,static_cast<int>(std::ceil(bounds.x+bounds.w))+extra);
        const int b=std::min(clip.bottom,static_cast<int>(std::ceil(bounds.y+bounds.h))+extra);
        if (r<=l || b<=t) return;
        const size_t area=static_cast<size_t>(r-l)*(b-t);
        if (area>remaining) return;
        remaining-=area;
        if (pad && !filter(source,kernel,l,t,r,b)) return;
        for (int y=t;y<b;++y) {
            const auto cut=box.row(y), shape=source.row(y);
            for (int x=l;x<r;++x) {
                const float edge=cut.at(x);
                if (inset ? edge<=0 : edge>=1) continue;
                const float alpha=pad ? mask[(y-t)*(r-l)+x-l] : shape.at(x);
                const float coverage=!pad ? (inset ? edge-alpha : alpha-edge) :
                    inset ? edge*(1-alpha) : (1-edge)*alpha;
                over(dst+4*(y*width+x),ink,coverage);
            }
        }
    }
};
} // namespace bp::compat::panel::shadow
