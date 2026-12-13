// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../css_color.hpp"
#include "css_rules.hpp"
#include <windows.h>
#include <optional>

namespace bp::navigation {
struct Outline {
    unsigned width{};
    COLORREF color{};
    bool operator==(const Outline&) const = default;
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

inline std::optional<Outline> parse(std::string_view value) {
    if (value=="none" || value=="0") return Outline{};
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
    return Outline{width,RGB(color->r,color->g,color->b)};
}
} // namespace bp::navigation
