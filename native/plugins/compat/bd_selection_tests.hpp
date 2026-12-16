// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// Run an unchanged external add-on in an isolated, portable worker. Capture
// the explicit open request at the boundary, never launch a real browser.
inline bool originalTextActions(HWND client) {
    const auto root=fs::canonical(fs::current_path());
    const auto file=root/L"data/plugins/ADifferentSearch.plugin.js";
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag") ||
        !fs::is_regular_file(file) || fs::file_size(file)>65536) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    bool registered=false,direct=false;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.setCommandWindow([&](bool has,bool only){registered=has;direct=only;});
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableNativePanel();
    const auto fail=[&](const char* stage) {
        std::printf("FAIL BetterDiscord text actions %s %.180ls %.180ls\n",stage,runtime.error().c_str(),runtime.lastError().c_str());
        for (const auto& line:runtime.pluginLog()) std::printf("  %.220s\n",line.c_str());
        return false;
    };
    if (!runtime.loadStorage(root,L"text-actions-test") || !runtime.start() ||
        !runtime.invokeLifecycle("start") || !runtime.hasSettings() || !pumpPanel(runtime,50)) return fail("start");
    runtime.tick();
    if (!registered || !direct || runtime.debugRun(R"JS(
        globalThis.requested=[];
        BetterPhoenixUI.open=url=>{requested.push(url);return true;};
        typeof window.open==="function" && !globalThis.VencordHost &&
        BdApi.Patcher.getPatchesByCaller("ADifferentSearch").length===1
    )JS")!="true") return fail("registration");
    if (runtime.debugRun(R"JS(
        (()=>{
            const api=BdApi.Webpack;
            const match=api.getBySource(/search-google/g,{raw:true});
            const mapped=api.getBySource("search-google",{map:{selection:api.Filters.byStrings("copy-text")}});
            if (!match || match.exports.default!==mapped?.selection ||
                api.getAllBySource(/search-google/g).length!==1 || api.getBySource("not-a-real-factory")) return false;
            const previous=match.exports.default;
            const off=BdApi.Patcher.before("lookup",mapped,"selection",()=>{});
            const live=previous===mapped.selection && mapped.selection===match.exports.default &&
                BdApi.Patcher.getPatchesByCaller("lookup").length===1;
            off();
            return live && !BdApi.Patcher.getPatchesByCaller("lookup").length;
        })()
    )JS")!="true") return fail("source lookup and mapped method");
    const auto selected=runtime.commandView(R"({"openDraft":true,"reviewedText":"Selected sample"})");
    if (selected.find("\"dialog\":true")==selected.npos || !pumpPanel(runtime,50) ||
        runtime.debugRun("document.bpDialog.querySelector('textarea').value")!="Selected sample")
        return fail("reviewed selection");
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.debugRun("!document.bpDialog && !document.bpEditorPreview")!="true")
        return fail("selection lifetime");
    commands::Screen choices;
    const auto call=[&](const std::string& request){return choices.receive(runtime.commandView(request)).empty();};
    if (!call({}) || choices.commands.size()!=1 || !choices.commands.front().localDraft ||
        !call(choices.choose(0)) || !call(choices.run()) || !choices.dialog) return fail("local command");
    runtime.tick();
    RECT box{};
    if (!pumpPanel(runtime,50) || !centeredDialog(runtime,client,560,box) ||
        !focusSetting(runtime,"Local draft")) return fail("local focus");
    dialogKey(runtime,VK_RETURN);
    auto input=testEdit(runtime);
    if (!input || GetWindowTextLengthW(input)) return fail("text area or retained selection");
    if (runtime.debugRun(R"JS(
        globalThis.menuCalls=0;
        globalThis.appendAction=(menu,props)=>{
            if (props.target.tagName.toLowerCase()!=="textarea") return;
            menuCalls++;
            menu.props.children.push(BdApi.ContextMenu.buildItem({id:"probe",label:"Added action"}));
        };
        globalThis.draftCalls=0;
        globalThis.cancelDraft=BdApi.ContextMenu.patch("textarea-context", (tree,props) => {
            const text=BdApi.Webpack.getStore("DraftStore").getDraft(props.channel.id,0);
            if (text.includes("A B ✨") && props.target.tagName.toLowerCase()==="textarea") draftCalls++;
        });
        globalThis.regexCalls=0;
        globalThis.onMatch=()=>{regexCalls++;};
        globalThis.cancelPattern=BdApi.ContextMenu.patch("mess*",appendAction);
        BdApi.ContextMenu.patch("mess*",appendAction);
        BdApi.ContextMenu.patch(/^message$/gi,onMatch);
        true
    )JS")!="true") return fail("patch subscriptions");
    for (int index=0;index<100;++index) {
        const bool pointer=index%2!=0;
        if (index==2 && runtime.debugRun(R"JS(
            cancelPattern();
            cancelDraft();
            BdApi.ContextMenu.unpatch(/^message$/gi,onMatch);
            if (menuCalls!==2 || regexCalls!==2 || draftCalls!==2) console.error("menu callback counts",menuCalls,regexCalls,draftCalls);
            menuCalls===2 && regexCalls===2 && draftCalls===2
        )JS")!="true") return fail("unpatch");
        if (!SetWindowTextW(input,L"off\r\nA B ✨ tail")) return fail("text");
        SendMessageW(input,EM_SETSEL,5,10);
        POINT where{20,26};
        if (!ClientToScreen(input,&where)) return fail("anchor");
        const auto timer=SetTimer(nullptr,0,800,[](HWND,UINT,UINT_PTR id,DWORD) {
            KillTimer(nullptr,id);
            EndMenu();
        });
        SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),
            pointer ? MAKELPARAM(where.x,where.y) : -1);
        if (timer) KillTimer(nullptr,timer);
        if (!pumpPanel(runtime,index<2?50:8)) return fail("render");
        runtime.tick();
        const auto menu=popupFor(runtime.keyboardPanel());
        if (!menu || menu==input || runtime.debugRun(R"JS(
            String(document.getSelection())==="A B ✨" &&
            document.popup?.textContent.includes("Search with Startpage") &&
            !document.popup.textContent.includes("Google")
        )JS")!="true") return fail("original menu label");
        if (runtime.debugRun("document.popup.textContent.includes('Added action')")!=(index<2?"true":"false"))
            return fail("additional action");
        if (index>=2) SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
        else if (pointer) chooseMenuItem(runtime,menu,32,20);
        else {
            SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
            SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
        }
        runtime.tick();
        if (!pumpPanel(runtime,index<2?40:8) || IsWindow(menu) || !IsWindow(input) ||
            runtime.debugRun("BdApi.Patcher.getPatchesByCaller('ADifferentSearch').length")!="1")
            return fail("selection cleanup");
    }
    if (runtime.debugRun(R"JS(menuCalls===2 && regexCalls===2 && requested.length===2 && requested.every(value=>
        value==="https://startpage.com/sp/search?query=A%20B%20%E2%9C%A8"))JS")!="true") return fail("URL");
    if (runtime.debugRun(R"JS(
        globalThis.referenceHits=[];
        globalThis.removeReferences=["user-context","expression-picker","channel-context","guild-context","image-context"].map(
            id=>BdApi.ContextMenu.patch(id,(tree,props)=>{
                const {user,channel,guild,emoji,target}=props;
                if (props.message || !target || (emoji && (target.dataset.id!==emoji.id ||
                    !target.firstChild.src.endsWith(".gif")))) throw Error("Incorrect menu payload");
                if (id==="image-context" && (props.src!=="https://example.org/square.png?x=1" ||
                    target.src!==props.src || !tree.props.children[0].props.children.some(row=>
                        row.props.id==="copy-native-link"))) throw Error("Incorrect image target");
                referenceHits.push([id,user?.id,channel?.id,props.guildId,guild?.id,emoji?.name].join("/"));
                tree.props.children.push(BdApi.ContextMenu.buildItem({id:"selected-target",label:"Custom action"}));
            }));
        true
    )JS")!="true") return fail("reference listeners");
    for (const auto* value:{L"<@123456789012345678>",L"<a:wave:123456789012345678>",
            L"https://discord.com/channels/234567890123456789/345678901234567890",
            L"https://discord.com/channels/234567890123456789", L"https://example.org/square.png?x=1"}) {
        if (!SetWindowTextW(input,value)) return fail("set reference");
        SendMessageW(input,EM_SETSEL,0,-1);
        SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
        if (!pumpPanel(runtime,50)) return fail("reference frame");
        const auto menu=popupFor(runtime.keyboardPanel());
        if (!menu || menu==input || runtime.debugRun(R"JS(
            document.popup?.textContent.includes("Custom action") && !document.popup.textContent.includes("Startpage")
        )JS")!="true") return fail("reference action routing");
        SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
        if (!pumpPanel(runtime,25) || IsWindow(menu) || !IsWindow(input)) return fail("dismiss reference menu");
    }
    if (runtime.debugRun(R"JS(
        removeReferences.forEach(remove=>remove());
        JSON.stringify(referenceHits)===JSON.stringify([
            "user-context/123456789012345678////","expression-picker/////wave",
            "channel-context//345678901234567890/234567890123456789//",
            "guild-context///234567890123456789/234567890123456789/", "image-context/////"
        ]) && requested.length===2
    )JS")!="true") return fail("typed reference payloads");
    std::puts("PASS BetterDiscord user, emoji, channel and server reference routing and dismissal");
    if (!runtime.invokeLifecycle("stop") || registered || direct ||
        runtime.debugRun(R"JS(!document.popup && !document.bpDialog && !document.bpEditorPreview &&
            BdApi.Patcher.getPatchesByCaller("ADifferentSearch").length===0)JS")!="true")
        return fail("stop with draft open");
    runtime.tick();
    if (IsWindow(input)) return fail("native editor retirement");
    runtime.stop();
    std::puts("PASS original BetterDiscord text actions, 100 menus, pointer, keyboard, wildcard, regex, cleanup");
    for (int pass=0;pass<2;++pass) {
        compat::JsCompatRuntime settings(client,{},file);
        settings.setCommandWindow([](bool,bool){});
        settings.enableNativePanel();
        settings.setPanelDpiResolver([](HWND){return 96u;});
        if (!settings.loadStorage(root,L"text-actions-test") || !settings.start() ||
            !settings.invokeLifecycle("start")) return fail("settings startup");
        settings.tick();
        const auto result=settings.editSettings({});
        settings.tick();
        RECT rect{};
        if (result.find("\"dialog\":true")==result.npos ||
            !centeredDialog(settings,client,560,rect) || settings.debugRun(R"JS(
                document.bpDialog?.querySelectorAll(".bd-setting-input").length===2 &&
                document.bpDialog.querySelectorAll(".bd-setting-options button").length===10 &&
                document.bpDialog.querySelector(".marginBottom20-bp")!=null &&
                document.bpDialog.textContent.includes("manually provide")
            )JS")!="true") {
            std::printf("FAIL original component %s %.260s\n",result.c_str(),
                settings.debugRun("document.bpDialog?.textContent").c_str());
            return false;
        }
        if (!pass) {
            if (!saveDialog(settings,rect,root/L"bd-text-settings.png")) return fail("original component image");
            const auto choose=[&](const wchar_t* label) {
                // A nonselected radio option is addressable by name without
                // activating every intermediate engine on the way to it.
                SettingControl control;
                return findSetting(settings,label,control,true);
            };
            if (!choose(L"duckduckgo") || settings.debugRun(R"JS(
                document.bpDialog.textContent.includes("Try full option") &&
                BdApi.Data.load("ADifferentSearch","settings")?.searchEngineName==="startpage"
            )JS")!="true") return fail("preset requires explicit retry");
            if (!choose(L"Try full option") || settings.debugRun(R"JS(
                !document.bpDialog.textContent.includes("Try full option") &&
                BdApi.Data.load("ADifferentSearch","settings")?.searchEngineName==="duckduckgo"
            )JS")!="true" || !choose(L"brave") ||
                settings.debugRun("BdApi.Data.load('ADifferentSearch','settings')?.searchEngineName")!="brave")
                return fail("full radio option");
            const auto enter=[&](const char* label,const wchar_t* text) {
                if (!focusSetting(settings,label)) return false;
                dialogKey(settings,VK_RETURN);
                return typeSetting(settings,text,VK_RETURN);
            };
            if (!enter("Search Engine Name",L"example") ||
                !enter("Search Engine URL",L"https://example.org/find?q=")) return fail("custom fields");
        }
        if (settings.debugRun(R"JS(
            (()=>{
                const data=BdApi.Data.load("ADifferentSearch","settings");
                const fields=document.bpDialog.querySelectorAll(".bd-setting-input");
                return data?.searchEngineName==="example" && data.searchEngineURL==="https://example.org/find?q=" &&
                    fields[0].props.value===data.searchEngineName && fields[1].props.value===data.searchEngineURL;
            })()
        )JS")!="true") return fail(pass ? "settings after reload" : "custom setting changes");
        dialogKey(settings,VK_ESCAPE);
        if (!settings.invokeLifecycle("stop") || !settings.flushStorage(true)) return fail("settings close");
        settings.stop();
    }
    std::puts("PASS original BetterDiscord component factory, native text fields, persisted and restored settings");
    return true;
}
}
