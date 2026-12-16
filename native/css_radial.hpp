// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_color.hpp"
#include <algorithm>

namespace bp::css {
// Resolve CSS lengths in the gradient box, independently of the destination
// bitmap. This also keeps px radii stable when a wallpaper is downsampled.
struct Radial {
    enum class Extent { nearSide, farSide, nearCorner, farCorner, radii };
    struct Length {
        double n=0;
        bool percent=false;
        double resolve(double span) const { return percent ? n*.01*span : n; }
    };
    struct Geometry {
        double cx,cy,rx,ry;
        double fraction(double x,double y) const {
            const auto u=(x-cx)/rx,v=(y-cy)/ry;
            return std::sqrt(u*u+v*v);
        }
    };
    bool circle=false;
    Extent extent=Extent::farCorner;
    Length x{50,true},y{50,true},a{},b{};

    Geometry geometry(double width,double height) const {
        const auto cx=x.resolve(width),cy=y.resolve(height);
        double rx=a.resolve(width),ry=b.resolve(height);
        if (extent!=Extent::radii) {
            const bool nearEdge=extent==Extent::nearSide || extent==Extent::nearCorner;
            const bool corner=extent==Extent::nearCorner || extent==Extent::farCorner;
            const auto choose=[nearEdge](double u,double v) {
                return nearEdge ? std::min(u,v) : std::max(u,v);
            };
            rx=choose(std::abs(cx),std::abs(width-cx));
            ry=choose(std::abs(cy),std::abs(height-cy));
            if (circle) rx=ry=corner ? std::hypot(rx,ry) : choose(rx,ry);
            else if (corner) { rx*=std::sqrt(2.); ry*=std::sqrt(2.); }
        } else if (circle) ry=rx;
        // CSS Images 3, degeneracies. A zero-width ellipse is a line.
        if (circle && !rx) rx=ry=.000001;
        else if (!rx) { rx=.000001; ry=1e12; }
        else if (!ry) { ry=.000001; rx=1e12; }
        return {cx,cy,rx,ry};
    }
};

inline bool radialLength(std::string_view text,Radial::Length& out) {
    Channel value{};
    if (!channel(text,value,true) || !text.empty() || std::abs(value.n)>65536 ||
        (value.unit!="%" && value.unit!="px" && (!value.unit.empty() || value.n))) return false;
    out={value.n,value.unit=="%"};
    return true;
}

// Support the one- and two-token position forms, including 'top left'.
// Numeric offsets use the usual x, y order.
inline bool radialPosition(std::string_view first,std::string_view second,Radial& out) {
    const auto horizontal=[](std::string_view s) { return s=="left" || s=="right"; };
    const auto vertical=[](std::string_view s) { return s=="top" || s=="bottom"; };
    if (vertical(first) || horizontal(second)) {
        if ((!vertical(first) && first!="center") ||
            (!second.empty() && !horizontal(second) && second!="center")) return false;
        std::swap(first,second);
    }
    const auto coordinate=[](std::string_view word,Radial::Length& dst,bool x) {
        if (word.empty() || word=="center") return true;
        if (word==(x ? "left" : "top")) dst={0,true};
        else if (word==(x ? "right" : "bottom")) dst={100,true};
        else return radialLength(word,dst);
        return true;
    };
    return coordinate(first,out.x,true) && coordinate(second,out.y,false);
}

// Parse a prelude only on complete success. The first argument may instead
// be a color stop, including a color function containing whitespace.
inline bool radialShape(std::string_view text,Radial& result) {
    const auto lower=phoenix_theme::LowerAscii(std::string(text));
    auto rest=trimToken(lower);
    if (rest.empty()) return false;
    const auto next=[&] {
        auto word=rest.substr(0,rest.find_first_of(" \t\r\n\f"));
        rest.remove_prefix(word.size());
        space(rest);
        return word;
    };
    Radial shape;
    bool named=false,sized=false,splitPair=false;
    unsigned lengths=0;
    while (!rest.empty()) {
        const auto word=next();
        if (word=="at") {
            const auto first=next();
            const auto second=next();
            if (first.empty() || !rest.empty() || !radialPosition(first,second,shape)) return false;
            break;
        }
        if (word=="circle" || word=="ellipse") {
            if (named) return false;
            splitPair=lengths!=0;
            named=true;
            shape.circle=word=="circle";
        } else if (word=="closest-side" || word=="closest-corner" ||
                   word=="farthest-side" || word=="farthest-corner") {
            if (sized || lengths) return false;
            sized=true;
            using E=Radial::Extent;
            shape.extent=word=="closest-side" ? E::nearSide : word=="closest-corner" ? E::nearCorner :
                         word=="farthest-side" ? E::farSide : E::farCorner;
        } else {
            auto& length=lengths ? shape.b : shape.a;
            if (sized || lengths>=2 || splitPair ||
                !radialLength(word,length) || length.n<0) return false;
            ++lengths;
        }
    }
    if (lengths) {
        shape.extent=Radial::Extent::radii;
        if (!named) shape.circle=lengths==1;
        if (shape.circle ? lengths!=1 || shape.a.percent : lengths!=2) return false;
    }
    result=shape;
    return true;
}
} // namespace bp::css
