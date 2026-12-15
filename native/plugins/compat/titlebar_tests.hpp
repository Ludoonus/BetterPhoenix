// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "titlebar_anchor.hpp"

namespace bp::test {
inline bool trailingControlSpace() {
    using compat::panel::TitlebarGeometry;
    for (const int dpi : {96,120,144,192}) {
        const auto px=[dpi](int n){ return MulDiv(n,dpi,96); };
        const RECT view{0,0,px(1000),px(600)};
        const auto control=[&](int x){return RECT{px(x),px(4),px(x+24),px(28)};};
        compat::panel::TitlebarRefresh refresh;
        if (!refresh.due(100,view,dpi,false,false)) return false;
        refresh={view,static_cast<UINT>(dpi),100};
        auto changedView=view;
        ++changedView.right;
        if (refresh.due(249,view,dpi,true,true) || !refresh.due(250,view,dpi,true,true) ||
            refresh.due(1099,view,dpi,false,true) || !refresh.due(1100,view,dpi,false,true) ||
            refresh.due(2599,view,dpi,false,false) || !refresh.due(2600,view,dpi,false,false) ||
            !refresh.due(110,changedView,dpi,false,false) || !refresh.due(110,view,dpi+1,false,false))
            return false;
        const auto inbox=control(812),help=control(848);
        const RECT minimize{px(896),0,px(928),px(32)};
        TitlebarGeometry row;
        RECT slot{};
        row.add(help,L"Help");
        row.add(minimize,L"Minimize");
        if (row.slot(view,dpi,slot)) return false;
        row.add(inbox,L"Inbox");
        row.add({px(200),px(33),px(1000),px(600)});
        const auto expected=control(776);
        if (!row.slot(view,dpi,slot) || !EqualRect(&slot,&expected)) return false;
        auto changed=row;
        changed.add({expected.left-1,expected.top,expected.left+1,expected.bottom});
        if (changed.slot(view,dpi,slot)) return false;
        changed=row;
        changed.add(control(740),L"Inbox");
        if (changed.slot(view,dpi,slot)) return false;
        changed=row;
        OffsetRect(&changed.inbox,0,px(10));
        if (changed.slot(view,dpi,slot)) return false;
        changed=row;
        OffsetRect(&changed.help,px(49),0);
        if (changed.slot(view,dpi,slot)) return false;
        changed=row;
        OffsetRect(&changed.minimize,0,-px(8));
        if (changed.slot(view,dpi,slot)) return false;
        changed=row;
        if (changed.slot({0,0,px(300),px(200)},dpi,slot)) return false;
        for (unsigned n=0;n<128;++n) changed.add({0,0,4,4});
        if (changed.slot(view,dpi,slot)) return false;
    }
    return true;
}
} // namespace bp::test
