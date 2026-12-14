// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")

namespace bp::compat::panel {
// WinEvents are queued on the thread that registers the out-of-context
// observer. Match the exact source window and release it on that thread.
// No event payload or input is forwarded to a plugin.
class WindowEvent {
    inline static thread_local WindowEvent* first_{};
    WindowEvent* next_{};
    HWINEVENTHOOK events_{};
    HWND source_{};
    DWORD pid_{};
    void* owner_{};
    void (*onChange_)(void*,LONG,LONG){};
    bool local_{};
    DWORD event_{};
    static constexpr UINT layerChanged=WM_APP+0x137;
    static LRESULT CALLBACK localEvent(HWND window,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR context) {
        auto& state=*reinterpret_cast<WindowEvent*>(context);
        if (msg==layerChanged && state.event_==EVENT_OBJECT_LOCATIONCHANGE) {
            state.onChange_(state.owner_,OBJID_WINDOW,CHILDID_SELF);
        } else if (msg==WM_NCDESTROY) {
            RemoveWindowSubclass(window,localEvent,id);
            state.local_=false;
            state.source_=nullptr;
            if (state.event_==EVENT_OBJECT_HIDE) state.onChange_(state.owner_,OBJID_WINDOW,CHILDID_SELF);
        } else if (msg==WM_WINDOWPOSCHANGED && l) {
            const auto& pos=*reinterpret_cast<const WINDOWPOS*>(l);
            const bool resized=(pos.flags & (SWP_NOMOVE|SWP_NOSIZE))!=(SWP_NOMOVE|SWP_NOSIZE);
            if ((state.event_==EVENT_OBJECT_LOCATIONCHANGE && resized) ||
                (state.event_==EVENT_OBJECT_HIDE && (pos.flags & SWP_HIDEWINDOW)))
                state.onChange_(state.owner_,OBJID_WINDOW,CHILDID_SELF);
        }
        return DefSubclassProc(window,msg,w,l);
    }
    static void CALLBACK changed(HWINEVENTHOOK observer,DWORD,HWND window,LONG object,LONG child,DWORD,DWORD) {
        for (auto* p=first_;p;p=p->next_) {
            if (p->events_!=observer || p->source_!=window) continue;
            DWORD pid{};
            if (GetWindowThreadProcessId(window,&pid) && pid==p->pid_)
                p->onChange_(p->owner_,object,child);
            return;
        }
    }
public:
    // UpdateLayeredWindow can commit new bounds without WM_WINDOWPOSCHANGED.
    // Notify direct same-thread observers and Windows accessibility clients
    // only after our own layer has adopted its new geometry.
    static void geometryChanged(HWND layer) {
        if (!layer || GetWindowThreadProcessId(layer,nullptr)!=GetCurrentThreadId()) return;
        SendMessageW(layer,layerChanged,0,0);
        NotifyWinEvent(EVENT_OBJECT_LOCATIONCHANGE,layer,OBJID_WINDOW,CHILDID_SELF);
    }
    WindowEvent()=default;
    WindowEvent(const WindowEvent&)=delete;
    WindowEvent& operator=(const WindowEvent&)=delete;
    ~WindowEvent() { reset(); }
    void reset() {
        if (local_) {
            RemoveWindowSubclass(source_,localEvent,reinterpret_cast<UINT_PTR>(this));
            local_=false;
            source_=nullptr;
            return;
        }
        if (!events_) return;
        auto** link=&first_;
        while (*link && *link!=this) link=&(*link)->next_;
        if (*link) *link=next_;
        next_=nullptr;
        UnhookWinEvent(events_);
        events_=nullptr;
        source_=nullptr;
    }
    explicit operator bool() const { return local_ || events_!=nullptr; }
    bool listen(HWND window,DWORD event,void* owner,void (*handler)(void*,LONG,LONG),bool wholeClient=false,DWORD through=0) {
        reset();
        const DWORD thread=window ? GetWindowThreadProcessId(window,&pid_) : 0;
        if (!thread || !pid_ || !handler || (through && through<event)) return false;
        owner_=owner;
        onChange_=handler;
        // Only BetterPhoenix windows owned by this very UI thread qualify.
        // A queued observer on our own thread also observes each layer we
        // create. Pending notifications then retain USER objects during a
        // burst of opens and closes. Observe only the actual local parent.
        if (!through && pid_==GetCurrentProcessId() && thread==GetCurrentThreadId() &&
            (event==EVENT_OBJECT_LOCATIONCHANGE || event==EVENT_OBJECT_HIDE)) {
            const auto id=reinterpret_cast<UINT_PTR>(this);
            if (!SetWindowSubclass(window,localEvent,id,id)) return false;
            local_=true;
            source_=window;
            event_=event;
            return true;
        }
        // The external client always uses an out-of-context observer.
        events_=SetWinEventHook(event,through ? through : event,nullptr,changed,pid_,wholeClient ? 0 : thread,WINEVENT_OUTOFCONTEXT);
        if (!events_) return false;
        next_=first_;
        first_=this;
        source_=window;
        return true;
    }
};
} // namespace bp::compat::panel
