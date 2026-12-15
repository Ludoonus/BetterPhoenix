// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "shortcut_grants.hpp"
#include <array>

namespace bp::shortcuts {
// Own registrations on the manager's message thread. WinEvents here carry
// foreground changes only. Windows reports just the chords the user chose.
class Router {
    struct Entry { WORD key{}; int id{}; bool unavailable{}; };
    std::array<Entry,capacity> entries_{};
    HWND manager_{},client_{};
    DWORD clientPid_{};
    HWINEVENTHOOK watcher_{};
    bool focused_{};
    int next_=0x4000;
    inline static thread_local Router* instance_{};

    static UINT modifiers(WORD key) {
        return ((HIBYTE(key)&HOTKEYF_SHIFT) ? MOD_SHIFT : 0u) |
               ((HIBYTE(key)&HOTKEYF_CONTROL) ? MOD_CONTROL : 0u);
    }
    static void CALLBACK foreground(HWINEVENTHOOK hook,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
        if (instance_ && instance_->watcher_==hook) instance_->sync();
    }
    bool active() const {
        DWORD pid{};
        return client_ && GetForegroundWindow()==client_ && IsWindowVisible(client_) &&
            !IsIconic(client_) && GetWindowThreadProcessId(client_,&pid) && pid==clientPid_;
    }
    void release() {
        for (auto& entry:entries_) if (entry.id) {
            UnregisterHotKey(manager_,entry.id);
            entry.id=0;
        }
        focused_=false;
    }
    void sync() {
        if (!active()) {
            if (focused_) release();
            return;
        }
        if (focused_) return;
        focused_=true;
        for (auto& entry:entries_) if (entry.key) {
            // Rotate IDs on focus changes. A hotkey posted just before an
            // unregister must never reach a replacement plugin.
            if (++next_>0xbfff) next_=0x4000;
            entry.unavailable=!RegisterHotKey(manager_,next_,modifiers(entry.key)|MOD_NOREPEAT,LOBYTE(entry.key));
            if (!entry.unavailable) entry.id=next_;
        }
    }
public:
    Router()=default;
    ~Router() { clear(); }
    Router(const Router&)=delete;
    Router& operator=(const Router&)=delete;

    void clear() {
        if (instance_==this) instance_=nullptr;
        if (watcher_) UnhookWinEvent(watcher_);
        watcher_=nullptr;
        release();
        entries_={};
        manager_=client_=nullptr;
        clientPid_=0;
    }
    bool watch(HWND manager,HWND client,DWORD pid,const Grants& allowed) {
        clear();
        if (allowed.empty() || !client) return true;
        if (instance_ || !manager || !pid || allowed.size()>capacity) return false;
        size_t i=0;
        for (const auto& item:allowed) {
            if (!supported(item.first)) { clear(); return false; }
            entries_[i++].key=item.first;
        }
        manager_=manager;
        client_=client;
        clientPid_=pid;
        instance_=this;
        watcher_=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foreground,
            0,0,WINEVENT_OUTOFCONTEXT);
        if (!watcher_) { clear(); return false; }
        sync();
        return true;
    }
    int registered(WORD key) const {
        for (const auto& entry:entries_) if (key && entry.key==key) return entry.id;
        return 0;
    }
    bool unavailable(WORD key) const {
        for (const auto& entry:entries_) if (key && entry.key==key) return entry.unavailable;
        return false;
    }
    WORD resolve(WPARAM id,LPARAM chord) {
        if (!id || !focused_) return 0;
        if (!active()) { release(); return 0; }
        for (const auto& entry:entries_) if (entry.id && id==static_cast<WPARAM>(entry.id) &&
            HIWORD(chord)==LOBYTE(entry.key) && LOWORD(chord)==modifiers(entry.key)) return entry.key;
        return 0;
    }
};
} // namespace bp::shortcuts
