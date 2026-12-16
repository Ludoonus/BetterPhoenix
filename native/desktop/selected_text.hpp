// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cwctype>
#include <future>
#include <string>
#include <string_view>
#include <utility>
#include <thread>

namespace bp::selected_text {
using Microsoft::WRL::ComPtr;
inline constexpr unsigned limit=2000;
enum class State { available, empty, unsupported, invalid, changed };
struct Result {
    State state=State::unsupported;
    std::wstring text;
    Result()=default;
    Result(State status):state(status) {}
    Result(Result&& other) noexcept :state(other.state),text(std::move(other.text)) {}
    Result& operator=(Result&& other) noexcept {
        if (this!=&other) {
            if (!text.empty()) SecureZeroMemory(text.data(),text.size()*sizeof(wchar_t));
            state=other.state;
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
// the clipboard, the document range, an edit value, or neighboring elements.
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
    auto other=range();
    BOOL same{};
    ComPtr<IUIAutomationElement> now;
    if (!other || FAILED(selected->Compare(other.Get(),&same)) || !same ||
        FAILED(api->GetFocusedElement(&now)) || !now ||
        FAILED(api->CompareElements(target.Get(),now.Get(),&same)) || !same ||
        !field(api.Get(),root.Get(),now.Get(),pid) || !valid()) return State::changed;
    return validate({raw.value,SysStringLen(raw.value)});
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
