// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_source.hpp"
#include "wallpaper_blur.hpp"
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

// Only a single blur can be baked into the saved image without changing
// filter ordering. Leave combined or unsupported effects untouched.
inline std::optional<double> blur(std::string text) {
    text=phoenix_theme::LowerAscii(phoenix_theme::TrimAscii(text));
    if (text=="none" || text=="blur()") return 0;
    if (!text.starts_with("blur(") || !text.ends_with(')')) return {};
    const auto value=phoenix_theme::TrimAscii(text.substr(5,text.size()-6));
    if (value=="0") return 0;
    if (!value.ends_with("px") || value.size()==2) return {};
    double sigma{};
    const auto end=value.data()+value.size()-2;
    const auto n=std::from_chars(value.data(),end,sigma);
    if (n.ec!=std::errc{} || n.ptr!=end || !(sigma==0 || (sigma>=1 && sigma<=wallpaper::maxBlur))) return {};
    return sigma;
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
