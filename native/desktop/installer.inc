// SPDX-License-Identifier: Apache-2.0
// Setup stores the chosen channel and can create a per-user Start menu link.
// It never edits a Discord installation or starts add-ons.
class Installer {
public:
    enum class Result { cancelled, installed, removed };
    explicit Installer(bp::Model& model) : model_(model),saved_(model.installedChannel()) {}
    Installer(const Installer&)=delete;
    ~Installer() {
        if (window_) DestroyWindow(window_);
        releaseFonts();
        if (icon_) DestroyIcon(icon_);
    }
    Result run(HINSTANCE instance,HWND parent=nullptr,unsigned timeout=0) {
        WNDCLASSEXW wc{};
        wc.cbSize=sizeof(wc); wc.hInstance=instance;
        wc.lpfnWndProc=dispatch;
        wc.lpszClassName=L"BetterPhoenix.Install";
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if (!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Cannot open the BetterPhoenix installer.");
        icon_=makeIcon();
        dpi_=GetDpiForSystem();
        constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
        link_=bp::setup::StartLink::portable(executablePath(),model_.root());
        const auto state=link_.status();
        hasLink_=state==bp::setup::StartLink::Status::installed;
        showLink_=state!=bp::setup::StartLink::Status::unavailable;
        RECT r{0,0,px(514),px(showLink_ ? 368 : 336)},work{};
        AdjustWindowRectExForDpi(&r,style,FALSE,0,dpi_);
        SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        const int w=r.right-r.left,h=r.bottom-r.top;
        window_=CreateWindowExW(0,wc.lpszClassName,L"BetterPhoenix Setup",style,
            work.left+(work.right-work.left-w)/2,work.top+(work.bottom-work.top-h)/2,w,h,
            parent,nullptr,instance,this);
        if (!window_) throw std::runtime_error("Windows could not create the setup window.");
        SendMessageW(window_,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon_));
        SendMessageW(window_,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon_));
        BOOL dark=TRUE;
        DwmSetWindowAttribute(window_,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
        DwmSetWindowAttribute(window_,DWMWA_CAPTION_COLOR,&kBackground,sizeof(kBackground));
        dpi_=GetDpiForWindow(window_);
        if (showLink_) {
            const auto box=CreateWindowExW(0,L"BUTTON",L"Add Discord with BetterPhoenix to the Start menu",
                WS_TABSTOP|WS_VISIBLE|WS_CHILD|BS_AUTOCHECKBOX,0,0,1,1,window_,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(shortcut)),instance,nullptr);
            if (!box) throw std::runtime_error("Cannot create the shortcut option.");
            SetWindowTheme(box,L"",L"");
            SendMessageW(box,BM_SETCHECK,hasLink_ ? BST_CHECKED : BST_UNCHECKED,0);
        }
        for (const auto id:{change,refresh,remove,install}) {
            const wchar_t* label=id==change ? L"Change" : id==refresh ? L"Find again" :
                id==remove ? L"Uninstall" : L"Install and open";
            if (!CreateWindowExW(0,L"BUTTON",label,WS_TABSTOP|WS_CHILD|BS_OWNERDRAW,
                0,0,1,1,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr))
                throw std::runtime_error("Cannot create the setup controls.");
        }
        // Static labels expose the selected channel and next step to assistive technology.
        for (int id:{title,client,details,help})
            if (!CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,
                0,0,1,1,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr))
                throw std::runtime_error("Cannot create the setup labels.");
        layout();
        scan(saved_);
        if (timeout) SetTimer(window_,1,timeout,nullptr);
        if (parent) EnableWindow(parent,FALSE);
        ShowWindow(window_,SW_SHOWNORMAL);
        UpdateWindow(window_);
        SetFocus(control(choices_.empty() ? refresh : install));
        MSG msg{};
        while (window_) {
            const auto status=GetMessageW(&msg,nullptr,0,0);
            if (status<=0) { if (!status) PostQuitMessage(static_cast<int>(msg.wParam)); break; }
            if (msg.message==WM_KEYDOWN && IsChild(window_,msg.hwnd)) {
                if (msg.wParam==VK_ESCAPE) { finish(Result::cancelled); break; }
                if (msg.wParam==VK_RETURN) {
                    if (!(msg.lParam&(1LL<<30))) SendMessageW(msg.hwnd,BM_CLICK,0,0);
                    continue;
                }
            }
            if (!IsDialogMessageW(window_,&msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        }
        if (parent && IsWindow(parent)) EnableWindow(parent,TRUE);
        return result_;
    }

private:
    enum Id { change=950,refresh,remove,install,title,client,details,help,shortcut };
    bp::setup::StartLink link_;
    bool hasLink_{},showLink_{};
    bp::Model& model_;
    std::wstring saved_;
    std::vector<bp::ClientInfo> choices_;
    std::size_t selected_{};
    HWND window_{};
    HICON icon_{};
    HFONT body_{},strong_{},heading_{};
    UINT dpi_=96;
    Result result_=Result::cancelled;

    int px(int n) const { return MulDiv(n,static_cast<int>(dpi_),96); }
    HWND control(int id) const { return GetDlgItem(window_,id); }
    RECT box(int x,int y,int w,int h) const { return {px(x),px(y),px(x+w),px(y+h)}; }
    HFONT font(int n,int weight) const {
        return CreateFontW(-px(n),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    }
    void releaseFonts() {
        for (auto face:{body_,strong_,heading_}) if (face) DeleteObject(face);
        body_=strong_=heading_=nullptr;
    }
    void layout() {
        releaseFonts();
        body_=font(14,FW_NORMAL); strong_=font(15,FW_SEMIBOLD); heading_=font(25,FW_SEMIBOLD);
        const auto move=[&](int id,int x,int y,int w,int h,HFONT face) {
            MoveWindow(control(id),px(x),px(y),px(w),px(h),TRUE);
            SendMessageW(control(id),WM_SETFONT,reinterpret_cast<WPARAM>(face),TRUE);
        };
        move(title,26,61,462,36,heading_);
        move(client,44,125,312,22,strong_);
        move(details,44,150,312,22,body_);
        move(change,377,131,93,34,body_);
        move(help,27,204,459,52,body_);
        if (showLink_) move(shortcut,27,261,459,26,body_);
        const int actions=showLink_ ? 307 : 275;
        move(refresh,26,actions,106,38,body_);
        move(remove,142,actions,100,38,body_);
        move(install,300,actions,188,38,strong_);
    }
    static std::wstring channelName(const std::wstring& channel) {
        if (channel==L"DiscordCanary") return L"Discord Canary";
        if (channel==L"DiscordPTB") return L"Discord PTB";
        return channel==L"DiscordPhoenix" ? L"Discord Phoenix" : L"Discord Stable";
    }
    void scan(const std::wstring& preferred) {
        choices_=bp::installationChoices(model_.inspectClients());
        selected_=0;
        for (size_t i=0;i<choices_.size();++i) if (choices_[i].channel==preferred) selected_=i;
        describe();
    }
    void describe() {
        const auto chosen=choices_.empty() ? nullptr : &choices_[selected_];
        const bool repair=chosen && chosen->channel==saved_;
        SetWindowTextW(control(title),saved_.empty() ? L"Install BetterPhoenix" : L"Manage installation");
        SetWindowTextW(control(client),chosen ? channelName(chosen->channel).c_str() : L"Phoenix not found");
        SetWindowTextW(control(details),chosen ? (L"Phoenix "+chosen->version+
            (chosen->running ? L"  ·  Running" : L"  ·  Ready")).c_str() : L"Requires native Discord for Windows");
        SetWindowTextW(control(help),!chosen ?
            L"Open the native Phoenix version of Discord, then choose Find again. The regular Electron app isn’t supported." :
            chosen->running ?
            L"Open User Settings in Discord and choose BetterPhoenix. For themes, quit Discord and reopen it with BetterPhoenix." :
            L"After installation, open Discord with BetterPhoenix. Your themes, plugins and updates are in Discord’s User Settings.");
        SetWindowTextW(control(install),repair ? L"Repair and open" :
            saved_.empty() ? L"Install and open" : L"Switch and open");
        if (showLink_) EnableWindow(control(shortcut),chosen!=nullptr);
        EnableWindow(control(install),chosen!=nullptr);
        ShowWindow(control(refresh),SW_SHOW);
        ShowWindow(control(change),choices_.size()>1 ? SW_SHOW : SW_HIDE);
        ShowWindow(control(remove),saved_.empty() ? SW_HIDE : SW_SHOW);
        ShowWindow(control(install),SW_SHOW);
        InvalidateRect(window_,nullptr,TRUE);
    }
    void finish(Result value) {
        result_=value;
        DestroyWindow(window_);
    }
    void applyLink(bool want) {
        if (!showLink_ || want==hasLink_) return;
        if (want ? link_.install() : link_.remove()) { hasLink_=want; return; }
        MessageBoxW(window_,want ?
            L"Setup finished, but Windows couldn’t add the Start menu shortcut. You can still open betterphoenix.exe." :
            L"Windows couldn’t remove the Start menu shortcut. Check the shortcut before removing it yourself.",
            L"BetterPhoenix Setup",MB_OK|MB_ICONWARNING);
    }
    void act(int id) {
        if (id==refresh) {
            const auto previous=choices_.empty() ? saved_ : choices_[selected_].channel;
            scan(previous);
        } else if (id==change && choices_.size()>1) {
            auto menu=CreatePopupMenu();
            if (!menu) return;
            for (size_t i=0;i<choices_.size();++i) {
                const auto label=channelName(choices_[i].channel)+L"   "+choices_[i].version;
                AppendMenuW(menu,MF_STRING|(i==selected_ ? MF_CHECKED : 0u),i+1,label.c_str());
            }
            RECT anchor{}; GetWindowRect(control(change),&anchor);
            const auto picked=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTALIGN,
                anchor.right,anchor.bottom,0,window_,nullptr);
            DestroyMenu(menu);
            if (picked>0 && static_cast<size_t>(picked)<=choices_.size()) { selected_=picked-1; describe(); }
        } else if (id==remove && !saved_.empty()) {
            if (MessageBoxW(window_,L"Uninstall BetterPhoenix? Your themes, plugins and preferences will stay in the data folder. Restart Discord to finish.",
                L"Uninstall BetterPhoenix",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
                model_.removeInstallation();
                applyLink(false);
                finish(Result::removed);
            }
        } else if (id==install && !choices_.empty()) {
            const auto pick=choices_[selected_];
            scan(pick.channel);
            if (choices_.empty() || choices_[selected_].executable!=pick.executable)
                throw std::runtime_error("Discord changed during setup. Check the new selection and try again.");
            model_.verifyRenderer();
            model_.installChannel(pick.channel);
            applyLink(showLink_ && SendMessageW(control(shortcut),BM_GETCHECK,0,0)==BST_CHECKED);
            finish(Result::installed);
        }
    }
    LRESULT handle(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        switch (msg) {
        case WM_COMMAND:
            if (HIWORD(wp)==BN_CLICKED && lp && reinterpret_cast<HWND>(lp)==control(LOWORD(wp))) act(LOWORD(wp));
            return 0;
        case WM_TIMER:
        case WM_CLOSE: finish(Result::cancelled); return 0;
        case WM_NCDESTROY: window_=nullptr; break;
        case WM_ERASEBKGND: return 1;
        case WM_DPICHANGED: {
            dpi_=HIWORD(wp);
            const auto pos=reinterpret_cast<const RECT*>(lp);
            SetWindowPos(w,nullptr,pos->left,pos->top,pos->right-pos->left,pos->bottom-pos->top,
                SWP_NOZORDER|SWP_NOACTIVATE);
            layout();
            InvalidateRect(w,nullptr,TRUE);
            return 0;
        }
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORSTATIC: {
            const auto dc=reinterpret_cast<HDC>(wp);
            const auto id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
            const auto bg=id==client || id==details ? kCard : kBackground;
            SetDCBrushColor(dc,bg);
            SetBkColor(dc,bg);
            SetTextColor(dc,id==title || id==client || id==shortcut ? kText : kMuted);
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        case WM_DRAWITEM: {
            const auto& item=*reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            const auto active=wp==install && !(item.itemState&ODS_DISABLED);
            const auto fill=active ? (item.itemState&ODS_SELECTED ? RGB(221,152,118) : kAccent) :
                (item.itemState&ODS_SELECTED ? kBorder : kControl);
            fillRect(item.hDC,item.rcItem,wp==change ? kCard : kBackground);
            roundedRect(item.hDC,item.rcItem,fill,(item.itemState&ODS_FOCUS) ? kText : active ? fill : kBorder,px(12));
            wchar_t label[80]{}; GetWindowTextW(item.hwndItem,label,80);
            text(item.hDC,label,item.rcItem,active ? strong_ : body_,active ? RGB(39,27,32) :
                item.itemState&ODS_DISABLED ? kMuted : kText,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            return TRUE;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{}; auto dc=BeginPaint(w,&ps);
            RECT area{}; GetClientRect(w,&area);
            fillRect(dc,area,kBackground);
            phoenix(dc,px(21),px(19),px(31),kBackground);
            text(dc,L"BetterPhoenix",box(58,21,275,26),strong_,kText);
            text(dc,L"v"+bp::wide(BETTERPHOENIX_VERSION),box(362,21,125,26),body_,kMuted,
                DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
            roundedRect(dc,box(26,110,462,77),kCard,kBorder,px(16));
            EndPaint(w,&ps);
            return 0;
        }
        }
        return DefWindowProcW(w,msg,wp,lp);
    }
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Installer*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self=static_cast<Installer*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            self->window_=w;
        }
        if (!self) return DefWindowProcW(w,msg,wp,lp);
        try { return self->handle(w,msg,wp,lp); }
        catch (const std::exception& ex) {
            MessageBoxW(w,bp::wide(ex.what()).c_str(),L"BetterPhoenix Setup",MB_OK|MB_ICONWARNING);
            return 0;
        }
    }
};
