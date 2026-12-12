// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../vendor/phoenix-themes/src/theme_css.hpp"
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

// The desktop compiler and the plugin renderer must agree on channel syntax,
// alpha and rounding. Keep the original alpha for the opaque palette check.
namespace bp::css {
struct Color {
    unsigned r, g, b, a;
    bool opaque;
    unsigned argb() const { return (a<<24) | (r<<16) | (g<<8) | b; }
    std::string hex() const {
        constexpr char digits[]="0123456789abcdef";
        std::string s="#";
        for (auto n : {r,g,b,a}) {
            s+=digits[n>>4];
            s+=digits[n&15];
        }
        if (a==255) s.resize(7);
        return s;
    }
};

inline bool space(std::string_view& s) {
    const auto n=s.find_first_not_of(" \t\n\r\f");
    s.remove_prefix(std::min(n,s.size()));
    return n!=0;
}

struct Channel {
    double n{};
    std::string_view unit;
};
inline bool channel(std::string_view& s, Channel& out) {
    if (s.starts_with('+')) {
        s.remove_prefix(1);
        if (s.starts_with('-')) return false;
    }
    if (s.empty()) return false;
    const auto result=std::from_chars(s.data(),s.data()+s.size(),out.n);
    if (result.ec!=std::errc{} || !std::isfinite(out.n) || result.ptr[-1]=='.') return false;
    s.remove_prefix(result.ptr-s.data());
    out.unit=s.substr(0,s.find_first_not_of("%abcdefghijklmnopqrstuvwxyz"));
    s.remove_prefix(out.unit.size());
    return out.unit.empty() || out.unit=="%" || out.unit=="deg" ||
           out.unit=="turn" || out.unit=="grad" || out.unit=="rad";
}

inline double hueTurns(Channel hue) {
    const double turn=hue.unit=="turn" ? 1. : hue.unit=="grad" ? 400. :
                      hue.unit=="rad" ? 6.283185307179586 : 360.;
    const double fraction=std::fmod(hue.n,turn)/turn;
    return fraction<0 ? fraction+1. : fraction;
}

struct LinearRgb { double r, g, b; };
struct Oklab { double light, x, y; };

// CSS Color 4, D65. Combine the XYZ matrices so the hot path goes directly
// between Oklab and linear sRGB. Apply the transfer curve only once, at output.
inline LinearRgb toLinear(Oklab lab) {
    const auto cube=[](double v) { return v*v*v; };
    const double l=cube(lab.light+0.3963377774*lab.x+0.2158037573*lab.y);
    const double m=cube(lab.light-0.1055613458*lab.x-0.0638541728*lab.y);
    const double s=cube(lab.light-0.0894841775*lab.x-1.2914855480*lab.y);
    return {4.0767416621*l-3.3077115913*m+0.2309699292*s,
           -1.2684380046*l+2.6097574011*m-0.3413193965*s,
           -0.0041960863*l-0.7034186147*m+1.7076147010*s};
}

inline Oklab toOklab(LinearRgb rgb) {
    const double l=std::cbrt(0.4122214708*rgb.r+0.5363325363*rgb.g+0.0514459929*rgb.b);
    const double m=std::cbrt(0.2119034982*rgb.r+0.6806995451*rgb.g+0.1073969566*rgb.b);
    const double s=std::cbrt(0.0883024619*rgb.r+0.2817188376*rgb.g+0.6299787005*rgb.b);
    return {0.2104542553*l+0.7936177850*m-0.0040720468*s,
            1.9779984951*l-2.4285922050*m+0.4505937099*s,
            0.0259040371*l+0.7827717662*m-0.8086757660*s};
}

// https://www.w3.org/TR/css-color-4/#binsearch
// Reduce chroma at constant lightness and hue only when clipping would
// produce a perceptible difference. In-gamut colors skip the search.
inline LinearRgb mapToSrgb(Oklab lab) {
    if (lab.light<=0) return {};
    if (lab.light>=1) return {1,1,1};
    constexpr double threshold=0.02, epsilon=0.0001;
    const double chroma=std::hypot(lab.x,lab.y);
    double low=0, high=chroma, current=chroma;
    LinearRgb clipped{};
    for (;;) {
        const double scale=chroma ? current/chroma : 0.;
        const Oklab candidate{lab.light,lab.x*scale,lab.y*scale};
        const auto rgb=toLinear(candidate);
        if (rgb.r>=0 && rgb.r<=1 && rgb.g>=0 && rgb.g<=1 && rgb.b>=0 && rgb.b<=1) {
            if (current==chroma) return rgb;
            low=current;
        } else {
            clipped={std::clamp(rgb.r,0.,1.),std::clamp(rgb.g,0.,1.),std::clamp(rgb.b,0.,1.)};
            const auto actual=toOklab(clipped);
            const double delta=std::hypot(actual.light-lab.light,actual.x-candidate.x,actual.y-candidate.y);
            if (delta<threshold) {
                if (current==chroma || threshold-delta<epsilon) return clipped;
                low=current;
            } else high=current;
        }
        if (high-low<=epsilon) return clipped;
        current=(high+low)*0.5;
    }
}

inline double encodeSrgb(double channel) {
    return channel<=0.0031308 ? channel*12.92 : 1.055*std::pow(channel,1./2.4)-0.055;
}

inline std::optional<Color> parse(std::string text) {
    if (text.size()>512) return {};
    text=phoenix_theme::LowerAscii(phoenix_theme::TrimAscii(text));
    if (text=="transparent") return Color{0,0,0,0,false};
    double r{},g{},b{},a=1;
    if (text.starts_with('#')) {
        if (text.size()==4 || text.size()==5) {
            std::string expanded="#";
            for (size_t i=1;i<text.size();++i) expanded.append(2,text[i]);
            text=expanded;
        }
        if (text.size()!=7 && text.size()!=9) return {};
        unsigned value{};
        const auto end=text.data()+text.size();
        const auto read=std::from_chars(text.data()+1,end,value,16);
        if (read.ec!=std::errc{} || read.ptr!=end) return {};
        if (text.size()==7) value=(value<<8)|255u;
        return Color{value>>24,(value>>16)&255,(value>>8)&255,value&255,(value&255)==255};
    }
    std::string_view s(text);
    const bool hsl=s.starts_with("hsl(") || s.starts_with("hsla(");
    const bool lch=s.starts_with("oklch("), lab=s.starts_with("oklab(");
    if (!lab && !lch && !hsl && !s.starts_with("rgb(") && !s.starts_with("rgba(")) return {};
    if (!s.ends_with(')')) return {};
    s.remove_prefix(s.find('(')+1);
    s.remove_suffix(1);
    space(s);
    Channel c[4]{};
    bool commas=false;
    for (int i=0;i<3;++i) {
        if (!channel(s,c[i])) return {};
        const bool separated=space(s);
        if (i==2) break;
        if (!i) commas=s.starts_with(',');
        if (commas) {
            if (!s.starts_with(',')) return {};
            s.remove_prefix(1);
            space(s);
        } else if (!separated) return {};
    }
    if (!s.empty()) {
        if (!s.starts_with(commas ? ',' : '/')) return {};
        s.remove_prefix(1);
        space(s);
        if (!channel(s,c[3]) || (!c[3].unit.empty() && c[3].unit!="%")) return {};
        space(s);
        if (!s.empty()) return {};
        a=std::clamp(c[3].n/(c[3].unit=="%" ? 100. : 1.),0.,1.);
    }
    const int angle=hsl ? 0 : lch ? 2 : -1;
    for (int i=0;i<3;++i) {
        if (i==angle ? c[i].unit=="%" : (!c[i].unit.empty() && c[i].unit!="%")) return {};
    }
    if (lab || lch) {
        if (commas) return {};
        const auto axis=[](Channel ch) { return ch.n*(ch.unit=="%" ? 0.004 : 1.); };
        Oklab value{c[0].n/(c[0].unit=="%" ? 100. : 1.),axis(c[1]),axis(c[2])};
        if (lch) {
            const double radians=hueTurns(c[2])*6.283185307179586;
            const double chroma=std::max(0.,value.x);
            value.x=chroma*std::cos(radians);
            value.y=chroma*std::sin(radians);
        }
        // Bound the chroma search and avoid overflow from extreme CSS numbers.
        if (std::abs(value.x)>1024 || std::abs(value.y)>1024) return {};
        const auto rgb=mapToSrgb(value);
        r=encodeSrgb(rgb.r); g=encodeSrgb(rgb.g); b=encodeSrgb(rgb.b);
    } else if (hsl) {
        const double hue=hueTurns(c[0]);
        const double saturation=std::clamp(c[1].n/100.,0.,1.);
        const double light=std::clamp(c[2].n/100.,0.,1.);
        const double chroma=saturation*std::min(light,1.-light);
        const auto component=[&](double offset) {
            const double k=std::fmod(offset+hue*12.,12.);
            return light-chroma*std::clamp(std::min(k-3.,9.-k),-1.,1.);
        };
        r=component(0); g=component(8); b=component(4);
    } else {
        const auto component=[](Channel ch) { return ch.n/(ch.unit=="%" ? 100. : 255.); };
        r=component(c[0]); g=component(c[1]); b=component(c[2]);
    }
    const auto byte=[](double n) { return static_cast<unsigned>(std::lround(std::clamp(n,0.,1.)*255)); };
    return Color{byte(r),byte(g),byte(b),byte(a),a==1};
}
} // namespace bp::css
