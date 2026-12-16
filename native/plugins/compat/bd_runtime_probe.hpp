// SPDX-License-Identifier: Apache-2.0
#pragma once
// Test binary only. Each invocation receives one verified, offline source in
// its own process. A local-only command window records registrations.
// No account, clipboard gesture, installed catalog,
// network, persistent storage, shortcut, speech or media provider is attached.
// Keep untrusted console output and exception messages out of the report.
namespace bp::test {
// An unsubscribed listener and a generic Copy row are insufficient.
// Offer synthetic selections to a fresh worker, never execute an item.
// Also record changes to committed local text from field callbacks.
// This reports only fixed example categories, never text from an add-on.
inline int inspectDraftMenus(HWND client,const fs::path& file) {
    if (file.parent_path()!=fs::current_path() || !file.filename().wstring().ends_with(L".plugin.js") ||
        !fs::is_regular_file(file) || !fs::is_regular_file(L"settings-test.flag")) return 2;
    const auto workspace=fs::current_path()/L"fresh-storage";
    if (!fs::create_directory(workspace)) return 2;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    bool registered=false;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.setCommandWindow([&](bool has,bool only){registered=has && only;});
    runtime.enableNativePanel();
    unsigned mask=0;
    const auto finish=[](unsigned bits) {
        std::printf("{\"examples\":%u}\n",bits);
        return 0;
    };
    if (!runtime.loadStorage(workspace,L"menu") || !runtime.start() ||
        runtime.debugRun("BetterPhoenixUI.open=BetterPhoenixUI.copy=()=>false;true")!="true" ||
        !runtime.invokeLifecycle("start") || !registered || !pumpPanel(runtime,50)) return finish(0);
    // Give the menu provider its initial frame. Dismiss a first-run
    // changelog using the same close path as a settings trial.
    runtime.tick();
    if (auto popup=runtime.keyboardPanel()) {
        SendMessageW(popup,WM_CLOSE,0,0);
        if (!pumpPanel(runtime,35) || runtime.keyboardPanel()) return finish(0);
    }
    const auto open=runtime.commandView(R"({"openDraft":true,"reviewedText":"Example"})");
    if (open.find("\"dialog\":true")==open.npos || !pumpPanel(runtime,50) || !focusSetting(runtime,"Local draft"))
        return finish(0);
    dialogKey(runtime,VK_RETURN);
    const auto input=testEdit(runtime);
    if (!input) return finish(0);
    unsigned bit=1;
    for (const wchar_t* sample:{L"Plain text", L"<@123456789012345678>", L"<:wave:123456789012345678>",
        L"https://discord.com/channels/234567890123456789", L"https://discord.com/channels/234567890123456789/345678901234567890",
        L"https://example.org/wave.png", L"https://example.org/article", L"<@&123456789012345678>"}) {
        if (!SetWindowTextW(input,sample)) return finish(0);
        SendMessageW(input,EM_SETSEL,0,-1);
        const auto timer=SetTimer(nullptr,0,600,[](HWND,UINT,UINT_PTR id,DWORD){KillTimer(nullptr,id); EndMenu();});
        if (!timer) return 3;
        SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
        KillTimer(nullptr,timer);
        if (!pumpPanel(runtime,40)) return finish(0);
        const auto popup=popupFor(runtime.keyboardPanel());
        if (popup && popup!=input) {
            RECT rect{};
            if (IsWindowVisible(popup) && GetWindowRect(popup,&rect) && !IsRectEmpty(&rect) && runtime.debugRun(R"JS(
                (() => {
                    const rows=document.popup?.querySelectorAll('[role="menuitem"]')??[];
                    const baseline=new Map([["copy-text","Copy"],["copy-reference","Copy reference"],
                        ["copy-native-link","Copy image link"],["search-google","Search with Google"]]);
                    return Array.from(rows).some(row=>{
                        const label=row.textContent.trim();
                        const box=row.getBoundingClientRect();
                        return label && box.width>0 && box.height>0 && row.props["aria-disabled"]!==true &&
                            baseline.get(row.props.id)!==label;
                    });
                })()
            )JS")=="true") mask|=bit;
            SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
            if (!pumpPanel(runtime,26) || IsWindow(popup) || !IsWindow(input)) return finish(0);
        }
        bit<<=1;
    }
    // Text plugins can work without adding a menu. Start with an empty
    // editor so a previous selection cannot be mistaken for a change.
    if (!mask) {
        dialogKey(runtime,VK_ESCAPE);
        if (!pumpPanel(runtime,40)) return finish(0);
        if (runtime.keyboardPanel()) dialogKey(runtime,VK_ESCAPE);
        if (!pumpPanel(runtime,40) || runtime.keyboardPanel()) return finish(0);
        const auto blank=runtime.commandView(R"({"openDraft":true})");
        if (blank.find("\"dialog\":true")==blank.npos || !pumpPanel(runtime,50) ||
            !focusSetting(runtime,"Local draft")) return finish(0);
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"hello. next",VK_TAB) || !pumpPanel(runtime,60)) return finish(0);
        if (runtime.debugRun(R"JS(
            (() => {
                const value=document.bpDialog?.querySelector('textarea')?.value;
                return typeof value==="string" && value.length>0 && value!=="hello. next";
            })()
        )JS")=="true") mask|=bit;
    }
    if (!runtime.invokeLifecycle("stop") || registered) return finish(0);
    runtime.tick();
    return finish(IsWindow(input) || runtime.keyboardPanel() ? 0 : mask);
}

inline const char* runtimeCause(std::wstring_view error) {
    const auto has=[&](std::wstring_view value) { return error.find(value)!=error.npos; };
    if (has(L"interrupted") || has(L"timed out")) return "timeout";
    if (has(L"out of memory")) return "memory";
    if (has(L"Node modules") || has(L"Node module")) return "node-module";
    if (has(L"unavailable offline") || has(L"Network")) return "resource";
    if (has(L"Phoenix menu") || has(L"text actions")) return "menu";
    if (has(L"connection") || has(L"connected")) return "provider";
    if (has(L"start() and stop()")) return "contract";
    if (has(L"not a function")) return "method";
    if (has(L"not defined")) return "global";
    if (has(L"read property") || has(L"of undefined") || has(L"of null")) return "object";
    if (has(L"TypeError")) return "type";
    if (has(L"RangeError")) return "range";
    if (has(L"SyntaxError")) return "syntax";
    if (has(L"settings") || has(L"Settings")) return "settings";
    return error.empty() ? "no-hook" : "other";
}

inline int inspectBetterDiscord(HWND client, const fs::path& file) {
    if (!file.filename().wstring().ends_with(L".plugin.js") || !fs::is_regular_file(file)) return 2;
    unsigned pending=0;
    compat::JsCompatRuntime runtime(client, {}, file);
    bool registered=false,direct=false;
    runtime.setCommandWindow([&](bool has,bool only) { registered=has; direct=only; });
    runtime.setPendingModules([&](unsigned count) { pending=count; });
    const auto finish=[&](const char* stage, const char* cause, bool settings=false) {
        std::printf("{\"stage\":\"%s\",\"cause\":\"%s\",\"pending\":%u,\"settings\":%s}\n",
                    stage,cause,pending,settings?"true":"false");
        return 0;
    };
    if (!runtime.start()) return finish("evaluate",runtimeCause(runtime.error()));
    if (!runtime.hasLifecycle()) return finish("contract","no-hook");
    if (!runtime.invokeLifecycle("start")) return finish("start",runtimeCause(runtime.lastError()));
    const bool settings=runtime.hasSettings();
    // A module wait is visible at the end of startup, even if stop()
    // unsubscribes correctly. Never count a waiter as a loaded component.
    const unsigned waiting=pending;
    const bool draft=registered && direct;
    commands::Screen window;
    const bool valid=!draft || (window.receive(runtime.commandView({})).empty() &&
        window.commands.size()==1 && window.commands.front().localDraft);
    if (!runtime.invokeLifecycle("stop")) return finish("stop",runtimeCause(runtime.lastError()),settings);
    if (registered || direct) return finish("stop","menu",settings);
    pending=waiting;
    if (!valid) return finish("start","menu",settings);
    return finish(waiting ? "waiting" : draft ? "draft" : "completed","none",settings);
}

// This is a separate process and a fresh profile. Exercise Configure while the
// plugin is disabled, even if the original start() would fail on this client.
// Never invoke start(), grant a provider or activate a plugin control.
// Both probes look for the same named, enabled setting. Dialog buttons
// (e.g. a dependency prompt) do not count. Keep all labels in the worker.
inline std::string firstSettingsSwitch(compat::JsCompatRuntime& runtime) {
    return runtime.debugRun(R"SEL((()=>{
        const labels=new Map();
        for (const button of document.bpDialog.querySelectorAll(".bd-switch")) {
            const p=button.props ?? button;
            if (!p.disabled && p.role==="switch" && typeof p["aria-label"]==="string" &&
                p["aria-label"]) labels.set(p["aria-label"],(labels.get(p["aria-label"])??0)+1);
        }
        for (const [label,count] of labels) if (count===1) return label;
        return "";
    })())SEL");
}

inline int inspectBetterDiscordSettings(HWND client, const fs::path& file) {
    if (!file.filename().wstring().ends_with(L".plugin.js") || !fs::is_regular_file(file)) return 2;
    const auto finish=[](const char* status) {
        std::printf("{\"panel\":\"%s\"}\n",status);
        return 0;
    };
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableSettingsOnly();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    if (!runtime.start()) return finish("evaluate");
    if (!runtime.hasSettings()) return finish("absent");
    if (runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return finish("rejected");
    runtime.tick();
    const auto panel=runtime.keyboardPanel();
    RECT bounds{};
    if (!runtime.settingsDialogOpen() || !panel || !IsWindowVisible(panel) ||
        !GetClientRect(panel,&bounds) || bounds.right<=0 || bounds.bottom<=0 ||
        !dialogShade(client)) return finish("layout");
    // The modal itself supplies one Close button. Require another accessible
    // target before crediting any controls to the plugin.
    Microsoft::WRL::ComPtr<IAccessible> reader;
    long count{};
    if (FAILED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader))) ||
        FAILED(reader->get_accChildCount(&count)) || count<1) return finish("layout");
    reader.Reset();
    const auto text=runtime.debugRun(
        "!!document.bpDialog?.querySelector('.bp-dialog-body')?.textContent?.trim()")=="true";
    const bool hasSwitch=count>1 && !runtime.usesEditorLibrary() && !firstSettingsSwitch(runtime).empty();
    // The renderer may schedule a React commit after handling the close
    // message. Process ordinary worker turns before checking retirement.
    SendMessageW(panel,WM_CLOSE,0,0);
    for (int pass=0;pass<5;++pass) {
        if (pass) Sleep(10);
        runtime.tick();
        if (!runtime.settingsDialogOpen() && !runtime.keyboardPanel() && !dialogShade(client))
            return finish(hasSwitch ? "switch-controls" : count>1 ? (runtime.usesEditorLibrary() ? "library-controls" : "controls") :
                          text ? "text" : "empty");
    }
    return finish("close");
}

// Optional isolated interaction test. Only test-owned storage and a
// framework-rendered switch are eligible. No library installer is activated.
inline int probeConfiguredSwitch(HWND client,const fs::path& file,bool active=false) {
    if (file.parent_path()!=fs::current_path() || !file.filename().wstring().ends_with(L".plugin.js") ||
        !fs::is_regular_file(file) || !fs::is_regular_file(L"settings-test.flag")) return 2;
    const auto workspace=fs::current_path()/L"fresh-storage";
    if (!fs::create_directory(workspace)) return 2;
    const auto finish=[](const char* status) {
        std::printf("{\"switch\":\"%s\"}\n",status);
        return 0;
    };
    ShowWindow(client,SW_SHOWNOACTIVATE);
    std::string control;
    bool original=false;
    for (int pass=0;pass!=2;++pass) {
        compat::JsCompatRuntime runtime(client,{},file);
        if (active) {
            runtime.setCommandWindow([](bool,bool){});
            runtime.enableNativePanel();
        }
        else runtime.enableSettingsOnly();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        if (!runtime.loadStorage(workspace,L"editor") || !runtime.start()) {
            // Keep the public status stable, but distinguish infrastructure
            // and startup failures from an absent settings panel in test logs.
            std::printf("{\"switch\":\"unavailable\",\"pass\":%d,\"stage\":\"%s\"}\n",
                        pass+1,runtimeCause(runtime.error()));
            return 0;
        }
        if (active) {
            if (!runtime.hasLifecycle() || !runtime.invokeLifecycle("start") || !runtime.flushStorage(true))
                return finish("start");
            // A first-run changelog belongs to startup. Dismiss its window
            // without activating any of its actions.
            runtime.tick();
            if (const auto popup=runtime.keyboardPanel()) {
                SendMessageW(popup,WM_CLOSE,0,0);
                runtime.tick();
                if (runtime.keyboardPanel()) return finish("startup-dialog");
            }
        }
        if (!runtime.hasSettings()) return finish("unavailable");
        if (runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return finish("rejected");
        runtime.tick();
        if (!runtime.keyboardPanel() || !runtime.settingsDialogOpen()) return finish("layout");
        const auto nextLabel=firstSettingsSwitch(runtime);
        if (!pass) control=nextLabel;
        if (control.empty()) return finish("no-switch");
        if (nextLabel!=control) return finish("changed-layout");
        if (!focusSetting(runtime,control.c_str())) return finish("focus");
        const auto state=[&]{return runtime.debugRun(R"SEL((()=>{
            const props=document.activeElement?.props;
            return props?.role==="switch" && !props.disabled ?
                String(props["aria-checked"]) : "unavailable";
        })())SEL");};
        auto before=state();
        if (before!="true" && before!="false") return finish("state");
        if (!pass) {
            original=before=="true";
            dialogKey(runtime,VK_RETURN);
            if (state()!=(original ? "false" : "true")) return finish("change");
        } else if ((before=="true")==original) return finish("reset");
        SendMessageW(runtime.keyboardPanel(),WM_CLOSE,0,0);
        runtime.tick();
        if (runtime.settingsDialogOpen() || runtime.keyboardPanel()) return finish("close");
        if (active && !runtime.invokeLifecycle("stop")) return finish("stop");
        if (!runtime.flushStorage(true)) return finish("storage");
        runtime.stop();
    }
    return finish("persisted");
}

// Feed an original plugin an isolated Flux action with local artwork. No
// account, session, audio device or network provider participates. Require
// the plugin to emit a fresh sheet for each change and remove it on stop.
inline int probeArtwork(HWND client,const fs::path& file) {
    if (file.parent_path()!=fs::current_path() || !file.filename().wstring().ends_with(L".plugin.js") ||
        !fs::is_regular_file(file) || !fs::is_regular_file(L"settings-test.flag") ||
        !fs::create_directory(L"palette")) return 2;
    compat::JsCompatRuntime runtime(client,{},file);
    if (!runtime.start() || !runtime.hasLifecycle() || !runtime.invokeLifecycle("start")) return 3;
    std::string css,last;
    (void)runtime.takeStyleSource(css);
    if (runtime.debugRun(R"ART((()=>{
        const dispatcher=BdApi.Webpack.getByKeys("subscribe","dispatch");
        globalThis.playFixture=(color)=>{
            const canvas=document.createElement("canvas");
            canvas.width=canvas.height=16;
            const context=canvas.getContext("2d");
            context.fillStyle=color;
            context.fillRect(0,0,16,16);
            dispatcher.dispatch({type:"SELF_PRESENCE_STORE_UPDATE",activities:[{
                type:2,name:"Spotify",details:color,state:"Local artwork",
                assets:{large_image:canvas.toDataURL()}
            }]});
            return true;
        };
        return true;
    })())ART")!="true") return 4;
    for (unsigned pass=0;pass<2;++pass) {
        if (runtime.debugRun(pass ? "playFixture('#0000cc')" : "playFixture('#00cc00')")!="true") return 5;
        css.clear();
        for (int i=0;i<10;++i) {
            runtime.tick();
            if (runtime.takeStyleSource(css) && !css.empty()) break;
        }
        if (css.empty() || css==last || !runtime.lastError().empty()) return 6;
        last=css;
        std::ofstream out(pass ? "palette/second.theme.css" : "palette/first.theme.css",std::ios::binary);
        out<<css;
        out.close();
        if (!out) return 7;
    }
    if (!runtime.invokeLifecycle("stop") || !runtime.takeStyleSource(css) || !css.empty()) return 8;
    std::puts("{\"artwork\":true}");
    return 0;
}
} // namespace bp::test
