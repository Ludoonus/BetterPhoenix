// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "css_radial.hpp"
#include <limits>

// A single image, evaluated after custom property substitution. Keep the same
// stop list for native drawing and for Phoenix's solid-color palette fallback.
namespace bp::css {
struct Gradient {
    struct Stop { Color color; double at; };
    static constexpr unsigned limit=16;
    std::array<Stop,limit> stops{};
    unsigned count{};
    double x=0,y=1;
    bool corner=false;
    std::optional<Radial> radial;

    // Project the box onto the gradient line. A CSS corner is perpendicular
    // to the line connecting the two adjacent corners of a non-square box.
    std::array<double,2> vector(double width,double height) const {
        const double dx=corner ? x*height : x;
        const double dy=corner ? y*width : y;
        const double scale=(std::abs(dx)*width+std::abs(dy)*height)/(dx*dx+dy*dy);
        return {dx*scale,dy*scale};
    }

    Color sample(double fraction) const {
        unsigned i=0;
        while (i<count && stops[i].at<=fraction) ++i;
        if (!i) return stops[0].color;
        if (i==count) return stops[i-1].color;
        const auto& a=stops[i-1];
        const auto& b=stops[i];
        const double t=(fraction-a.at)/(b.at-a.at);
        const double left=(1.-t)*a.color.a,right=t*b.color.a,alpha=left+right;
        // A decimal stop such as 30% can leave an exact half byte a few ULPs low.
        const auto byte=[](double n) { return static_cast<unsigned>(std::lround(n+1e-10)); };
        const auto mix=[&](unsigned u,unsigned v) {
            return alpha ? byte((u*left+v*right)/alpha) : 0u;
        };
        return {mix(a.color.r,b.color.r),mix(a.color.g,b.color.g),mix(a.color.b,b.color.b),
                byte(alpha),a.color.opaque && b.color.opaque};
    }
};

inline bool gradientDirection(std::string_view value,Gradient& result) {
    const auto lower=phoenix_theme::LowerAscii(std::string(value));
    std::string_view s=lower;
    if (s.starts_with("to")) {
        s.remove_prefix(2);
        if (!space(s) || s.empty()) return false;
        int x=0,y=0;
        while (!s.empty()) {
            const auto word=s.substr(0,s.find_first_of(" \t\r\n\f"));
            if (!x && word=="left") x=-1;
            else if (!x && word=="right") x=1;
            else if (!y && word=="top") y=-1;
            else if (!y && word=="bottom") y=1;
            else return false;
            s.remove_prefix(word.size());
            space(s);
        }
        result.x=x; result.y=y; result.corner=x && y;
        return true;
    }
    Channel angle{};
    if (!channel(s,angle) || !s.empty() || angle.unit=="%" || (angle.unit.empty() && angle.n!=0)) return false;
    const double radians=hueTurns(angle)*6.283185307179586;
    result.x=std::sin(radians); result.y=-std::cos(radians);
    return true;
}

template<class ReadColor,class DynamicDirection>
inline std::optional<Gradient> readGradient(std::string_view value,ReadColor readColor,DynamicDirection dynamicDirection) {
    constexpr std::string_view linear="linear-gradient(",radial="radial-gradient(";
    static_assert(linear.size()==radial.size());
    if (value.size()>512 || value.size()<=linear.size() || !value.ends_with(')')) return {};
    const auto prefix=phoenix_theme::LowerAscii(std::string(value.substr(0,linear.size())));
    if (prefix!=linear && prefix!=radial) return {};
    std::array<std::string_view,Gradient::limit+1> parts{};
    const auto count=splitArguments(value.substr(prefix.size(),value.size()-prefix.size()-1),parts);
    if (count<2) return {};
    Gradient result;
    if (prefix==radial) result.radial.emplace();
    const bool direction=(result.radial ? radialShape(parts[0],*result.radial) :
        gradientDirection(parts[0],result)) || dynamicDirection(parts[0],result.radial.has_value());
    if (count<2u+direction) return {};
    for (size_t i=direction;i<count;++i) {
        auto token=parts[i];
        const auto end=token.find_last_of(')');
        const auto split=end==token.npos ? token.find_first_of(" \t\n\r\f") : end+1;
        const auto color=readColor(token.substr(0,split));
        if (!color) return {};
        auto positions=token.substr(std::min(split,token.size()));
        for (int j=0;;++j) {
            if (result.count==Gradient::limit || j==2) return {};
            double at=std::numeric_limits<double>::quiet_NaN();
            if (!positions.empty()) {
                Channel stop;
                if (!space(positions) || !channel(positions,stop) ||
                    (stop.unit!="%" && !(stop.unit.empty() && stop.n==0))) return {};
                at=stop.n/100.;
            }
            result.stops[result.count++]={*color,at};
            if (positions.empty()) break;
        }
    }
    // CSS Images stop fixup. Equal stops create a hard transition. Unspecified
    // runs divide the space between their two neighboring fixed positions.
    auto& stops=result.stops;
    if (std::isnan(stops[0].at)) stops[0].at=0;
    if (std::isnan(stops[result.count-1].at)) stops[result.count-1].at=1;
    unsigned last=0;
    for (unsigned i=1;i<result.count;++i) {
        if (std::isnan(stops[i].at)) continue;
        stops[i].at=std::max(stops[last].at,stops[i].at);
        for (unsigned j=last+1;j<i;++j)
            stops[j].at=std::lerp(stops[last].at,stops[i].at,double(j-last)/(i-last));
        last=i;
    }
    return result;
}

inline std::optional<Gradient> gradient(std::string_view value) {
    return readGradient(trimToken(value),[](std::string_view token) { return parse(std::string(token)); },
                        [](std::string_view,bool) { return false; });
}
} // namespace bp::css
