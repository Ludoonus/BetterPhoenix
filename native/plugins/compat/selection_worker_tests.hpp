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
        const auto call=[&](const std::string& body) {
            if (!host.requestCommands(id,body)) return std::string{};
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
        if (!screen.receive(call(request)).empty() || !screen.dialog || !screen.text.empty()) return fail("open");
        const auto limit=GetTickCount64()+3000;
        HWND panel{};
        while (!(panel=host.keyboardPanel(id)) && GetTickCount64()<limit) pumpFor(std::chrono::milliseconds(12));
        if (!panel) return fail("missing worker window");
        if (screen.receive(call(request)).empty() || host.keyboardPanel(id)!=panel) return fail("duplicate");
        // The field belongs to the worker launched above. Never enumerate
        // unrelated accessibility elements or query a real client's text.
        struct Find { HWND owner{},edit{}; } target{panel};
        const auto findField=[](HWND w,LPARAM data)->BOOL {
                auto& result=*reinterpret_cast<Find*>(data);
                wchar_t type[20]{};
                if (GetPropW(w,L"BetterPhoenix.PopupOwner")==result.owner && IsWindowVisible(w) &&
                    GetClassNameW(w,type,20) && !_wcsicmp(type,L"Edit")) { result.edit=w; return FALSE; }
                return TRUE;
            };
        const auto waitFor=[&](auto predicate) {
            const auto deadline=GetTickCount64()+3000;
            do {
                pumpFor(std::chrono::milliseconds(15));
                if (predicate()) return true;
            } while (GetTickCount64()<deadline);
            return false;
        };
        if (!waitFor([&]{return (panel=host.keyboardPanel(id))!=nullptr;})) return fail("review window");
        const auto locate=[&](std::wstring_view name,POINT* click=nullptr) {
            Microsoft::WRL::ComPtr<IAccessible> reader;
            long count{};
            if (FAILED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader))) ||
                !reader || reader->get_accChildCount(&count)!=S_OK) return false;
            VARIANT child{};
            child.vt=VT_I4;
            for (child.lVal=1;child.lVal<=count;++child.lVal) {
                BSTR label{};
                reader->get_accName(child,&label);
                const bool match=label && std::wstring_view(label)==name;
                SysFreeString(label);
                if (!match) continue;
                if (!click) return reader->accDoDefaultAction(child)==S_OK;
                long x{},y{},w{},h{};
                if (FAILED(reader->accLocation(&x,&y,&w,&h,child)) || w<2 || h<2) return false;
                *click={x+w/2,y+h/2};
                return ScreenToClient(panel,click)!=FALSE;
            }
            return false;
        };
        if (!waitFor([&]{return locate(L"Local draft");})) return fail("activate worker text field");
        const auto thread=GetWindowThreadProcessId(panel,nullptr);
        if (!waitFor([&] {
            EnumThreadWindows(thread,findField,reinterpret_cast<LPARAM>(&target));
            return target.edit!=nullptr;
        })) return fail("native editor");
        wchar_t value[4050]{};
        DWORD_PTR length{};
        if (!target.edit || host.keyboardPanel(id)!=panel ||
            !SendMessageTimeoutW(target.edit,WM_GETTEXT,std::size(value),reinterpret_cast<LPARAM>(value),
                SMTO_ABORTIFHUNG,500,&length) || length!=2000 ||
            std::wstring_view(value)!=std::wstring(1993,L'a')+L"\r\n☀ end") return fail("selection content");
        if (!host.setEnabled(id,false) || host.commandRevision(id)!=0 || host.requestCommands(id,request) ||
            host.workerInstance(id) || host.keyboardPanel(id) || IsWindow(target.edit) || IsWindow(panel))
            return fail("retirement");
        // The worker receives a correlation number only. Only a rendered
        // user action may offer text and no window identity can be chosen.
        if (!host.setEnabled(id,true) || !host.workerInstance(id) || host.workerInstance(id)==instance ||
            host.commandRevision(id)>=0 || host.keyboardPanel(id)) return fail("new worker reused a draft identity");
        constexpr auto edit=R"JSON({"openDraft":true,"reviewedText":"before","reviewTicket":27})JSON";
        commands::Screen edited;
        edited.pending=commands::Request::openDraft;
        if (!edited.receive(call(edit)).empty() || !edited.dialog) return fail("reviewed draft");
        if (!waitFor([&]{return (panel=host.keyboardPanel(id))!=nullptr;})) return fail("review window");
        if (!waitFor([&]{return locate(L"Local draft");})) return fail("review editor");
        Find second{panel};
        const auto nextThread=GetWindowThreadProcessId(panel,nullptr);
        if (!waitFor([&] {
            EnumThreadWindows(nextThread,findField,reinterpret_cast<LPARAM>(&second));
            return second.edit!=nullptr;
        })) return fail("review field");
        if (host.takeDraftRequest(id,client)) return fail("proposal without gesture");
        if (!SendMessageTimeoutW(second.edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"after"),
                SMTO_ABORTIFHUNG,500,&length)) return fail("review input");
        SendMessageW(second.edit,WM_KEYDOWN,VK_TAB,0);
        POINT point{};
        if (!waitFor([&]{return !IsWindowVisible(second.edit) && locate(L"Review edit",&point);}))
            return fail("review action");
        if (host.takeDraftRequest(id,client)) return fail("automatic proposal");
        const auto at=MAKELPARAM(point.x,point.y);
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,at);
        SendMessageW(panel,WM_LBUTTONUP,0,at);
        bool match{};
        if (!waitFor([&] {
            const auto result=host.takeDraftRequest(id,client);
            if (!result) return false;
            match=result->ticket==27 && result->text==L"after";
            return true;
        }) || !match || host.takeDraftRequest(id,client)) return fail("single approved proposal");
        host.stopAll();
        const auto running=[&] {
            const auto rows=host.currentPlugins();
            return std::any_of(rows.begin(),rows.end(),[&](const auto& row) {
                return row.id==id && row.enabled && row.running;
            });
        };
        if (running() || host.workerInstance(id)) return fail("stopped plugin still active");
        host.startEnabled();
        if (!running() || !host.workerInstance(id) || host.commandRevision(id)>=0)
            return fail("startup draft unavailable before opening Plugins");
        if (!host.setEnabled(id,false) || running()) return fail("review worker retirement");
        std::puts("PASS original startup draft available before opening Plugins without a rescan");
        std::puts("PASS original plugin offers one explicitly edited selection to the native manager");
        return true;
    });
    if (!delivered) return false;
    std::puts("PASS reviewed selection reached an original packaged draft, rejected duplicates and retired");
    return true;
}
} // namespace bp::test
