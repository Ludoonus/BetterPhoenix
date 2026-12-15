// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <atomic>
#pragma comment(lib, "uiautomationcore.lib")

namespace bp::test::focus {
// A test-owned accessibility provider lets us expose a focused row without
// taking the foreground, moving the mouse or sending input to an application.
class Row final : public IRawElementProviderSimple, public IInvokeProvider {
    std::atomic<ULONG> references_{1};
    const CONTROLTYPEID role_;
    const wchar_t* const id_;
    Row(CONTROLTYPEID type,const wchar_t* id) : role_(type),id_(id) {}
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
    std::atomic<bool> enabled{true},offscreen{},invokable{};
    std::atomic<unsigned> invoked{};
    std::atomic<bool> arm{};
    std::atomic<ULONGLONG> entered{},resumed{};
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=--references_;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id==IID_IUnknown || id==__uuidof(IRawElementProviderSimple)) *out=static_cast<IRawElementProviderSimple*>(this);
        else if (id==__uuidof(IInvokeProvider) && invokable) *out=static_cast<IInvokeProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override {
        *out=ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke() override {
        if (!invokable || !enabled || offscreen) return E_FAIL;
        ++invoked;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern,IUnknown** out) override {
        *out=nullptr;
        if (pattern==UIA_InvokePatternId && invokable) {
            *out=static_cast<IInvokeProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id,VARIANT* value) override {
        if (id==UIA_HasKeyboardFocusPropertyId && arm.exchange(false)) {
            entered=GetTickCount64();
            Sleep(1800);
            resumed=GetTickCount64();
        }
        VariantInit(value);
        if (id==UIA_ControlTypePropertyId) {
            value->vt=VT_I4;
            value->lVal=role_;
        } else if (id==UIA_AutomationIdPropertyId && id_) {
            value->vt=VT_BSTR;
            value->bstrVal=SysAllocString(id_);
            if (!value->bstrVal) return E_OUTOFMEMORY;
        } else if (invokable && (id==UIA_IsEnabledPropertyId || id==UIA_IsOffscreenPropertyId)) {
            value->vt=VT_BOOL;
            value->boolVal=(id==UIA_IsEnabledPropertyId ? enabled.load() : offscreen.load()) ? VARIANT_TRUE : VARIANT_FALSE;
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
    static Row* make(HWND parent,CONTROLTYPEID role,int x,int y,int w,int h,const wchar_t* id=nullptr) {
        auto* row=new Row(role,id);
        const auto created=CreateWindowExW(0,className,L"",WS_VISIBLE|WS_CHILD,x,y,w,h,parent,
                                            nullptr,GetModuleHandleW(nullptr),row);
        row->Release(); // The fixture window owns the remaining reference.
        return created ? row : nullptr;
    }
};
} // namespace bp::test::focus
