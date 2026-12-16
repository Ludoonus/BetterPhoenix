// SPDX-License-Identifier: Apache-2.0
    bp::addon_import::Paths chooseAddons(const wchar_t* title,const wchar_t* filter,bool multiple) {
        std::vector<wchar_t> files(65536);
        OPENFILENAMEW picker{};
        picker.lStructSize=sizeof(picker);
        picker.hwndOwner=hwnd_;
        picker.lpstrTitle=title;
        picker.lpstrFilter=filter;
        picker.lpstrFile=files.data();
        picker.nMaxFile=static_cast<DWORD>(files.size());
        picker.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER|OFN_DONTADDTORECENT|
                     (multiple ? OFN_ALLOWMULTISELECT : 0);
        if (!GetOpenFileNameW(&picker)) {
            const auto error=CommDlgExtendedError();
            if (error) setMessage(error==FNERR_BUFFERTOOSMALL ? L"Select fewer files at once." : L"Could not open the file picker.",true);
            return {};
        }
        return bp::addon_import::chosenFiles({files.data(),files.size()});
    }
    void chooseAddonFolder() {
        using Microsoft::WRL::ComPtr;
        ComPtr<IFileOpenDialog> picker;
        if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))) ||
            FAILED(picker->SetOptions(FOS_PICKFOLDERS|FOS_PATHMUSTEXIST|FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_DONTADDTORECENT))) {
            setMessage(L"Drop a BetterDiscord folder or a Vencord userplugins folder here.",true);
            return;
        }
        picker->SetTitle(page_==kDiscover ? L"Choose a BetterDiscord, Vencord or theme folder" :
            L"Choose a BetterDiscord, Vencord userplugins or themes folder");
        picker->SetOkButtonLabel(L"Review add-ons");
        wchar_t profile[MAX_PATH]{};
        const auto length=GetEnvironmentVariableW(L"APPDATA",profile,MAX_PATH);
        if (length && length<MAX_PATH) {
            ComPtr<IShellItem> folder;
            const auto path=bp::fs::path(profile)/L"BetterDiscord";
            if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&folder))))
                picker->SetDefaultFolder(folder.Get());
        }
        const auto result=picker->Show(hwnd_);
        if (result==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return;
        ComPtr<IShellItem> item;
        PWSTR path=nullptr;
        if (FAILED(result) || FAILED(picker->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
            setMessage(L"Choose a local folder or drop it here.",true);
            return;
        }
        const bp::fs::path selected(path);
        CoTaskMemFree(path);
        if (page_==kDiscover && repositoryFolder(selected)) installScript(selected);
        else reviewAddons({selected},page_==kDiscover);
    }
    void choosePreferences(bp::addon_import::Paths files={}) {
        if (busy_ || page_!=kDiscover || storeOpen_ || updateRestarting_) return;
        if (files.empty()) files=chooseAddons(L"Choose plugin settings or a Vencord backup",
            L"BetterDiscord or Vencord settings\0*.json\0BetterDiscord plugin settings\0*.config.json\0\0",true);
        if (files.empty() || busy_ || page_!=kDiscover || storeOpen_ || updateRestarting_) return;
        readingAddons_=true;
        startJob(ResultKind::ReadAddons,L"Matching settings to installed plugins...",
            [workspace=workspace_,files=std::move(files),plugins=pluginList_](Result& result) {
                result.addons=std::make_shared<bp::addon_import::Review>(
                    bp::plugin_preferences::inspect(workspace,files,plugins));
            });
    }
    bool reviewingVencord() const {
        return importReview_ && !importReview_->empty() && importReview_->front().vencord.has_value();
    }
    bool reviewingPreferences() const {
        return importReview_ && !importReview_->empty() && importReview_->front().settingsSource;
    }
    void reviewAddons(bp::addon_import::Paths inputs,bool allowThemeFolder=false) {
        if (busy_ || inputs.empty() || updateRestarting_) return;
        readingAddons_=true;
        const bool library=page_!=5;
        startJob(ResultKind::ReadAddons,L"Checking local files...",
            [workspace=workspace_,inputs=std::move(inputs),layers=theme_.layers,allowThemeFolder,library](Result& result) {
                const auto files=bp::addon_import::collect(inputs,allowThemeFolder);
                if (files.empty()) {
                    // Preserve single-theme folder previews, including Quick CSS.
                    result.folderTheme=bp::theme_source::read(inputs.front());
                    result.toLibrary=library;
                } else result.addons=std::make_shared<bp::addon_import::Review>(bp::addon_import::inspect(workspace,files,layers));
            });
    }
    bool needsImportedModules() const {
        return importReview_ && std::any_of(importReview_->begin(),importReview_->end(),
            [](const auto& row){ return row.needsModules; });
    }
    void retryImportedModules() {
        if (gettingModules_) {
            cancelLinks_.store(true);
            refreshEnabled();
            return;
        }
        if (busy_ || closing_ || updateRestarting_ || !needsImportedModules()) return;
        cancelLinks_.store(false);
        gettingModules_=true;
        readingAddons_=true;
        startJob(ResultKind::ReadAddons,L"Checking Vencord files...",[this,previous=importReview_](Result& result) {
            prepareVencordFiles();
            if (cancelLinks_.load()) return;
            bp::addon_import::Paths paths;
            for (const auto& item:*previous) paths.push_back(item.file);
            result.addons=std::make_shared<bp::addon_import::Review>(
                bp::addon_import::inspect(workspace_,paths,{},previous.get()));
        });
    }
    void layoutImport(int left,int content) {
        if (!importControls_) return;
        const bool visible=importReview_!=nullptr;
        for (int id=kImportList;id<=kImportCommit;++id) show(id,visible);
        show(kImportSource,needsImportedModules());
        if (!visible) return;
        move(kImportList,left,123,content,height_-335);
        move(kImportAll,left,height_-190,100,36);
        move(kImportNone,left+110,height_-190,84,36);
        move(kImportSource,left+content-166,height_-190,166,36);
        move(kImportCancel,width_-284,height_-60,92,36);
        move(kImportCommit,width_-182,height_-60,150,36);
    }
    void openImport(std::shared_ptr<bp::addon_import::Review> review) {
        if (!importControls_) {
            add(L"LISTBOX",L"Select items to import",LBS_NOTIFY|LBS_HASSTRINGS|LBS_MULTIPLESEL|LBS_OWNERDRAWFIXED|
                LBS_NOINTEGRALHEIGHT|WS_VSCROLL,kImportList,WS_EX_CLIENTEDGE);
            button(L"Select all",kImportAll);
            button(L"Clear",kImportNone);
            button(L"Cancel",kImportCancel);
            button(L"Import",kImportCommit);
            button(L"Get Vencord files",kImportSource);
            SendMessageW(control(kImportSource),WM_SETFONT,reinterpret_cast<WPARAM>(body_),TRUE);
            for (int id=kImportList;id<=kImportCommit;++id)
                SendMessageW(control(id),WM_SETFONT,reinterpret_cast<WPARAM>(body_),TRUE);
            SendMessageW(control(kImportList),LB_SETITEMHEIGHT,0,scale(51));
            importControls_=true;
        }
        closeOptions();
        if (archive_) showArchive(nullptr);
        closeReport();
        const auto list=control(kImportList);
        const bool retry=importReview_ && importReview_->size()==review->size();
        std::vector<bool> selected;
        const auto top=retry ? SendMessageW(list,LB_GETTOPINDEX,0,0) : 0;
        const auto caret=retry ? SendMessageW(list,LB_GETCARETINDEX,0,0) : 0;
        if (retry) {
            for (size_t i=0;i<review->size();++i)
                selected.push_back((*importReview_)[i].needsModules || SendMessageW(list,LB_GETSEL,i,0)>0);
        } else importPage_=page_;
        page_=2;
        importReview_=std::move(review);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        for (const auto& item:*importReview_) {
            auto label=item.name+L"   ·   "+item.type()+L"   ·   "+item.subtitle();
            if (!item.ready()) label+=L"   ·   "+item.issue;
            else if (item.vencord) label+=L"   ·   "+item.vencord->label;
            if (item.settings) label+=L"   ·   "+std::to_wstring(item.settings->count)+L" to import";
            const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            if (index<0) {
                closeImport();
                throw std::runtime_error("Could not prepare the add-on list.");
            }
        }
        if (retry) {
            for (size_t i=0;i<selected.size();++i)
                if (selected[i] && (*importReview_)[i].ready()) SendMessageW(list,LB_SETSEL,TRUE,i);
        }
        SendMessageW(list,LB_SETCARETINDEX,caret,FALSE);
        if (retry) SendMessageW(list,LB_SETTOPINDEX,top,0);
        selectImports(retry ? kImportList : reviewingVencord() ? 0 : kImportAll);
        if (retry) setMessage(L"Vencord files verified. Review the list before importing.");
        layout();
        SetFocus(list);
    }
    void closeImport() {
        if (!importReview_) return;
        if (gettingModules_) { cancelLinks_.store(true); readingAddons_=false; }
        importReview_.reset();
        importSelection_={};
        importError_.clear();
        SendMessageW(control(kImportList),LB_RESETCONTENT,0,0);
        page_=importPage_;
        layout();
        if (page_==2) refreshPlugins();
        if (page_==kDiscover && GetForegroundWindow()==hwnd_)
            SetFocus(control(storeOpen_ ? kStoreList : kStoreBrowse));
        setMessage(L"");
    }
    void selectImports(int action) {
        if (!importReview_ || busy_) return;
        const auto list=control(kImportList);
        importSelection_={};
        importError_.clear();
        const auto caret=SendMessageW(list,LB_GETCARETINDEX,0,0);
        const auto top=SendMessageW(list,LB_GETTOPINDEX,0,0);
        size_t ready=0,blocked=0;
        bool profiles=false;
        const auto current=static_cast<size_t>(caret);
        const auto* choice=action==kImportList && current<importReview_->size() &&
            (*importReview_)[current].chooseProfile && SendMessageW(list,LB_GETSEL,current,0)>0 ?
            (*importReview_)[current].settings.get() : nullptr;
        for (size_t i=0;i<importReview_->size();++i) {
            const auto& item=(*importReview_)[i];
            if (item.ready()) ++ready;
            const bool was=SendMessageW(list,LB_GETSEL,i,0)>0;
            const bool recommended=action==0 && item.vencord && item.vencord->passed;
            // A bulk action cannot decide which account a backup belongs
            // to. Selecting a profile replaces just that plugin's selection.
            if (item.ready() && item.chooseProfile) profiles=true;
            const bool selectAll=action==kImportAll && (!item.chooseProfile || was);
            const bool changed=choice && item.settings && i!=current && choice->plugin==item.settings->plugin;
            const bool selected=item.ready() && (recommended || selectAll || (action==kImportList && was && !changed));
            if (was!=selected) SendMessageW(list,LB_SETSEL,selected,i);
            if (!selected) continue;
            if (item.vencord) {
                if (!item.vencord->passed) ++blocked;
                importSelection_.archive=item.vencord->source;
                importSelection_.entries.push_back({item.vencord->index,item.name});
                importSelection_.scriptRows.push_back(i);
            } else if (item.settings) importSelection_.settings.push_back(item.settings);
            else if (item.theme) importSelection_.themes.push_back(item.theme);
            else {
                importSelection_.scripts.push_back(item.script);
                importSelection_.scriptRows.push_back(i);
            }
        }
        if (SendMessageW(list,LB_GETCARETINDEX,0,0)!=caret) SendMessageW(list,LB_SETCARETINDEX,caret,FALSE);
        if (SendMessageW(list,LB_GETTOPINDEX,0,0)!=top) SendMessageW(list,LB_SETTOPINDEX,top,0);
        try { if (!importSelection_.themes.empty()) importSelection_.append(theme_.layers); }
        catch (const std::exception& error) { importError_=bp::wide(error.what()); }
        const auto count=importSelection_.size();
        SetWindowTextW(control(kImportCommit),count ? (L"Import "+std::to_wstring(count)).c_str() : L"Import");
        if (!importError_.empty()) setMessage(importError_,true);
        else if (blocked) setMessage(std::to_wstring(blocked)+(blocked==1 ?
            L" selected plugin failed its startup test." : L" selected plugins failed their startup tests."),true);
        else if (reviewingVencord()) setMessage(ready ? L"Click a row or press Space to change your selection." : L"No new plugins to install.");
        else if (profiles) setMessage(L"Choose one profile per plugin. Select all keeps your profile choices.");
        else if (reviewingPreferences()) setMessage(ready ? L"Only import backups you trust. Plugins stay off." : L"No new settings to import.");
        else setMessage(ready ? L"Original files stay in place." : L"No new add-ons to import.");
        refreshEnabled();
        invalidate();
    }
    void commitImport() {
        if (busy_ || !importReview_) return;
        selectImports(kImportList);
        if (!importSelection_.size() || !importError_.empty()) return;
        installingAddons_=true;
        if (reviewingVencord()) {
            startJob(ResultKind::InstallAddons,L"Installing the selected Vencord plugins...",
                [workspace=workspace_,archive=importSelection_.archive,choices=importSelection_.entries](Result& result) {
                    bp::PluginHost installer(workspace);
                    result.installErrors=installer.installReviewed(*archive,choices);
                });
            return;
        }
        if (reviewingPreferences()) {
            startJob(ResultKind::InstallAddons,L"Importing plugin settings...",
                [workspace=workspace_,selection=importSelection_.settings,plugins=pluginList_](Result&) {
                    bp::plugin_preferences::apply(workspace,selection,plugins);
                });
            return;
        }
        startJob(ResultKind::InstallAddons,L"Importing selected add-ons...",
            [workspace=workspace_,scripts=importSelection_.scripts](Result& result) {
                bp::PluginHost installer(workspace);
                result.installErrors=installer.installReviewed(scripts);
            });
    }
    void finishImport(const std::vector<std::wstring>& errors) {
        if (reviewingPreferences()) {
            const auto id=importSelection_.settings.front()->plugin;
            const auto count=importSelection_.settings.size();
            importPage_=2;
            SetWindowTextW(control(kPluginSearch),L"");
            closeImport();
            refreshPlugins(id,true);
            SetFocus(control(kPluginList));
            setMessage(count==1 ? L"Settings imported. The plugin is still off." :
                L"Settings imported for "+std::to_wstring(count)+L" plugins. They are still off.");
            return;
        }
        const bool vencord=reviewingVencord();
        const auto themes=importSelection_.themes.size();
        const auto selected=importSelection_.size();
        size_t failed=0;
        std::wstring firstError,firstPlugin;
        for (size_t i=0;i<errors.size();++i) {
            const auto& row=(*importReview_)[importSelection_.scriptRows[i]];
            if (!errors[i].empty()) {
                if (!failed++) firstError=row.file.filename().wstring()+L" — "+errors[i];
            } else if (firstPlugin.empty()) firstPlugin=row.name;
        }
        const auto firstTheme=theme_.layers.size();
        auto layers=importSelection_.append(theme_.layers);
        importPage_=themes ? kThemes : 2;
        closeImport();
        if (themes) changeLayers(std::move(layers),firstTheme);
        if (!firstPlugin.empty()) {
            SetWindowTextW(control(kPluginSearch),L"");
            refreshPlugins(firstPlugin,themes!=0);
        }
        SetFocus(control(themes ? kLayerList : kPluginList));
        if (failed) setMessage(std::to_wstring(failed)+L" skipped. "+firstError,true);
        else setMessage(std::to_wstring(selected)+L" imported. "+
            (themes ? L"Save and apply to keep your themes." : vencord ? L"Plugins are off. Import settings from Discover." : L"Choose a plugin to enable it."));
    }
    void drawImport(const DRAWITEMSTRUCT& item,bool selected,bool focused) {
        const auto bounds=item.rcItem;
        fillRect(item.hDC,bounds,selected ? palette_.selected : palette_.control);
        if (!importReview_ || item.itemID>=importReview_->size()) return;
        const auto& row=(*importReview_)[item.itemID];
        const bool ready=row.ready();
        RECT box{bounds.left+scale(15),bounds.top+scale(16),bounds.left+scale(34),bounds.top+scale(35)};
        if (ready) {
            roundedRect(item.hDC,box,selected ? palette_.accent : palette_.card,selected ? palette_.accent : palette_.muted,scale(5));
            if (selected) text(item.hDC,L"✓",box,strong_,palette_.onAccent,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        }
        RECT name=bounds,kind=bounds,detail=bounds;
        name.left+=scale(48);
        name.right-=scale(188);
        name.bottom=name.top+scale(29);
        detail.left=name.left;
        detail.right=name.right;
        detail.top+=scale(24);
        kind.right-=scale(16);
        kind.left=name.right+scale(8);
        text(item.hDC,row.name,name,strong_,ready?palette_.text:palette_.muted);
        text(item.hDC,row.subtitle(),detail,small_,palette_.muted);
        const auto summary=row.settings ? std::to_wstring(row.settings->count)+(row.settings->count==1 ? L" setting" : L" settings") :
            ready ? (row.vencord ? row.vencord->label : std::wstring(row.type())) : row.issue;
        const auto ink=!ready ? palette_.muted : row.vencord ? (row.vencord->passed ? palette_.secondary : palette_.accent) :
            row.theme ? palette_.secondary : palette_.accent;
        text(item.hDC,summary,kind,small_,ink,
             DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        if (focused) DrawFocusRect(item.hDC,&bounds);
    }
    void paintImport(HDC dc,int left,int content) {
        const auto plugins=importSelection_.scripts.size()+importSelection_.entries.size(), themes=importSelection_.themes.size();
        const auto summary=reviewingPreferences() || reviewingVencord() ?
            std::to_wstring(importSelection_.size())+L" selected" :
            std::to_wstring(plugins)+(plugins==1 ? L" plugin" : L" plugins")+L"   ·   "+
            std::to_wstring(themes)+(themes==1 ? L" theme" : L" themes");
        const bool pending=needsImportedModules();
        const int available=content-209-(pending ? 178 : 0);
        if (available>=160) text(dc,summary,rect(left+209,height_-190,available,36),strong_,palette_.text,
            DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
        const auto index=static_cast<size_t>(SendMessageW(control(kImportList),LB_GETCARETINDEX,0,0));
        if (index<importReview_->size()) {
            const auto& row=(*importReview_)[index];
            label(dc,row.details(),left,height_-140,content,23);
        }
        label(dc,pending ? L"Download shared Vencord files from GitHub once. Plugins stay off." :
            reviewingVencord() ? L"New plugins start disabled. Use Import settings to bring over your preferences." :
            reviewingPreferences() ? L"Existing values stay in place. Your plugins stay off." :
            L"New add-ons start disabled. Use Save and apply to keep themes.",left,height_-114,content,23);
    }
