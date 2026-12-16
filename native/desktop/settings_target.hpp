// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>
#include <thread>
#include <cstdint>
#include <utility>
#include "rail_selection.hpp"

namespace bp::settings {
// Client coordinates, independent of the screen and monitor origin. A generic
// search box, the normal channel list and the account gear are not landmarks.
struct Frame {
    HWND client{};
    DWORD pid{};
    UINT dpi{};
    SIZE viewport{};
    RECT body{},entry{};
    size_t page{};
    bool moving{};
    explicit operator bool() const { return client!=nullptr; }
    bool valid() const {
        RECT view{};
        DWORD owner{};
        return client && pid && GetWindowThreadProcessId(client,&owner) && owner==pid &&
            IsWindowVisible(client) && !IsIconic(client) && GetDpiForWindow(client)==dpi &&
            GetClientRect(client,&view) && view.right==viewport.cx && view.bottom==viewport.cy;
    }
};

inline UINT contentDpi(const Frame& frame) {
    const auto w=frame.body.right-frame.body.left;
    // Short panes scroll instead of reducing every title and button to fit.
    return std::max(1u,std::min(frame.dpi,static_cast<UINT>(w*96/732)));
}

inline bool locate(Frame& f,RECT close,RECT title) {
    if (f.dpi<72 || f.dpi>768 || f.viewport.cx<=0 || f.viewport.cy<=0) return false;
    const auto px=[&](int d){ return MulDiv(d,static_cast<int>(f.dpi),96); };
    const auto& body=f.body;
    if (body.left<0 || body.top<=0 || body.right>f.viewport.cx || body.bottom>f.viewport.cy ||
        body.right-body.left<px(540) || body.bottom-body.top<px(380) ||
        close.top<0 || close.bottom>body.top || close.right>body.right+px(4) ||
        body.right-close.right>px(64) || body.top-close.bottom>px(48) ||
        close.right-close.left<px(16) || close.right-close.left>px(72) ||
        close.bottom-close.top<px(16) || close.bottom-close.top>px(72) ||
        title.left<body.left || title.top<0 || title.top>=body.top ||
        title.top<close.top-px(12) || title.top>close.bottom+px(12)) return false;
    const auto h=std::min<LONG>(close.bottom-close.top,px(32));
    const auto top=close.top+(close.bottom-close.top-h)/2;
    const auto right=close.left-px(12);
    const RECT entry{right-px(152),top,right,top+h};
    if (entry.left<std::max(body.left+px(240),title.right+px(12))) return false;
    f.entry=entry;
    return true;
}

// Cache only three specific accessibility nodes, never the account fields or
// the message tree. Title identity is transient and lets native navigation
// dismiss the section without intercepting mouse or keyboard input.
class Reader {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<IUIAutomation2> api_;
    Ptr<IUIAutomationCacheRequest> cache_;
    Ptr<IUIAutomationCondition> match_,window_;
public:
    IUIAutomation* automation() const { return api_.Get(); }
    bool start() {
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api_))) ||
            FAILED(api_->put_ConnectionTimeout(450)) || FAILED(api_->put_TransactionTimeout(450)) ||
            FAILED(api_->CreateCacheRequest(&cache_))) return false;
        for (auto p:{UIA_AutomationIdPropertyId,UIA_ControlTypePropertyId,UIA_ProcessIdPropertyId,
                     UIA_BoundingRectanglePropertyId,UIA_IsOffscreenPropertyId,UIA_IsEnabledPropertyId})
            if (FAILED(cache_->AddProperty(p))) return false;
        VARIANT kind{};
        kind.vt=VT_I4;
        kind.lVal=UIA_WindowControlTypeId;
        if (FAILED(api_->CreatePropertyCondition(UIA_ControlTypePropertyId,kind,&window_))) return false;
        Ptr<IUIAutomationCondition> filters[3];
        IUIAutomationCondition* ptrs[3]{};
        int index=0;
        for (auto id:{L"user-settings-content",L"user-settings-close",L"settings-page-title"}) {
            VARIANT v{}; v.vt=VT_BSTR; v.bstrVal=SysAllocString(id);
            if (!v.bstrVal) return false;
            const auto hr=api_->CreatePropertyCondition(UIA_AutomationIdPropertyId,v,&filters[index]);
            VariantClear(&v);
            if (FAILED(hr)) return false;
            ptrs[index]=filters[index].Get();
            ++index;
        }
        return SUCCEEDED(api_->CreateOrConditionFromNativeArray(ptrs,3,&match_));
    }

    Frame read(HWND client,DWORD pid) const {
        Frame f{}; f.client=client; f.pid=pid; f.dpi=GetDpiForWindow(client);
        POINT origin{}; RECT view{};
        if (!GetClientRect(client,&view) || !ClientToScreen(client,&origin)) return {};
        f.viewport={view.right,view.bottom};
        if (!f.valid()) return {};
        // The provider keeps detached controls alive after navigation. Start
        // from the current top-level dialogs every time. Limit both queries
        // to direct children so neither conversation content nor the owned
        // BetterPhoenix controls are walked on idle ticks.
        Ptr<IUIAutomationElement> root;
        Ptr<IUIAutomationElementArray> dialogs,parts;
        int count{};
        if (FAILED(api_->ElementFromHandle(client,&root)) || !root ||
            FAILED(root->FindAllBuildCache(TreeScope_Children,window_.Get(),cache_.Get(),&dialogs)) ||
            !dialogs || FAILED(dialogs->get_Length(&count)) || count>12) return {};
        for (int index=0;index<count;++index) {
            Ptr<IUIAutomationElement> dialog;
            int owner{},length{}; BOOL off=TRUE,enabled=FALSE;
            if (FAILED(dialogs->GetElement(index,&dialog)) || !dialog ||
                FAILED(dialog->get_CachedProcessId(&owner)) || static_cast<DWORD>(owner)!=pid ||
                FAILED(dialog->get_CachedIsOffscreen(&off)) || off ||
                FAILED(dialog->get_CachedIsEnabled(&enabled)) || !enabled) continue;
            Ptr<IUIAutomationElementArray> nodes;
            if (FAILED(dialog->FindAllBuildCache(TreeScope_Children,match_.Get(),cache_.Get(),&nodes)) ||
                !nodes || FAILED(nodes->get_Length(&length))) return {};
            if (length!=3) continue;
            if (parts) return {};
            parts=std::move(nodes);
        }
        if (!parts) return {};
        RECT close{},title{};
        unsigned seen=0;
        for (int i=0;i<3;++i) {
            Ptr<IUIAutomationElement> element;
            RECT bounds{}; BOOL off=TRUE,enabled=FALSE;
            int kind{},owner{}; BSTR id{};
            if (FAILED(parts->GetElement(i,&element)) || !element ||
                FAILED(element->get_CachedProcessId(&owner)) || static_cast<DWORD>(owner)!=pid ||
                FAILED(element->get_CachedIsOffscreen(&off)) || off ||
                FAILED(element->get_CachedControlType(&kind)) ||
                FAILED(element->get_CachedBoundingRectangle(&bounds)) ||
                FAILED(element->get_CachedAutomationId(&id)) || !id) return {};
            OffsetRect(&bounds,-origin.x,-origin.y);
            const std::wstring_view name(id,SysStringLen(id));
            if (name==L"user-settings-content" && kind==UIA_PaneControlTypeId) {
                f.body=bounds; seen|=1;
            } else if (name==L"user-settings-close" && kind==UIA_ButtonControlTypeId &&
                       SUCCEEDED(element->get_CachedIsEnabled(&enabled)) && enabled) {
                close=bounds; seen|=2;
            } else if (name==L"settings-page-title" && kind==UIA_TextControlTypeId) {
                BSTR page{};
                if (SUCCEEDED(element->get_CurrentName(&page)) && page) {
                    f.page=std::hash<std::wstring_view>{}(std::wstring_view(page,SysStringLen(page)));
                    title=bounds; seen|=4;
                }
                SysFreeString(page);
            }
            SysFreeString(id);
        }
        POINT now{};
        if (seen!=7 || !ClientToScreen(client,&now)) return {};
        if (now.x!=origin.x || now.y!=origin.y || !f.valid()) { f.moving=true; return f; }
        if (!locate(f,close,title)) return {};
        return f;
    }
};

// A hidden tray host can miss a settings window opened while some other
// application is active. Subscribe only to the selected Phoenix window.
// A notification schedules the same shallow identity and geometry checks
// as foreground discovery. It grants no access to an unverified dialog.
class DialogEvents {
    class Opened final : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IUIAutomationEventHandler> {
        std::function<void()> signal_;
    public:
        explicit Opened(std::function<void()> signal):signal_(std::move(signal)) {}
        HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement*,EVENTID event) override {
            if (event==UIA_Window_WindowOpenedEventId) signal_();
            return S_OK;
        }
    };
    IUIAutomation* api_;
    Microsoft::WRL::ComPtr<IUIAutomationElement> root_;
    Microsoft::WRL::ComPtr<Opened> handler_;
    HWND client_{};
    DWORD pid_{};
    ULONGLONG retry_{};
public:
    explicit DialogEvents(IUIAutomation* api):api_(api) {}
    DialogEvents(const DialogEvents&)=delete;
    ~DialogEvents() { reset(); }
    void reset() {
        if (handler_) api_->RemoveAutomationEventHandler(UIA_Window_WindowOpenedEventId,root_.Get(),handler_.Get());
        handler_.Reset();
        root_.Reset();
        client_=nullptr;
        pid_=0;
        retry_=0;
    }
    void follow(HWND client,DWORD pid,std::function<void()> wake) {
        if (client==client_ && pid==pid_ && (!client || handler_ || GetTickCount64()<retry_)) return;
        reset();
        if (!client || !pid) return;
        client_=client;
        pid_=pid;
        retry_=GetTickCount64()+5000;
        DWORD owner{};
        if (!GetWindowThreadProcessId(client,&owner) || owner!=pid ||
            FAILED(api_->ElementFromHandle(client,&root_)) || !root_) return;
        auto handler=Microsoft::WRL::Make<Opened>(std::move(wake));
        if (handler && SUCCEEDED(api_->AddAutomationEventHandler(UIA_Window_WindowOpenedEventId,
                root_.Get(),TreeScope_Children,nullptr,handler.Get()))) handler_=std::move(handler);
        else root_.Reset();
    }
};

// A single MTA reader per active host. Requests are coalesced. No COM calls
// or joins against an external provider on the window thread, even at exit.
class Monitor {
    struct State {
        std::mutex mutex;
        std::condition_variable signal;
        HWND owner{},client{};
        DWORD pid{};
        UINT message{};
        bool queued{},busy{},stopping{};
        Frame latest;
        HWND railClient{};
        DWORD railPid{};
        UINT railMessage{};
        uint64_t generation{};
        ULONGLONG retry{};
        bool rebind{},sample{},changed{};

        void opened(HWND window,DWORD process) {
            std::lock_guard lock(mutex);
            if (stopping || window!=client || process!=pid || queued) return;
            queued=true;
            signal.notify_one();
        }
        void wake(uint64_t ticket) {
            std::lock_guard lock(mutex);
            if (stopping || !railClient || ticket!=generation || sample) return;
            sample=true;
            signal.notify_one();
        }
    };
    std::shared_ptr<State> state_;
    void ensure(HWND owner) {
        if (state_) return;
        auto state=std::make_shared<State>();
        state->owner=owner;
        std::thread(loop,state).detach();
        state_=std::move(state);
    }
    static void loop(const std::shared_ptr<State>& s) {
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
        struct Cleanup { ~Cleanup(){CoUninitialize();} } cleanup;
        Reader reader;
        if (!reader.start()) return;
        RailSelection rail(reader.automation());
        DialogEvents dialogs(reader.automation());
        std::unique_lock lock(s->mutex);
        while (!s->stopping) {
            s->signal.wait(lock,[&]{return s->stopping || s->queued || s->rebind || s->sample;});
            if (s->stopping) break;
            const HWND client=s->client,target=s->railClient;
            const DWORD pid=s->pid,targetPid=s->railPid;
            const auto ticket=s->generation;
            const bool page=std::exchange(s->queued,false);
            const bool bind=std::exchange(s->rebind,false);
            const bool sample=std::exchange(s->sample,false);
            s->busy=page;
            lock.unlock();
            if (page) {
                const std::weak_ptr<State> owner=s;
                dialogs.follow(client,pid,[owner,client,pid] {
                    if (auto current=owner.lock()) current->opened(client,pid);
                });
            }
            const auto frame=page && client ? reader.read(client,pid) : Frame{};
            bool connected=false,changed=false;
            if (bind) {
                if (!target) rail.reset();
                else {
                    const std::weak_ptr<State> owner=s;
                    connected=rail.bind(target,targetPid,[owner,ticket] {
                        if (auto current=owner.lock()) current->wake(ticket);
                    });
                }
            } else if (sample && target) changed=rail.changed();
            lock.lock();
            s->busy=false;
            if (s->stopping) break;
            if (page && client && client==s->client && pid==s->pid) {
                s->latest=frame;
                PostMessageW(s->owner,s->message,0,0);
            }
            if (ticket!=s->generation) continue;
            // The launcher can open before the rail exists. Retry through
            // the normal client discovery pass, with no new polling timer.
            if (bind) s->retry=target && !connected ? GetTickCount64()+5000 : 0;
            if (changed && !s->changed && PostMessageW(s->owner,s->railMessage,0,0)) s->changed=true;
        }
    }
public:
    Monitor()=default;
    Monitor(const Monitor&)=delete;
    ~Monitor(){ stop(); }
    void request(HWND owner,UINT message,HWND client) {
        DWORD pid{};
        if (client && (!GetWindowThreadProcessId(client,&pid) || !pid)) client=nullptr;
        if (!client && !state_) return;
        ensure(owner);
        std::lock_guard lock(state_->mutex);
        if (!client && !state_->client) return;
        if (state_->client!=client || state_->pid!=pid) state_->latest={};
        state_->message=message;
        if (state_->busy && state_->client==client && state_->pid==pid) return;
        state_->client=client; state_->pid=pid; state_->queued=true;
        state_->signal.notify_one();
    }
    // One subscription for the whole manager, only while a live worker
    // actually supplies onSwitch. Do not retain names or account snapshots.
    void navigation(HWND owner,UINT message,HWND client) {
        DWORD pid{};
        if (client && (!GetWindowThreadProcessId(client,&pid) || !pid)) client=nullptr;
        if (!state_ && !client) return;
        ensure(owner);
        std::lock_guard lock(state_->mutex);
        auto& s=*state_;
        if (client==s.railClient && pid==s.railPid && (!s.retry || GetTickCount64()<s.retry)) return;
        ++s.generation;
        s.retry=0;
        s.railMessage=message;
        s.railClient=client;
        s.railPid=pid;
        s.sample=s.changed=false;
        s.rebind=true;
        s.signal.notify_one();
    }
    bool takeNavigation(HWND client) {
        if (!state_) return false;
        std::lock_guard lock(state_->mutex);
        DWORD pid{};
        return std::exchange(state_->changed,false) && client && client==state_->railClient &&
            GetWindowThreadProcessId(client,&pid) && pid==state_->railPid;
    }
    Frame current() const {
        if (!state_) return {};
        std::lock_guard lock(state_->mutex);
        return state_->latest;
    }
    void stop() {
        if (!state_) return;
        const auto state=std::move(state_);
        std::lock_guard lock(state->mutex);
        state->stopping=true;
        state->signal.notify_one();
    }
};
} // namespace bp::settings
