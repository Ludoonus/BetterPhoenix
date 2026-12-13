// SPDX-License-Identifier: Apache-2.0
#pragma once

// Include only in the native package test. The small plugin below uses
// public menu APIs and runs in the same worker runtime as imported sources.
namespace bp::test {
inline bool ownedMenuPatches(HWND client,const fs::path& workspace) {
    const auto folder=workspace/L"menu-patch-test";
    fs::create_directories(folder);
    const auto source=folder/L"index.tsx";
    std::ofstream(source) << R"TS(
        import definePlugin from "@utils/types";
        import { React, Menu, ContextMenuApi } from "@webpack/common";
        import { addContextMenuPatch, addGlobalContextMenuPatch, removeContextMenuPatch,
            removeGlobalContextMenuPatch, findGroupChildrenByChildId as find,
            navPatches, globalPatches } from "@api/ContextMenu";
        const original = <Menu.MenuGroup><Menu.MenuItem id="old-id" label="Old" /></Menu.MenuGroup>;
        const base = [[null, original]];
        const state = globalThis.probe = { calls: [], chosen: "", closes: 0,
            clean: () => !navPatches.size && !globalPatches.size,
            intact: () => original.props.children.props.id === "old-id" };
        function local(items, props, number) {
            state.calls.push(props.name + number);
            const group = find(["absent","old-"], items, true);
            if (!group || group !== find("old-id", items) || find("old", items) !== null) throw Error("Lookup");
            group.splice(0,1,<Menu.MenuItem id="new" label="Patched" action={() => state.chosen = props.name} />);
        }
        function globalPatch(nav, items, props) {
            if (nav !== "notes" || props.name !== "Read" || !find("new",items)) throw Error("Order");
            state.calls.push("global");
        }
        export default definePlugin({
            name:"MenuOwner",
            patches:[{find:"#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
                replacement:{match:/(Account)/,replace:"$self.Widget,{Base:$1,"}}],
            start() {
                const unused = () => { throw Error("removed"); };
                addGlobalContextMenuPatch(unused);
                if (!removeGlobalContextMenuPatch(unused) || removeGlobalContextMenuPatch(unused)) throw Error("Global removal");
                addContextMenuPatch(["a","b"], unused);
                if (removeContextMenuPatch(["a","b","b"],unused).join() !== "true,true,false") throw Error("Removal");
                addContextMenuPatch("notes", () => { throw Error("deliberate patch failure"); });
                addContextMenuPatch(["notes","other"], local);
                addContextMenuPatch("notes", local);
                addGlobalContextMenuPatch(globalPatch);
            },
            Widget() {
                return <div style={{padding:"10px"}} onContextMenu={e => ContextMenuApi.openContextMenu(e,
                    () => <Menu.Menu navId="notes" contextMenuAPIArguments={[{name:"Read"},7]}
                        onClose={() => state.closes++}>{base}</Menu.Menu>)}>
                    Open notes
                </div>;
            }
        });
    )TS";
    const auto file=folder/L"owner.vencord.js";
    std::ofstream(file,std::ios::binary) << vencord::compile(source).script;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL menu owner start %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str()); return false;
    }
    runtime.tick();
    for (int n=1;n<=2;++n) {
        const auto menu=openMenu(runtime,client,22,14);
        if (!menu || runtime.debugRun("probe.intact() && probe.calls.join() === 'Read7,global'")!="true") {
            std::printf("FAIL menu order window=%d calls=%s error=%ls\n",!!menu,
                runtime.debugRun("probe.calls.join()").c_str(),runtime.lastError().c_str());
            return false;
        }
        if (n==1) chooseMenuItem(runtime,menu,28,16);
        else {
            SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
            SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
            runtime.tick();
        }
        if (IsWindow(menu) || runtime.debugRun("probe.chosen")!="Read" ||
            runtime.debugRun("probe.closes")!=std::to_string(n)) {
            std::printf("FAIL menu action %d result=%s\n",n,runtime.debugRun("JSON.stringify(probe)").c_str()); return false;
        }
        runtime.debugRun("probe.calls=[];probe.chosen=''");
    }
    if (runtime.pluginLog().size()!=2 ||
        runtime.pluginLog().front().find("deliberate patch failure")==std::string::npos ||
        !runtime.invokeLifecycle("stop") || runtime.debugRun("probe.clean()")!="true") return false;
    runtime.stop();
    ShowWindow(client,SW_HIDE);
    std::puts("PASS Vencord menu patches group lookup order isolation errors mouse keyboard teardown");
    return true;
}

// Run only after check-portable verifies the pinned archive and the native
// picker installs its original entry. The provider owns an off-screen test
// surface. It supplies local text and records URLs without launching anything.
inline bool originalSearchMenu(HWND client) {
    const auto root=fs::current_path();
    const auto script=root/L"data/plugins/vc-ReplaceGoogleSearch.vencord.js";
    if (!root.filename().wstring().starts_with(L"portable-") ||
        !fs::is_regular_file(root/L"portable.flag") || !fs::is_regular_file(script)) return false;
    PluginArchive archive(root/L"Vencord.zip");
    const auto& entries=archive.entries();
    const auto entry=std::find_if(entries.begin(),entries.end(),[](const auto& item){
        return item.label=="replaceGoogleSearch";
    });
    std::ifstream input(script,std::ios::binary);
    const std::string installed((std::istreambuf_iterator<char>(input)),{});
    if (entry==entries.end() || installed!=vencord::compile(archive,*entry).script) return false;
    compat::JsCompatRuntime runtime(client,{},script);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || runtime.invokeLifecycle("start") ||
        runtime.lastError().find(L"Phoenix menu unavailable: message")==std::wstring::npos) {
        std::printf("FAIL missing menu provider %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    if (runtime.debugRun(R"JS((() => {
        const React = BdApi.React, Menu = VencordHost.modules.get("menu-components");
        const original = React.createElement(Menu.MenuGroup, null,
            React.createElement(Menu.MenuItem, { id:"search-google", label:"Original", action:() => test.original++ }));
        const test = globalThis.test = { selected:"", original:0, requests:[], active:0 };
        globalThis.open = (...args) => test.requests.push(args);
        document.getSelection = () => test.selected;
        globalThis.BetterPhoenixMenus = {
            register(id, show) {
                if (id !== "message" || test.active) throw Error("Unexpected registration");
                test.active++;
                test.show = show;
                return () => test.active--;
            }
        };
        const target = document.createElement("div");
        target.style.padding = "10px";
        target.textContent = "Sample text";
        target.addEventListener("contextmenu", event => test.show(event, {
            children: original, contextMenuAPIArguments: [{}]
        }));
        document.body.appendChild(target);
        return true;
    })())JS")!="true" || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL search registration %ls\n",runtime.lastError().c_str()); return false;
    }
    // The default setting produces a nested group. Exercise the installed
    // plugin's actual engine URLs without allowing a browser to open.
    runtime.tick();
    runtime.debugRun("test.selected='  tea & cake  '");
    for (int pointer=0;pointer<2;++pointer) {
        const auto menu=openMenu(runtime,client,22,14);
        if (!menu) {
            std::printf("FAIL default search menu %ls\n",runtime.lastError().c_str()); return false;
        }
        if (pointer) SendMessageW(menu,WM_MOUSEMOVE,0,MAKELPARAM(30,20));
        else {
            SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
            SendMessageW(menu,WM_KEYDOWN,VK_RIGHT,0);
        }
        runtime.tick();
        RECT r{};
        if (!GetClientRect(menu,&r) || r.right!=480 || r.bottom<200) {
            std::printf("FAIL search flyout %ldx%ld %ls\n",r.right,r.bottom,runtime.lastError().c_str());
            return false;
        }
        if (pointer) chooseMenuItem(runtime,menu,274,30);
        else {
            SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
            SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
            runtime.tick();
        }
        if (IsWindow(menu)) return false;
    }
    if (runtime.debugRun(R"JS(test.requests.length===2 && test.original===0 &&
        test.requests[0][0]==="https://duckduckgo.com/?q=tea%20%26%20cake" &&
        test.requests[1][0]==="https://www.google.com/search?q=tea%20%26%20cake")JS")!="true") {
        std::printf("FAIL submenu callback %s\n",runtime.debugRun("JSON.stringify(test.requests)").c_str());
        return false;
    }
    runtime.debugRun("test.requests=[]");
    std::puts("PASS original ReplaceGoogleSearch default submenu keyboard mouse and captured URLs");
    const auto result=runtime.editSettings(R"({"key":"replacementEngine","input":"3"})");
    if (result.find("DuckDuckGo")==std::string::npos) {
        std::printf("FAIL search engine setting %s\n",result.substr(0,180).c_str());return false;
    }
    runtime.tick();
    for (int n=0;n<3;++n) {
        runtime.debugRun(n==1?"test.selected='  text & tea  '":"test.selected=''");
        const auto menu=openMenu(runtime,client,22,14);
        if (!menu) {
            std::printf("FAIL search menu %d %ls\n",n,runtime.lastError().c_str()); return false;
        }
        SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
        SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
        runtime.tick();
        if (IsWindow(menu)) return false;
    }
    if (runtime.debugRun(R"JS(test.original===2 && test.requests.length===1 &&
        test.requests[0][0]==="https://duckduckgo.com/?q=text%20%26%20tea" &&
        test.requests[0][1]==="_blank" && test.active===1)JS")!="true") {
        std::printf("FAIL original search callback %s\n",runtime.debugRun("JSON.stringify(test)").c_str()); return false;
    }
    if (!runtime.invokeLifecycle("stop") ||
        runtime.debugRun("test.show(null,{});test.active===0 && !document.popup")!="true") return false;
    runtime.stop();
    ShowWindow(client,SW_HIDE);
    std::puts("PASS original ReplaceGoogleSearch unchanged native menu selection action URL capture restoration cleanup");
    return true;
}
} // namespace bp::test
