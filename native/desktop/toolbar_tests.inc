// SPDX-License-Identifier: Apache-2.0
// A pinned, disposable extraction. All actions target this manager or its
// child processes. Phoenix supplies only the visible window and button row.
void verifyLiveToolbar(const fs::path& exe) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto root=exe.parent_path(),data=root/L"data",bundle=root/L"Vencord.zip";
    require(root.filename().wstring().starts_with(L"portable-") && fs::canonical(root)==root &&
        fs::is_regular_file(root/L"portable.flag") && !fs::exists(data) &&
        repository::verified(pluginBytes(bundle)),"Use an empty extraction and the pinned Vencord archive");
    require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"Cannot initialize the title bar reader");
    struct Cleanup { ~Cleanup() { CoUninitialize(); } } cleanup;
    const auto toolbar=data/L"plugins/vc-VencordToolbox.vencord.js";
    const auto player=data/L"plugins/vc-SpotifyControls.vencord.js";
    const auto range=data/L"plugins/vc-FixSpotifyEmbeds.vencord.js";
    const auto choiceFile=data/L"plugins/vc-GifProviderSwitcher.vencord.js";
    OwnedApp app;
    const auto import=[&](const wchar_t* term,const fs::path& file) {
        launch(app,exe,{},{},bundle);
        chooseFromZip(app,term);
        require(fs::is_regular_file(file) && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
            "Import must retain each add-on disabled");
        close(app);
        return pluginBytes(file);
    };
    const auto playerSource=import(L"spotifyControls",player);
    const auto toolbarSource=import(L"vencordToolbox",toolbar);
    const auto rangeSource=import(L"fixSpotifyEmbeds",range);
    const auto choiceSource=import(L"gifProviderSwitcher",choiceFile);
    Model model(data);
    auto profile=preset(0);
    profile.quickCss=":root{--accent:#336699;}\n";
    std::vector<std::pair<fs::path,std::string>> sources;
    for (int i=1;i<=32;++i) {
        const auto sheet=root/(L"Ocean "+std::to_wstring(100+i)+L".theme.css");
        const auto original=":root{--accent:#cba742;--layer:"+std::to_string(i)+";}";
        std::ofstream(sheet,std::ios::binary)<<original;
        profile.layers.push_back({theme_library::imported(theme_source::read(sheet)),false});
        sources.emplace_back(sheet,original);
    }
    model.save(profile);
    const auto choice=plugin_client::choose(model.inspectClients(),plugin_client::visible(),{},{});
    const HWND client=choice.target.current();
    require(client && !choice.ambiguous && IsWindowVisible(client) && !IsIconic(client),
        "Use one visible native Phoenix client");
    Microsoft::WRL::ComPtr<IUIAutomation> automation;
    require(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&automation))),"Cannot initialize UI Automation");
    RECT view{},slot{};
    compat::panel::TitlebarReader reader;
    require(GetClientRect(client,&view) && reader.locate(automation.Get(),client,choice.target.pid,
        view,GetDpiForWindow(client),slot),"Expected a free control beside Inbox and Help");
    LASTINPUTINFO initial{sizeof(initial)};
    require(GetLastInputInfo(&initial)!=FALSE,"Cannot check foreground input");
    const auto connected=[&] {
        LASTINPUTINFO now{sizeof(now)};
        return choice.target.current()==client && IsWindowVisible(client) && !IsIconic(client) &&
            GetLastInputInfo(&now) && now.dwTime==initial.dwTime;
    };
    const auto select=[&](const wchar_t* name) {
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(name));
        require(send(control(app,810),LB_GETCOUNT)==1,"Expected exactly one installed Vencord entry");
    };
    const auto toggle=[&](const wchar_t* name,bool enable,size_t count) {
        select(name);
        wait(app,[&]{return IsWindowEnabled(control(app,811)) &&
            text(control(app,811))==(enable ? L"Enable" : L"Disable");},"Incorrect initial plugin state");
        click(app,811);
        wait(app,[&]{return workers(app,exe).size()==count && IsWindowEnabled(control(app,811)) &&
            text(control(app,811))==(enable ? L"Disable" : L"Enable");},"Plugin switch or retirement failed");
    };
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"Phoenix was not selected");
    toggle(L"SpotifyControls",true,1);
    const auto first=workers(app,exe);
    const auto firstPid=GetProcessId(first.at(0).get());
    toggle(L"FixSpotifyEmbeds",true,2);
    toggle(L"GifProviderSwitcher",true,3);
    const auto previous=workers(app,exe);
    toggle(L"VencordToolbox",true,4);
    const auto children=workers(app,exe);
    DWORD pid{};
    for (const auto& handle:children) {
        const auto candidate=GetProcessId(handle.get());
        if (candidate && std::none_of(previous.begin(),previous.end(),
            [=](const auto& other){return GetProcessId(other.get())==candidate;})) pid=candidate;
    }
    require(pid && firstPid,"Missing separate settings workers");
    const auto active=[&] {
        return connected() && std::all_of(children.begin(),children.end(),
            [](const auto& process){return WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT;});
    };
    const auto hide=[&] {
        require(active(),"The test client or worker changed");
        ShowWindowAsync(app.window,SW_MINIMIZE);
        wait(app,[&]{return IsIconic(app.window) && GetForegroundWindow()==client;},"Keep Phoenix in front");
    };
    hide();
    HWND button{},menu{};
    const auto inspect=[&] {
        if (!active()) return false;
        POINT origin{};
        if (!ClientToScreen(client,&origin)) return false;
        for (HWND w=nullptr;(w=FindWindowExW(nullptr,w,nullptr,nullptr));) {
            DWORD process{};
            RECT box{};
            if (!GetWindowThreadProcessId(w,&process) || process!=pid || !IsWindowVisible(w) ||
                GetPropW(w,L"BetterPhoenix.LayerClient")!=client || !GetWindowRect(w,&box)) continue;
            OffsetRect(&box,-origin.x,-origin.y);
            if (!EqualRect(&box,&slot)) continue;
            button=w;
            return true;
        }
        return false;
    };
    const auto open=[&] {
        wait(app,[&]{return GetForegroundWindow()==client && inspect() && !ownedPopup(pid,button,nullptr);},
             "Expected one real toolbar control in the measured slot");
        const auto point=MAKELPARAM((slot.right-slot.left)/2,(slot.bottom-slot.top)/2);
        send(button,WM_LBUTTONDOWN,MK_LBUTTON,point);
        send(button,WM_LBUTTONUP,0,point);
        wait(app,[&]{
            menu=ownedPopup(pid,button,nullptr);
            RECT a{},b{};
            return active() && menu && GetWindowRect(button,&a) && GetWindowRect(menu,&b) &&
                b.top==a.bottom && b.right==a.right;
        },"The original menu did not open at the button");
    };
    const auto key=[&](WPARAM code) {
        require(active() && menu && ownedPopup(pid,button,nullptr)==menu,"Lost ownership of the menu");
        send(menu,WM_KEYDOWN,code);
        Sleep(60);
    };
    const auto themes=[&] { open(); key(VK_DOWN); key(VK_DOWN); key(VK_RIGHT); };
    const auto plugin=[&](std::wstring_view term=L"spotifyc") {
        open();
        key(VK_DOWN);key(VK_DOWN);key(VK_DOWN);key(VK_RIGHT);
        for (const auto ch:term) {
            require(active() && ownedPopup(pid,button,nullptr)==menu,"Missing search menu");
            send(menu,WM_CHAR,ch);
        }
        Sleep(120);
        key(VK_DOWN);
    };
    themes();key(VK_NEXT);key(VK_END);key(VK_PRIOR);key(VK_HOME);key(VK_RETURN);
    wait(app,[&]{return IsWindowEnabled(control(app,500)) && !model.load().useQuickCss;},
        "The Quick CSS switch did not save");
    themes();
    RECT menuArea{};
    require(active() && menu && ownedPopup(pid,button,nullptr)==menu && GetWindowRect(menu,&menuArea),
        "The scroll target closed");
    send(menu,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),MAKELPARAM(menuArea.left+20,menuArea.top+30));
    key(VK_END);key(VK_RETURN);
    wait(app,[&]{const auto current=model.load();return IsWindowEnabled(control(app,500)) &&
        !current.useQuickCss && current.quickCss==profile.quickCss && current.layers.size()==sources.size() &&
        current.layers.back().enabled && std::count_if(current.layers.begin(),current.layers.end(),
            [](const auto& layer){return layer.enabled;})==1;},
        "The theme did not save independently of Quick CSS");
    themes();key(VK_DOWN);key(VK_RETURN);
    wait(app,[&]{return !IsIconic(app.window) && IsWindowVisible(control(app,820)) &&
        text(control(app,820))==wide(profile.quickCss) && text(control(app,884))==L"Enable Quick CSS";},
        "The original editor action did not open native Quick CSS");
    hide();
    themes();key(VK_DOWN);key(VK_DOWN);key(VK_RETURN);
    wait(app,[&]{return !IsIconic(app.window) && IsWindowVisible(control(app,853)) &&
        send(control(app,853),LB_GETCOUNT)==32;},"The original manager action did not open Themes");
    hide();
    // Read the values through the owner's native settings page. The menu
    // and each owner are different workers and share no JS objects.
    plugin(L"gifprov");key(VK_RIGHT);key(VK_RIGHT);key(VK_DOWN);key(VK_RETURN);
    wait(app,[&]{return !ownedPopup(pid,button,nullptr);},"The radio item did not close its menu");
    plugin(L"gifprov");key(VK_RETURN);
    wait(app,[&]{return !IsIconic(app.window) && IsWindowVisible(control(app,846)) &&
        send(control(app,846),CB_GETCURSEL)==1;},"The original radio item did not update its owner");
    click(app,830);
    hide();
    plugin(L"fixspo");key(VK_RIGHT);
    key(VK_RIGHT);Sleep(350);
    key(VK_RIGHT);Sleep(350);
    key(VK_ESCAPE);
    wait(app,[&]{return !ownedPopup(pid,button,nullptr);},"The slider did not close");
    plugin(L"fixspo");key(VK_RETURN);
    wait(app,[&]{return !IsIconic(app.window) && IsWindowVisible(control(app,843)) &&
        text(control(app,843))==L"12";},"Two arrow steps did not reach the original slider");
    click(app,830);
    hide();
    plugin();key(VK_RIGHT);key(VK_RETURN);
    wait(app,[&]{return !ownedPopup(pid,button,nullptr);},"The player control did not accept the change");
    plugin();key(VK_RETURN);
    wait(app,[&]{return !IsIconic(app.window) && IsWindowVisible(control(app,840)) &&
        text(control(app,840))==L"On";},"Open Settings did not show the new value in the owning worker");
    click(app,830);
    toggle(L"VencordToolbox",false,3);
    require(!IsWindow(button) && !ownedPopup(pid,button,nullptr),"Toolbar survived disable");
    toggle(L"FixSpotifyEmbeds",false,2);
    toggle(L"GifProviderSwitcher",false,1);
    close(app);
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    select(L"SpotifyControls");
    wait(app,[&]{return IsWindowEnabled(control(app,818)) && workers(app,exe).size()==1;},
        "Restart did not restore just the enabled player");
    click(app,818);
    wait(app,[&]{return IsWindowVisible(control(app,840)) && text(control(app,840))==L"On";},
        "The player setting did not survive manager restart");
    click(app,830);
    toggle(L"SpotifyControls",false,0);
    close(app);
    for (const auto& [sheet,original]:sources) require(pluginBytes(sheet)==original,"A theme file changed");
    require(pluginBytes(player)==playerSource && pluginBytes(toolbar)==toolbarSource &&
            pluginBytes(range)==rangeSource && pluginBytes(choiceFile)==choiceSource &&
            repository::verified(pluginBytes(bundle)),"A menu action changed the original package");
    std::puts("PASS original toolbar placement, menu search, Quick CSS, 32 themes, peer toggle, choice and slider, native pages, restart and removal");
}
