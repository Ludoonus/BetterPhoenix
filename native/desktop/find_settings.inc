// SPDX-License-Identifier: Apache-2.0
// Included inside App. Typing uses installed add-ons and the built-in test index.
// A search only reads the registrations of workers already running.
// Activation goes through the same actions as the Plugins page.
    struct SettingTarget {
        unsigned page;
        int focus;
        std::wstring label, plugin;
        ThemeSource source;
        int rank;
        LONG revision;
        const bp::store::Assessment* bd;
        const bp::repository::Assessment* vc;
        bool listing() const { return bd || vc; }
        const wchar_t* detail() const {
            return bd ? bp::store::resultNote(bd->result) : vc ? vc->summary() : L"";
        }
        const wchar_t* section() const {
            if (bd) return bd->theme ? L"BetterDiscord theme" : L"BetterDiscord plugin";
            if (vc) return L"Vencord plugin";
            return label.empty() ? L"Page" : kPageNames[page];
        }
        std::wstring title() const {
            if (!listing()) return label.empty() ? std::wstring(kPageNames[page]) : label;
            return label+L"   ·   "+(bd ? bp::store::resultLabel(bd->result) : vc->label());
        }
    };
    bool finding_{};
    HWND findOrigin_{};
    int findScroll_{};
    std::vector<SettingTarget> results_;
    size_t matchCount_{};

    bool canFind() const {
        return !busy_ && !closing_ && !updateRestarting_ && !installingAddons_ &&
            !importReview_ && !archive_ && !report_ && optionsId_.empty() &&
            !quitWait_.pending() && !loadingStore_ && !browsing_ &&
            !(page_==kDiscover && storeOpen_) && !reviewingPreferences();
    }

    const SettingTarget* catalogSelected() const {
        const auto i=static_cast<size_t>(SendMessageW(control(kFindResults),LB_GETCURSEL,0,0));
        return i<results_.size() && results_[i].listing() ? &results_[i] : nullptr;
    }
    bool canEditPlugin(const bp::PluginInfo* plugin) {
        return !recovery_.paused() && plugin && ((plugin->canConfigure() && !options_.noPluginWindows) ||
            (plugin->running && plugins_.hasSettings(plugin->id)));
    }
    bool canEditFoundPlugin() {
        const auto i=static_cast<size_t>(SendMessageW(control(kFindResults),LB_GETCURSEL,0,0));
        if (i>=results_.size() || results_[i].plugin.empty() || results_[i].revision) return false;
        const auto it=std::find_if(pluginList_.begin(),pluginList_.end(),
            [&](const auto& item){return item.id==results_[i].plugin;});
        return it!=pluginList_.end() && canEditPlugin(&*it);
    }
    void updateFinderAction() {
        const bool edit=canEditFoundPlugin();
        show(kFindConfigure,edit);
        EnableWindow(control(kFindConfigure),edit && canFind());
        const auto index=static_cast<size_t>(SendMessageW(control(kFindResults),LB_GETCURSEL,0,0));
        const auto actions=index<results_.size() ? results_[index].revision : 0;
        const bool draft=actions<0 && !options_.noPluginWindows;
        SetWindowTextW(control(kFindOpen),actions ? (draft ? L"Open draft" : L"Commands") :
            catalogSelected() ? L"View catalog" : edit ? L"Go to plugin" : L"Go to setting");
        invalidate();
    }
    void filterSettings() {
        const auto list=control(kFindResults);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        results_.clear();
        matchCount_=0;
        wchar_t query[129]{};
        GetWindowTextW(control(kFindQuery),query,129);
        std::wistringstream input(query);
        std::vector<std::wstring> words;
        for (std::wstring word;input>>word;) words.push_back(std::move(word));
        const auto offer=[&](unsigned page,int focus,const std::wstring& name,
                             const std::wstring& keys=L"",const std::wstring& plugin=L"",ThemeSource source={},
                             const bp::store::Assessment* bd=nullptr,const bp::repository::Assessment* vc=nullptr,LONG revision=0) {
            const std::wstring title=name.empty() ? kPageNames[page] : name;
            const auto contains=[](const auto& line,const auto& term) {
                return FindStringOrdinal(FIND_FROMSTART,line.c_str(),-1,term.c_str(),-1,TRUE)>=0;
            };
            const auto full=std::wstring(kPageNames[page])+L" "+name+L" "+keys;
            const bool listing=bd || vc;
            int rank=listing ? 2 : 0;
            for (const auto& word:words) {
                if (!contains(full,word)) {
                    if (!listing) return;
                    auto compact=searchName(word);
                    if (compact.empty() || !contains(searchName(name),compact)) return;
                }
                if (!contains(title,word)) ++rank;
            }
            if (CompareStringOrdinal(title.c_str(),-1,query,-1,TRUE)==CSTR_EQUAL) rank=-1;
            ++matchCount_;
            // Keep the best 80 results. A late exact name outranks keyword matches.
            const auto place=std::upper_bound(results_.begin(),results_.end(),rank,
                [](int key,const auto& row){return key<row.rank;});
            if (results_.size()==80 && place==results_.end()) return;
            results_.insert(place,{page,focus,name,plugin,std::move(source),rank,revision,bd,vc});
            if (results_.size()>80) results_.pop_back();
        };
        for (int page:kNavigationOrder) offer(page,kNavFirst+page,L"");
        if (!words.empty()) {
            offer(0,kThemeName,L"Theme name",L"rename");
            offer(0,kPresetFirst,L"Starting palette",L"presets Ember Midnight Moss");
            for (int i=0;i<static_cast<int>(kColorNames.size());++i)
                offer(0,kColorFirst+i,kColorNames[i],L"colour color palette");
            offer(0,kRadius,L"Corner scale",L"radius rounding");
            offer(1,kChooseImage,L"Choose image",L"wallpaper photo upload picture");
            offer(1,kPasteImage,L"Paste image",L"clipboard");
            offer(1,kOpacity,L"Background opacity",L"wallpaper transparency");
            offer(1,kPanelOpacity,L"Panel opacity",L"transparency");
            offer(1,kZoom,L"Zoom and crop",L"fit framing position");
            offer(kThemes,kLayerAdd,L"Add theme",L"import install CSS file");
            offer(kThemes,kLayerUrl,L"Theme URL",L"link download");
            offer(kThemes,kCssMode,L"Color mode",L"dark light darker midnight");
            offer(kThemes,kReport,L"Theme details",L"compatibility report");
            offer(5,kCss,L"Edit Quick CSS",L"custom style overrides");
            offer(5,kToggleCss,L"Quick CSS on or off",L"enable disable");
            offer(5,kWatchCss,L"Watch file",L"external editor live reload");
            offer(5,kImportCss,L"Import CSS",L"file");
            offer(2,kPluginSearch,L"Installed plugins",L"search filter");
            offer(2,kPluginAdd,L"Add plugin",L"install import file zip");
            offer(2,kPluginFolder,L"Open plugins folder",L"directory");
            offer(kDiscover,kStoreBrowse,L"Browse BetterDiscord",L"bd themes plugins");
            offer(kDiscover,kStoreVencord,L"Browse Vencord",L"vc plugins");
            offer(kDiscover,kStoreBackup,L"Find Vencord plugins from backup",L"restore enabled list settings json");
            offer(kDiscover,kStoreLocal,L"Find on this PC",L"local libraries migrate existing BetterDiscord Vencord CSS settings");
            offer(kDiscover,kStoreFolder,L"Import folder",L"plugins themes");
            offer(kDiscover,kStorePreferences,L"Import plugin settings",L"preferences");
            offer(3,kScan,L"Find Phoenix",L"scan detect Discord");
            offer(3,kLaunch,L"Connect Phoenix",L"launch restart");
            offer(3,kAdvancedClient,L"Advanced client options",L"path installation");
            offer(4,kAutomaticUpdates,L"Automatic updates",L"preference download");
            offer(4,kCheckUpdates,L"Check for updates",L"version release");
            for (const auto& item:pluginList_) {
                const auto& name=item.name.empty() ? item.id : item.name;
                offer(2,kPluginList,name,item.id+L" "+item.author+
                    (canEditPlugin(&item) ? L" configure settings" : L""),item.id);
                if (!item.running || recovery_.paused()) continue;
                const LONG revision=plugins_.commandRevision(item.id);
                if (!revision) continue;
                const bool draft=revision<0 && !options_.noPluginWindows;
                offer(2,kPluginCommands,(draft ? L"Open draft · " : L"Local commands · ")+name,
                    item.id+(draft ? L" menu selection" : L""),item.id,{},nullptr,nullptr,revision);
            }
            for (const auto& layer:theme_.layers) {
                const auto& source=layer.source;
                offer(kThemes,kLayerList,source->title(),source->fileName+L" "+source->field("@author"),{},source);
            }
            // Pinned names are for discovery only. An explicit catalog
            // action resolves the actual entry by stable identity again.
            if (searchName(query).size()>=2) {
                for (const auto& item:bp::store::assessments)
                    offer(kDiscover,kStoreBrowse,std::wstring(item.name),
                        item.theme ? L"BD BetterDiscord theme" : L"BD BetterDiscord plugin",{}, {},&item);
                for (const auto& item:bp::repository::assessments) {
                    std::wstring name(item.folder.begin(),item.folder.end());
                    if (!name.empty() && name.front()>=L'a' && name.front()<=L'z') name.front()-=L'a'-L'A';
                    offer(2,kPluginBrowse,name,L"Vencord VC plugin",{}, {},nullptr,&item);
                }
            }
        }
        for (size_t i=0;i<results_.size();++i) {
            const auto& row=results_[i];
            auto label=row.label.empty() ? row.title() : row.title()+L"   ·   "+row.section();
            if (row.listing()) label+=std::wstring(L"   ·   ")+row.detail();
            if (SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0) {
                results_.resize(i);
                break;
            }
        }
        if (!results_.empty()) SendMessageW(list,LB_SETCURSEL,0,0);
        show(kFindResults,!results_.empty());
        EnableWindow(control(kFindOpen),!results_.empty());
        updateFinderAction();
    }

    void showFinder() {
        if (finding_ || !canFind()) return;
        if (page_==5 && !readCssEditor()) return;
        if (!control(kFindQuery)) {
            const auto query=add(L"EDIT",L"",ES_AUTOHSCROLL,kFindQuery,WS_EX_CLIENTEDGE);
            SendMessageW(query,EM_SETLIMITTEXT,128,0);
            SendMessageW(query,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Search settings, plugins and themes"));
            add(L"LISTBOX",L"Search results",LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED |
                LBS_NOINTEGRALHEIGHT | WS_VSCROLL,kFindResults);
            button(L"Back",kFindBack);
            button(L"Configure…",kFindConfigure);
            button(L"Go to setting",kFindOpen);
            for (int id=kFindQuery;id<=kFindConfigure;++id)
                SendMessageW(control(id),WM_SETFONT,reinterpret_cast<WPARAM>(body_),TRUE);
        }
        findOrigin_=GetFocus();
        findScroll_=scrollY_;
        scrollSettings(0);
        SetWindowTextW(control(kFindQuery),L"");
        finding_=true;
        for (HWND child:controls_) ShowWindow(child,SW_HIDE);
        filterSettings();
        layout();
        SetFocus(control(kFindQuery));
    }
    void layoutFinder() {
        const int left=pageLeft(),width=pageWidth();
        move(kOpenFiles,left+width-104,16,104,34);
        move(kFindQuery,left,76,width,36);
        move(kFindResults,left,128,width,height_-232);
        SendMessageW(control(kFindResults),LB_SETITEMHEIGHT,0,scale(42));
        move(kFindConfigure,left+width-368,height_-60,120,36);
        move(kFindBack,left+width-238,height_-60,90,36);
        move(kFindOpen,left+width-138,height_-60,138,36);
        for (int id=kFindQuery;id<=kFindOpen;++id) show(id,id!=kFindResults || !results_.empty());
        show(kOpenFiles,true);
        invalidate();
    }
    void hideFinder(bool restore) {
        if (!finding_) return;
        finding_=false;
        for (int id=kFindQuery;id<=kFindConfigure;++id) show(id,false);
        SendMessageW(control(kFindResults),LB_RESETCONTENT,0,0);
        SetWindowTextW(control(kFindQuery),L"");
        results_.clear();
        layout();
        if (restore) {
            scrollSettings(findScroll_);
            const HWND prior=IsChild(hwnd_,findOrigin_) && IsWindowVisible(findOrigin_) &&
                IsWindowEnabled(findOrigin_) ? findOrigin_ : control(kNavFirst+page_);
            SetFocus(prior);
        }
        findOrigin_=nullptr;
    }

    void visitSetting(bool edit=false) {
        const auto index=static_cast<size_t>(SendMessageW(control(kFindResults),LB_GETCURSEL,0,0));
        if (!finding_ || !canFind() || index>=results_.size()) return;
        if (edit && !canEditFoundPlugin()) return;
        const auto target=results_[index];
        hideFinder(false);
        command(kNavFirst+target.page,BN_CLICKED);
        if (page_!=target.page) return;
        if (target.bd) {
            if (store_.entries.empty()) loadStore(target.bd);
            else showStoreListing(*target.bd);
            return;
        }
        if (target.vc) {
            browseRepository(target.vc);
            return;
        }
        if (!target.plugin.empty()) {
            SetWindowTextW(control(kPluginSearch),L"");
            refreshPlugins(target.plugin,false);
            const auto* item=selectedPlugin();
            if (!item || item->id!=target.plugin) {
                setMessage(L"That plugin is no longer installed.",true);
                SetFocus(control(kPluginSearch));
                return;
            }
            if (target.revision) {
                // A running plugin can remove or replace its commands while
                // Find is open. Never turn an old action into a different one.
                if (!item->running || recovery_.paused() || plugins_.commandRevision(item->id)!=target.revision ||
                    !IsWindowVisible(control(kPluginCommands)) || !IsWindowEnabled(control(kPluginCommands))) {
                    setMessage(L"The available actions changed. Choose again.");
                    SetFocus(control(kPluginList));
                    return;
                }
                SetFocus(control(kPluginCommands));
                revealControl(control(kPluginCommands));
                command(kPluginCommands,BN_CLICKED);
                return;
            }
        } else if (target.source) {
            const auto& layers=theme_.layers;
            const auto it=std::find_if(layers.begin(),layers.end(),
                [&](const auto& layer){return layer.source==target.source;});
            if (it==layers.end()) {
                setMessage(L"The theme list changed. Search again.",true);
                SetFocus(control(kLayerAdd));
                return;
            }
            SendMessageW(control(kLayerList),LB_SETCURSEL,it-layers.begin(),0);
            command(kLayerList,LBN_SELCHANGE);
        }
        HWND dest=control(target.focus);
        if (!dest || !IsWindowVisible(dest) || !IsWindowEnabled(dest)) dest=control(kNavFirst+page_);
        SetFocus(dest);
        revealControl(dest);
        if (edit && !target.plugin.empty() && IsWindowVisible(control(kPluginSettings)) &&
            IsWindowEnabled(control(kPluginSettings)) && canEditPlugin(selectedPlugin())) {
            SetFocus(control(kPluginSettings));
            revealControl(control(kPluginSettings));
            command(kPluginSettings,BN_CLICKED);
        }
    }

    bool findKey(const MSG& event) {
        if (event.message!=WM_KEYDOWN || event.hwnd!=GetFocus() || GetKeyState(VK_MENU)<0 ||
            !IsChild(hwnd_,event.hwnd)) return false;
        const bool ctrl=GetKeyState(VK_CONTROL)<0;
        const auto key=event.wParam;
        if (ctrl && key=='K' && GetKeyState(VK_SHIFT)>=0 && (finding_ || canFind())) {
            if (!finding_) showFinder();
            else {
                SetFocus(control(kFindQuery));
                SendMessageW(control(kFindQuery),EM_SETSEL,0,-1);
            }
            return true;
        }
        if (!finding_) return false;
        const int id=GetDlgCtrlID(event.hwnd);
        if (ctrl) {
            if (key!=VK_RETURN || (id!=kFindQuery && id!=kFindResults)) return false;
            if (!(event.lParam&(1LL<<30))) visitSetting(true);
            return true;
        }
        if (key==VK_ESCAPE) {
            if (!(event.lParam&(1LL<<30))) hideFinder(true);
            return true;
        }
        if (id!=kFindQuery && id!=kFindResults) return false;
        if (key==VK_RETURN) {
            if (!(event.lParam&(1LL<<30))) visitSetting();
            return true;
        }
        if (id==kFindQuery && (key==VK_UP || key==VK_DOWN || key==VK_PRIOR || key==VK_NEXT)) {
            SendMessageW(control(kFindResults),WM_KEYDOWN,key,event.lParam);
            return true;
        }
        return false;
    }

    void paintFinder(HDC dc) {
        const int left=pageLeft(),width=pageWidth();
        text(dc,L"Find in BetterPhoenix",rect(left,12,width-120,40),heading_,palette_.text);
        fillRect(dc,rect(left,height_-81,width,1),palette_.border);
        const auto* listing=catalogSelected();
        label(dc,listing ? L"Viewing may download files. You choose what to install." :
              L"Search settings, installed add-ons and both catalogs.",left,48,width-10);
        if (results_.empty())
            text(dc,L"No matches. Try another name.",rect(left,128,width,60),strong_,palette_.muted);
        if (listing) {
            const auto info=std::wstring(L"In the tested version  ·  ")+listing->detail();
            text(dc,info,rect(left,height_-66,width-253,61),small_,palette_.muted,
                 DT_WORDBREAK|DT_NOPREFIX|DT_WORD_ELLIPSIS);
            return;
        }
        if (IsWindowVisible(control(kFindConfigure))) {
            label(dc,L"Ctrl + Enter  Configure",left,height_-55,width-380);
            return;
        }
        const std::wstring status=matchCount_>results_.size() ?
            L"First "+std::to_wstring(results_.size())+L" of "+std::to_wstring(matchCount_)+L". Type more to narrow your search." :
            L"↑ ↓  Choose     Enter  Open     Esc  Back";
        label(dc,status,left,height_-55,width-256);
    }
    void drawFound(const DRAWITEMSTRUCT& item,bool selected,bool focused) const {
        auto bounds=item.rcItem;
        fillRect(item.hDC,bounds,palette_.background);
        if (item.itemID>=results_.size()) return;
        if (selected) {
            auto highlight=bounds;
            InflateRect(&highlight,0,-scale(1));
            roundedRect(item.hDC,highlight,palette_.selected,focused ? palette_.accent : palette_.selected,scale(12));
        }
        const auto& hit=results_[item.itemID];
        RECT label=bounds,section=bounds;
        label.left+=scale(16); label.right-=scale(168);
        section.left=label.right+scale(8); section.right-=scale(16);
        text(item.hDC,hit.title(),label,strong_,selected ? palette_.accent : palette_.text);
        text(item.hDC,hit.section(),section,small_,palette_.muted,
            DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_NOPREFIX);
        if (focused && !selected) DrawFocusRect(item.hDC,&bounds);
    }
    bool finderCommand(int id,int notification) {
        if (!finding_) {
            if (id!=kFind) return false;
            if (notification==BN_CLICKED) showFinder();
        } else if (id==kOpenFiles) return false;
        else if (id==kFindQuery && notification==EN_CHANGE) filterSettings();
        else if (id==kFindResults && notification==LBN_SELCHANGE) updateFinderAction();
        else if (id==kFindBack && notification==BN_CLICKED) hideFinder(true);
        else if (id==kFindConfigure && notification==BN_CLICKED) visitSetting(true);
        else if ((id==kFindOpen && notification==BN_CLICKED) ||
                 (id==kFindResults && notification==LBN_DBLCLK)) visitSetting();
        return true;
    }
