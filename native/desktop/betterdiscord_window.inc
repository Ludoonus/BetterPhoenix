// SPDX-License-Identifier: Apache-2.0
// Shared manager controls and worker queue. Discovery never starts an add-on.
    void ensureStore() {
        if (storeControls_) return;
        button(L"Browse BetterDiscord",kStoreBrowse);
        button(L"Browse Vencord",kStoreVencord);
        button(L"From backup…",kStoreBackup);
        button(L"Choose files…",kStoreFiles);
        button(L"Choose folder…",kStoreFolder);
        button(L"Find on this PC",kStoreLocal);
        add(L"COMBOBOX",L"Local library",CBS_DROPDOWNLIST | CBS_HASSTRINGS |
            CBS_OWNERDRAWFIXED | WS_VSCROLL,kStoreSources);
        button(L"Review",kStoreLocalReview);
        button(L"Import settings…",kStorePreferences);
        const auto search=add(L"EDIT",L"",ES_AUTOHSCROLL,kStoreSearch,WS_EX_CLIENTEDGE);
        SendMessageW(search,EM_SETLIMITTEXT,128,0);
        SendMessageW(search,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Search names, authors and descriptions"));
        const auto filter=add(L"COMBOBOX",L"Type",CBS_DROPDOWNLIST | CBS_HASSTRINGS |
            CBS_OWNERDRAWFIXED | WS_VSCROLL,kStoreKind);
        for (auto name:bp::store::filters)
            SendMessageW(filter,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        SendMessageW(filter,CB_SETCURSEL,0,0);
        add(L"LISTBOX",L"BetterDiscord add-ons",LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED |
            LBS_NOINTEGRALHEIGHT | WS_VSCROLL,kStoreList,WS_EX_CLIENTEDGE);
        button(L"Download for review",kStoreReview);
        button(L"Back",kStoreBack);
        button(L"Refresh",kStoreRefresh);
        for (int id=kStoreBrowse;id<=kStoreBackup;++id)
            SendMessageW(control(id),WM_SETFONT,reinterpret_cast<WPARAM>(body_),TRUE);
        storeControls_=true;
        sizeStore();
    }
    void sizeStore() {
        if (!storeControls_) return;
        SendMessageW(control(kStoreList),LB_SETITEMHEIGHT,0,scale(52));
        for (int id:{kStoreKind,kStoreSources}) {
            SendMessageW(control(id),CB_SETITEMHEIGHT,0,scale(28));
            SendMessageW(control(id),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        }
    }
    int storeActionsTop() const { return height_-134; }
    void layoutStore(int left,int content) {
        if (page_==kDiscover) ensureStore();
        if (!storeControls_) return;
        const bool landing=page_==kDiscover && !storeOpen_;
        const bool listing=page_==kDiscover && storeOpen_;
        const int width=(content-16)/2;
        move(kStoreBrowse,left+20,258,width-40,40);
        const int half=(content-width-66)/2;
        move(kStoreVencord,left+width+36,258,half,40);
        move(kStoreBackup,left+width+46+half,258,content-width-66-half,40);
        const int action=(content-64)/3;
        move(kStoreFiles,left+20,444,action,38);
        move(kStoreFolder,left+32+action,444,action,38);
        move(kStorePreferences,left+44+2*action,444,content-64-2*action,38);
        move(kStoreLocal,left+content-188,347,168,32);
        move(kStoreSources,left+20,391,content-182,280);
        move(kStoreLocalReview,left+content-148,389,128,36);
        const bool found=landing && !libraries_.sources.empty();
        show(kStoreLocal,landing);
        show(kStoreSources,found);
        show(kStoreLocalReview,found);
        show(kStorePreferences,landing);
        show(kStoreFiles,landing);
        show(kStoreFolder,landing);
        show(kStoreBrowse,landing);
        show(kStoreVencord,landing);
        show(kStoreBackup,landing);
        move(kStoreSearch,left,122,content-220,36);
        move(kStoreKind,left+content-208,122,208,354);
        const int actions=storeActionsTop();
        move(kStoreList,left,174,content,std::max(52,actions-270));
        if (listing) {
            // Use the actual client height after borders and DPI scaling.
            // Fit whole rows instead of clipping the last description.
            const auto list=control(kStoreList);
            RECT area{};
            if (GetClientRect(list,&area) && area.bottom>0) {
                const int rows=std::max(1,static_cast<int>(area.bottom)/scale(52));
                const int height=std::min(255,static_cast<int>(area.bottom)/rows);
                if (SendMessageW(list,LB_GETITEMHEIGHT,0,0)!=height)
                    SendMessageW(list,LB_SETITEMHEIGHT,0,height);
            }
        }
        move(kStoreReview,left,actions,186,38);
        move(kStoreBack,left+198,actions,96,38);
        move(kStoreRefresh,left+content-110,actions,110,38);
        for (int id=kStoreSearch;id<=kStoreRefresh;++id) show(id,listing);
    }
    const bp::store::Listing* storeEntry(LRESULT row) const {
        if (row<0 || !storeControls_) return nullptr;
        const auto index=SendMessageW(control(kStoreList),LB_GETITEMDATA,static_cast<WPARAM>(row),0);
        if (index<0 || static_cast<size_t>(index)>=store_.entries.size()) return nullptr;
        return &store_.entries[static_cast<size_t>(index)];
    }
    const bp::store::Listing* storeSelection() const {
        return storeControls_ && storeOpen_ ? storeEntry(SendMessageW(control(kStoreList),LB_GETCURSEL,0,0)) : nullptr;
    }
    void filterStore(std::string_view keep={}) {
        if (page_!=kDiscover || !storeOpen_) return;
        const auto list=control(kStoreList);
        const auto filter=SendMessageW(control(kStoreKind),CB_GETCURSEL,0,0);
        wchar_t search[129]{};
        GetWindowTextW(control(kStoreSearch),search,129);
        const auto compact=searchName(search);
        const auto matches=[&](const std::wstring& field) {
            return !field.empty() && FindStringOrdinal(FIND_FROMSTART,field.c_str(),-1,search,-1,TRUE)>=0;
        };
        LRESULT selected=0;
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        for (size_t i=0;i<store_.entries.size();++i) {
            const auto& item=store_.entries[i];
            if (!bp::store::matchesFilter(item.result,item.theme,filter,item.panel,item.off,item.on)) continue;
            if (*search && !matches(item.name) && !matches(item.author) && !matches(item.description) &&
                !matches(item.file) && (compact.empty() || searchName(item.name).find(compact)==std::wstring::npos)) continue;
            const auto value=item.name+(item.theme ? L"   ·   Theme · " : L"   ·   Plugin · ")+bp::store::resultLabel(item.result)+
                (item.panel==bp::store::Panel::untested ? L"" : L"   ·   "+bp::store::editorNote(item.panel,item.off,item.on))+
                (item.author.empty()?L"":L"   ·   "+item.author)+L"   "+item.description;
            const auto row=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(value.c_str()));
            if (item.id==keep) selected=row;
            if (row<0 || SendMessageW(list,LB_SETITEMDATA,row,static_cast<LPARAM>(i))==LB_ERR) {
                SendMessageW(list,LB_RESETCONTENT,0,0);
                setMessage(L"Could not display the list. Try refreshing.",true);
                break;
            }
        }
        SendMessageW(list,LB_SETCURSEL,selected,0);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        InvalidateRect(list,nullptr,TRUE);
        refreshEnabled();
        invalidate();
    }
    void showStore(std::string_view keep={}) {
        storeOpen_=true;
        layout();
        filterStore(keep);
        if (GetForegroundWindow()==hwnd_) SetFocus(control(kStoreSearch));
        const auto skipped=store_.skipped;
        setMessage(skipped ? std::to_wstring(skipped)+L" invalid or duplicate listings skipped." :
            L"Only the selected file is downloaded. Imports start disabled.");
    }
    void showStoreListing(const bp::store::Assessment& target) {
        const auto* listing=store_.find(target);
        // The live listing may have changed names or moved on to a new
        // revision. Use its current metadata and its own assessment only.
        const auto name=listing ? listing->name : std::wstring(target.name);
        SendMessageW(control(kStoreKind),CB_SETCURSEL,0,0);
        SetWindowTextW(control(kStoreSearch),name.substr(0,128).c_str());
        showStore(listing ? listing->id : std::string{});
        const auto* selected=storeSelection();
        if (!selected || selected!=listing) {
            SendMessageW(control(kStoreList),LB_SETCURSEL,static_cast<WPARAM>(-1),0);
            refreshEnabled();
            setMessage(L"That listing is no longer available. Refresh or search for a different add-on.",true);
        } else if (selected->result==bp::store::Result::unknown) {
            setMessage(L"This revision is untested. Review it before installing.");
        }
    }
    void loadStore(const bp::store::Assessment* target=nullptr) {
        if (busy_ || closing_ || updateRestarting_ || page_!=kDiscover) return;
        cancelLinks_.store(false);
        loadingStore_=true;
        startJob(ResultKind::Store,L"Loading the BetterDiscord catalog...",[this,target](Result& result) {
            result.storeTarget=target;
            bp::linked_css::Download fetch(cancelLinks_);
            result.store=bp::store::parse(fetch(bp::store::endpoint,bp::store::maxListBytes));
        });
    }
    void downloadListing() {
        const auto* selected=storeSelection();
        if (!selected || busy_ || closing_ || updateRestarting_ || page_!=kDiscover) return;
        cancelLinks_.store(false);
        loadingStore_=true;
        startJob(ResultKind::StoreFile,L"Downloading the selected file from GitHub...",
            [this,entry=*selected,layers=theme_.layers](Result& result) {
                bp::linked_css::Download fetch(cancelLinks_);
                auto review=bp::store::review(workspace_,entry,layers,
                    [&](const auto& link,size_t limit){ return fetch(link,limit); });
                result.addons=std::make_shared<bp::addon_import::Review>(std::move(review));
            });
    }
    // File picker and drag-and-drop use the same review. A ZIP needs its
    // own contents browser, so never unpack it as a member of a batch.
    void reviewStoreFiles(bp::addon_import::Paths files) {
        if (files.empty() || busy_ || closing_ || updateRestarting_ || page_!=kDiscover) return;
        if (std::any_of(files.begin(),files.end(),[](const auto& file) {
                return !_wcsicmp(file.extension().c_str(),L".zip");
            })) {
            if (files.size()!=1) setMessage(L"Choose one ZIP at a time to review its contents.",true);
            else installScript(files.front());
            return;
        }
        reviewAddons(std::move(files));
    }
    void presentLibraries(bp::local_libraries::Found found) {
        if (page_!=kDiscover || storeOpen_) return;
        const auto list=control(kStoreSources);
        SendMessageW(list,CB_RESETCONTENT,0,0);
        for (const auto& source:found.sources) {
            if (SendMessageW(list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(source.name.c_str()))<0) {
                SendMessageW(list,CB_RESETCONTENT,0,0);
                found.sources.clear();
                found.incomplete=true;
                break;
            }
        }
        libraries_=std::move(found);
        const bool empty=libraries_.sources.empty();
        if (!empty) SendMessageW(list,CB_SETCURSEL,0,0);
        SetWindowTextW(control(kStoreLocal),empty ? L"Find on this PC" : L"Scan again");
        layout();
        if (!empty && GetForegroundWindow()==hwnd_) SetFocus(list);
        if (libraries_.incomplete) setMessage(L"Some items could not be listed. Choose files to review them directly.",true);
        else if (empty) setMessage(L"No local BetterDiscord or Vencord files found. You can still choose files below.");
        else setMessage(L"Select a library to review. Nothing has been imported.");
    }
    void matchVencord(bp::fs::path file={}) {
        if (file.empty()) {
            const auto paths=chooseAddons(L"Choose Vencord settings or a backup to find enabled plugins",
                L"Vencord settings or backup\0*.json\0\0",false);
            if (paths.size()!=1) return;
            file=paths.front();
        }
        if (busy_ || page_!=kDiscover || storeOpen_ || closing_ || updateRestarting_) return;
        readingAddons_=matchingBackup_=true;
        cancelLinks_.store(false);
        startJob(ResultKind::ReadAddons,L"Matching names to the verified Vencord source...",
            [this,file=std::move(file),installed=pluginList_](Result& result) {
                bp::local_libraries::validate({file});
                const auto names=bp::vencord_library::enabled(file);
                // Always request the same pinned archive. No names or settings leave this PC.
                auto catalog=bp::repository::browse(model_,cancelLinks_,[this](const auto& source,size_t limit) {
                    return bp::linked_css::Download(cancelLinks_)(source,limit);
                });
                result.addons=std::make_shared<bp::addon_import::Review>(
                    bp::vencord_library::review(names,std::move(catalog),installed));
            });
    }
    void reviewLibrary() {
        const auto index=SendMessageW(control(kStoreSources),CB_GETCURSEL,0,0);
        if (index<0 || static_cast<size_t>(index)>=libraries_.sources.size()) return;
        const auto& selected=libraries_.sources[static_cast<size_t>(index)];
        if (selected.kind==bp::local_libraries::Kind::enabled) {
            matchVencord(selected.files.front());
            return;
        }
        readingAddons_=true;
        startJob(ResultKind::ReadAddons,L"Checking local files...",
            [workspace=workspace_,source=selected,layers=theme_.layers,plugins=pluginList_](Result& result) {
                using bp::local_libraries::Kind;
                const auto& files=source.files;
                bp::local_libraries::validate(files);
                if (source.kind==Kind::quickCss) {
                    result.folderTheme=bp::theme_source::read(files.front());
                    result.toLibrary=false;
                } else result.addons=std::make_shared<bp::addon_import::Review>(source.kind==Kind::preferences ?
                    bp::plugin_preferences::inspect(workspace,files,plugins) : bp::addon_import::inspect(workspace,files,layers));
            });
    }
    void storeCommand(int id,int notification) {
        if (page_!=kDiscover || closing_ || !storeControls_) return;
        if (matchingBackup_) {
            if (id==kStoreBackup && notification==BN_CLICKED) {
                cancelLinks_.store(true);
                setMessage(L"Cancelling...");
                refreshEnabled();
            }
            return;
        }
        if (loadingStore_) {
            if (notification==BN_CLICKED && (id==(storeOpen_?kStoreRefresh:kStoreBrowse))) {
                cancelLinks_.store(true);
                setMessage(L"Cancelling download...");
                refreshEnabled();
            }
            return;
        }
        if (busy_ || updateRestarting_) return;
        if (!storeOpen_) {
            if (notification!=BN_CLICKED) return;
            if (id==kStoreBrowse) {
                if (store_.entries.empty()) loadStore();
                else showStore();
            } else if (id==kStoreFiles) {
                reviewStoreFiles(chooseAddons(L"Choose plugins or themes",
                    L"Plugins and themes\0*.plugin.js;*.css;*.zip;*.ts;*.tsx;index.jsx;index.js\0BetterDiscord plugins\0*.plugin.js\0Vencord plugins\0*.ts;*.tsx;index.jsx;index.js\0CSS themes\0*.css\0ZIP archives\0*.zip\0\0",true));
            } else if (id==kStoreBackup) {
                matchVencord();
            } else if (id==kStoreLocal) {
                readingAddons_=true;
                startJob(ResultKind::LocalScan,L"Looking for local add-ons...",[](Result& result) {
                    result.libraries=bp::local_libraries::scan(bp::local_libraries::installed());
                });
            } else if (id==kStoreLocalReview) {
                reviewLibrary();
            } else if (id==kStorePreferences) {
                choosePreferences();
            } else if (id==kStoreFolder) {
                chooseAddonFolder();
            } else if (id==kStoreVencord) {
                page_=2;
                layout();
                refreshPlugins();
                browseRepository();
            }
            return;
        }
        if (id==kStoreBack && notification==BN_CLICKED) {
            storeOpen_=false;
            layout();
            setMessage(L"");
            if (GetForegroundWindow()==hwnd_) SetFocus(control(kStoreBrowse));
        } else if (id==kStoreRefresh && notification==BN_CLICKED) loadStore();
        else if (id==kStoreReview && notification==BN_CLICKED) downloadListing();
        else if ((id==kStoreSearch && notification==EN_CHANGE) ||
                 (id==kStoreKind && notification==CBN_SELCHANGE)) filterStore();
        else if (id==kStoreList && notification==LBN_SELCHANGE) {
            refreshEnabled();
            invalidate();
        }
    }
    bool storeKey(HWND focus,WPARAM key,bool ctrl,bool repeat) {
        if (matchingBackup_ && key==VK_ESCAPE && !ctrl) {
            if (!repeat) storeCommand(kStoreBackup,BN_CLICKED);
            return true;
        }
        if (loadingStore_ && key==VK_ESCAPE && !ctrl) {
            if (!repeat) storeCommand(storeOpen_?kStoreRefresh:kStoreBrowse,BN_CLICKED);
            return true;
        }
        if (!storeOpen_ && focus==control(kStoreSources) && !ctrl && key==VK_RETURN &&
            !SendMessageW(focus,CB_GETDROPPEDSTATE,0,0)) {
            if (!repeat) storeCommand(kStoreLocalReview,BN_CLICKED);
            return true;
        }
        if (!storeOpen_ || busy_ || SendMessageW(control(kStoreKind),CB_GETDROPPEDSTATE,0,0)) return false;
        const auto search=control(kStoreSearch),list=control(kStoreList);
        if (ctrl && key=='F') {
            SetFocus(search);
            SendMessageW(search,EM_SETSEL,0,-1);
        } else if (!ctrl && key==VK_ESCAPE) {
            if (!repeat) {
                if (GetWindowTextLengthW(search)) { SetWindowTextW(search,L""); SetFocus(search); }
                else storeCommand(kStoreBack,BN_CLICKED);
            }
        } else if (!ctrl && key==VK_RETURN && focus==list) {
            if (!repeat) downloadListing();
        } else if (!ctrl && focus==search && (key==VK_DOWN || key==VK_RETURN)) {
            if (storeSelection()) SetFocus(list);
        } else return false;
        return true;
    }
    void drawStore(const DRAWITEMSTRUCT& item,bool selected,bool focus) {
        auto bounds=item.rcItem;
        fillRect(item.hDC,bounds,selected ? palette_.selected : palette_.control);
        if (item.itemID==static_cast<UINT>(-1)) return;
        const auto* row=storeEntry(item.itemID);
        if (!row) return;
        auto name=bounds,detail=bounds,kind=bounds;
        name.left+=scale(14);
        name.right-=scale(176);
        name.bottom=name.top+scale(29);
        detail.left=name.left;
        detail.right-=scale(14);
        detail.top+=scale(23);
        const int inset=std::max(0,static_cast<int>(bounds.bottom-bounds.top)-scale(52))/2;
        OffsetRect(&name,0,inset);
        detail.top+=inset;
        kind.top+=inset;
        kind.left=name.right;
        kind.right=detail.right;
        kind.bottom=name.bottom;
        text(item.hDC,row->name+(row->author.empty()?L"":L"    ·    "+row->author),name,strong_,selected?palette_.accent:palette_.text);
        text(item.hDC,row->description,detail,small_,palette_.muted);
        text(item.hDC,std::wstring(row->theme?L"Theme · ":L"Plugin · ")+bp::store::resultLabel(row->result),kind,small_,palette_.secondary,
            DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        if (focus) DrawFocusRect(item.hDC,&bounds);
    }
    void paintStore(HDC dc,int left,int content) {
        if (!storeOpen_) {
            const int gap=16,width=(content-gap)/2;
            const auto tile=[&](int x,int w,const wchar_t* title,const wchar_t* line,const wchar_t* source) {
                roundedRect(dc,rect(x,119,w,200),palette_.card,palette_.border,scale(20));
                text(dc,title,rect(x+20,137,w-40,27),section_,palette_.text);
                text(dc,line,rect(x+20,171,w-40,42),body_,palette_.muted,
                    DT_LEFT|DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
                text(dc,source,rect(x+20,217,w-40,21),small_,palette_.secondary);
            };
            tile(left,width,L"BetterDiscord",L"Find plugins and themes by name, author or test result.",
                L"BetterDiscord community catalog");
            tile(left+width+gap,content-width-gap,L"Vencord",L"Browse originals or match enabled plugins from your settings backup.",
                L"Verified source from GitHub");
            roundedRect(dc,rect(left,335,content,166),palette_.card,palette_.border,scale(20));
            text(dc,L"From your computer",rect(left+20,352,content-220,28),section_,palette_.text);
            if (libraries_.sources.empty()) {
                label(dc,L"Find your BetterDiscord and Vencord add-ons, settings and CSS.",left+20,384,content-40);
                label(dc,L"Or choose files below. You can drop a plugin, theme or ZIP here.",left+20,406,content-40,22);
            }
            return;
        }
        const int detailTop=storeActionsTop()-85;
        const auto* item=storeSelection();
        if (!item) {
            label(dc,L"No matches. Try a different name or choose All add-ons.",left,detailTop,content);
            return;
        }
        const auto count=std::to_wstring(SendMessageW(control(kStoreList),LB_GETCOUNT,0,0));
        const auto version=item->version.empty()?std::wstring{}:L"   ·   v"+item->version;
        label(dc,item->file+version,left,detailTop,content-132,24,true,palette_.text);
        text(dc,count+L" found",rect(left+content-130,detailTop,130,24),small_,palette_.muted,
             DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        const auto link=bp::store::source(*item);
        if (link) {
            const auto revision=link->path.find('/',link->path.find('/',1)+1);
            const auto origin=link->path.substr(1,revision-1)+" @ "+link->path.substr(revision+1,10);
            auto line=bp::store::editorNote(item->panel,item->off,item->on);
            if (!line.empty()) line+=L"   ·   ";
            text(dc,line+L"GitHub   ·   "+bp::wide(origin),rect(left,detailTop+26,content,22),small_,palette_.muted);
        }
        text(dc,bp::store::resultNote(item->result),
             rect(left,detailTop+51,content,22),small_,palette_.muted);
    }
