// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "../plugins/panel_appearance.hpp"

namespace bp::settings {
// Defaults are shared with the installer. Only an attached settings pane
// receives the user's active colors. Recovery must stay usable independently.
struct Palette {
    COLORREF background=RGB(32,32,36),sidebar=RGB(22,19,26),card=RGB(38,38,43),control=RGB(47,47,53);
    COLORREF border=RGB(65,65,73),text=RGB(242,243,245),muted=RGB(182,183,193);
    COLORREF accent=RGB(244,177,139),secondary=RGB(194,173,244),error=RGB(244,150,153);
    COLORREF selected=RGB(62,46,52),nav=RGB(57,56,64),pressed=RGB(62,48,63);
    COLORREF primaryPressed=RGB(219,150,116),onAccent=RGB(45,30,34),success=RGB(152,220,193);
    COLORREF disabled=RGB(112,101,119),well=RGB(24,21,29);
    bool operator==(const Palette&) const = default;
};
inline COLORREF mix(COLORREF a,COLORREF b,unsigned part) {
    auto blend=[part](unsigned x,unsigned y){ return (x*(255-part)+y*part+127)/255; };
    return RGB(blend(GetRValue(a),GetRValue(b)),blend(GetGValue(a),GetGValue(b)),blend(GetBValue(a),GetBValue(b)));
}
inline double luminance(COLORREF color) {
    static const auto lookup=[] {
        std::array<double,256> table{};
        for (unsigned i=0;i<table.size();++i) {
            const auto x=i/255.;
            table[i]=x<=.04045 ? x/12.92 : std::pow((x+.055)/1.055,2.4);
        }
        return table;
    }();
    return .2126*lookup[GetRValue(color)]+.7152*lookup[GetGValue(color)]+.0722*lookup[GetBValue(color)];
}
inline double contrast(COLORREF a,COLORREF b) {
    const auto x=luminance(a),y=luminance(b);
    return ((std::max)(x,y)+.05)/((std::min)(x,y)+.05);
}
inline COLORREF ink(COLORREF background) {
    return contrast(background,0)>contrast(background,0xffffff) ? 0 : 0xffffff;
}

inline Palette palette(const PanelAppearance& theme) {
    Palette p;
    if (!theme.hasColors || !theme.custom) return p;
    const auto role=[&](size_t slot,COLORREF fallback) {
        if (!(theme.custom&(1u<<slot))) return fallback;
        const auto rgb=theme.colors[slot];
        return mix(fallback,RGB(rgb>>16,rgb>>8,rgb),theme.alpha[slot]);
    };
    p.background=role(2,p.background);
    const auto strong=ink(p.background);
    // A light card on a dark page (or vice versa) cannot share one text
    // color. Pull mismatched fills toward the page before choosing labels.
    const auto surface=[&](COLORREF color) {
        for (unsigned step=0;step<255;step+=17) {
            auto next=mix(color,p.background,step);
            if (contrast(next,strong)>=4.5) return next;
        }
        return p.background;
    };
    p.sidebar=surface(role(1,p.background));
    p.card=surface(role(3,mix(p.background,strong,12)));
    p.control=surface(mix(p.card,strong,13));
    p.well=surface(role(0,p.sidebar));
    p.nav=surface(mix(p.control,strong,14));
    const auto accent=role(4,p.accent);
    p.selected=surface(mix(p.control,accent,35));
    p.pressed=surface(mix(p.control,accent,57));
    p.border=role(5,mix(p.control,strong,58));
    if (contrast(p.border,p.control)<1.3) p.border=mix(p.control,strong,65);
    const auto readable=[&](COLORREF requested,double minimum=4.5) {
        for (unsigned step=0;step<255;step+=17) {
            const auto next=mix(requested,strong,step);
            bool visible=true;
            for (const auto bg:{p.background,p.card,p.sidebar,p.control,p.well,p.nav,p.selected,p.pressed})
                if (contrast(next,bg)<minimum) { visible=false; break; }
            if (visible) return next;
        }
        return strong;
    };
    p.text=readable(role(6,p.text));
    p.muted=readable(role(7,mix(p.background,p.text,184)));
    p.accent=readable(accent);
    p.secondary=readable(mix(p.accent,p.text,72));
    p.error=readable(strong ? p.error : RGB(160,19,43));
    p.success=readable(strong ? p.success : RGB(12,94,60));
    p.disabled=readable(mix(p.control,p.muted,152),3);
    p.onAccent=ink(p.accent);
    p.primaryPressed=mix(p.accent,p.onAccent,26);
    if (contrast(p.primaryPressed,p.onAccent)<4.5) p.primaryPressed=p.accent;
    return p;
}
} // namespace bp::settings
