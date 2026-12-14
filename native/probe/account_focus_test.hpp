// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/account_anchor.hpp"
#include <commctrl.h>
#include <atomic>
#include <cstdio>

namespace bp::test::focus {
// A test-owned accessibility provider lets us expose a focused row without
// taking the foreground, moving the mouse or sending input to an application.
class Row final : public IRawElementProviderSimple {
    std::atomic<ULONG> references_{1};
    const CONTROLTYPEID role_;
    explicit Row(CONTROLTYPEID type) : role_(type) {}
    static constexpr auto className=L"BetterPhoenix.FocusFixture";
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto* row=reinterpret_cast<Row*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            row=static_cast<Row*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            row->AddRef();
            row->window=w;
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(row));
        } else if (msg==WM_GETOBJECT && static_cast<LONG>(lp)==UiaRootObjectId && row) {
            return UiaReturnRawElementProvider(w,wp,lp,row);
        } else if (msg==WM_NCDESTROY && row) {
            SetWindowLongPtrW(w,GWLP_USERDATA,0);
            UiaReturnRawElementProvider(w,0,0,nullptr);
            row->Release();
        }
        return DefWindowProcW(w,msg,wp,lp);
    }
public:
    HWND window{};
    std::atomic<bool> focused{};
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=--references_;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id!=IID_IUnknown && id!=__uuidof(IRawElementProviderSimple)) return E_NOINTERFACE;
        *out=static_cast<IRawElementProviderSimple*>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override {
        *out=ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID,IUnknown** out) override {
        *out=nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id,VARIANT* value) override {
        VariantInit(value);
        if (id==UIA_ControlTypePropertyId) {
            value->vt=VT_I4;
            value->lVal=role_;
        } else if (id==UIA_HasKeyboardFocusPropertyId || id==UIA_IsKeyboardFocusablePropertyId) {
            value->vt=VT_BOOL;
            value->boolVal=(id==UIA_IsKeyboardFocusablePropertyId || focused.load()) ? VARIANT_TRUE : VARIANT_FALSE;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
        return UiaHostProviderFromHwnd(window,out);
    }
    static bool registerClass() {
        WNDCLASSW cls{};
        cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpszClassName=className;
        cls.lpfnWndProc=proc;
        return RegisterClassW(&cls)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
    }
    static Row* make(HWND parent,CONTROLTYPEID role,int x,int y,int w,int h) {
        auto* row=new Row(role);
        const auto created=CreateWindowExW(0,className,L"",WS_VISIBLE|WS_CHILD,x,y,w,h,parent,
                                            nullptr,GetModuleHandleW(nullptr),row);
        row->Release(); // The fixture window owns the remaining reference.
        return created ? row : nullptr;
    }
};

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
    const auto button=[&](HWND owner,LPCWSTR name,DWORD flags,int x,int y,int w,int h) {
        return CreateWindowExW(0,L"Button",name,WS_VISIBLE|WS_CHILD|flags,px(x),px(y),px(w),px(h),owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    };
    auto group=button(client,L"Account",BS_GROUPBOX,8,580,312,60);
    if (!group || !button(group,L"Mute",0,2,16,60,36) || !button(group,L"Deafen",0,65,16,70,36) ||
        !button(group,L"User Settings",0,145,16,155,36)) return false;
    const auto node=[&](HWND parent,CONTROLTYPEID role,int x,int y,int w,int h) {
        return Row::make(parent,role,px(x),px(y),px(w),px(h));
    };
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
