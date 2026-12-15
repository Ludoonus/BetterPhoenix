// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_source.hpp"
#include "wallpaper_filters.hpp"
#include "../css_color.hpp"
#include "../../vendor/phoenix-themes/src/theme_css.hpp"
#include <charconv>
#include <optional>

namespace bp::background_css {
struct Layer {
    std::string image;
    std::optional<bool> fit;
    struct Position { double x, y; };
    std::optional<Position> position;
};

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

inline std::optional<bool> parseSize(std::string_view word) {
    if (word=="cover") return false;
    if (word=="contain") return true;
    return {};
}

inline std::optional<double> coordinate(std::string_view value,bool horizontal) {
    if (value=="center") return 0.5;
    if (value==(horizontal ? "left" : "top") || value=="0") return 0;
    if (value==(horizontal ? "right" : "bottom")) return 1;
    if (!value.ends_with('%')) return {};
    value.remove_suffix(1);
    double percent{};
    const auto end=value.data()+value.size();
    const auto parsed=std::from_chars(value.data(),end,percent);
    if (parsed.ec==std::errc{} && parsed.ptr==end && percent>=0 && percent<=100)
        return percent/100;
    return {};
}

inline std::optional<Layer::Position> position(std::string_view a,std::string_view b) {
    if (a.empty()) return {};
    if (b.empty()) b="center";
    if (a=="top" || a=="bottom" || b=="left" || b=="right") std::swap(a,b);
    const auto x=coordinate(a,true), y=coordinate(b,false);
    if (!x || !y) return {};
    return Layer::Position{*x,*y};
}

// Parse a single layer after var() substitution. Consume complete URL tokens
// so spaces and slashes within quoted paths never become layout values.
inline std::optional<Layer> parse(std::string_view css,bool shorthand) {
    using namespace theme_source::detail;
    Layer layer;
    std::string first,second;
    bool slash=false, repeat=false, attachment=false;
    Prelude token(css);
    for (;;) {
        token.trivia();
        if (!token.peek()) break;
        if (word(css.substr(token.pos),"url(")) {
            if (!shorthand || !layer.image.empty() || slash) return {};
            layer.image=token.path();
            if (layer.image.empty()) return {};
            continue;
        }
        if (token.eat('/')) {
            if (!shorthand || first.empty() || slash || layer.fit) return {};
            slash=true;
            continue;
        }
        const auto start=token.pos;
        while (token.peek() && !space(token.peek()) && token.peek()!='/') ++token.pos;
        std::string value(css.substr(start,token.pos-start));
        for (auto& c:value) if (c>='A' && c<='Z') c+=32;
        if (slash) {
            layer.fit=parseSize(value);
            if (!layer.fit) return {};
            slash=false;
        } else if (shorthand && value=="no-repeat" && !repeat) repeat=true;
        else if (shorthand && (value=="fixed" || value=="scroll") && !attachment) attachment=true;
        else if (first.empty()) first=value;
        else if (second.empty() && !layer.fit) second=value;
        else return {};
    }
    if (slash) return {};
    if (!first.empty()) {
        layer.position=position(first,second);
        if (!layer.position) return {};
    }
    return layer;
}
} // namespace bp::background_css
