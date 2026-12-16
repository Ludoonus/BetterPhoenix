// SPDX-License-Identifier: Apache-2.0
// Included from ui_tests.cpp after the isolated desktop helpers.
void verifyRepositoryInput(const fs::path& folder) {
    const auto data=folder/L"catalog verification";
    require(fs::create_directory(data),"Expected a fresh catalog fixture");
    Model model(data);
    const auto original=pluginBytes(folder/L"Vencord.zip");
    require(repository::verified(original),"Expected the pinned Vencord source ZIP");
    auto changed=original;
    changed[changed.size()/2]^=1;
    require(!repository::verified(changed) && !repository::verified(std::string_view(original).substr(1)),
            "Altered source or changed length was accepted");
    std::atomic<bool> cancel{false};
    const auto reject=[&](auto&& fetch) {
        bool failed=false;
        try { (void)repository::browse(model,cancel,fetch); }
        catch (const std::runtime_error&) { failed=true; }
        require(failed && model.repositoryCache(repository::size).empty(),"Unverified or cancelled data reached the cache");
    };
    reject([&](auto&,size_t) { return changed; });
    reject([&](auto&,size_t) { cancel=true; return original; });
    cancel=false;
    require(model.cacheRepository(changed),"Could not seed a corrupt cache");
    unsigned calls=0;
    const auto open=[&] {
        return repository::browse(model,cancel,[&](const linked_css::Link& link,size_t limit) {
            require(++calls==1 && link.url()==repository::source.url() && limit==original.size(),
                    "Source request on cache hit, or unexpected origin or limit");
            return original;
        });
    };
    auto first=open();
    require(!first.fromCache && first.saved && first.details.size()==168 &&
            first.archive->bytes()==original,"A corrupt cache was not replaced with the checked source");
    for (const auto& item:first.details)
        require(!item.name.empty() && !item.description.empty(),"Static upstream description missing");
    require(first.details.size()==std::size(repository::assessments),"Missing source assessments");
    for (size_t i=0;i<first.details.size();++i) {
        const auto& status=first.details[i].assessment;
        unsigned reasons=0;
        for (unsigned index=11;index<18;++index) reasons+=status.matches(index);
        if (status.matches(18))
            require(!status.matches(7) && status.passed() && !status.blocked(),"Registration alone counted as a draft action");
        require(reasons<=1 && (!reasons || status.blocked()),"Only blocked entries may have a missing connection");
        require(status.status!=repository::Status::unknown && status.folder==first.archive->entries()[i].label &&
                *status.label() && *status.summary(),"Wrong runtime result for this source");
    }
    require(repository::assessmentFor("unlisted-source").status==repository::Status::unknown,
            "An untested entry inherited another plugin's result");
    const auto second=open();
    require(second.fromCache && calls==1 && second.details.size()==168,"Offline catalog did not use the verified copy");
    require(model.cacheRepository(changed) && first.archive->bytes()==original && second.archive->bytes()==original,
            "Changing a cache file should not alter a catalog that is already open");
    const auto computed=repository::describe("export default definePlugin({\n    name: run(),\n    description: 'foo'+action()\n});","fallback");
    require(computed.name==L"fallback" && computed.description.empty(),"Computed fields were read as literal metadata");
    std::puts("PASS Vencord source integrity, cancellation, cache recovery, offline reuse and 168 static descriptions");
}

void openRepository(OwnedApp& app,const fs::path& exe,bool offline) {
    require(IsWindowVisible(control(app,836)) && text(control(app,836))==L"Browse Vencord",
            "Missing native source browser");
    click(app,836);
    wait(app,[&] { return IsWindowVisible(control(app,826)) ||
                         (IsWindowEnabled(control(app,836)) && text(control(app,836))==L"Browse Vencord"); },
         "Source browser did not finish",20000);
    if (!IsWindowVisible(control(app,826)))
        throw std::runtime_error("Could not open Vencord source. "+utf8(text(control(app,700))));
    require(send(control(app,810),LB_GETCOUNT)==168 && workers(app,exe).empty(),
            "Browsing the original repository must not start workers");
    require((text(control(app,700)).find(L"copy on this PC")!=std::wstring::npos)==offline,
            "Wrong source for native catalog");
    const auto query=[&](const wchar_t* value) {
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(value));
        return send(control(app,810),LB_GETCOUNT);
    };
    const auto search=control(app,813),list=control(app,810);
    const auto filter=control(app,838);
    require(IsWindowVisible(filter) && send(filter,CB_GETCOUNT)==19 && send(filter,CB_GETCURSEL)==0,
            "Startup filter must open on the complete catalog");
    const auto selectFilter=[&](unsigned index) {
        require(send(filter,CB_SETCURSEL,index)==index,"Could not select a startup filter");
        send(app.window,WM_COMMAND,MAKEWPARAM(838,CBN_SELCHANGE),reinterpret_cast<LPARAM>(filter));
    };
    for (const unsigned index : {1u,2u,3u,5u,6u,7u,8u,9u,10u,11u,12u,13u,14u,15u,16u,17u,18u,4u}) {
        selectFilter(index);
        const auto count=std::count_if(std::begin(repository::assessments),std::end(repository::assessments),
            [index](const auto& item) { return item.matches(index); });
        require(send(list,LB_GETCOUNT)==count && (count!=0)==!!IsWindowEnabled(control(app,826)) &&
                workers(app,exe).empty(),"Startup filter count, disabled state or isolation");
    }
    require(query(L"Spotify Controls")==0 && !IsWindowEnabled(control(app,826)),
            "Blocked filter allowed a passing plugin");
    selectFilter(3);
    require(query(L"customCommands")==1 && workers(app,exe).empty(),"Missing measured command provider");
    require(query(L"Spotify Controls")==0 && !IsWindowEnabled(control(app,826)),"Command filter leaked a non-command entry");
    selectFilter(2);
    require(send(list,LB_GETCOUNT)==1 && text(search)==L"Spotify Controls" && IsWindowEnabled(control(app,826)),
            "Filter reset search or lost a matching settings entry");
    selectFilter(5);
    require(query(L"BetterRoleContext")==1 && IsWindowEnabled(control(app,826)) && workers(app,exe).empty(),
            "Missing an original settings editor for a plugin that cannot start");
    selectFilter(1);
    require(!send(list,LB_GETCOUNT) && !IsWindowEnabled(control(app,826)),
            "A settings-only result must not be promoted to a startup pass");
    selectFilter(10);
    require(!send(list,LB_GETCOUNT) && query(L"VencordToolbox")==1 && IsWindowEnabled(control(app,826)) &&
            workers(app,exe).empty(),"Missing measured title bar entry or activation while browsing");
    for (unsigned index:{1u,3u,4u,7u,8u}) {
        selectFilter(index);
        require(!send(list,LB_GETCOUNT) && !IsWindowEnabled(control(app,826)),
                "A title bar button appeared in an unrelated group");
    }
    selectFilter(9);
    require(!send(list,LB_GETCOUNT) && query(L"CallTimer")==1 && IsWindowEnabled(control(app,826)) &&
            workers(app,exe).empty(),"Missing voice status entry or activation during search");
    for (unsigned index:{1u,3u,4u,7u,8u}) {
        selectFilter(index);
        require(!send(list,LB_GETCOUNT) && !IsWindowEnabled(control(app,826)),
                "Voice-only surface leaked into unrelated results");
    }
    selectFilter(8);
    require(!send(list,LB_GETCOUNT) && query(L"WebKeybinds")==1 && IsWindowEnabled(control(app,826)) &&
        workers(app,exe).empty(),"Missing document shortcut with no implicit activation");
    for (unsigned index:{1u,3u,4u,7u}) {
        selectFilter(index);
        require(!send(list,LB_GETCOUNT) && !IsWindowEnabled(control(app,826)),
            "A shortcut listener was counted as ordinary startup, command, blocked or draft");
    }
    require(!send(list,LB_GETCOUNT) && query(L"ReplaceGoogleSearch")==1 &&
        IsWindowEnabled(control(app,826)) && workers(app,exe).empty(),"Selection menu missing from local drafts");
    require(query(L"TextReplace")==1 && IsWindowEnabled(control(app,826)) && workers(app,exe).empty(),
        "Local drafts must be discoverable without promoting an editor-only plugin");
    for (unsigned index:{1u,3u,4u}) {
        selectFilter(index);
        require(!send(list,LB_GETCOUNT) && !IsWindowEnabled(control(app,826)),
            "Local draft was counted as ordinary startup, a plugin command or a blocked plugin");
    }
    selectFilter(6);
    require(!send(list,LB_GETCOUNT) && workers(app,exe).empty(),"Partial editor filter mixed in a clean result");
    selectFilter(0);
    require(query(L"spotify")>1,"Need both title and description hits");
    const auto length=send(list,LB_GETTEXTLEN,0);
    require(length>0 && length<2048,"Expected a bounded first result");
    std::vector<wchar_t> first(static_cast<size_t>(length)+1);
    send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(first.data()));
    require(std::wstring_view(first.data()).starts_with(L"  SpotifyControls   "),"Names should rank above descriptions");
    require(std::wstring_view(first.data()).find(L"Startup passed")!=std::wstring_view::npos,
            "The accessible list name is missing the startup result");
    const auto focus=[&](HWND field) {
        GUITHREADINFO gui{sizeof(gui)};
        return GetGUIThreadInfo(GetWindowThreadProcessId(field,nullptr),&gui) && gui.hwndFocus==field;
    };
    send(search,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(12,14));
    send(search,WM_LBUTTONUP,0,MAKELPARAM(12,14));
    require(focus(search) && PostMessageW(search,WM_KEYDOWN,VK_RETURN,1),"Expected keyboard search focus");
    wait(app,[&]{ return focus(list); },"Enter with several results did not focus the list");
    require(IsWindowVisible(control(app,826)) && workers(app,exe).empty(),"A broad search installed a plugin");
    require(PostMessageW(list,WM_KEYDOWN,VK_ESCAPE,1)!=FALSE,"Could not clear search");
    wait(app,[&]{ return focus(search) && text(search).empty() && send(list,LB_GETCOUNT)==168; },
         "Escape did not clear the query and show all original entries");
    require(query(L"zero-matches-qz9827")==0 && !IsWindowEnabled(control(app,826)),
            "An empty catalog search could still install");
    require(query(L"Adds a Spotify player above")==1 && query(L"Spotify Controls")==1 &&
            text(control(app,826))==L"Install plugin" && IsWindowEnabled(control(app,826)),
            "Catalog name or description search failed");
}

// A separate mode for the real public HTTPS download. Other modes use only
// local test inputs and never need a connection to obtain the source.
void verifyRepositoryDownload(const fs::path& exe) {
    const auto folder=exe.parent_path(),data=folder/L"data";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
            fs::is_regular_file(folder/L"portable.flag") && !fs::exists(data) &&
            repository::verified(pluginBytes(folder/L"Vencord.zip")),"Expected a fresh portable test extraction");
    verifyRepositoryInput(folder);
    const auto cache=data/L".local/vencord-source.zip";
    const auto plugin=data/L"plugins/vc-SpotifyControls.vencord.js";
    OwnedApp app;
    launch(app,exe);
    require(!fs::exists(cache),"Startup unexpectedly downloaded the repository");
    openRepository(app,exe,false);
    require(pluginBytes(cache)==pluginBytes(folder/L"Vencord.zip") && !fs::exists(plugin),
            "Public download changed, or browsing installed a plugin");
    click(app,827);
    require(!fs::exists(plugin) && IsWindowVisible(control(app,836)) && !IsWindowVisible(control(app,838)) && workers(app,exe).empty(),
            "Backing out of the browser must leave plugins unchanged");
    close(app);
    launch(app,exe);
    openRepository(app,exe,true);
    require(PostMessageW(control(app,813),WM_KEYDOWN,VK_RETURN,1)!=FALSE,"Could not confirm a unique search");
    wait(app,[&]{ return !IsWindowVisible(control(app,826)) && IsWindowVisible(control(app,811)); },
         "The chosen catalog entry was not installed");
    const auto result=pluginBytes(plugin);
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),
            "Catalog install must be disabled");
    click(app,816);
    require(!fs::exists(plugin),"Catalog installation did not uninstall");
    close(app);
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"spotifyControls");
    require(result==pluginBytes(plugin) && workers(app,exe).empty(),
            "Native browser and original archive produced different plugin modules");
    close(app);
    std::puts("PASS Vencord public download, search, back, restart, disabled install and byte-identical manual import");
}
