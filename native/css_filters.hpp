// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_color.hpp"
#include <algorithm>
#include <numbers>
#include <vector>

// One bounded CSS grammar for the wallpaper and plugin artwork. Separating
// it from the bitmap implementation keeps the worker independent of setup.
namespace bp::wallpaper {
inline constexpr double maxBlur = 32;
enum class Effect { blur, brightness, contrast, grayscale, hue, invert, opacity, saturate, sepia };

struct Filter {
    Effect kind;
    // Normalized multiplier, degrees for hue rotation, pixels for blur.
    double amount;
    bool operator==(const Filter&) const = default;
};
using Filters = std::vector<Filter>;
inline constexpr size_t maxFilters=8;

inline bool valid(const Filters& filters) {
    if (filters.size()>maxFilters) return false;
    bool blurred=false;
    for (auto [kind,n]:filters) {
        if (!std::isfinite(n) || n<0) return false;
        switch (kind) {
        case Effect::blur:
            if (blurred || (n!=0 && (n<1 || n>maxBlur))) return false;
            blurred=true;
            break;
        case Effect::hue: if (n>=360) return false; break;
        case Effect::brightness: case Effect::contrast: case Effect::saturate:
            if (n>100) return false;
            break;
        case Effect::opacity: case Effect::grayscale: case Effect::invert: case Effect::sepia:
            if (n>1) return false;
            break;
        default: return false;
        }
    }
    return true;
}

namespace detail {
using Matrix=std::array<std::array<double,3>,3>;
// CSS Filter Effects Level 1. The luminance constants for grayscale
// differ from the ones in the SVG saturation and hue matrices.
inline Matrix colorMatrix(Effect kind,double n) {
    constexpr Matrix sepia{{{.393,.769,.189},{.349,.686,.168},{.272,.534,.131}}};
    constexpr Matrix skew{{{-.213,-.715,.928},{.143,.140,-.283},{-.787,.715,.072}}};
    constexpr std::array<double,3> gray{.2126,.7152,.0722},luma{.213,.715,.072};
    const double angle=n*std::numbers::pi/180;
    const double scale=kind==Effect::hue ? std::cos(angle) : n;
    const double offset=kind==Effect::hue ? std::sin(angle) : 0;
    Matrix result{};
    for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
        const double identity=i==j ? 1 : 0;
        if (kind==Effect::sepia) result[i][j]=identity+(sepia[i][j]-identity)*n;
        else if (kind==Effect::grayscale) result[i][j]=identity+(gray[j]-identity)*n;
        else result[i][j]=luma[j]+(identity-luma[j])*scale+skew[i][j]*offset;
    }
    return result;
}
} // namespace detail
} // namespace bp::wallpaper

namespace bp::background_css {
// The whole declaration must be supported. In particular a valid prefix
// before an unknown function cannot be applied on its own.
inline std::optional<wallpaper::Filters> filters(std::string text) {
    using wallpaper::Effect;
    static constexpr std::pair<std::string_view,Effect> functions[]{
        {"blur",Effect::blur},{"brightness",Effect::brightness},{"contrast",Effect::contrast},
        {"grayscale",Effect::grayscale},{"hue-rotate",Effect::hue},{"invert",Effect::invert},
        {"opacity",Effect::opacity},{"saturate",Effect::saturate},{"sepia",Effect::sepia}
    };
    if (text.size()>2048) return {};
    text=phoenix_theme::LowerAscii(phoenix_theme::TrimAscii(text));
    if (text=="none") return wallpaper::Filters{};
    std::string_view s=text;
    if (s.empty()) return {};
    wallpaper::Filters result;
    while (!s.empty()) {
        const auto open=s.find('(');
        if (open==s.npos || result.size()>=wallpaper::maxFilters) return {};
        const auto it=std::find_if(std::begin(functions),std::end(functions),
            [&](const auto& entry) { return entry.first==s.substr(0,open); });
        if (it==std::end(functions)) return {};
        auto kind=it->second;
        s.remove_prefix(open+1);
        css::space(s);
        double n=kind==Effect::hue || kind==Effect::blur ? 0 : 1;
        if (!s.starts_with(')')) {
            css::ColorChannels math;
            math.pixels=kind==Effect::blur;
            css::Channel value;
            if (!math.component(s,value)) return {};
            css::space(s);
            if (kind==Effect::blur) {
                if (value.unit!="px" && (!value.unit.empty() || value.n!=0)) return {};
                n=value.n;
            } else if (kind==Effect::hue) {
                if (value.unit=="%" || (value.unit.empty() && value.n!=0)) return {};
                n=css::hueTurns(value)*360;
            } else {
                if (!value.unit.empty() && value.unit!="%") return {};
                n=value.unit=="%" ? value.n/100 : value.n;
                if (kind==Effect::invert || kind==Effect::opacity || kind==Effect::grayscale ||
                    kind==Effect::sepia) n=std::min(n,1.);
            }
        }
        if (!s.starts_with(')')) return {};
        s.remove_prefix(1);
        css::space(s);
        result.push_back({kind,n});
    }
    if (!wallpaper::valid(result)) return {};
    return result;
}

// Artwork is sampled in the existing GDI+ draw. Reject the entire list
// if any operation needs additional surfaces or exceeds the paint limits.
inline std::optional<wallpaper::Filters> imageFilters(const std::string& text) {
    if (text.size()>512) return {};
    auto result=filters(text);
    if (!result) return {};
    for (const auto& [kind,n]:*result)
        if (kind==wallpaper::Effect::blur || (kind!=wallpaper::Effect::hue && n>8)) return {};
    return result;
}
} // namespace bp::background_css
