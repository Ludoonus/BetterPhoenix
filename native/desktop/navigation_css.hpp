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

// Map only selectors supported by the native role. A longer compound or an
// ancestor requires more information than the current-page marker provides.
inline unsigned specificity(std::string_view text) {
    const bool link=text.starts_with("a[");
    if (link) text.remove_prefix(1);
    if (!text.starts_with('[') || !text.ends_with(']')) return 0;
    const auto eq=text.find('=');
    if (eq==text.npos || quick_css::syntax::strip(text.substr(1,eq-1))!="aria-current") return 0;
    const auto value=quick_css::syntax::strip(text.substr(eq+1,text.size()-eq-2));
    if (value!="page" && value!="\"page\"" && value!="'page'") return 0;
    return link ? 101 : 100;
}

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
