// SPDX-License-Identifier: Apache-2.0
// This process only acts on the disposable manager and its own child. The
// offline editor must not rely on a selected client or an enabled plugin.
struct ConfigurationApartment {
    ConfigurationApartment() {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"Cannot initialize native accessibility");
    }
    ~ConfigurationApartment() { CoUninitialize(); }
};
HWND configurationPanel(DWORD pid,HWND owner) {
    LayerProbe sample{pid,owner};
    sample.dialogWidth=560;
    require(EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),"Lost the local settings dialog");
    return sample.count==1 && sample.shade && sample.dialog &&
        bp::window_order::directlyBehind(sample.dialog,sample.shade) ? sample.dialog : nullptr;
}

void verifyConfiguration(const fs::path& exe,bool migrate=false) {
    ConfigurationApartment initialized;
    const auto root=exe.parent_path(),data=root/L"data",archive=root/L"Vencord.zip";
    require(root.filename().wstring().starts_with(L"portable-") && fs::canonical(root)==root &&
        fs::is_regular_file(root/L"portable.flag") && repository::verified(pluginBytes(archive)),
        "Use the verified repository in a disposable portable folder");
    const auto source=data/L"plugins/vc-TextReplace.vencord.js";
    require(!fs::exists(source),"Use a fresh settings profile");
    OwnedApp app;
    launch(app,exe,{},{},archive,PluginWindows::Automatic);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"No plugin archive");
    chooseFromZip(app,L"textReplace");
    const auto original=pluginBytes(source);
    const auto disabled=[&] {
        return IsWindowVisible(control(app,818)) && IsWindowEnabled(control(app,818)) &&
            text(control(app,818))==L"Configure" && text(control(app,811))==L"Enable" &&
            workers(app,exe).empty();
    };
    if (migrate) {
        const auto backup=root/L"Backup.json";
        const std::string key="Lvencord.settings.v1";
        const std::wstring owner=L"js:TextReplace";
        addon::Store(data).insertMissing({{owner,{{key,R"({"regexRules":[]})"}}}});
        std::ofstream(backup)<<R"json({"settings":{"plugins":{"TextReplace":{"enabled":true,"regexRules":[{"find":"wrong"}],"stringRules":[{"find":"brb","replace":"be right back","onlyIfIncludes":"","name":""}]}}},"quickCss":":root{--accent:#112233}"})json";
        const auto bytes=pluginBytes(backup);
        const Model model(data);
        click(app,107);
        chooseTestFile(app,920,backup);
        wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,878));},
            "Vencord backup did not match the installed plugin");
        require(send(control(app,874),LB_GETSELCOUNT)==1 && workers(app,exe).empty(),"Backup started a worker");
        click(app,878);
        wait(app,disabled,"Import did not leave Vencord off");
        const auto record=addon::Store(data).load(owner).at(key);
        require(record.starts_with(R"({"regexRules":[],)") && record.find("wrong")==std::string::npos &&
            record.find("be right back")!=std::string::npos,"Vencord merge lost local settings or missing rules");
        require(model.load().quickCss.empty(),"Plugin settings changed Quick CSS");
        click(app,105);
        chooseTestFile(app,821,backup);
        wait(app,[&]{return text(control(app,820))==L":root{--accent:#112233}";},"Missing Quick CSS preview");
        require(model.load().quickCss.empty() && workers(app,exe).empty(),"Preview saved or started plugins");
        save(app,model,[](const Theme& t){return t.quickCss==":root{--accent:#112233}";});
        require(pluginBytes(backup)==bytes,"Original backup changed");
        click(app,102);
        wait(app,disabled,"Quick CSS changed plugin state");
    }
    wait(app,disabled,"The new plugin should be configurable and off");
    answerPrompt(app,818,L"Configure plugin",source.filename().c_str(),IDNO);
    require(disabled(),"Cancelling ran the disabled module");
    for (int pass=0;pass<2;++pass) {
        if (pass) {
            launch(app,exe,{},{},{},PluginWindows::Automatic);
            send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"TextReplace"));
            wait(app,disabled,"Restart activated the disabled plugin");
        }
        answerPrompt(app,818,L"Configure plugin",source.filename().c_str(),IDYES);
        std::vector<ProcessRef> children;
        wait(app,[&]{children=workers(app,exe);return children.size()==1;},"No editor worker");
        const auto pid=GetProcessId(children.front().get());
        const auto layer=[&] {return configurationPanel(pid,app.window);};
        HWND dialog{};
        wait(app,[&] {return (dialog=layer()) && text(control(app,700))==L"Editing settings. The plugin is still off.";},
            "The original editor did not open above BetterPhoenix");
        // Expanding a row or dismissing its native text field can reposition
        // the panel and backdrop in separate window messages. Wait for the
        // same worker and exact original layout before sending another action.
        const auto settled=[&] {
            wait(app,[&] {
                require(WaitForSingleObject(children.front().get(),0)==WAIT_TIMEOUT &&
                    IsWindow(dialog),"The original editor closed during input");
                return layer()==dialog;
            },"The original editor did not settle above its backdrop");
        };
        const auto press=[&](const wchar_t* name) {
            settled();
            auto [reader,child]=findDialogControl(dialog,name);
            require(reader->accDoDefaultAction(child)==S_OK,"No accessible editor action");
        };
        press((pass || migrate) ? L"Rule 1 - brb" : L"Empty Rule 1");
        const auto type=[&](const wchar_t* label,const wchar_t* value) {
            press(label);
            typeOwnedField(app,pid,dialog,value);
            settled();
        };
        if (!pass && !migrate) {
            type(L"The text to replace",L"brb");
            type(L"The text to replace the found text with",L"be right back");
        } else {
            settled();
            auto [reader,child]=findDialogControl(dialog,L"The text to replace the found text with");
            BSTR b{};
            const bool kept=reader->get_accValue(child,&b)==S_OK && b && std::wstring_view(b)==L"be right back";
            SysFreeString(b);
            require(kept,"Missing replacement after starting a fresh manager");
        }
        type(L"Type a message to test rules on",L"brb soon");
        require(text(control(app,811))==L"Enable","The editor changed activation");
        send(dialog,WM_CLOSE);
        wait(app,[&]{return !IsWindow(dialog) && !layer() && disabled() &&
            WaitForSingleObject(children.front().get(),0)==WAIT_OBJECT_0;},"Editor worker survived dismissal");
        require(text(control(app,700))==L"Settings closed. The plugin is still off." &&
            original==pluginBytes(source) && repository::verified(pluginBytes(archive)),"Changed module or editor close state");
        close(app);
    }
    if (migrate) std::puts("PASS Vencord backup in original disabled editor after restart and separate Quick CSS preview and save");
    else std::puts("PASS disabled original Vencord editor consent, native input, saved rules, fresh process, worker exit and unchanged source");
}

void verifyLibraryProfiles(const fs::path& exe) {
    ConfigurationApartment initialized;
    const auto root=fs::current_path()/L"library-profiles",data=root/L"data";
    const auto backup=root/L"Groups.config.json",source=data/L"plugins/Groups.plugin.js";
    require(fs::create_directory(root) && fs::create_directories(source.parent_path()),"Use an empty profile test folder");
    std::ofstream(source)<<R"JS(/** @name Groups */
if (!window.BDFDB_Global || !window.BDFDB_Global.started) throw Error("Missing settings provider");
const [Plugin,lib]=window.BDFDB_Global.PluginUtils.buildPlugin({});
module.exports=class extends Plugin {
    onLoad(){this.defaults={display:{compact:{value:false}}};}
    onStart(){throw Error("A settings import must not start a plugin");}
    getSettingsPanel() {
        return lib.PluginUtils.createSettingsPanel(this,{children:()=>[
            lib.ReactUtils.createElement(lib.LibraryComponents.SettingsSaveItem,{
                type:"Switch",plugin:this,keys:["display","compact"],label:"Compact rows",value:this.settings.display.compact})
        ]});
    }
};
)JS";
    std::ofstream(backup)<<R"({"all":{"display":{"compact":false}},"10000000000000004321":{"display":{"compact":true,"future":42}}})";
    const auto original=pluginBytes(source),saved=pluginBytes(backup);
    Model(data).save(preset(0));
    OwnedApp app;
    launch(app,exe,data,{},{},PluginWindows::Automatic);
    click(app,107);
    chooseTestFile(app,920,backup);
    wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,877)) &&
        !IsWindowVisible(control(app,920));},"No account profile review");
    const auto list=control(app,874);
    require(send(list,LB_GETCOUNT)==2 && !send(list,LB_GETSELCOUNT) && !IsWindowEnabled(control(app,878)) &&
        workers(app,exe).empty(),"A profile was selected automatically or a worker was started");
    click(app,875);
    require(!send(list,LB_GETSELCOUNT),"Select all picked an account");
    const auto choose=[&](int index) {
        send(list,LB_SETCARETINDEX,index,FALSE);
        send(list,LB_SETSEL,TRUE,index);
        send(app.window,WM_COMMAND,MAKEWPARAM(874,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
        require(send(list,LB_GETSELCOUNT)==1 && send(list,LB_GETSEL,index)>0 && IsWindowEnabled(control(app,878)),
            "Choosing a profile must replace the other selection");
    };
    const auto length=send(list,LB_GETTEXTLEN,0);
    require(length>0 && length<512,"Missing profile label");
    std::wstring label(static_cast<size_t>(length)+1,wchar_t{});
    require(send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(label.data()))==length &&
        label.find(L"10000000000000004321")==label.npos,"Profile label must mask the identifier");
    const int account=label.find(L"4321")!=label.npos ? 0 : 1;
    choose(1-account);
    choose(account);
    click(app,875);
    require(send(list,LB_GETSELCOUNT)==1 && send(list,LB_GETSEL,account)>0,"Lost the chosen profile");
    click(app,878);
    const auto inactive=[&]{return IsWindowVisible(control(app,818)) && IsWindowEnabled(control(app,818)) &&
        text(control(app,811))==L"Enable" && workers(app,exe).empty();};
    wait(app,inactive,"The import did not leave the plugin disabled");
    const auto findEditor=[&] {
        click(app,104);
        searchSettings(app,L"Groups configure");
        require(IsWindowVisible(control(app,891)) && IsWindowEnabled(control(app,891)) &&
            text(control(app,890))==L"Go to plugin" && workers(app,exe).empty(),
            "Find did not offer a safe shortcut to the installed editor");
    };
    findEditor();
    answerPrompt(app,891,L"Configure plugin",source.filename().c_str(),IDNO);
    wait(app,inactive,"Declining Configure from Find changed the disabled plugin");
    require(!IsWindowVisible(control(app,891)),"Find action leaked onto the Plugins page");
    findEditor();
    answerPrompt(app,891,L"Configure plugin",source.filename().c_str(),IDYES);
    std::vector<ProcessRef> children;
    wait(app,[&]{children=workers(app,exe);return children.size()==1;},"No settings-only worker");
    const auto pid=GetProcessId(children.front().get());
    HWND dialog{};
    wait(app,[&]{return (dialog=configurationPanel(pid,app.window)) &&
        text(control(app,700))==L"Editing settings. The plugin is still off.";},"No library settings window");
    auto [reader,child]=findDialogControl(dialog,L"Compact rows");
    const auto checked=[&](bool value) {
        VARIANT state{};
        return reader->get_accState(child,&state)==S_OK && state.vt==VT_I4 && !!(state.lVal&STATE_SYSTEM_CHECKED)==value;
    };
    require(checked(true) && reader->accDoDefaultAction(child)==S_OK,"Configure did not read the selected profile");
    wait(app,[&]{return checked(false);},"Imported option did not change");
    reader.Reset();
    send(dialog,WM_CLOSE);
    wait(app,[&]{return !IsWindow(dialog) && inactive() && WaitForSingleObject(children.front().get(),0)==WAIT_OBJECT_0;},
        "The library settings worker did not exit");
    close(app);
    const auto values=addon::Store(data).load(L"js:Groups");
    const auto updated=winrt::Windows::Data::Json::JsonObject::Parse(wide(values.at(R"(D["Groups","BDFDB/display"])")));
    require(!updated.GetNamedBoolean(L"compact") && updated.GetNamedNumber(L"future")==42 &&
        pluginBytes(source)==original && pluginBytes(backup)==saved,"A settings change lost a sibling or changed the originals");
    std::puts("PASS shared and account settings, exclusive choice, imported disabled switch, update and preserved originals");
}

void verifyDisabledDemo(const fs::path& exe) {
    ConfigurationApartment initialized;
    const auto root=exe.parent_path(),source=root/L"data/plugins/DemoPlugin.plugin.js";
    require(root.filename().wstring().starts_with(L"portable-") && fs::canonical(root)==root &&
        fs::is_regular_file(root/L"portable.flag") && fs::is_regular_file(source) &&
        pluginBytes(root/L"DemoPlugin.plugin.js")==pluginBytes(source),"Expected the unchanged settings demo");
    const auto original=pluginBytes(source);
    OwnedApp app;
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Demo Plugin"));
    const auto disabled=[&] {
        return send(control(app,810),LB_GETCOUNT)==1 && IsWindowEnabled(control(app,818)) &&
            IsWindowVisible(control(app,818)) && text(control(app,818))==L"Configure" &&
            text(control(app,811))==L"Enable" && workers(app,exe).empty();
    };
    wait(app,disabled,"Expected the disabled demo with no active worker");
    answerPrompt(app,818,L"Configure plugin",source.filename().c_str(),IDYES);
    std::vector<ProcessRef> children;
    wait(app,[&]{children=workers(app,exe);return children.size()==1;},"No BetterDiscord settings worker");
    const auto pid=GetProcessId(children.front().get());
    HWND dialog{};
    wait(app,[&] {return (dialog=configurationPanel(pid,app.window)) &&
        text(control(app,700))==L"Editing settings. The plugin is still off.";},
        "No BetterDiscord settings over the manager");
    auto [reader,child]=findDialogControl(dialog,L"Panel Root Setting");
    const auto checked=[&](bool value) {
        VARIANT state{};
        return reader->get_accState(child,&state)==S_OK && state.vt==VT_I4 &&
            !!(state.lVal&STATE_SYSTEM_CHECKED)==value;
    };
    require(checked(false) && reader->accDoDefaultAction(child)==S_OK,"Missing the original demo switch");
    wait(app,[&]{return configurationPanel(pid,app.window)==dialog && checked(true);},"Demo checkbox did not change");
    reader.Reset();
    send(dialog,WM_CLOSE);
    wait(app,[&]{return !IsWindow(dialog) && disabled() && WaitForSingleObject(children.front().get(),0)==WAIT_OBJECT_0;},
        "The demo started its changelog, activated or retained a settings worker");
    require(pluginBytes(source)==original,"Settings modified a BetterDiscord plugin");
    close(app);
    std::puts("PASS disabled original BetterDiscord settings switch, no startup changelog, worker exit and unchanged source");
}
