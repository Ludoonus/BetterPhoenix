// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "panel_appearance.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace bp {
// The only style data a plugin can contribute to the rest of the app.
// No selectors, filenames, arbitrary CSS, commands or pointers cross over.
struct StylePalette {
    std::array<std::uint32_t,8> rgb{};
    std::uint32_t mask{};
    std::uint32_t mode{};
    bool operator==(const StylePalette&) const = default;
    bool valid() const {
        if (mode>=PanelAppearance::names.size() || mask>255) return false;
        for (size_t i=0;i<rgb.size();++i)
            if (rgb[i]>0xffffff || (!(mask&(1u<<i)) && rgb[i])) return false;
        return true;
    }
    void merge(const StylePalette& top, unsigned reserved=0) {
        if (!top.valid() || mode!=top.mode) return;
        const auto add=top.mask & ~reserved;
        for (size_t i=0;i<rgb.size();++i)
            if (add&(1u<<i)) rgb[i]=top.rgb[i];
        mask|=add;
    }
    PanelAppearance overlay(PanelAppearance base) const {
        if (!mask || !valid() || base.mode!=mode) return base;
        for (size_t i=0;i<rgb.size();++i) {
            const auto flag=1u<<i;
            if (!(mask&flag) || (base.overrides&flag)) continue;
            base.colors[i]=rgb[i];
            base.alpha[i]=255;
            base.custom|=flag;
            base.hasColors=1;
        }
        return base;
    }
};
// The renderer follows the last successful Save. Plugin windows may
// preview a different CSS mode until that happens. A mode match needs
// only one compilation and the second record stays empty.
struct StyleLayers {
    StylePalette preview, applied;
    RelativeRounding rounding{};
    bool operator==(const StyleLayers&) const = default;
    bool valid() const { return preview.valid() && applied.valid() && rounding<=RelativeRounding::truncate; }
    StylePalette forMode(PanelAppearance::Mode requested) const {
        if (preview.mode==requested) return preview;
        if (applied.mode==requested) return applied;
        return {};
    }
};
using PaletteCompiler=StylePalette (*)(const std::string&,PanelAppearance::Mode);
} // namespace bp
