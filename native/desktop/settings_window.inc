// SPDX-License-Identifier: Apache-2.0
// Included inside App. These are the same controls, model and worker as the
// recovery editor. Only the placement and navigation change in User Settings.
    bp::settings::Monitor settingsMonitor_;
    bp::settings::Frame settingsFrame_;
    bp::settings::Entry settingsEntry_;
    bp::compat::panel::LayerMotion settingsMotion_;
    bp::shortcuts::SettingsLauncher settingsAction_;
    ULONGLONG settingsDeadline_{};
    bool settingsOpen_{},settingsInvoked_{};


    int scrollY_{},scrollLimit_{},wheelRemainder_{};
    bool adjustingScroll_{};
    void sizeSettings(RECT& client) {
        if (!options_.settings || adjustingScroll_) return;
        adjustingScroll_=true;
        const int view=std::max(1L,client.bottom);
        const int extent=std::max(view,scale(696));
        scrollLimit_=extent-view;
        scrollY_=std::clamp(scrollY_,0,scrollLimit_);
        SCROLLINFO info{sizeof(info),SIF_PAGE|SIF_RANGE|SIF_POS,0,extent-1,static_cast<UINT>(view),scrollY_,0};
        SetScrollInfo(hwnd_,SB_VERT,&info,TRUE);
        // Scrollbar changes can send WM_SIZE synchronously.
        GetClientRect(hwnd_,&client);
        client.bottom=extent;
        adjustingScroll_=false;
    }
    void scrollSettings(int y) {
        const int before=scrollY_;
        scrollY_=std::clamp(y,0,scrollLimit_);
        if (before==scrollY_) return;
        SetScrollPos(hwnd_,SB_VERT,scrollY_,TRUE);
        ScrollWindowEx(hwnd_,0,before-scrollY_,nullptr,nullptr,nullptr,nullptr,SW_INVALIDATE|SW_SCROLLCHILDREN);
        invalidate();
    }
    bool scrollMessage(WORD action) {
        if (!scrollLimit_) return false;
        RECT r{};
        GetClientRect(hwnd_,&r);
        switch (action) {
        case SB_TOP: scrollSettings(0); break;
        case SB_BOTTOM: scrollSettings(scrollLimit_); break;
        case SB_LINEUP: scrollSettings(scrollY_-scale(32)); break;
        case SB_LINEDOWN: scrollSettings(scrollY_+scale(32)); break;
        case SB_PAGEUP: scrollSettings(scrollY_-r.bottom+scale(48)); break;
        case SB_PAGEDOWN: scrollSettings(scrollY_+r.bottom-scale(48)); break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK: {
            SCROLLINFO info{sizeof(info),SIF_TRACKPOS};
            if (GetScrollInfo(hwnd_,SB_VERT,&info)) scrollSettings(info.nTrackPos);
            break;
        }
        }
        return true;
    }
    void revealControl(HWND w) {
        RECT area{},view{};
        if (!w || !scrollLimit_ || !IsChild(hwnd_,w) || !GetClientRect(hwnd_,&view) ||
            !GetWindowRect(w,&area)) return;
        MapWindowPoints(nullptr,hwnd_,reinterpret_cast<POINT*>(&area),2);
        if (area.top<0) scrollSettings(scrollY_+area.top-scale(8));
        else if (area.bottom>view.bottom) scrollSettings(scrollY_+area.bottom-view.bottom+scale(8));
    }

    int pageLeft() const { return options_.settings ? 16 : 230; }
    int pageWidth() const { return std::max(600,width_-pageLeft()-32); }

    bool switchSettingsTab(const MSG& event) const {
        if (!options_.settings || event.message!=WM_KEYDOWN || busy_ || updateRestarting_ ||
            event.hwnd!=GetFocus() || GetKeyState(VK_MENU)<0 || !IsChild(hwnd_,event.hwnd)) return false;
        const bool ctrl=GetKeyState(VK_CONTROL)<0,shift=GetKeyState(VK_SHIFT)<0;
        const auto key=event.wParam;
        const int tab=GetDlgCtrlID(event.hwnd)-kNavFirst;
        const bool arrows=tab>=0 && tab<static_cast<int>(kNavigationOrder.size()) && !ctrl && !shift &&
            (key==VK_LEFT || key==VK_RIGHT || key==VK_HOME || key==VK_END);
        if (!arrows && !(ctrl && key==VK_TAB)) return false;
        const auto first=kNavigationOrder.begin(),last=kNavigationOrder.end();
        auto it=std::find(first,last,arrows ? tab : static_cast<int>(importReview_ ? importPage_ : page_));
        if (it==last) return false;
        if (key==VK_HOME) it=first;
        else if (key==VK_END) it=last-1;
        else if (key==VK_LEFT || shift) it=it==first ? last-1 : it-1;
        else if (++it==last) it=first;
        const auto next=control(kNavFirst+*it);
        if (IsWindowEnabled(next)) {
            SetFocus(next);
            SendMessageW(next,BM_CLICK,0,0);
        }
        return true;
    }

    void arrangeTabs() const {
        // Keep the Discord sidebar exposed. On a narrow pane the data folder
        // stays available in Find, leaving space for all eight tabs.
        const bool wide=width_>=920;
        constexpr std::array<int,8> weights{110,112,81,74,82,96,79,90};
        const int space=width_-32-100-8*4-(wide ? 108 : 0);
        int x=16;
        for (int page:kNavigationOrder) {
            const int width=space*weights[page]/724;
            move(kNavFirst+page,x,6,width,32);
            show(kNavFirst+page,true);
            x+=width+4;
        }
        move(kFind,width_-(wide ? 224 : 116),6,100,32);
        show(kFind,true);
        move(kOpenFiles,width_-116,6,100,32);
        show(kOpenFiles,wide);
    }

    static void drawSettingsEntry(const DRAWITEMSTRUCT& item,UINT dpi,bool selected,const bp::settings::Palette& palette) {
        const auto px=[&](int v){ return MulDiv(v,static_cast<int>(dpi),96); };
        const auto bg=(item.itemState&ODS_SELECTED) ? palette.pressed :
            selected ? palette.nav : palette.control;
        fillRect(item.hDC,item.rcItem,bg);
        phoenix(item.hDC,px(9),(item.rcItem.bottom-px(20))/2,px(20),bg);
        const HFONT face=CreateFontW(-px(14),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        RECT caption=item.rcItem;
        caption.left+=px(33); caption.right-=px(6);
        text(item.hDC,selected ? L"Back to Discord" : L"BetterPhoenix",caption,face,palette.text,
            DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        if (face) DeleteObject(face);
    }

    HWND settingsClient() const {
        return options_.settings && !managing_ && !closing_ && !options_.noPluginWindows && !pluginClient_.ambiguous
            ? pluginClient_.target.current() : nullptr;
    }

    void dismissSettings(bool restoreFocus=false) {
        settingsDeadline_=0;
        settingsAction_.cancel();
        settingsInvoked_=false;
        settingsMotion_.reset();
        if (!settingsOpen_) return;
        settingsOpen_=false;
        hideFinder(false);
        const bool active=GetForegroundWindow()==hwnd_;
        ShowWindow(hwnd_,SW_HIDE);
        SetWindowLongPtrW(hwnd_,GWLP_HWNDPARENT,0);
        if (restoreFocus && active && settingsFrame_.valid()) SetForegroundWindow(settingsFrame_.client);
    }

    void clearSettings() {
        dismissSettings();
        settingsFrame_={};
        settingsEntry_.reset();
        KillTimer(hwnd_,kSettingsTimer);
    }

    bool placeSettings(const bp::settings::Frame& frame) {
        POINT origin{};
        if (!frame.valid() || !ClientToScreen(frame.client,&origin)) return false;
        auto area=frame.body;
        const int w=area.right-area.left,h=area.bottom-area.top;
        OffsetRect(&area,origin.x,origin.y);
        const bool opening=!settingsOpen_;
        const bool focus=opening && GetForegroundWindow()==frame.client;
        if (opening) {
            SetWindowLongPtrW(hwnd_,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(frame.client));
            if (GetWindow(hwnd_,GW_OWNER)!=frame.client) return false;
        }
        const auto dpi=bp::settings::contentDpi(frame);
        const bool resize=dpi!=dpi_;
        if (resize) { dpi_=dpi; refreshFonts(); }
        RECT current{};
        if (opening || resize || !GetWindowRect(hwnd_,&current) || !EqualRect(&current,&area)) {
            settingsOpen_=true;
            if (!SetWindowPos(hwnd_,bp::settings::aboveClient(frame.client,hwnd_),area.left,area.top,w,h,
                    SWP_SHOWWINDOW|SWP_NOOWNERZORDER|(focus ? 0u : SWP_NOACTIVATE)|
                    (opening ? 0u : SWP_NOZORDER))) return false;
            settingsMotion_.follow(hwnd_,frame.client,{area.left,area.top},origin);
            layout();
            invalidate();
        }
        if (opening) {
            scrollSettings(0);
            if (focus) {
                SetForegroundWindow(hwnd_);
                SetFocus(control(kNavFirst+static_cast<int>(page_)));
            }
        }
        return true;
    }

    void sampleSettings(bool changed=false) {
        if (!options_.settings) return;
        if (settingsAction_.busy()) settingsAction_.poll();
        const auto client=settingsClient();
        if (settingsFrame_ && settingsFrame_.client!=client) clearSettings();
        if (!client) settingsMonitor_.request(hwnd_,kSettingsFrame,nullptr);
        if (!client || (settingsDeadline_ && GetTickCount64()>=settingsDeadline_)) {
            clearSettings();
            return;
        }
        const HWND active=GetForegroundWindow();
        if (changed || settingsDeadline_ || active==client || active==hwnd_ ||
            (settingsFrame_ && IsWindowEnabled(hwnd_)))
            settingsMonitor_.request(hwnd_,kSettingsFrame,client);
    }

    void receiveSettings() {
        const HWND client=settingsClient();
        const auto next=settingsMonitor_.current();
        if (!client || (next && next.client!=client)) { clearSettings(); return; }
        // Movement during capture invalidates screen coordinates, but the
        // existing client-relative placement remains correct during a drag.
        if (next.moving || (next && !next.valid())) return;
        if (!next) {
            if (settingsDeadline_ && GetTickCount64()<settingsDeadline_ && GetForegroundWindow()==client) {
                if (!settingsInvoked_ && !settingsAction_.busy()) {
                    settingsInvoked_=true;
                    settingsAction_.start(client,pluginClient_.target.pid,settingsDeadline_);
                }
                return;
            }
            clearSettings();
            return;
        }
        if (settingsOpen_ && (settingsFrame_.page!=next.page || settingsFrame_.client!=client))
            dismissSettings();
        settingsFrame_=next;
        const auto active=GetForegroundWindow();
        if (active==client || active==hwnd_) SetTimer(hwnd_,kSettingsTimer,180,nullptr);
        else KillTimer(hwnd_,kSettingsTimer);
        const bool requested=settingsDeadline_ && GetTickCount64()<settingsDeadline_;
        settingsDeadline_=0;
        settingsInvoked_=false;
        if ((settingsOpen_ || requested) && !placeSettings(next)) { clearSettings(); return; }
        if (!settingsEntry_.place(hwnd_,kSettingsToggle,next,settingsOpen_,drawSettingsEntry))
            clearSettings();
    }

    void openSettings() {
        const auto client=settingsClient();
        if (!client) {
            MessageBoxW(nullptr,L"Open one supported Discord Phoenix window, then choose BetterPhoenix in User Settings.",
                L"BetterPhoenix",MB_OK|MB_ICONINFORMATION);
            return;
        }
        if (settingsOpen_) {
            SetForegroundWindow(GetLastActivePopup(hwnd_));
            return;
        }
        if (GetForegroundWindow()!=client) SetForegroundWindow(client);
        settingsDeadline_=GetTickCount64()+3500;
        settingsInvoked_=false;
        SetTimer(hwnd_,kSettingsTimer,100,nullptr);
        sampleSettings();
    }

    void toggleSettings() {
        if (!IsWindowEnabled(hwnd_) || !settingsFrame_.valid() ||
            settingsFrame_.client!=settingsClient()) return;
        if (!settingsOpen_) { openSettings(); return; }
        dismissSettings(true);
        if (!settingsEntry_.place(hwnd_,kSettingsToggle,settingsFrame_,false,drawSettingsEntry))
            clearSettings();
    }
