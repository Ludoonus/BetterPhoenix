// SPDX-License-Identifier: Apache-2.0
// A pair of ordinary scripts in a brand new extracted application. Every
// action is scoped to the job-owned manager. There is no live client.
void verifyRecovery(const fs::path& exe) {
    const auto dir=exe.parent_path(),data=dir/L"data",local=data/L".local";
    require(dir.filename().wstring().starts_with(L"portable-recovery-") && fs::canonical(dir)==dir &&
        fs::is_regular_file(dir/L"portable.flag") && fs::create_directory(data),
        "Recovery requires a brand new portable profile");
    fs::create_directories(data/L"plugins");
    const auto marker=local/desktop::PluginRecovery::marker;
    const auto db=local/L"plugins.sqlite3";
    const auto create=[&](const char* name,const char* variable) {
        auto script=data/L"plugins"/(std::string(name)+".plugin.js");
        std::ofstream file(script,std::ios::binary);
        file<<"/**\n * @name "<<name<<"\n * @version 1.0.0\n * @author BetterPhoenix\n"
              " * @description Crash recovery fixture.\n */\n"
              "const {DOM}=new BdApi('"<<name<<"');\n"
              "module.exports=class { start(){DOM.addStyle(':root{"<<variable<<"}');} stop(){DOM.removeStyle();} };";
        file.close();
        require(file.good(),"Could not write recovery fixture");
        return script;
    };
    const auto one=create("LocalColors","--brand-500:#123456");
    const auto two=create("LocalText","--text-default:#abcdef");
    const auto original=std::array{pluginBytes(one),pluginBytes(two)};
    OwnedApp app;
    const auto choose=[&](const wchar_t* name) {
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(name));
        wait(app,[&]{return send(control(app,810),LB_GETCOUNT)==1;},"Recovery plugin filter");
    };
    const auto paused=[&]{
        wait(app,[&]{return IsWindowVisible(control(app,879)) &&
            text(control(app,701))==L"Plugins paused";},"Safe mode must explain which plugins are paused");
        require(!IsWindowVisible(control(app,814)) && !IsWindowEnabled(control(app,818)) &&
            !IsWindowEnabled(control(app,814)) && workers(app,exe).empty(),
            "Safe mode offered a path to execute plugin code");
        choose(L"LocalColors");
        const auto list=control(app,810);
        const auto length=send(list,LB_GETTEXTLEN,0);
        require(length>0 && length<1024,"Missing paused plugin row");
        std::wstring row(static_cast<size_t>(length)+1,L'\0');
        require(send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(row.data()))==length &&
            row.find(L"Paused")!=std::wstring::npos,"Plugin row omitted paused state");
        require(text(control(app,811))==L"Disable","Pause changed a saved switch");
    };
    launch(app,exe);
    choose(L"LocalColors");
    click(app,811);
    choose(L"LocalText");
    click(app,811);
    wait(app,[&]{return workers(app,exe).size()==2;},"Two enabled scripts should run");
    close(app);
    require(!fs::exists(marker),"Clean exit left a startup marker");
    const auto preferences=pluginBytes(db);
    launch(app,exe,{},{},{},PluginWindows::Safe);
    paused();
    close(app);
    require(pluginBytes(db)==preferences && !fs::exists(marker),"Manual safe mode changed preferences");

    // The guard must count aborted starts, not normal shutdowns or a slow
    // window. Simulate abrupt unwinding without killing a real process.
    for (unsigned pass=0;pass<2;++pass) {
        desktop::PluginRecovery aborted;
        require(aborted.begin(data,false,true) && fs::is_regular_file(marker),"Missing startup record");
        aborted.ready(100);
        aborted.tick(10099);
        require(fs::exists(marker),"A slow startup cleared the crash guard too early");
    }
    launch(app,exe);
    paused();
    click(app,811);
    require(text(control(app,811))==L"Enable" && !IsWindowEnabled(control(app,811)) &&
        workers(app,exe).empty(),"Disable while paused started plugin code");
    send(app.window,WM_COMMAND,MAKEWPARAM(814,BN_CLICKED),reinterpret_cast<LPARAM>(control(app,814)));
    require(workers(app,exe).empty(),"Disabled command bypassed safe mode");
    choose(L"LocalText");
    click(app,879);
    wait(app,[&]{return workers(app,exe).size()==1 && !IsWindowVisible(control(app,879)) &&
        IsWindowEnabled(control(app,814));},"Resume did not respect the stored switches");
    close(app);
    require(!fs::exists(marker),"Resume left a pending marker");
    launch(app,exe);
    choose(L"LocalColors");
    require(IsWindowEnabled(control(app,811)) && text(control(app,811))==L"Enable" &&
        workers(app,exe).size()==1,"Disabled plugin returned on relaunch");
    choose(L"LocalText");
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty();},"Resumed worker leaked");
    close(app);
    require(!fs::exists(marker) && original==std::array{pluginBytes(one),pluginBytes(two)},
        "Recovery changed a source or left a startup marker");
    {
        desktop::PluginRecovery normal;
        require(normal.begin(data,false,true),"Could not rearm healthy startup");
        normal.ready(100);
        normal.tick(10100);
        require(!fs::exists(marker),"Healthy heartbeat left stale startup state");
    }
    std::ofstream(marker,std::ios::binary)<<"unrelated file";
    {
        desktop::PluginRecovery conflict;
        require(!conflict.begin(data,false,true) && !conflict.resume(data) &&
            conflict.reason()==desktop::PluginRecovery::Reason::storage,
            "Unknown startup file was accepted");
        conflict.finish();
    }
    require(pluginBytes(marker)=="unrelated file","Recovery overwrote an unrelated file");
    std::puts("PASS plugin safe mode, two interrupted starts, disable while paused, resume, clean exit and stale-file protection");
}
