// SPDX-License-Identifier: Apache-2.0
// Exercise the shipped manager and common picker, scoped to one disposable
// profile. Never send keyboard input or look up windows by title alone.
namespace css_file_test {
HWND modal(OwnedApp& app,const wchar_t* title,int action) {
    HWND result{};
    wait(app,[&] {
        for (HWND item{};(item=FindWindowExW(nullptr,item,L"#32770",title));) {
            DWORD pid{};
            GetWindowThreadProcessId(item,&pid);
            if (pid==app.pid && GetWindow(item,GW_OWNER)==app.window &&
                IsWindowVisible(item) && GetDlgItem(item,action)) {
                result=item;
                return true;
            }
        }
        return false;
    },"Owned CSS dialog missing",6500);
    return result;
}
BOOL CALLBACK findEdit(HWND child,LPARAM param) {
    wchar_t type[32]{};
    if (!GetClassNameW(child,type,32) || _wcsicmp(type,L"Edit") || !IsWindowVisible(child) ||
        !IsWindowEnabled(child)) return TRUE;
    const HWND parent=GetParent(child),outer=GetParent(parent);
    if (GetDlgCtrlID(child)==1152 || GetDlgCtrlID(parent)==1148 || GetDlgCtrlID(outer)==1148) {
        *reinterpret_cast<HWND*>(param)=child;
        return FALSE;
    }
    return TRUE;
}
void pick(OwnedApp& app,const fs::path& source,int action) {
    require(PostMessageW(control(app,885),BM_CLICK,0,0)!=FALSE,"Open Watch file");
    const auto dialog=modal(app,L"Watch one CSS file",IDOK);
    HWND input{};
    wait(app,[&] {
        EnumChildWindows(dialog,findEdit,reinterpret_cast<LPARAM>(&input));
        return input!=nullptr;
    },"No filename input in the owned picker");
    require(IsChild(dialog,input) && send(input,WM_SETTEXT,0,reinterpret_cast<LPARAM>(source.c_str())) &&
        text(input)==source.native(),"Select the test stylesheet");
    require(PostMessageW(GetDlgItem(dialog,IDOK),BM_CLICK,0,0)!=FALSE,"Accept test path");
    const auto prompt=modal(app,L"Watch CSS file",action);
    bool named=false;
    for (HWND label{};(label=FindWindowExW(prompt,label,L"Static",nullptr));)
        if (text(label).find(source.native())!=std::wstring::npos) named=true;
    require(named && LOWORD(send(prompt,DM_GETDEFID))==IDNO,"Expected exact path with default refusal");
    send(GetDlgItem(prompt,action),BM_CLICK);
    wait(app,[&] { return IsWindowEnabled(app.window)!=FALSE; },"Watch prompt remained open");
}
void run(const fs::path& exe) {
    const auto parent=fs::current_path()/L"owned-style-watch";
    const auto root=parent/L"manager",source=parent/L"Ocean draft Ω.css",temp=parent/L"next.tmp";
    require(fs::create_directory(parent) && fs::create_directory(root),"Use an empty CSS test folder.");
    Model model(root);
    auto theme=preset(0);
    theme.quickCss=":root{--accent:#123456;}";
    model.save(theme);
    OwnedApp app;
    const auto write=[&](const std::string& bytes,bool replace=false) {
        {
            std::ofstream file(replace ? temp : source,std::ios::binary|std::ios::trunc);
            file<<bytes;
            file.close();
            require(file.good(),"Save the local test stylesheet");
        }
        if (replace) require(MoveFileExW(temp.c_str(),source.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE,
            "The editor cannot replace the watched file");
    };
    const std::string first=":root{--accent:#d02030;}",second=":root{--accent:#3098bc;}",
                      third=":root{--accent:#bc7050;}",fourth=":root{--accent:#45c961;}";
    const auto applied=[&](const std::string& css) {
        wait(app,[&] {
            return IsWindowEnabled(control(app,500)) && text(control(app,820))==wide(css) &&
                model.load().quickCss==css && text(control(app,885))==L"Stop watching";
        },"External CSS did not reach the native editor and saved profile");
    };
    const auto unchanged=[&](const std::string& css) {
        wait(app,[&] {
            return IsWindowEnabled(control(app,500)) &&
                text(control(app,700)).find(L"Kept your last CSS.")!=std::wstring::npos;
        },"Expected rejected CSS feedback");
        require(text(control(app,820))==wide(css) && model.load().quickCss==css,
            "Bad external CSS replaced valid settings");
    };
    write(first);
    launch(app,exe,root);
    click(app,105);
    RECT button{},other{},overlap{};
    require(GetWindowRect(control(app,885),&button) && IsWindowVisible(control(app,885)) &&
        GetWindowRect(control(app,701),&other) && !IntersectRect(&overlap,&button,&other) &&
        GetWindowRect(control(app,884),&other) && !IntersectRect(&overlap,&button,&other),
        "Watch button overlaps a neighbor");
    pick(app,source,IDNO);
    require(text(control(app,885))==L"Watch file..." && model.load().quickCss==theme.quickCss,
        "Declining replaced Quick CSS");
    pick(app,source,IDYES);
    applied(first);
    write(":root{--accent:");
    unchanged(first);
    write(second,true);
    applied(second);
    write("");
    unchanged(second);
    write(third);
    applied(third);
    write("@import url(https://example.invalid/unused.css);\n"+first,true);
    unchanged(third);
    write(fourth,true);
    applied(fourth);
    write(first,true);
    {
        const HANDLE writer=CreateFileW(source.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,
            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(writer!=INVALID_HANDLE_VALUE,"Acquire an editor write lock");
        try { unchanged(fourth); }
        catch (...) { CloseHandle(writer); throw; }
        CloseHandle(writer);
    }
    applied(first);
    write(fourth);
    applied(fourth);
    click(app,885);
    require(text(control(app,885))==L"Watch file...","Stopping did not detach");
    write(second);
    std::this_thread::sleep_for(std::chrono::milliseconds(550));
    require(model.load().quickCss==fourth && text(control(app,820))==wide(fourth),"Stop retained a watch");
    pick(app,source,IDYES);
    applied(second);
    send(control(app,820),WM_SETTEXT,0,reinterpret_cast<LPARAM>(wide(first).c_str()));
    click(app,100);
    click(app,105);
    require(text(control(app,885))==L"Watch file...","Personal edit kept automatic saves enabled");
    write(third,true);
    save(app,model,[&](const Theme& now){return now.quickCss==first;});
    close(app);
    launch(app,exe,root);
    click(app,105);
    require(text(control(app,820))==wide(first) && text(control(app,885))==L"Watch file..." &&
        theme_source::read(source).original==third,"Reopen changed the source, restored a watch or lost the edit");
    close(app);
    std::puts("PASS watched CSS retry after a file lock without a second save");
    std::puts("PASS watched CSS picker, refusal, atomic replace, invalid edit, stop, conflict and restart");
}
} // namespace css_file_test
