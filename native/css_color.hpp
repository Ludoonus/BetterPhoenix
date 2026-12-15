// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../vendor/phoenix-themes/src/theme_css.hpp"
#include "css_named_colors.hpp"
#include <array>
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
inline bool channel(std::string_view& s, Channel& out,bool pixels=false) {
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
    return out.unit.empty() || (pixels && out.unit=="px") || out.unit=="%" || out.unit=="deg" ||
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

// CSS Color 5, two-stop color-mix(). The compiler can validate the stops
// before resolving var(). Both consumers use the same grammar and weights.
struct Mix {
    std::string space;
    std::string_view first, second;
    double left, right, alpha;
};
inline std::string_view trimToken(std::string_view s) {
    space(s);
    return s.substr(0,s.find_last_not_of(" \t\n\r\f")+1);
}
template<size_t N>
inline size_t splitArguments(std::string_view text,std::array<std::string_view,N>& parts) {
    unsigned depth=0;
    size_t start=0,count=0;
    for (size_t i=0;i<text.size();++i) {
        const char ch=text[i];
        if (ch=='(') {
            if (++depth>24) return 0;
        } else if (ch==')') {
            if (!depth) return 0;
            --depth;
        } else if (ch==',' && !depth) {
            if (count+1==N) return 0;
            parts[count++]=trimToken(text.substr(start,i-start));
            start=i+1;
        }
    }
    if (depth) return 0;
    parts[count++]=trimToken(text.substr(start));
    return count;
}
inline std::optional<Mix> readMix(std::string_view input) {
    if (input.size()<12 || !input.ends_with(')') ||
        phoenix_theme::LowerAscii(std::string(input.substr(0,10)))!="color-mix(") return {};
    std::array<std::string_view,3> parts{};
    const auto count=splitArguments(input.substr(10,input.size()-11),parts);
    if (count<2) return {};
    std::string method="oklab";
    if (count==3) {
        auto spec=phoenix_theme::LowerAscii(std::string(parts[0]));
        if (!spec.starts_with("in")) return {};
        auto tail=std::string_view(spec).substr(2);
        if (!space(tail)) return {};
        method=tail;
        if (method!="srgb" && method!="srgb-linear" && method!="oklab" &&
            method!="hsl" && method!="oklch") return {};
    }
    auto stop=[](std::string_view& s, double& percent) {
        if (s.empty()) return false;
        const bool trailing=s.ends_with('%');
        if (!trailing && s.find_first_of("+-.0123456789")!=0) return true;
        const auto sep=trailing ? s.find_last_of(" \t\n\r\f") : s.find_first_of(" \t\n\r\f");
        if (sep==s.npos) return false;
        auto token=trailing ? s.substr(sep+1) : s.substr(0,sep);
        Channel c;
        if (!channel(token,c) || !token.empty() || c.unit!="%" || c.n<0 || c.n>100) return false;
        percent=c.n;
        s=trimToken(trailing ? s.substr(0,sep) : s.substr(sep+1));
        return !s.empty();
    };
    auto a=parts[count-2], b=parts[count-1];
    double x=-1,y=-1;
    if (!stop(a,x) || !stop(b,y)) return {};
    if (x<0) x=y<0 ? 50 : 100-y;
    if (y<0) y=100-x;
    if (x+y==0) return {};
    return Mix{method,a,b,x/(x+y),y/(x+y),std::min(1.,(x+y)/100.)};
}

// Keep floating-point channels and alpha until the outermost expression.
// Otherwise nested tints accumulate rounding errors and can look opaque.
struct Rgba { double r,g,b,a; };
inline Rgba fromHsl(double hue, double saturation, double light, double alpha) {
    const double chroma=saturation*std::min(light,1.-light);
    const auto component=[&](double offset) {
        const double k=std::fmod(offset+hue*12.,12.);
        return light-chroma*std::clamp(std::min(k-3.,9.-k),-1.,1.);
    };
    return {component(0),component(8),component(4),alpha};
}
struct Hsl { double hue, saturation, light; };
inline Hsl toHsl(Rgba c) {
    const double low=std::min({c.r,c.g,c.b}), high=std::max({c.r,c.g,c.b});
    const double range=high-low, light=(low+high)/2;
    if (!range) return {0,0,light};
    const double hue=high==c.r ? (c.g-c.b)/range :
                     high==c.g ? (c.b-c.r)/range+2 : (c.r-c.g)/range+4;
    return {(hue<0 ? hue+6 : hue)/6,range/(light<=.5 ? low+high : (1-low)+(1-high)),light};
}
inline LinearRgb decode(Rgba c) {
    const auto linear=[](double x) { return x<=.04045 ? x/12.92 : std::pow((x+.055)/1.055,2.4); };
    return {linear(c.r),linear(c.g),linear(c.b)};
}
inline Rgba interpolate(const Mix& mix, Rgba a, Rgba b) {
    const double x=mix.left, y=mix.right;
    const double alpha=a.a==b.a ? a.a : a.a*x+b.a*y;
    if (!alpha) return {};
    const double out=alpha*mix.alpha;
    const auto blend=[&](double v,double w) { return (v*a.a*x+w*b.a*y)/alpha; };
    // Hue alone isn't premultiplied. An achromatic endpoint borrows the
    // other hue. For two chromatic stops take the shorter arc.
    const auto hue=[&](double u,double v,double c,double d) {
        if (c<1e-7) return v;
        if (d<1e-7) return u;
        if (v-u>.5) ++u;
        else if (u-v>.5) ++v;
        return std::fmod(u*x+v*y,1.);
    };
    if (mix.space=="srgb") return {blend(a.r,b.r),blend(a.g,b.g),blend(a.b,b.b),out};
    if (mix.space=="hsl") {
        const auto u=toHsl(a), v=toHsl(b);
        return fromHsl(hue(u.hue,v.hue,u.saturation,v.saturation),
                       blend(u.saturation,v.saturation),blend(u.light,v.light),out);
    }
    const auto left=decode(a), right=decode(b);
    LinearRgb rgb;
    if (mix.space=="srgb-linear") {
        rgb={blend(left.r,right.r),blend(left.g,right.g),blend(left.b,right.b)};
    } else {
        const auto u=toOklab(left), v=toOklab(right);
        Oklab lab{blend(u.light,v.light),blend(u.x,v.x),blend(u.y,v.y)};
        if (mix.space=="oklch") {
            constexpr double turn=6.283185307179586;
            const double c=std::hypot(u.x,u.y), d=std::hypot(v.x,v.y);
            const auto angle=[](Oklab p) { return std::fmod(std::atan2(p.y,p.x)/turn+1.,1.); };
            const double h=hue(angle(u),angle(v),c,d)*turn;
            lab.x=blend(c,d)*std::cos(h);
            lab.y=blend(c,d)*std::sin(h);
        }
        rgb=mapToSrgb(lab);
    }
    return {encodeSrgb(rgb.r),encodeSrgb(rgb.g),encodeSrgb(rgb.b),out};
}
// Channel keywords in relative colors are numbers in the destination color
// space. Preserve percentages and angles as dimensions inside calc(), and
// convert to the destination range only once the expression is complete.
struct ColorChannels {
    std::string_view names{};
    double values[4]{};
    unsigned terms{};
    bool pixels{}; // Only enabled for CSS length expressions.

    bool component(std::string_view& s, Channel& out, unsigned depth=0) {
        if (depth>8 || ++terms>64) return false;
        const bool calc=s.starts_with("calc(");
        if (calc || (depth && s.starts_with('('))) {
            s.remove_prefix(calc ? 5 : 1);
            space(s);
            if (!sum(s,out,depth+1)) return false;
            space(s);
            if (!s.starts_with(')')) return false;
            s.remove_prefix(1);
            return true;
        }
        if (!names.empty() && !s.empty()) {
            const auto key=s.substr(0,s.find_first_not_of("abcdefghijklmnopqrstuvwxyz"));
            if (!key.empty()) {
                const auto index=key=="alpha" ? 3u : names.find(key);
                if (index==names.npos || (index!=3 && key.size()!=1)) return false;
                out={values[index],{}};
                s.remove_prefix(key.size());
                return true;
            }
        }
        if (!channel(s,out,pixels)) return false;
        if (out.unit.empty() || out.unit=="%" || out.unit=="px") return true;
        // Angles inside a sum must stay unwrapped until all operations finish.
        if (depth) {
            out.n*=out.unit=="turn" ? 360. : out.unit=="rad" ? 180./3.141592653589793 :
                out.unit=="grad" ? .9 : 1.;
            out.unit="deg";
        }
        return std::isfinite(out.n);
    }

private:
    bool product(std::string_view& s, Channel& out, unsigned depth) {
        if (!component(s,out,depth)) return false;
        for (;;) {
            auto rest=s;
            space(rest);
            if (!rest.starts_with('*') && !rest.starts_with('/')) return true;
            const bool divide=rest.front()=='/';
            rest.remove_prefix(1);
            space(rest);
            Channel right;
            if (!component(rest,right,depth)) return false;
            if (divide) {
                if (!right.unit.empty() || right.n==0) return false;
                out.n/=right.n;
            } else {
                if (!right.unit.empty()) {
                    if (!out.unit.empty()) return false;
                    out.unit=right.unit;
                }
                out.n*=right.n;
            }
            if (!std::isfinite(out.n)) return false;
            s=rest;
        }
    }

    bool sum(std::string_view& s, Channel& out, unsigned depth) {
        if (!product(s,out,depth)) return false;
        while (space(s) && (s.starts_with('+') || s.starts_with('-'))) {
            const bool subtract=s.front()=='-';
            s.remove_prefix(1);
            Channel right;
            if (!space(s) || !product(s,right,depth) || out.unit!=right.unit) return false;
            out.n+=subtract ? -right.n : right.n;
            if (!std::isfinite(out.n)) return false;
        }
        return true;
    }
};

// Consume one complete source color, including nested color functions.
// An origin and the first channel must be separated by whitespace.
inline std::string_view originToken(std::string_view& s) {
    size_t depth=0;
    for (size_t pos=0;pos<s.size();++pos) {
        if (s[pos]=='(') ++depth;
        if (s[pos]==')') {
            if (!depth) return {};
            --depth;
        }
        if (!depth && std::string_view(" \t\r\n\f").find(s[pos])!=s.npos) {
            const auto result=s.substr(0,pos);
            s.remove_prefix(pos);
            space(s);
            return result;
        }
    }
    return {};
}

inline std::optional<Rgba> computed(std::string text, unsigned depth) {
    if (depth>12) return {};
    if (text=="transparent") return Rgba{};
    if (!text.empty() && text.front()!='#' && text.back()!=')') {
        const auto rgb=namedColor(text);
        if (!rgb) return {};
        return Rgba{(*rgb>>16)/255.,((*rgb>>8)&255)/255.,(*rgb&255)/255.,1};
    }
    if (text.starts_with("color-mix(")) {
        const auto mix=readMix(text);
        if (!mix) return {};
        const auto a=computed(std::string(mix->first),depth+1);
        const auto b=computed(std::string(mix->second),depth+1);
        if (!a || !b) return {};
        return interpolate(*mix,*a,*b);
    }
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
        return Rgba{(value>>24)/255.,((value>>16)&255)/255.,((value>>8)&255)/255.,(value&255)/255.};
    }
    std::string_view s(text);
    const bool hsl=s.starts_with("hsl(") || s.starts_with("hsla(");
    const bool lch=s.starts_with("oklch("), lab=s.starts_with("oklab(");
    if (!lab && !lch && !hsl && !s.starts_with("rgb(") && !s.starts_with("rgba(")) return {};
    if (!s.ends_with(')')) return {};
    s.remove_prefix(s.find('(')+1);
    s.remove_suffix(1);
    space(s);
    ColorChannels channels;
    const bool relative=s.starts_with("from");
    if (relative) {
        if (lab || lch) return {};
        s.remove_prefix(4);
        if (!space(s)) return {};
        const auto token=originToken(s);
        if (token.empty()) return {};
        const auto origin=computed(std::string(token),depth+1);
        if (!origin) return {};
        a=origin->a;
        if (hsl) {
            const auto base=toHsl(*origin);
            channels={"hsl",{base.hue*360.,base.saturation*100.,base.light*100.,a}};
        } else channels={"rgb",{origin->r*255.,origin->g*255.,origin->b*255.,a}};
    }
    Channel c[4]{};
    bool commas=false;
    for (int i=0;i<3;++i) {
        if (!channels.component(s,c[i])) return {};
        const bool separated=space(s);
        if (i==2) break;
        if (!i) commas=!relative && s.starts_with(',');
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
        if (!channels.component(s,c[3]) || (!c[3].unit.empty() && c[3].unit!="%")) return {};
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
        return fromHsl(hue,saturation,light,a);
    } else {
        const auto component=[](Channel ch) { return ch.n/(ch.unit=="%" ? 100. : 255.); };
        r=component(c[0]); g=component(c[1]); b=component(c[2]);
    }
    const auto clip=[](double n) { return std::clamp(n,0.,1.); };
    return Rgba{clip(r),clip(g),clip(b),a};
}

inline std::optional<Color> parse(std::string text) {
    if (text.size()>512) return {};
    const auto v=computed(phoenix_theme::LowerAscii(phoenix_theme::TrimAscii(text)),0);
    if (!v) return {};
    const auto byte=[](double n) { return static_cast<unsigned>(std::lround(std::clamp(n,0.,1.)*255)); };
    return Color{byte(v->r),byte(v->g),byte(v->b),byte(v->a),v->a==1};
}
} // namespace bp::css
