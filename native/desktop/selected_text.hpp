// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <bcrypt.h>
#include "../plugins/draft_request.hpp"
#include <chrono>
#include <cwctype>
#include <future>
#include <string>
#include <string_view>
#include <utility>
#include <thread>

namespace bp::selected_text {
using Microsoft::WRL::ComPtr;
inline constexpr unsigned limit=static_cast<unsigned>(compat::draftLimit);
// A reviewed edit is bound to a public automation element and the exact
// selected value. Keep only a digest for the later comparison.
struct Destination {
    std::array<int,64> id{};
    size_t length{};
    std::array<UCHAR,32> digest{};
    bool operator==(const Destination&) const = default;
    explicit operator bool() const { return length!=0; }
};
inline Destination destination(IUIAutomationElement* target,IUIAutomationTextPattern* pattern,
                               IUIAutomationTextRange* selected,std::wstring_view text) {
    if (!compat::draftLine(text)) return {};
    CONTROLTYPEID role{};
    ComPtr<IUIAutomationValuePattern> value;
    BOOL readOnly=TRUE;
    if (FAILED(target->get_CurrentControlType(&role)) || role!=UIA_EditControlTypeId ||
        FAILED(target->GetCurrentPatternAs(UIA_ValuePatternId,IID_PPV_ARGS(&value))) || !value ||
        FAILED(value->get_CurrentIsReadOnly(&readOnly)) || readOnly) return {};
    // Compare ranges without retrieving the rest of the document. A partial
    // selection remains usable by a local draft, with no return capability.
    ComPtr<IUIAutomationTextRange> all;
    BOOL same=FALSE;
    if (FAILED(pattern->get_DocumentRange(&all)) || !all ||
        FAILED(selected->Compare(all.Get(),&same)) || !same) return {};
    struct RuntimeId {
        SAFEARRAY* ids{};
        ~RuntimeId() { if (ids) SafeArrayDestroy(ids); }
    } identity;
    Destination out;
    if (FAILED(target->GetRuntimeId(&identity.ids)) || !identity.ids ||
        SafeArrayGetDim(identity.ids)!=1 || SafeArrayGetElemsize(identity.ids)!=sizeof(int)) return {};
    LONG low{},high{};
    if (FAILED(SafeArrayGetLBound(identity.ids,1,&low)) || FAILED(SafeArrayGetUBound(identity.ids,1,&high)) ||
        low!=0 || high<1 || static_cast<size_t>(high)>=out.id.size()) return {};
    for (LONG i=0;i<=high;++i)
        if (FAILED(SafeArrayGetElement(identity.ids,&i,&out.id[static_cast<size_t>(i)]))) return {};
    out.length=static_cast<size_t>(high)+1;
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                   reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(text.data())),
                   static_cast<ULONG>(text.size()*sizeof(wchar_t)),
                   out.digest.data(),static_cast<ULONG>(out.digest.size()))<0) return {};
    return out;
}

enum class State { available, empty, unsupported, invalid, changed };
struct Result {
    State state=State::unsupported;
    std::wstring text;
    Destination target{};
    Result()=default;
    Result(State status):state(status) {}
    Result(Result&& other) noexcept :state(other.state),text(std::move(other.text)),target(std::exchange(other.target,{})) {}
    Result& operator=(Result&& other) noexcept {
        if (this!=&other) {
            if (!text.empty()) SecureZeroMemory(text.data(),text.size()*sizeof(wchar_t));
            state=other.state;
            target=std::exchange(other.target,{});
            text=std::move(other.text);
        }
        return *this;
    }
    ~Result() { if (!text.empty()) SecureZeroMemory(text.data(),text.size()*sizeof(wchar_t)); }
};

inline Result validate(std::wstring_view value) {
    if (value.size()>limit) return State::invalid;
    Result result;
    bool blank=true;
    result.text.reserve(value.size());
    for (size_t i=0;i<value.size();++i) {
        auto ch=value[i];
        if (ch==L'\r') {
            if (i+1<value.size() && value[i+1]==L'\n') ++i;
            ch=L'\n';
        }
        if ((ch<32 && ch!=L'\n' && ch!=L'\t') || (ch>=0x7f && ch<=0x9f) ||
            (ch>=0x202a && ch<=0x202e) || (ch>=0x2066 && ch<=0x2069)) return State::invalid;
        if (ch>=0xd800 && ch<=0xdbff) {
            if (++i>=value.size() || value[i]<0xdc00 || value[i]>0xdfff) return State::invalid;
            result.text.push_back(ch);
            ch=value[i];
        } else if (ch>=0xdc00 && ch<=0xdfff) return State::invalid;
        if (!std::iswspace(ch)) blank=false;
        result.text.push_back(ch);
    }
    if (blank) return State::empty;
    result.state=State::available;
    return result;
}

// A foreground shortcut may supply one explicit selection. No fallback to
// the clipboard, document text, an edit value or neighboring elements.
inline bool current(HWND window,DWORD pid) {
    DWORD owner{};
    return window && pid && GetForegroundWindow()==window && !IsIconic(window) &&
        IsWindowVisible(window) && GetWindowThreadProcessId(window,&owner) && owner==pid;
}

inline bool field(IUIAutomation* api,IUIAutomationElement* root,IUIAutomationElement* target,DWORD pid) {
    CONTROLTYPEID role{};
    BOOL offscreen=TRUE,focused=FALSE,enabled=FALSE;
    if (FAILED(target->get_CurrentControlType(&role)) ||
        (role!=UIA_EditControlTypeId && role!=UIA_DocumentControlTypeId) ||
        FAILED(target->get_CurrentHasKeyboardFocus(&focused)) || !focused ||
        FAILED(target->get_CurrentIsOffscreen(&offscreen)) || offscreen ||
        FAILED(target->get_CurrentIsEnabled(&enabled)) || !enabled) return false;
    // An unsupported password attribute is not permission.
    VARIANT password{};
    const bool plain=SUCCEEDED(target->GetCurrentPropertyValueEx(UIA_IsPasswordPropertyId,TRUE,&password)) &&
        password.vt==VT_BOOL && password.boolVal==VARIANT_FALSE;
    VariantClear(&password);
    if (!plain) return false;
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(api->get_RawViewWalker(&walker)) || !walker) return false;
    ComPtr<IUIAutomationElement> item(target);
    for (unsigned n=0;item && n<32;++n) {
        int process{}; BOOL same{};
        if (FAILED(item->get_CurrentProcessId(&process)) || static_cast<DWORD>(process)!=pid ||
            FAILED(api->CompareElements(root,item.Get(),&same))) return false;
        if (same) return true;
        ComPtr<IUIAutomationElement> parent;
        if (FAILED(walker->GetParentElement(item.Get(),&parent))) return false;
        item=std::move(parent);
    }
    return false;
}

inline Result read(HWND window,DWORD pid,ULONGLONG expires) {
    const auto valid=[&]{return GetTickCount64()<expires && current(window,pid);};
    if (!valid()) return State::changed;
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return State::unsupported;
    struct Scope { ~Scope() { CoUninitialize(); } } scope;
    ComPtr<IUIAutomation2> api;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) ||
        FAILED(api->put_ConnectionTimeout(400)) || FAILED(api->put_TransactionTimeout(400))) return State::unsupported;
    ComPtr<IUIAutomationElement> root,target;
    if (FAILED(api->ElementFromHandle(window,&root)) || !root || FAILED(api->GetFocusedElement(&target)) ||
        !target || !field(api.Get(),root.Get(),target.Get(),pid) || !valid()) return State::unsupported;
    ComPtr<IUIAutomationTextPattern> pattern;
    if (FAILED(target->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&pattern))) || !pattern)
        return State::unsupported;
    const auto range=[&] {
        ComPtr<IUIAutomationTextRangeArray> selection;
        ComPtr<IUIAutomationTextRange> selected;
        int count{};
        if (SUCCEEDED(pattern->GetSelection(&selection)) && selection &&
            SUCCEEDED(selection->get_Length(&count)) && count==1) selection->GetElement(0,&selected);
        return selected;
    };
    auto selected=range();
    if (!selected) return State::empty;
    if (!valid()) return State::changed;
    struct Text {
        BSTR value{};
        ~Text() {
            if (value) SecureZeroMemory(value,SysStringByteLen(value));
            SysFreeString(value);
        }
    } raw;
    if (FAILED(selected->GetText(limit+1,&raw.value))) return State::unsupported;
    if (!raw.value) return State::empty;
    auto result=validate({raw.value,SysStringLen(raw.value)});
    if (result.state==State::available) result.target=destination(target.Get(),pattern.Get(),selected.Get(),result.text);
    auto other=range();
    BOOL same{};
    ComPtr<IUIAutomationElement> now;
    if (!other || FAILED(selected->Compare(other.Get(),&same)) || !same ||
        FAILED(api->GetFocusedElement(&now)) || !now ||
        FAILED(api->CompareElements(target.Get(),now.Get(),&same)) || !same ||
        !field(api.Get(),root.Get(),now.Get(),pid) || !valid()) return State::changed;
    return result;
}

// Only the manager calls this after a second native confirmation and a
// fresh read. WM_CHAR goes to the verified Phoenix window. No key presses,
// clipboard, global input queue or simulated Enter are involved.
enum class Edit { changed, interrupted, entered };
inline DWORD lastInput() {
    LASTINPUTINFO stamp{sizeof(stamp)};
    return GetLastInputInfo(&stamp) ? stamp.dwTime : 0;
}
inline Edit replace(HWND window,DWORD pid,const Destination& original,const Result& fresh,
                    std::wstring_view proposal,DWORD input,ULONGLONG deadline) {
    if (!original || fresh.state!=State::available || original!=fresh.target ||
        !compat::draftLine(proposal) || fresh.text==proposal || !input) return Edit::changed;
    const auto ok=[&] {
        return GetTickCount64()<deadline && current(window,pid) && lastInput()==input &&
            !(GetAsyncKeyState(VK_CONTROL)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000) &&
            !(GetAsyncKeyState(VK_LWIN)&0x8000) && !(GetAsyncKeyState(VK_RWIN)&0x8000);
    };
    if (!ok()) return Edit::changed;
    for (const auto unit:proposal) {
        DWORD_PTR reply{};
        if (!ok() || !SendMessageTimeoutW(window,WM_CHAR,unit,1,
              SMTO_BLOCK|SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,100,&reply)) return Edit::interrupted;
    }
    return Edit::entered;
}

// Keep COM calls off the window thread. An expired request retains no app
// pointers and cannot be replaced by another thread until its read finishes.
class Reader {
    std::future<Result> pending_;
    ULONGLONG expires_{};
public:
    bool begin(HWND window,DWORD pid) {
        if (!current(window,pid) || (pending_.valid() && !ready())) return false;
        const auto until=GetTickCount64()+1800;
        try {
            std::packaged_task<Result()> request([window,pid,until]{return read(window,pid,until);});
            auto result=request.get_future();
            std::thread(std::move(request)).detach();
            pending_=std::move(result);
            expires_=until;
            return true;
        } catch (...) { return false; }
    }
    bool ready() const {
        return pending_.valid() && pending_.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;
    }
    bool expired() const { return GetTickCount64()>=expires_; }
    Result take() {
        if (!ready()) return State::changed;
        try {
            auto result=pending_.get();
            if (expired()) return State::changed;
            return result;
        } catch (...) { return State::unsupported; }
    }
};
} // namespace bp::selected_text
