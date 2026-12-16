// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_shadow.hpp"
#include <gdiplus.h>

namespace bp::compat::panel::shadow {
// Paint the same glyphs as the foreground, including trimming, wrapping,
// rotation and DPI. Scratch space belongs to this frame only. A long
// string, huge offset or oversized blur must never suppress the label.
struct TextFrame {
    static constexpr size_t tileLimit=128*1024;
    size_t pixels=512*1024, work=8*1024*1024;
    std::vector<uint8_t> glyph;
    std::vector<float> horizontal;

    template<class Paint>
    void layer(uint8_t* dst,int width,Clip clip,Box box,float degrees,float scale,
               uint32_t ink,float dx,float dy,float blur,Paint paint) {
        if (!(ink>>24) || !pixels || box.empty() || clip.left>=clip.right || clip.top>=clip.bottom ||
            !(scale>=1 && scale<=5 && blur>=0 && blur<=32 && std::abs(degrees)<=360 &&
              std::abs(dx)<=8192 && std::abs(dy)<=8192 && std::abs(box.x)<=65536 && std::abs(box.y)<=65536 &&
              box.w<=65536 && box.h<=65536)) return;
        const float angle=degrees*.01745329252f;
        const float c=std::cos(angle)*scale,s=std::sin(angle)*scale;
        const float cx=(box.x+box.w*.5f+dx)*scale,cy=(box.y+box.h*.5f+dy)*scale;
        const float ex=(std::abs(c)*box.w+std::abs(s)*box.h)*.5f+2.f;
        const float ey=(std::abs(s)*box.w+std::abs(c)*box.h)*.5f+2.f;
        const int pad=static_cast<int>(std::ceil(2*blur*scale));
        // Only glyphs within one kernel of the clip can contribute.
        const int l=std::max(clip.left,static_cast<int>(std::floor(cx-ex)))-pad;
        const int t=std::max(clip.top,static_cast<int>(std::floor(cy-ey)))-pad;
        const int r=std::min(clip.right,static_cast<int>(std::ceil(cx+ex)))+pad;
        const int b=std::min(clip.bottom,static_cast<int>(std::ceil(cy+ey)))+pad;
        const int w=r-l,h=b-t;
        if (w<=0 || h<=0) return;
        const size_t area=static_cast<size_t>(w)*h;
        if (area>tileLimit || area>pixels) return;
        const auto cost=area*(pad ? 2*(2*pad+1) : 1);
        if (cost>work) return;
        pixels-=area;
        work-=cost;
        glyph.assign(area*4,0);
        {
            using namespace Gdiplus;
            Bitmap bitmap(w,h,w*4,PixelFormat32bppPARGB,glyph.data());
            if (bitmap.GetLastStatus()!=Ok) return;
            Graphics scratch(&bitmap);
            // drawMask places the top-left corner at (1,1) in CSS pixels.
            const float x=1+box.w*.5f,y=1+box.h*.5f;
            Matrix mapping(c,s,-s,c,cx-static_cast<float>(l)-c*x+s*y,cy-static_cast<float>(t)-s*x-c*y);
            if (scratch.GetLastStatus()!=Ok || scratch.SetPageUnit(UnitPixel)!=Ok ||
                scratch.SetTransform(&mapping)!=Ok ||
                scratch.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit)!=Ok) return;
            paint(scratch);
        }
        const int from=std::max(l,clip.left)-l,to=std::min(r,clip.right)-l;
        const int first=std::max(t,clip.top)-t,last=std::min(b,clip.bottom)-t;
        if (!pad) {
            for (int y=first;y<last;++y)
                for (int x=from;x<to;++x)
                    Frame::over(dst+4*((y+t)*width+x+l),ink,glyph[4*(y*w+x)+3]/255.f);
            return;
        }
        // Reuse the box-shadow Gaussian, applying its weights separately
        // in X and Y. Tint the filtered alpha just once, in paint order.
        Kernel kernel(blur*scale);
        for (size_t n=kernel.sums.size()-1;n>0;--n)
            kernel.sums[n]-=kernel.sums[n-1];
        const auto* weights=kernel.sums.data()+pad;
        horizontal.resize(area);
        for (int y=0;y<h;++y) {
            const auto* row=glyph.data()+4*y*w+3;
            for (int x=from;x<to;++x) {
                const int stop=std::min(w,x+pad+1);
                float sum=0;
                for (int k=std::max(0,x-pad);k<stop;++k) sum+=row[4*k]*weights[k-x];
                horizontal[y*w+x]=sum/255.f;
            }
        }
        for (int y=first;y<last;++y) {
            const int start=std::max(0,y-pad),stop=std::min(h,y+pad+1);
            for (int x=from;x<to;++x) {
                float sum=0;
                for (int k=start;k<stop;++k) sum+=horizontal[k*w+x]*weights[k-y];
                Frame::over(dst+4*((y+t)*width+x+l),ink,sum);
            }
        }
    }
};
} // namespace bp::compat::panel::shadow
