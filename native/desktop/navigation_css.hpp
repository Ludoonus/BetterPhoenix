// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../css_color.hpp"
#include "css_rules.hpp"
#include <windows.h>
#include <array>
#include <optional>

namespace bp::navigation {
// Physical edges are ordered clockwise from the top, like CSS border widths.
inline constexpr std::array<const char*,4> sideKeys{
    "border-top","border-right","border-bottom","border-left"
};
struct Stroke {
    unsigned width{};
    COLORREF color{};
    bool operator==(const Stroke&) const = default;
};
struct Outline {
    unsigned width{};
    COLORREF color{};
    std::array<Stroke,4> edges{};
    bool operator==(const Outline&) const = default;
    bool active() const {
        if (width) return true;
        for (const auto& edge:edges) if (edge.width) return true;
        return false;
    }
};

inline constexpr unsigned hoverFlag=1, focusFlag=2, stateCount=4;

struct EdgeStyles {
    std::array<Outline,stateCount> states{};
    const Outline& resolve(bool hover=false,bool focus=false) const {
        return states[(hover?hoverFlag:0u) | (focus?focusFlag:0u)];
    }
    bool tracksHover() const {
        return resolve()!=resolve(true) || resolve(false,true)!=resolve(true,true);
    }
    bool tracksFocus() const {
        return resolve()!=resolve(false,true) || resolve(true)!=resolve(true,true);
    }
    bool active() const {
        for (const auto& state:states) if (state.active()) return true;
        return false;
    }
};

struct Styles {
    EdgeStyles page,fields;
    bool active() const { return page.active() || fields.active(); }
};

enum class Target { page, field };
// Only matching selectors contribute specificity to a role and state.
struct Ranks {
    std::array<unsigned,stateCount> values{};
    void include(std::string_view text,Target target) {
        const bool link=target==Target::page && text.starts_with("a[");
        if (link) text.remove_prefix(1);
        if (!text.starts_with('[')) return;
        const auto close=text.find(']');
        const auto eq=text.find('=');
        if (close==text.npos || eq==text.npos || eq>=close) return;
        const auto name=quick_css::syntax::strip(text.substr(1,eq-1));
        auto value=quick_css::syntax::strip(text.substr(eq+1,close-eq-1));
        if (value.size()>=2 && (value.front()=='"' || value.front()=='\'') && value.front()==value.back())
            value=value.substr(1,value.size()-2);
        if (target==Target::page ? name!="aria-current" || value!="page"
                                 : name!="role" || value!="textbox") return;
        text.remove_prefix(close+1);
        unsigned needs=0, rank=link?101:100;
        while (!text.empty()) {
            if (text.starts_with(":hover") && !(needs&hoverFlag)) needs|=hoverFlag;
            else if (text.starts_with(":focus") && !(needs&focusFlag)) needs|=focusFlag;
            else return;
            text.remove_prefix(6);
            rank+=100;
        }
        for (unsigned i=0;i<stateCount;++i)
            if ((i&needs)==needs && rank>values[i]) values[i]=rank;
    }
};

inline std::optional<Stroke> parse(std::string_view value) {
    if (value=="none" || value=="0") return Stroke{};
    if (value.size()<4 || value.front()<'1' || value.front()>'6' || value.substr(1,2)!="px") return {};
    const unsigned width=static_cast<unsigned>(value.front()-'0');
    value.remove_prefix(3);
    auto style=quick_css::syntax::strip(value);
    if (style.size()==value.size() || !style.starts_with("solid")) return {};
    style.remove_prefix(5);
    const auto ink=quick_css::syntax::strip(style);
    if (ink.size()==style.size()) return {};
    const auto color=css::parse(std::string(ink));
    if (!color || !color->opaque) return {};
    return Stroke{width,RGB(color->r,color->g,color->b)};
}
} // namespace bp::navigation
