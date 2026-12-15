// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../shortcut_queue.hpp"
#include "../public_controls.hpp"

namespace bp::test {

inline bool themeSwitches() {
    using namespace bp::compat;
    addon::ShortcutQueue keys{};
    for (unsigned pass=0; pass<30; ++pass) {
        if (keys.pending() || keys.front() || keys.frontTicket() || keys.enqueue(0)) return false;
        for (int n=0; n<keys.capacity; ++n)
            if (!keys.enqueue(MAKEWORD(VK_F1+n, HOTKEYF_CONTROL),n+1)) return false;
        if (keys.enqueue(VK_F10)) return false;
        for (int n=0; n<keys.capacity; ++n) {
            if (!keys.pending() || keys.front()!=MAKEWORD(VK_F1+n,HOTKEYF_CONTROL) || keys.frontTicket()!=n+1) return false;
            keys.complete();
        }
    }
    if (keys.pending()) return false;
    // Check composition against sequential execution, including opposite
    // requests and two independent toggles of the same bit.
    for (uint32_t before : {0u, 1u, 0xffffffffu})
        for (const auto a : {ThemeChanges{7,1,0}, ThemeChanges{7,1,1}, ThemeChanges{7,0,1}})
            for (const auto b : {ThemeChanges{7,1,0}, ThemeChanges{7,1,1}, ThemeChanges{7,0,1}}) {
                auto both=a;
                both.append(b);
                if (both.empty() || both.apply(before)!=b.apply(a.apply(before))) return false;
                both.append({8,3,3});
                if (both.apply(before)!=b.apply(a.apply(before))) return false;
            }
    const PluginRecord item{"Test","Test","test.theme.css","0.1","Ada","Blue"};
    std::vector<PluginRecord> entries(32,item);
    auto snapshot=ThemeSnapshot::build(entries,1,0);
    ThemeCatalog catalog;
    catalog.adopt(snapshot);
    if (catalog.entries!=entries || !catalog.update(31,ThemeCatalog::Enable) ||
        !catalog.update(31,ThemeCatalog::Query) || catalog.update(32,ThemeCatalog::Enable) ||
        catalog.take().apply(0)!=0x80000000u || !catalog.take().empty()) return false;
    catalog.setQuickCss(false);
    catalog.update(31,ThemeCatalog::Disable);
    auto combined=catalog.take();
    if (combined.empty() || combined.applyQuickCss(true) || combined.apply(0xffffffffu)!=0x7fffffffu) return false;
    catalog.setQuickCss(true);
    catalog.update(31,ThemeCatalog::Enable);
    combined.append(catalog.take());
    if (!combined.applyQuickCss(false) || combined.apply(0)!=0x80000000u) return false;
    combined.append({2,0,0,false,ThemeChanges::Disable});
    if (!combined.applyQuickCss(false)) return false;
    addon::SharedControls bridge{};
    DWORD epoch{};
    std::string rows;
    if (!bridge.publish("[]") || !bridge.receive(GetCurrentProcessId(),epoch,rows) ||
        !epoch || rows.empty() || bridge.publish(std::string(maxControlBytes+1,'a'))) return false;
    ControlEdit edit{"Example","enabled",GetCurrentProcessId(),epoch,1.0};
    if (!bridge.inbound.put(edit) || bridge.inbound.put(edit) || bridge.takeInput()!="control:enabled:1" ||
        !bridge.takeInput().empty()) return false;
    if (!bridge.inbound.put(edit) || !bridge.publish("[]") || !bridge.takeInput().empty()) return false;
    edit.key="untrusted:key";
    if (bridge.outbound.put(edit)) return false;
    if (!PublicControls::lookup("truncated","Example").empty()) return false;
    catalog.update(2,ThemeCatalog::Toggle);
    catalog.adopt(ThemeSnapshot::build({item},2,1));
    if (!catalog.take().empty() || catalog.enabled!=1) return false;
    snapshot.metadata.pop_back();
    if (!snapshot.entries().empty()) return false;
    entries.push_back(item);
    try { ThemeSnapshot::build(entries,3,0); return false; }
    catch (const std::length_error&) {}
    return true;
}

inline bool themeWorker(HWND client,const fs::path& workspace,const fs::path& app) {
    if (!themeSwitches()) return false;
    PluginHost host(workspace,client);
    host.isolateScripts(app);
    host.setClientWindowResolver([client] { return client; });
    const auto target=workspace/L"Target.plugin.js";
    std::ofstream(target) << "/** @name ActionTarget */\nmodule.exports={start(){throw Error('Unapproved start')},stop(){}};";
    const auto other=host.installScript(target);
    const auto source=workspace/L"ThemeObserver.plugin.js";
    std::ofstream(source) << R"JS(/**
     * @name ThemeObserver
     * @version 1
     * @author Tests
     * @description Theme API contract
     */
    const api = new BdApi("ThemeObserver").Themes;
    const row = api.get("Ocean");
    const rows = api.getAll();
    if (!row || row !== BdApi.Themes.get("blue.theme.css") || row !== rows[0] ||
        row.name !== "Ocean" || row.id !== row.name || row.version !== "1.2" ||
        row.author !== "Test" || row.description !== "Blue" || row.filename !== "blue.theme.css" ||
        !Object.isFrozen(row) || "path" in row || "css" in row || "url" in row ||
        rows.length !== 2 || api.get("../blue.theme.css") || api.get(null) ||
        api.get("Ocean\0extra") || api.isEnabled("unknown") || api.isEnabled(row.name))
        throw Error("Bad theme registry");
    rows.pop();
    if (api.getAll().length !== 2 || !api.isEnabled("light.css")) throw Error("Bad initial state");
    module.exports = {
        start() {
            const {Plugins} = new BdApi("ThemeObserver");
            if (Plugins.enable("missing") || Plugins.enable("ThemeObserver") || Plugins.reload("ActionTarget") ||
                !Plugins.enable("Target.plugin.js") || !Plugins.enable("ActionTarget") ||
                Plugins.isEnabled("ActionTarget") || !BdApi.Plugins.reload("ThemeObserver"))
                throw Error("Plugin proposals must respect state and aliases");
            this.handle = e => {
                if (!Plugins.disable("ThemeObserver")) throw Error("Disable request");
                if (e.keyCode !== 119 || e.code !== "F8" || e.ctrlKey || e.altKey || e.shiftKey)
                    throw Error("Wrong shortcut");
                api.toggle("Ocean");
                e.preventDefault();
                e.stopImmediatePropagation();
            };
            document.body.addEventListener("keydown",this.handle,true);
            document.body.addEventListener("keydown",() => { api.toggle("Light"); });
            if (api.enable("missing") || !api.enable("Ocean") || api.enable("blue.theme.css") ||
                !api.isEnabled("blue.theme.css") || !api.disable("Light") || api.disable("Light"))
                throw Error("Bad switch results");
            api.toggle("Ocean");
            if (api.isEnabled("Ocean")) throw Error("Toggle did not update state");
            api.toggle("blue.theme.css");
            this.timer = setInterval(() => {
                const next = api.get("New");
                if (next && !api.get("Ocean") && api.getAll().length === 1 && !api.isEnabled("new.css")) {
                    clearInterval(this.timer);
                    api.toggle(next.name);
                }
            }, 25);
        },
        stop() { document.body.removeEventListener("keydown",this.handle,true); clearInterval(this.timer); }
    };
    )JS";
    const auto id=host.installScript(source);
    host.scan();
    host.setThemeLibrary({{"Ocean","Ocean","blue.theme.css","1.2","Test","Blue"},
                          {"Light","Light","light.css","","",""}},2);
    if (!host.setEnabled(id,true)) {
        std::fwprintf(stderr,L"Theme worker failed: %ls\n",host.status(id).c_str());
        return false;
    }
    const auto wait=[&](uint32_t before,uint32_t expected) {
        for (int i=0;i<80;++i) {
            const auto delta=host.takeThemeChanges();
            if (!delta.empty()) return delta.apply(before)==expected;
            pumpFor(std::chrono::milliseconds(35));
            if (!host.stopTimedOut().empty()) break;
        }
        return false;
    };
    if (!wait(2,1)) return false;
    const auto requested=host.takeRequest(id), reload=host.takeRequest(id);
    if (!requested || !reload || host.hasRequest(id) || requested->id!="ActionTarget" ||
        requested->action!=compat::PluginAction::Enable || reload->id!="ThemeObserver" ||
        reload->action!=compat::PluginAction::Reload || host.status(other)==L"Running in a separate process")
        return false;
    host.confirmThemes(1);
    if (!host.shortcut(id)) return false;
    for (unsigned press=0; press<3; ++press) if (!host.shortcut(id,VK_F8)) {
        std::printf("FAIL dropped shortcut %u while the worker was busy\n", press+1); return false;
    }
    for (int n=0; host.pendingShortcut() && n<80; ++n) pumpFor(std::chrono::milliseconds(15));
    if (host.pendingShortcut() || !wait(1,0)) return false;
    std::puts("PASS consecutive shortcut delivery and final theme state");
    host.confirmThemes(0);
    // Remove a target after queuing a request. Review must reject the old
    // catalog revision even though the requesting worker is still alive.
    if (!host.hasRequest(id)) return false;
    host.archiveScript(other);
    if (host.takeRequest(id)) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    host.setThemeLibrary({{"New","New","new.css","","",""}},0);
    const bool refreshed=wait(0,1);
    ShowWindow(client,SW_HIDE);
    if (!refreshed || !host.setEnabled(id,false)) return false;
    host.archiveScript(id);
    std::puts("PASS BdApi.Themes metadata, aliases, state, coalescing, worker refresh and stale requests");
    return true;
}
// Optional portable test. The caller verifies the pinned source before and
// after the test. Configure the plugin through its native form, never by
// writing a plugin-specific settings file or replacing the plugin's logic.
inline bool originalThemeShortcut(HWND client) {
    const auto folder=fs::canonical(fs::current_path());
    if (!folder.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(folder/L"portable.flag")) return false;
    const auto source=folder/L"data/plugins/toggleYourStuff.plugin.js";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<2;++pass) {
        compat::ThemeCatalog themes;
        themes.adopt(compat::ThemeSnapshot::build({{"Breeze","Breeze","test.theme.css","1","Example",""}},1,0));
        compat::JsCompatRuntime runtime(client,{},source);
        runtime.enableNativePanel();
        runtime.setThemeCatalog(themes);
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* stage) {
            std::printf("FAIL original theme shortcut %s %ls %ls\n",stage,runtime.error().c_str(),runtime.lastError().c_str());
            for (const auto& entry:runtime.pluginLog()) std::printf("  %s\n",entry.c_str());
            return false;
        };
        if (!runtime.loadStorage(folder,L"form-shortcut-test") || !runtime.start() ||
            !runtime.invokeLifecycle("start") || !runtime.flushStorage(true) || !runtime.hasSettings() ||
            !runtime.shortcut()) return fail("start");
        runtime.tick();
        if (!pass) {
            const auto response=runtime.editSettings({});
            RECT r{};
            if (response.find("\"dialog\":true")==response.npos || !centeredDialog(runtime,client,560,r)) {
                std::printf("Settings result %s\n",response.c_str());
                return fail("open");
            }
            // A short viewport must preserve the control's accessible name,
            // but grant neither pointer coverage nor a visible edit box.
            RECT view{};
            const auto resize=[&](LONG h) {
                if (!SetWindowPos(client,nullptr,0,0,view.right-view.left,h,
                                  SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) return false;
                runtime.tick();
                return centeredDialog(runtime,client,560,r);
            };
            SettingControl shortcut{};
            if (!GetWindowRect(client,&view) || !resize(340) ||
                !findSetting(runtime,L"Breeze · Hotkey",shortcut) ||
                !(shortcut.state&STATE_SYSTEM_OFFSCREEN) || !IsRectEmpty(&shortcut.box) ||
                testEdit(runtime,HOTKEY_CLASSW)) return fail("offscreen shortcut");
            if (!focusSetting(runtime,"Breeze · Hotkey") ||
                !findSetting(runtime,L"Breeze · Hotkey",shortcut) ||
                (shortcut.state&STATE_SYSTEM_OFFSCREEN) || IsRectEmpty(&shortcut.box) ||
                !resize(view.bottom-view.top)) return fail("shortcut focus");
            std::puts("PASS scrollable settings retain accessible controls and reveal focused fields");
            dialogKey(runtime,VK_RETURN);
            const auto field=testEdit(runtime,HOTKEY_CLASSW);
            if (!field) return fail("shortcut control");
            SendMessageW(field,HKM_SETHOTKEY,MAKEWORD(VK_F8,0),0);
            SendMessageW(field,WM_KEYDOWN,VK_RETURN,0);
            runtime.tick();
            if (IsWindow(field) || !runtime.flushStorage()) return fail("shortcut entry");
            if (!saveDialog(runtime,r,folder/L"shortcut.png")) return fail("frame");
            dialogKey(runtime,VK_ESCAPE);
            if (dialogShade(client) || runtime.debugRun("!(document.head.childNodes.length===1 && document.head.firstChild.tagName==='LINK')")!="false") return fail("cleanup");
        }
        if (!runtime.shortcut(VK_F7) || !runtime.shortcut(MAKEWORD(VK_F8,HOTKEYF_SHIFT)) ||
            !themes.take().empty()) return fail("wrong combination");
        if (!runtime.shortcut(VK_F8) || themes.take().apply(0)!=1 ||
            !runtime.shortcut(VK_F8) || themes.take().apply(1)!=0) return fail(pass ? "restart" : "matching key");
        if (!runtime.invokeLifecycle("stop") || runtime.shortcut() || !themes.take().empty()) return fail("stop");
        runtime.stop();
    }
    ShowWindow(client,SW_HIDE);
    std::puts("PASS original Toggle Your Stuff native form, theme shortcut, modifiers, restart and cleanup");
    return true;
}

} // namespace bp::test
