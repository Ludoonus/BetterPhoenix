// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/account_anchor.hpp"
#include "../plugins/compat/layer_publisher.hpp"
#include "test_row.hpp"
#include <vector>
#include <commctrl.h>
#include <atomic>
#include <cstdio>

namespace bp::test::focus {
inline bool check() {
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return false;
    struct Fixture {
        HWND client=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"Static",L"",WS_POPUP,
                                    -30000,-30000,800,650,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~Fixture() { if (client) DestroyWindow(client); CoUninitialize(); }
    } fixture;
    const HWND client=fixture.client;
    if (!client || !Row::registerClass()) return false;
    const UINT dpi=GetDpiForWindow(client);
    const auto px=[&](int v) { return MulDiv(v,dpi,96); };
    if (!dpi || !SetWindowPos(client,nullptr,0,0,px(800),px(650),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))
        return false;
    const auto node=[&](HWND parent,CONTROLTYPEID role,int x,int y,int w,int h,const wchar_t* id=nullptr) {
        return Row::make(parent,role,px(x),px(y),px(w),px(h),id);
    };
    const auto panel=node(client,UIA_GroupControlTypeId,8,580,312,60,L"user-panels");
    if (!panel) return false;
    const auto group=panel->window;
    if (!node(group,UIA_ButtonControlTypeId,2,16,60,36,L"user-panel-mute") ||
        !node(group,UIA_ButtonControlTypeId,65,16,70,36,L"user-panel-deafen") ||
        !node(group,UIA_ButtonControlTypeId,145,16,155,36,L"user-panel-settings")) return false;
    auto list=node(client,UIA_ListControlTypeId,60,40,260,530);
    if (!list) return false;
    auto low=node(list->window,UIA_ListItemControlTypeId,0,400,260,16);
    auto high=node(list->window,UIA_HyperlinkControlTypeId,0,32,260,16);
    auto unrelated=node(client,UIA_ButtonControlTypeId,20,410,32,32);
    if (!low || !high || !unrelated) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    UpdateWindow(client);
    const auto until=[](auto predicate) {
        const auto deadline=GetTickCount64()+2000;
        do {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            if (predicate()) return true;
            MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        } while (GetTickCount64()<deadline);
        return false;
    };
    RECT view{},account{};
    if (!GetClientRect(client,&view)) return false;
    compat::panel::AccountAnchor anchor(client,GetCurrentProcessId(),client,WM_APP+7);
    if (!until([&]{return anchor.read(view,account,GetDpiForWindow(client));})) {
        std::fprintf(stderr,"Account focus fixture could not resolve its control group at %u DPI\n",dpi);
        return false;
    }
    {
        const auto original=account;
        std::atomic<bool> ok{},finished{};
        low->arm=true;
        // Wait for an actual menu query on this provider, independent of whether
        // UI Automation calls the fixture synchronously via the window thread.
        std::thread verify([&] {
            const auto start=GetTickCount64();
            while (GetTickCount64()-start<6500 && !low->entered.load()) Sleep(1);
            if (auto began=low->entered.load()) {
                while (GetTickCount64()<began+1610) Sleep(1);
                RECT during{};
                const bool valid=anchor.read(view,during,dpi);
                const auto elapsed=GetTickCount64()-began;
                const bool stalled=!low->resumed.load();
                std::printf("Measured at %llu ms with popup provider still blocked=%d valid=%d unchanged=%d\n",elapsed,stalled,valid,EqualRect(&during,&original));
                ok=stalled && valid && EqualRect(&during,&original) && elapsed>=1600 && elapsed<1810;
            }
            finished=true;
        });
        const auto deadline=GetTickCount64()+11000;
        while ((!finished.load() || (!low->resumed.load() && low->entered.load())) && GetTickCount64()<deadline) {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        verify.join();
        if (!ok || !low->resumed.load() || !until([&]{return anchor.read(view,account,dpi) && EqualRect(&original,&account);})) return false;
        std::puts("PASS current account geometry while a native popup provider stalls and recovers");
    }
    // Grow the same confirmed account group and request popup geometry
    // together. A blocked provider must not leave the newly occupied strip
    // under the old panel's pixels or hit targets.
    {
        if (!anchor.usesIds()) return false;
        const auto original=account;
        RECT grown=account;
        grown.top=px(480);
        low->entered=low->resumed=0;
        if (!MoveWindow(group,original.left,grown.top,original.right-original.left,
                        original.bottom-grown.top,FALSE)) return false;
        low->arm=true;
        NotifyWinEvent(EVENT_OBJECT_FOCUS,client,OBJID_CLIENT,CHILDID_SELF);
        std::atomic<bool> ok{},finished{};
        std::thread verify([&] {
            const auto start=GetTickCount64();
            while (GetTickCount64()-start<4500 && !low->entered.load()) Sleep(1);
            if (const auto began=low->entered.load()) {
                RECT measured{};
                const SIZE size{view.right,view.bottom};
                const RECT oldStrip{grown.left,grown.top,grown.right,original.top};
                const RECT above{grown.left,grown.top-px(80),grown.right,grown.top};
                const auto cuts=anchor.accountObstructions(oldStrip,&size);
                const bool expanded=anchor.read(view,measured,dpi) && EqualRect(&grown,&measured);
                const bool protectedRow=!cuts.local(oldStrip).empty() &&
                    anchor.accountObstructions(above,&size).local(above).empty();
                const bool waiting=!low->resumed.load();
                std::printf("Account expansion during popup query delay_ms=%llu waiting=%d expanded=%d guarded=%d\n",
                            GetTickCount64()-began,waiting,expanded,protectedRow);
                ok=waiting && expanded && protectedRow;
            }
            finished=true;
        });
        const auto deadline=GetTickCount64()+7500;
        while ((!finished.load() || (!low->resumed.load() && low->entered.load())) && GetTickCount64()<deadline) {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        verify.join();
        if (!ok || !low->resumed.load() ||
            !MoveWindow(group,original.left,original.top,original.right-original.left,
                        original.bottom-original.top,FALSE) ||
            !until([&]{return anchor.read(view,account,dpi) && EqualRect(&account,&original);})) return false;
        std::puts("PASS measured account expansion and overlap protection before a stalled popup lookup returns");
    }
    // The provider can retain the old group after the viewport grows.
    // Hold it there long enough to cover several samples, then expose an
    // actual height change so a cached projection alone cannot pass.
    if (!anchor.usesIds()) return false;
    const auto original=account;
    const auto viewport=[&](int height) {
        return SetWindowPos(client,nullptr,0,0,px(800),px(height),
            SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER) && GetClientRect(client,&view);
    };
    const auto previousBottom=view.bottom;
    if (!viewport(690)) return false;
    const auto projectedTop=original.top+view.bottom-previousBottom;
    const auto started=GetTickCount64();
    bool stale=false;
    if (!until([&] {
            RECT proposed{original.left,original.top,original.right,projectedTop};
            stale|=!anchor.read(view,account,dpi) || account.top!=projectedTop ||
                !anchor.accountObstructions(proposed).local(proposed).empty();
            return stale || GetTickCount64()-started>=96;
        }) || stale) return false;
    if (!MoveWindow(group,px(8),px(610),px(312),original.bottom+view.bottom-previousBottom-px(610),FALSE) ||
        !until([&]{return anchor.read(view,account,dpi) && account.top==px(610);})) return false;
    if (!viewport(650) || !MoveWindow(group,px(8),px(580),px(312),px(60),FALSE) ||
        !until([&]{return anchor.read(view,account,dpi) && EqualRect(&account,&original);})) return false;
    std::puts("PASS stale account geometry during resize, hit projection and measured correction");
    const auto focus=[&](Row* row,bool covered) {
        low->focused=row==low;
        high->focused=row==high;
        unrelated->focused=row==unrelated;
        RECT expected{};
        if (row && row!=unrelated) {
            if (!GetWindowRect(row->window,&expected)) return false;
            MapWindowPoints(nullptr,client,reinterpret_cast<LPPOINT>(&expected),2);
        }
        NotifyWinEvent(EVENT_OBJECT_FOCUS,client,OBJID_CLIENT,CHILDID_SELF);
        const bool matched=until([&] {
            const auto popups=anchor.popovers();
            return EqualRect(&popups.focusedRow,&expected) && popups.local({px(8),px(400),px(320),px(580)}).full==covered;
        });
        if (!matched) {
            const auto observed=anchor.popovers().focusedRow;
            std::fprintf(stderr,"Account focus fixture target=%s expected=(%ld,%ld,%ld,%ld) observed=(%ld,%ld,%ld,%ld) covered=%d\n",
                row==low ? "lower" : row==high ? "upper" : row ? "unrelated" : "none",
                expected.left,expected.top,expected.right,expected.bottom,
                observed.left,observed.top,observed.right,observed.bottom,covered);
        }
        return matched;
    };
    if (!focus(low,true) || !focus(high,false) || !focus(unrelated,false) || !focus(low,true) || !focus(nullptr,false))
        return false;
    // Keep focus unchanged. A menu appearing inside the same HWND must
    // invalidate both an account slot and a document with no account lookup.
    using namespace compat::panel;
    AccountAnchor menus(client,GetCurrentProcessId(),client,WM_APP+8,AccountAnchor::Scope::menus);
    struct Surface {
        HWND layer{};
        HRGN region=CreateRectRgn(0,0,0,0);
        LayerOcclusion clip;
        POINT point{};
        bool cut{}, restored{}, mismatch{};
        static LRESULT CALLBACK observe(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
            if (msg==WM_WINDOWPOSCHANGED) {
                auto& s=*reinterpret_cast<Surface*>(data);
                const bool hidden=GetWindowRgn(w,s.region)!=ERROR && !PtInRegion(s.region,s.point.x,s.point.y);
                s.mismatch|=hidden!=s.clip.contains(s.point);
                if (hidden) s.cut=true;
                else if (s.cut) s.restored=true;
            }
            return DefSubclassProc(w,msg,wp,lp);
        }
        ~Surface() {
            if (layer) { RemoveWindowSubclass(layer,observe,1); DestroyWindow(layer); }
            if (region) DeleteObject(region);
        }
    } surface;
    const auto fg=GetFocus();
    POINT pt{px(40),px(400)};
    if (!ClientToScreen(client,&pt)) return false;
    surface.layer=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"Static",L"",WS_POPUP,
        pt.x,pt.y,px(260),px(110),nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!surface.layer || !surface.region) return false;
    ShowWindow(surface.layer,SW_SHOWNOACTIVATE);
    surface.point={px(200),px(35)};
    if (!SetWindowSubclass(surface.layer,Surface::observe,1,reinterpret_cast<DWORD_PTR>(&surface))) return false;
    auto& clip=surface.clip;
    // Keep the old panel in place during account expansion. Windows hit
    // testing and the client's shared pixels must yield the same strip
    // before a new layout arrives. No focus or menu notification is sent.
    const auto checkResize=[&]() {
        const LONG width=px(260),height=px(110);
        const RECT slot{px(40),px(400),px(40)+width,px(400)+height};
        const std::vector<DWORD> pixels(size_t(width)*height,0xff238965u);
        const size_t bytes=pixels.size()*sizeof(DWORD);
        struct Local {
            HANDLE value;
            ~Local() { if (value) CloseHandle(value); }
        } memory{CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,
                     DWORD(FrameExchange::mappingBytes(bytes)),nullptr)},
          changed{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
        FrameExchange reader(memory.value,changed.value,bytes,false);
        LayerPublisher output(std::make_shared<FrameExchange>(memory.value,changed.value,bytes,true));
        surface.point={px(200),px(95)};
        const auto resize=[&](int top,bool expanded) {
            const auto start=GetTickCount64();
            if (!MoveWindow(group,px(8),px(top),px(312),px(640-top),FALSE) ||
                !until([&]{return anchor.read(view,account,dpi) && account.top==px(top);})) return false;
            const auto elapsed=GetTickCount64()-start;
            std::printf("Native account bounds top=%d elapsed_ms=%llu\n",top,elapsed);
            if (!clip.apply(surface.layer,slot,anchor.accountObstructions(slot))) return false;
            const auto region=GetWindowRgn(surface.layer,surface.region);
            if (expanded ? (region!=SIMPLEREGION ||
                            !PtInRegion(surface.region,px(200),px(35)) ||
                            PtInRegion(surface.region,surface.point.x,surface.point.y)) :
                           region!=ERROR) return false;
            if (clip.contains(surface.point)!=expanded || clip.contains({px(200),px(35)})) return false;
            output.present(pixels.data(),slot,clip.cutouts(),false);
            VisualFrame frame{};
            if (reader.receive(frame)!=FrameExchange::Result::ready || !frame.pixels ||
                frame.info.x!=slot.left || frame.info.y!=slot.top || frame.bytes()!=bytes) return false;
            const auto* image=static_cast<const DWORD*>(frame.pixels);
            for (LONG y=0;y<height;++y) for (LONG x=0;x<width;++x) {
                const auto index=size_t(y)*width+x;
                if (image[index]!=(y+slot.top>=account.top ? 0u : pixels[index])) return false;
            }
            RECT relocated=slot;
            OffsetRect(&relocated,0,account.top-slot.bottom);
            return anchor.accountObstructions(relocated).local(relocated).empty() && !surface.mismatch;
        };
        return resize(480,true) && resize(580,false) && resize(480,true) && resize(580,false) &&
            surface.cut && surface.restored && GetFocus()==fg;
    };
    if (!checkResize()) return false;
    std::puts("PASS native account expansion and collapse, matching input region and shared pixels");
    surface.point={px(200),px(35)};
    const auto test=[&](CONTROLTYPEID role,DWORD opened,DWORD closed) {
        surface.cut=surface.restored=false;
        auto item=node(client,role,170,410,190,120);
        if (!item) return false;
        const auto start=GetTickCount64();
        NotifyWinEvent(opened,client,OBJID_CLIENT,CHILDID_SELF);
        const auto cut=[&] {
            const auto a=anchor.popovers(), b=menus.popovers();
            return a.count==1 && b.count==1 && EqualRect(&a.areas[0],&b.areas[0]) &&
                clip.applyAtWindow(surface.layer,client,b) &&
                GetWindowRgn(surface.layer,surface.region)==COMPLEXREGION &&
                PtInRegion(surface.region,px(50),px(35)) &&
                !PtInRegion(surface.region,px(200),px(35)) &&
                PtInRegion(surface.region,px(200),px(4));
        };
        if (!until(cut)) {
            std::fprintf(stderr,"Menu open role=%d account=%u standalone=%u\n",role,
                anchor.popovers().count,menus.popovers().count);
            return false;
        }
        const auto shown=GetTickCount64()-start;
        // Simulate a menu finishing its opening animation with no second
        // focus, visibility or menu event. Both readers must follow it.
        if (!MoveWindow(item->window,px(130),px(410),px(190),px(120),FALSE) ||
            !until([&] { return cut() && !PtInRegion(surface.region,px(110),px(35)); })) return false;
        const auto moved=GetTickCount64();
        if (!DestroyWindow(item->window)) return false;
        NotifyWinEvent(closed,client,OBJID_CLIENT,CHILDID_SELF);
        if (!until([&] {
            const auto b=menus.popovers();
            return b.empty() && anchor.popovers().empty() && clip.applyAtWindow(surface.layer,client,b) &&
                GetWindowRgn(surface.layer,surface.region)==ERROR;
        }) || GetFocus()!=fg || surface.mismatch || !surface.restored) return false;
        std::printf("Native popup role=%d open_ms=%llu restored_ms=%llu moved_ms=%llu\n",
                    role,shown,GetTickCount64()-moved,moved-start-shown);
        return true;
    };
    if (!test(UIA_MenuControlTypeId,EVENT_SYSTEM_MENUPOPUPSTART,EVENT_SYSTEM_MENUPOPUPEND) ||
        !test(UIA_ToolTipControlTypeId,EVENT_OBJECT_SHOW,EVENT_OBJECT_HIDE)) return false;
    // Hover can leave a tooltip on screen while a device menu opens.
    // Removing the tooltip must restore only its portion of the panel.
    auto menu=node(client,UIA_MenuControlTypeId,170,380,190,140);
    auto tip=node(client,UIA_ToolTipControlTypeId,130,470,90,40);
    if (!menu || !tip) return false;
    const auto verify=[&](unsigned count) {
        if (count!=1) NotifyWinEvent(count==2 ? EVENT_OBJECT_SHOW : EVENT_OBJECT_HIDE,client,OBJID_CLIENT,CHILDID_SELF);
        return until([&] {
            const auto a=anchor.popovers(), b=menus.popovers();
            if (a.count!=count || b.count!=count || !clip.applyAtWindow(surface.layer,client,b)) return false;
            const auto kind=GetWindowRgn(surface.layer,surface.region);
            if (!count) return kind==ERROR;
            return kind==(count==2 ? COMPLEXREGION : SIMPLEREGION) &&
                !PtInRegion(surface.region,px(200),px(35)) &&
                PtInRegion(surface.region,px(110),px(35)) &&
                !!PtInRegion(surface.region,px(110),px(95))==(count==1);
        });
    };
    if (!verify(2)) return false;
    // Hold both bounds through a follow-up sample, then dismiss only
    // the tooltip without sending another accessibility notification.
    const auto both=GetTickCount64();
    if (!until([&] { return GetTickCount64()-both>=85; })) return false;
    const auto leaving=GetTickCount64();
    if (!DestroyWindow(tip->window) || !verify(1)) return false;
    std::printf("Native silent tooltip dismissal ms=%llu\n",GetTickCount64()-leaving);
    if (!DestroyWindow(menu->window) || !verify(0) || surface.mismatch || GetFocus()!=fg) return false;
    std::puts("PASS concurrent native menu and tooltip, independent release");
    std::puts("PASS focusless native menu and tooltip, partial region and restoration");
    std::puts("PASS account focus provider list row, peer, unrelated button and restoration");
    return true;
}
} // namespace bp::test::focus
