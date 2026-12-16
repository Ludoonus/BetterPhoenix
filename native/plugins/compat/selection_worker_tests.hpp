// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../desktop/selection_tests.hpp"
#include "../../desktop/command_view.hpp"

namespace bp::test {
// Open an original local draft through the same request as the manager.
// Both the selection provider and the window receiving the plugin are ours.
inline bool originalSelectionWorker() {
    const auto base=fs::canonical(fs::current_path());
    const auto app=base/L"betterphoenix.exe", profile=base/L"reviewed-selection";
    PluginArchive archive(base/L"Vencord.zip");
    if (!base.filename().wstring().starts_with(L"portable-") ||
        !repository::verified(archive.bytes()) || !fs::is_regular_file(base/L"portable.flag") ||
        !fs::is_regular_file(app) || !fs::create_directory(profile)) return false;
    const auto& entries=archive.entries();
    const auto entry=std::find_if(entries.begin(),entries.end(),[](const auto& item) {
        return !item.betterDiscord && item.label=="characterCounter";
    });
    if (entry==entries.end()) return false;
    const bool delivered=selectedText([&](HWND client,const std::string& request) {
        PluginHost host(profile,client);
        host.setClientWindowResolver([client]{return client;});
        host.isolateScripts(app);
        const auto id=host.installArchive(archive,static_cast<size_t>(entry-entries.begin()));
        host.scan();
        const auto fail=[&](const char* step) {
            std::printf("FAIL original selection worker %s %ls\n",step,host.status(id).c_str());
            return false;
        };
        if (!host.setEnabled(id,true) || host.commandRevision(id)>=0 || host.shortcut(id) ||
            host.shortcutSource(id).size()!=64) return fail("startup or identity");
        const auto instance=host.workerInstance(id);
        if (!instance) return fail("worker identity");
        const auto call=[&] {
            if (!host.requestCommands(id,request)) return std::string{};
            std::string reply;
            const auto deadline=GetTickCount64()+2500;
            while (GetTickCount64()<deadline) {
                if (host.pollView(id,reply)) return reply;
                pumpFor(std::chrono::milliseconds(12));
            }
            return std::string{};
        };
        commands::Screen screen;
        screen.pending=commands::Request::openDraft;
        if (!screen.receive(call()).empty() || !screen.dialog || !screen.text.empty()) return fail("open");
        const auto limit=GetTickCount64()+3000;
        HWND panel{};
        while (!(panel=host.keyboardPanel(id)) && GetTickCount64()<limit) pumpFor(std::chrono::milliseconds(12));
        if (!panel) return fail("missing worker window");
        if (screen.receive(call()).empty() || host.keyboardPanel(id)!=panel) return fail("duplicate");
        // The field belongs to the worker launched above. Never enumerate
        // unrelated accessibility elements or query a real client's text.
        bool activated=false;
        while (!activated && GetTickCount64()<limit) {
            Microsoft::WRL::ComPtr<IAccessible> reader;
            long count{};
            if (SUCCEEDED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader))) &&
                reader && reader->get_accChildCount(&count)==S_OK) {
                VARIANT child{};
                child.vt=VT_I4;
                for (child.lVal=1;child.lVal<=count;++child.lVal) {
                    BSTR label{};
                    reader->get_accName(child,&label);
                    const bool match=label && std::wstring_view(label)==L"Local draft";
                    SysFreeString(label);
                    if (!match) continue;
                    activated=reader->accDoDefaultAction(child)==S_OK;
                    break;
                }
            }
            if (!activated) pumpFor(std::chrono::milliseconds(16));
        }
        if (!activated) return fail("activate worker text field");
        const auto thread=GetWindowThreadProcessId(panel,nullptr);
        struct Find { HWND owner{},edit{}; } target{panel};
        const auto until=GetTickCount64()+2000;
        while (thread && !target.edit && GetTickCount64()<until) {
            pumpFor(std::chrono::milliseconds(12));
            EnumThreadWindows(thread,[](HWND w,LPARAM data)->BOOL {
                auto& result=*reinterpret_cast<Find*>(data);
                wchar_t type[20]{};
                if (GetPropW(w,L"BetterPhoenix.PopupOwner")==result.owner && IsWindowVisible(w) &&
                    GetClassNameW(w,type,20) && !_wcsicmp(type,L"Edit")) { result.edit=w; return FALSE; }
                return TRUE;
            },reinterpret_cast<LPARAM>(&target));
        }
        wchar_t value[4050]{};
        DWORD_PTR length{};
        if (!target.edit || host.keyboardPanel(id)!=panel ||
            !SendMessageTimeoutW(target.edit,WM_GETTEXT,std::size(value),reinterpret_cast<LPARAM>(value),
                SMTO_ABORTIFHUNG,500,&length) || length!=2000 ||
            std::wstring_view(value)!=std::wstring(1993,L'a')+L"\r\n☀ end") return fail("selection content");
        if (!host.setEnabled(id,false) || host.commandRevision(id)!=0 || host.requestCommands(id,request) ||
            host.workerInstance(id) || host.keyboardPanel(id) || IsWindow(target.edit) || IsWindow(panel))
            return fail("retirement");
        if (!host.setEnabled(id,true) || !host.workerInstance(id) || host.workerInstance(id)==instance ||
            host.commandRevision(id)>=0 || host.keyboardPanel(id) || !host.setEnabled(id,false))
            return fail("new worker reused a draft identity");
        return true;
    });
    if (!delivered) return false;
    std::puts("PASS reviewed selection reached an original packaged draft, rejected duplicates and retired");
    return true;
}
} // namespace bp::test
