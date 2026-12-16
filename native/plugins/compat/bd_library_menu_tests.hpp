// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// Run each pinned source on its own. The only inputs are selected text,
// a synthetic mention and keyboard events. Capture URL requests locally.
inline int probeLibraryMenus(HWND client,const fs::path& file,bool note) {
    if (file.parent_path()!=fs::current_path() || !file.filename().wstring().ends_with(L".plugin.js") ||
        !fs::is_regular_file(file) || !fs::is_regular_file(L"settings-test.flag")) return 2;
    const auto root=fs::current_path()/L"fresh-storage";
    if (!fs::create_directory(root)) return 2;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<2;++pass) {
        bool registered=false;
        compat::JsCompatRuntime runtime(client,{},file);
        runtime.setCommandWindow([&](bool has,bool){registered=has;});
        runtime.enableNativePanel();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* stage) {
            std::fprintf(stderr,"Library test failed at %s (pass %d)\n",stage,pass);
            return 1;
        };
        if (!runtime.loadStorage(root,L"library") || !runtime.start()) return fail("start");
        if (runtime.debugRun(R"JS(
            globalThis.requested=[];
            BetterPhoenixUI.open=url=>{ requested.push(url); return true; };
            true
        )JS")!="true" || !runtime.invokeLifecycle("start") || !pumpPanel(runtime,50)) return fail("startup");
        runtime.tick();
        if (!registered || !runtime.hasSettings()) return fail("registration");
        if (note && pass==1 && runtime.debugRun(R"JS(
            const saved=BdApi.Data.load("UserNotes","BDFDB/notes");
            Object.keys(saved).length===1 && saved["123456789012345678"]==="One ✓"
        )JS")!="true") return fail("reload");
        // First exercise a manual sub-selection. Reopen the original search
        // plugin and take the keyboard action on a newly reviewed draft.
        const bool direct=!note && pass==1;
        const auto draft=runtime.commandView(direct ?
            R"({"openDraft":true,"reviewedText":"A B ✨"})" : R"({"openDraft":true,"reviewedText":"Review this"})");
        if (draft.find("\"dialog\":true")==draft.npos || !pumpPanel(runtime,50) ||
            !focusSetting(runtime,"Local draft")) return fail("draft");
        if (direct) {
            // Footer buttons use visible text as their accessible name.
            for (int i=0;i<8 && runtime.debugRun("document.activeElement?.textContent")!="Text actions";++i)
                dialogKey(runtime,VK_TAB);
            if (runtime.debugRun("document.activeElement?.textContent")!="Text actions") return fail("text action");
        }
        dialogKey(runtime,VK_RETURN);
        const auto input=testEdit(runtime);
        if (!input) return fail("editor");
        if (!direct) {
            if (!SetWindowTextW(input,note ? L"<@123456789012345678>" : L"more A B ✨"))
                return fail("text");
            SendMessageW(input,EM_SETSEL,note ? 0 : 5,-1);
            SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
        }
        if (!pumpPanel(runtime,50)) return fail("popup");
        runtime.tick();
        const auto menu=popupFor(runtime.keyboardPanel());
        if (!menu || menu==input) return fail("menu");
        const auto key=[&](WPARAM code) {
            SendMessageW(menu,WM_KEYDOWN,code,0);
            runtime.tick();
            return pumpPanel(runtime,35);
        };
        if (!note) {
            if (!key(VK_DOWN) || !key(VK_RIGHT) || runtime.debugRun("document.popup?.textContent.includes('Bing')")!="true")
                return fail("search submenu");
            if (!key(VK_DOWN) || !key(VK_RETURN) || runtime.debugRun(R"JS(
                requested.length===1 && requested[0]==="https://www.bing.com/search?q=A%20B%20%E2%9C%A8"
            )JS")!="true") return fail("search action");
        } else {
            if (!key(VK_END) || !key(VK_RETURN) ||
                !focusSetting(runtime,pass ? "One ✓" : "Text")) return fail("note");
            dialogKey(runtime,VK_RETURN);
            if (!typeSetting(runtime,pass ? L"\b" : L"One ✓",VK_TAB)) return fail("type");
            for (int i=0;i<8 && runtime.debugRun("document.activeElement?.textContent")!="Save";++i)
                dialogKey(runtime,VK_TAB);
            if (runtime.debugRun("document.activeElement?.textContent")!="Save") return fail("confirm button");
            dialogKey(runtime,VK_RETURN);
            if (!pumpPanel(runtime,45) || runtime.debugRun(pass ?
                R"JS(!BdApi.Data.load("UserNotes","BDFDB/notes")?.["123456789012345678"])JS" :
                R"JS(BdApi.Data.load("UserNotes","BDFDB/notes")?.["123456789012345678"]==="One ✓")JS")!="true")
                return fail("save");
        }
        if (IsWindow(menu)) return fail("popup still visible");
        if (!runtime.invokeLifecycle("stop")) return fail("stop");
        runtime.tick();
        if (registered || IsWindow(input) ||
            runtime.debugRun("!document.popup && !document.bpDialog")!="true") return fail("teardown");
        if (!runtime.flushStorage(true)) return fail("storage");
        runtime.stop();
    }
    std::puts("{\"libraryMenu\":true}");
    return 0;
}
// Draft transforms use only this worker's native field. Create a setting,
// exercise original callbacks through the keyboard, then retire every patch.
inline int probeLibraryDraft(HWND client,const fs::path& file,bool submit) {
    const auto root=fs::current_path()/L"local-storage";
    if (file.parent_path()!=fs::current_path() || !file.filename().wstring().ends_with(L".plugin.js") ||
        !fs::is_regular_file(file) || !fs::is_regular_file(L"settings-test.flag") || !fs::create_directory(root)) return 2;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    bool registered=false;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.setCommandWindow([&](bool active,bool){registered=active;});
    runtime.enableNativePanel();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    const auto fail=[&](const char* step) {
        auto detail=runtime.debugRun("Array.from(document.bpDialog?.querySelectorAll('textarea') ?? []).map(n=>n.props?.value ?? n.value).join('|')");
        std::fprintf(stderr,"Native view visible=%d focusable=%d state=%.180s errors %.110ls %.110ls\n",
            int(runtime.overlayVisible()),int(!!runtime.keyboardPanel()),
            runtime.debugRun("JSON.stringify([!!document.bpDialog,document.activeElement?.props?.['aria-label'],document.bpDialog?.textContent?.slice(0,80)])").c_str(),
            runtime.error().c_str(),runtime.lastError().c_str());
        std::fprintf(stderr,"Original draft test failed at %s (%s)\n",step,detail.c_str());
        return 1;
    };
    if (!runtime.loadStorage(root,L"library") || !runtime.start()) return fail("startup");
    if (!runtime.invokeLifecycle("start") || !pumpPanel(runtime,50) || !registered) return fail("component hooks");
    const auto hooks=submit ? "BDFDB/ChatAliases" : "BDFDB/WriteUpperCase";
    const auto count=std::string("BdApi.Patcher.getPatchesByCaller('")+hooks+"').length";
    const auto baseline=runtime.debugRun(count.c_str());
    if (baseline!=(submit?"1":"2")) return fail("component count");
    if (submit) {
        // Exercise a pristine profile, including the plugin's own nested
        // validation, button ref and persistence, before previewing a change.
        const auto opened=runtime.commandView(R"({"openDraft":true,"reviewedText":"brb"})");
        if (opened.find("\"dialog\":true")==opened.npos || !pumpPanel(runtime,55) ||
            !focusSetting(runtime,"Local draft")) return fail("new draft");
        dialogKey(runtime,VK_RETURN);
        const auto field=testEdit(runtime);
        if (!field) return fail("new input");
        SendMessageW(field,EM_SETSEL,0,-1);
        SendMessageW(field,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(field),-1);
        if (!pumpPanel(runtime,50)) return fail("menu");
        runtime.tick();
        const auto menu=popupFor(runtime.keyboardPanel());
        if (!menu || menu==field ||
            runtime.debugRun("document.popup?.textContent.includes('Add to ChatAliases')")!="true")
            return fail("missing add action");
        for (auto key : {VK_END,VK_RETURN}) {
            SendMessageW(menu,WM_KEYDOWN,key,0);
            runtime.tick();
            if (!pumpPanel(runtime,45)) return fail("add action");
        }
        const auto button="Array.from(document.bpDialog.querySelectorAll('button'))"
            ".find(n=>n.textContent==='Add')?.props.disabled";
        if (runtime.debugRun(button)!="true" || !focusSetting(runtime,"With:"))
            return fail("empty replacement");
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"back soon",VK_TAB) || !pumpPanel(runtime,50) ||
            runtime.debugRun(button)!="false") return fail("valid replacement");
        for (int n=0;n<16 && runtime.debugRun("document.activeElement?.textContent")!="Add";++n)
            dialogKey(runtime,VK_TAB);
        if (runtime.debugRun("document.activeElement?.textContent")!="Add") return fail("confirm replacement");
        dialogKey(runtime,VK_RETURN);
        if (!pumpPanel(runtime,45) || runtime.debugRun(R"JS(
            BdApi.Data.load("ChatAliases","BDFDB/words")?.brb?.replace
        )JS")!="back soon") return fail("saved replacement");
        dialogKey(runtime,VK_ESCAPE);
        if (!pumpPanel(runtime,45) || runtime.debugRun("!document.bpDialog && !document.popup")!="true" ||
            runtime.debugRun(count.c_str())!=baseline) return fail("close after saving");
    }
    for (int pass=0;pass<2;++pass) {
        const auto reply=runtime.commandView(R"({"openDraft":true})");
        if (reply.find("\"dialog\":true")==reply.npos) {
            std::fprintf(stderr,"Open %d: %.240s\n",pass,reply.c_str());
            return fail("draft open");
        }
        if (!pumpPanel(runtime,55) || !focusSetting(runtime,"Local draft"))
            return fail(pass ? "reopen field":"initial field");
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,submit ? L"brb Brb" : L"hello. next",VK_TAB) ||
            !pumpPanel(runtime,60)) return fail("edit");
        if (submit) {
            SettingControl item;
            if (!findSetting(runtime,L"Preview changes",item)) return fail("preview control");
            const auto& box=item.box;
            if (!clickPanel(runtime,client,(box.left+box.right)/2,(box.top+box.bottom)/2))
                return fail("preview activation");
            if (!pumpPanel(runtime,70) || runtime.debugRun(R"JS(
                Array.from(document.bpDialog.querySelectorAll("textarea")).map((n,i)=>i?n.props.value:n.value).join("|")
            )JS")!="brb Brb|back soon Back soon") return fail("submit hook");
        } else if (runtime.debugRun("document.bpDialog.querySelector('textarea').value")!="Hello. Next")
            return fail("editor hook");
        dialogKey(runtime,VK_ESCAPE);
        if (!pumpPanel(runtime,50) || runtime.debugRun("!document.bpDialog")!="true" ||
            runtime.debugRun(count.c_str())!=baseline) return fail("field patch cleanup");
    }
    if (!runtime.invokeLifecycle("stop") || registered ||
        runtime.debugRun(count.c_str())!="0") return fail("worker cleanup");
    runtime.stop();
    std::puts("{\"libraryDraft\":true}");
    return 0;
}
} // namespace bp::test
