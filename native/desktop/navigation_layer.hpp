// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/account_anchor.hpp"
#include "navigation_tracker.hpp"
#include "navigation_surface.hpp"
#include <memory>

namespace bp::navigation {
class Layer {
    std::unique_ptr<Tracker> tracker_;
    using MenuObserver=compat::panel::AccountAnchor;
    std::unique_ptr<MenuObserver> menus_;
    std::array<OutlineSurface,1+fieldLimit> surfaces_{};
    HWND client_{};
    DWORD pid_{};
    HWINEVENTHOOK events_{};
    RECT viewport_{};
    unsigned dpi_{};
    HWND notify_{};
    UINT message_{};
    HoverSchedule hover_;
    bool changed_{},refresh_{};
    static inline thread_local Layer* active_{};
    static void CALLBACK invalidated(HWINEVENTHOOK hook,DWORD event,HWND,LONG,LONG,DWORD,DWORD) {
        // Out-of-context events are queued on the registering manager
        // thread. Coalesce a burst without calling UI Automation here.
        auto* self=active_;
        if (!self || hook!=self->events_) return;
        if (event!=EVENT_OBJECT_FOCUS) self->changed_=true;
        if (!self->refresh_) self->refresh_=PostMessageW(self->notify_,self->message_,0,0)!=FALSE;
    }
public:
    ~Layer() { reset(); }
    UINT interval() const { return hover_.interval(GetTickCount64()); }
    void reset() {
        for (auto& surface:surfaces_) surface.reset();
        if (active_==this) active_=nullptr;
        if (events_) UnhookWinEvent(events_);
        hover_={};
        changed_=refresh_=false;
        notify_=nullptr;
        message_=0;
        events_=nullptr;
        client_=nullptr;
        viewport_={};
        dpi_=0;
        menus_.reset();
        tracker_.reset();
    }
    void update(HWND client,const Styles& styles,HWND notify,UINT updateMessage) {
        DWORD pid{};
        RECT view{};
        if (!styles.active() || !client || !GetWindowThreadProcessId(client,&pid) || !viewport(client,pid,view)) {
            reset();
            return;
        }
        const Watch watch{styles.page.active(),styles.page.tracksFocus(),
                          styles.fields.active(),styles.fields.tracksFocus()};
        if (client_!=client || pid_!=pid || !tracker_ || tracker_->watch()!=watch) {
            reset();
            client_=client;
            pid_=pid;
            const auto first=watch.fields ? EVENT_OBJECT_SHOW : EVENT_OBJECT_FOCUS;
            events_=SetWinEventHook(first,EVENT_OBJECT_SELECTIONWITHIN,nullptr,invalidated,
                                    pid_,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
            if (events_) active_=this;
            notify_=notify;
            message_=updateMessage;
            tracker_=std::make_unique<Tracker>(client,pid,watch,notify,updateMessage);
            // Wake only on menu and visibility changes. The outline has no
            // need for an account lookup or another periodic timer.
            menus_=std::make_unique<MenuObserver>(client,pid,notify,updateMessage,MenuObserver::Scope::menus);
        }
        const auto dpi=GetDpiForWindow(client);
        const bool rediscover=changed_ || !sameExtent(view,viewport_) || dpi_!=dpi;
        const bool moving=!EqualRect(&view,&viewport_);
        dpi_=dpi;
        const bool refresh=refresh_;
        changed_=refresh_=false;
        viewport_=view;
        const auto positions=tracker_->sample(view,rediscover,moving,refresh,events_!=nullptr);
        const auto menus=menus_->popovers();
        POINT pointer{};
        const bool hovering=(styles.page.tracksHover() || styles.fields.tracksHover()) &&
            GetCursorPos(&pointer) && PtInRect(&view,pointer) &&
            !menus.contains({pointer.x-view.left,pointer.y-view.top});
        hover_.observe(hovering,pointer,GetTickCount64());
        for (size_t i=0;i<positions.size();++i) {
            auto& surface=surfaces_[i];
            const auto& bounds=positions[i].area;
            if (IsRectEmpty(&bounds)) { surface.hide(); continue; }
            const auto& rules=i ? styles.fields : styles.page;
            const bool hover=hovering && rules.tracksHover() && PtInRect(&bounds,pointer) &&
                WindowFromPoint(pointer)==client;
            const auto& style=rules.resolve(hover,positions[i].focus && GetForegroundWindow()==client);
            if (!style.active() || !surface.draw(client,bounds,{view.left,view.top},style,dpi,menus,i!=0))
                surface.hide();
        }
    }
};
} // namespace bp::navigation
