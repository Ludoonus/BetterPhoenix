// SPDX-License-Identifier: Apache-2.0
#pragma once

// Included by panel_paint.hpp inside bp::compat::panel. Repeated, short
// text on a pointer-transparent layer is common in decorative animations.
// Keep GDI+ coverage separate from placement, angle and tint.
// The cache belongs to one runtime and is released when its tree retires.
class GlyphMasks {
    struct Key {
        std::string text,face;
        float width{},height{},size{},spacing{};
        unsigned style{};
        bool operator==(const Key&) const = default;
    };
    struct Tile {
        Key key;
        int stride{},rows{};
        std::vector<BYTE> coverage;
    };
    using Mask=std::shared_ptr<const Tile>;
    std::array<Mask,48> entries_{};
    size_t next_{};

    Mask measure(const Value& op,float w,float h) {
        Key key{op.at(6).text(),op.at(13).text(),w,h,op.number(7),op.number(17),
            (op.number(8)>=600 ? 1u : 0u) | (op.at(9).u32()?2u:0u) |
            (op.at(11).u32()?4u:0u) | (op.at(14).u32()?8u:0u) | (std::min(2u,op.at(10).u32())<<4) |
            (op.at(18).u32()?64u:0u)};
        if (key.text.empty() || key.text.size()>16 || key.face.size()>128 || op.at(12).u32()) return nullptr;
        for (const auto& existing:entries_) if (existing && existing->key==key) return existing;
        // One transparent texel on all four sides for bilinear filtering.
        const int cols=static_cast<int>(std::ceil(w))+2, rows=static_cast<int>(std::ceil(h))+2;
        std::vector<BYTE> pixels(size_t(cols)*rows*4,0);
        {
            Gdiplus::Bitmap canvas(cols,rows,cols*4,PixelFormat32bppPARGB,pixels.data());
            Gdiplus::Graphics g(&canvas);
            if (g.GetLastStatus()!=Gdiplus::Ok) return nullptr;
            g.SetPageUnit(Gdiplus::UnitPixel);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            draw(g,op,nullptr,1,true);
        }
        auto stored=std::make_shared<Tile>();
        auto& result=*stored;
        result.stride=cols;
        result.rows=rows;
        result.key=std::move(key);
        result.coverage.resize(size_t(cols)*rows);
        for (size_t i=0;i<result.coverage.size();++i) result.coverage[i]=pixels[4*i+3];
        // A frame can still use the evicted entry until its last pixel is cleared.
        entries_[next_++%entries_.size()]=stored;
        return stored;
    }

    static void composite(const Tile& tile,BYTE* out,int width,int height,
                          float cx,float cy,float angle,unsigned color,bool erase) {
        const double r=angle*3.141592653589793/180;
        const float c=static_cast<float>(std::cos(r)),s=static_cast<float>(std::sin(r));
        const float hw=tile.key.width*.5f, hh=tile.key.height*.5f;
        const float dx=std::abs(c)*hw+std::abs(s)*hh+1,dy=std::abs(s)*hw+std::abs(c)*hh+1;
        const int left=std::max(0,static_cast<int>(std::floor(cx-dx)));
        const int top=std::max(0,static_cast<int>(std::floor(cy-dy)));
        const int right=std::min(width,static_cast<int>(std::ceil(cx+dx)));
        const int bottom=std::min(height,static_cast<int>(std::ceil(cy+dy)));
        if (left>=right || top>=bottom) return;
        if (erase) {
            for (int y=top;y<bottom;++y)
                std::memset(out+(size_t(y)*width+left)*4,0,size_t(right-left)*4);
            return;
        }
        const auto stride=tile.stride;
        const unsigned alpha=color>>24;
        // Inverse-map pixel centers to the coverage mask. Interpolate
        // before tinting and composite premultiplied colors in DOM order.
        for (int y=top;y<bottom;++y) {
            const float line=y+.5f-cy;
            float u=c*(left+.5f-cx)+s*line+hw+.5f;
            float v=-s*(left+.5f-cx)+c*line+hh+.5f;
            for (int x=left;x<right;++x,u+=c,v-=s) {
                if (u<0 || v<0 || u>=stride-1 || v>=tile.rows-1) continue;
                const int ix=static_cast<int>(u),iy=static_cast<int>(v);
                const auto* a=tile.coverage.data()+iy*stride+ix;
                const float fx=u-ix,fy=v-iy;
                const float above=a[0]+(a[1]-a[0])*fx,below=a[stride]+(a[stride+1]-a[stride])*fx;
                const unsigned ink=static_cast<unsigned>((above+(below-above)*fy)*alpha/255.f+.5f);
                if (!ink) continue;
                auto* dest=out+(size_t(y)*width+x)*4;
                const unsigned inv=255-ink;
                for (int channel=0;channel<3;++channel)
                    dest[channel]=static_cast<BYTE>((((color>>(channel*8))&255)*ink+dest[channel]*inv+127)/255);
                dest[3]=static_cast<BYTE>(ink+(dest[3]*inv+127)/255);
            }
        }
    }

    struct Stamp {
        Mask mask;
        float cx,cy,angle;
        unsigned color;
        bool operator==(const Stamp&) const = default;
    };

public:
    // Keep the two small lists of previous and pending glyphs. Stable-size
    // animations can then update the selected DIB without a second bitmap.
    class Frame {
        friend class GlyphMasks;
        std::vector<Stamp> stamps_;
        bool ready_{};
    public:
        explicit operator bool() const { return ready_; }
        void reset() { stamps_.clear(); ready_=false; }
        void draw(BYTE* out,int width,int height,bool erase=false) const {
            for (const auto& item:stamps_)
                composite(*item.mask,out,width,height,item.cx,item.cy,item.angle,item.color,erase);
        }
        bool present(Frame& previous,BYTE* out,int width,int height) {
            if (previous.ready_ && stamps_==previous.stamps_) {
                reset();
                return false;
            }
            // Clear every old footprint first. Painting interleaved with
            // erasure would punch holes wherever two elements overlap.
            if (previous.ready_) previous.draw(out,width,height,true);
            else std::memset(out,0,size_t(width)*height*4);
            draw(out,width,height);
            stamps_.swap(previous.stamps_);
            previous.ready_=true;
            reset();
            return true;
        }
    };

    bool prepare(const Value& ops,uint32_t count,Frame& pending) {
        pending.reset();
        if (count>512) return false;
        size_t remaining=1024*1024;
        for (uint32_t i=0;i<count;++i) {
            const auto op=ops.at(i);
            if (op.at(0).u32()!=1) return false;
            const float x=op.number(1),y=op.number(2),w=op.number(3),h=op.number(4),angle=op.number(15);
            if (!(w>0 && w<=96 && h>0 && h<=96 && std::abs(x)<=65536 &&
                std::abs(y)<=65536 && std::isfinite(angle))) return false;
            const auto span=static_cast<size_t>(std::ceil(w+h))+2;
            if (span*span>remaining) return false;
            remaining-=span*span;
            const unsigned color=op.at(5).u32();
            if (!(color>>24)) continue;
            auto tile=measure(op,w,h);
            if (!tile) return false;
            pending.stamps_.push_back({std::move(tile),x+w/2,y+h/2,angle,color});
        }
        pending.ready_=true;
        return true;
    }
};
