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
    for (int pass=0;pass<(note ? 2 : 1);++pass) {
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
        if (pass==1 && runtime.debugRun(R"JS(
            const saved=BdApi.Data.load("UserNotes","BDFDB/notes");
            Object.keys(saved).length===1 && saved["123456789012345678"]==="One ✓"
        )JS")!="true") return fail("reload");
        const auto draft=runtime.commandView(R"({"openDraft":true,"reviewedText":"Review this"})");
        if (draft.find("\"dialog\":true")==draft.npos || !pumpPanel(runtime,50) ||
            !focusSetting(runtime,"Local draft")) return fail("draft");
        dialogKey(runtime,VK_RETURN);
        const auto input=testEdit(runtime);
        if (!input || !SetWindowTextW(input,note ? L"<@123456789012345678>" : L"A B ✨")) return fail("editor");
        SendMessageW(input,EM_SETSEL,0,-1);
        SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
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
} // namespace bp::test
