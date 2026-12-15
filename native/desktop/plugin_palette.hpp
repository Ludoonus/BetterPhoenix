// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "quick_css.hpp"
#include "../plugins/style_palette.hpp"

namespace bp::desktop {
// Run in the isolated worker. Use the same variable cascade and color
// math as Quick CSS, restricted to explicit opaque host color tokens.
inline StylePalette compilePluginPalette(const std::string& source, PanelAppearance::Mode mode) {
    StylePalette palette;
    if (mode>=PanelAppearance::names.size()) return palette;
    palette.mode=mode;
    if (source.empty() || source.size()>65536 || source.find('\0')!=source.npos ||
        source.find("--")==source.npos) return palette;
    try {
        Theme base;
        const auto name=PanelAppearance::names[mode];
        base.cssMode.assign(name.begin(),name.end());
        const auto result=quick_css::compile(base,source,quick_css::Target::pluginPalette);
        palette.mask=result.mappedColors;
        for (size_t i=0;i<palette.rgb.size();++i) {
            if (!(palette.mask&(1u<<i))) continue;
            const auto c=result.theme.colors[i];
            palette.rgb[i]=(GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
        }
    } catch (const std::exception&) {
        // A broken replacement must withdraw the last valid contribution.
        // The plugin's private UI remains available for editing.
    }
    return palette;
}
} // namespace bp::desktop
