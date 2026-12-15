// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_css.hpp"
#include "../../../native/live_palette.hpp"

namespace phoenix_theme {
// Always recompute from the saved theme. A disabled plugin, a lost
// manager, or an empty contribution restores the exact previous colors.
inline Theme WithPluginColors(const Theme& saved,const bp::live_palette::Colors& layer) {
    auto next=saved;
    ColorStop* slots[]={&next.bg_tertiary,&next.bg_secondary,&next.bg_primary,&next.bg_elevated,
        &next.accent,&next.ui_border,&next.text_normal,&next.text_muted};
    for (size_t i=0;i<layer.size();++i) {
        const auto c=layer[i];
        if (!c || !bp::live_palette::valid(c)) continue;
        auto& slot=*slots[i];
        const float a=slot.set ? slot.color.a : 1.0f;
        slot={true,RgbToHsla(((c>>16)&255)/255.0f,((c>>8)&255)/255.0f,(c&255)/255.0f,a)};
        next.active=true;
    }
    return next;
}
} // namespace phoenix_theme
