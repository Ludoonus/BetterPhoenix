// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../vendor/phoenix-themes/src/theme_css.hpp"
#include <charconv>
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
    if (!hsl && !s.starts_with("rgb(") && !s.starts_with("rgba(")) return {};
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
    for (int i=hsl ? 1 : 0;i<3;++i)
        if (!c[i].unit.empty() && c[i].unit!="%") return {};
    if (hsl) {
        const auto unit=c[0].unit;
        if (unit=="%") return {};
        const double turn=unit=="turn" ? 1. : unit=="grad" ? 400. : unit=="rad" ? 6.283185307179586 : 360.;
        double hue=std::fmod(c[0].n,turn)/turn;
        if (hue<0) hue+=1.;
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
