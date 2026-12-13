// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// The original module owns every status decision. Supply only an isolated
// settings connection and game events in this disposable worker.
inline bool originalUserSettings(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag")) return false;
    const auto file=root/L"data/plugins/vc-AutoDNDWhilePlaying.vencord.js";
    compat::JsCompatRuntime worker(client,{},file);
    ShowWindow(client,SW_SHOWNOACTIVATE);
    worker.enableNativePanel();
    const auto fail=[&](const char* step) {
        std::printf("FAIL user settings %s %ls %ls\n",step,worker.error().c_str(),worker.lastError().c_str());
        return false;
    };
    const auto expect=[&](const char* script, const char* expected) {
        const auto result=worker.debugRun(script);
        if (result==expected) return true;
        std::printf("FAIL user settings expected %s got %.180s\n",expected,result.c_str());
        return false;
    };
    if (!worker.start()) return fail("load");
    if (!expect(R"JS(
        globalThis.fixture = {
            value:"idle", calls:[], closed:0, notify:null,
            external(next) { this.value=next; this.notify(); },
            games(playing) {
                VencordHost.dispatch({type:"RUNNING_GAMES_CHANGE",games:playing?[{id:"local"}]:[]});
            }
        };
        globalThis.BetterPhoenixUserSettings = {
            settings:[
                {group:"status",name:"status",read:()=>fixture.value,
                    write(next) { fixture.calls.push(next); fixture.external(next); }},
                {group:"textAndImages",name:"renderSpoilers",read:()=>"ON_CLICK"}
            ],
            subscribe(fn) { fixture.notify=fn; return ()=>{fixture.closed++;fixture.notify=null;}; }
        };
        BdApi.Webpack.getStore("UserSettingsProtoStore").isReady()
    )JS","false")) return false;
    if (!worker.invokeLifecycle("start")) return fail("activation");
    if (!expect(R"JS(
        const api=VencordHost.userSettings;
        globalThis.setting=api.getUserSetting("status","status");
        const el=document.createElement("div");
        document.body.appendChild(el);
        globalThis.view=BdApi.ReactDOM.createRoot(el);
        function Readout() {
            return BdApi.React.createElement("div",{id:"readout"},setting.useSetting());
        }
        view.render(BdApi.React.createElement(Readout));
        globalThis.label=()=>document.querySelector("#readout").textContent;
        BdApi.Webpack.getStore("UserSettingsProtoStore").isReady() &&
            api.getUserSetting("missing","option")===undefined && label()
    )JS","idle")) return false;
    const auto game=[&](bool playing, const char* status) {
        worker.debugRun(playing ? "fixture.games(true)" : "fixture.games(false)");
        worker.tick();
        return expect("label()",status);
    };
    if (!game(true,"dnd") || !game(true,"dnd")) return fail("default and repeat");
    ShowWindow(client,SW_HIDE);
    const auto frames=worker.framesRendered();
    if (!game(false,"idle") || worker.overlayVisible() || worker.framesRendered()!=frames ||
        !expect("fixture.calls.join()","dnd,idle")) return fail("hidden restore");
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!game(true,"dnd") || !expect("fixture.external('online'); label()","online") ||
        !game(false,"online") || !expect("fixture.calls.join()","dnd,idle,dnd")) return fail("manual change");
    worker.debugRun("fixture.external('invisible')");
    if (!game(true,"invisible") || !game(false,"invisible") ||
        !expect("fixture.calls.length","3")) return fail("invisible");
    worker.debugRun("fixture.external('online')");
    worker.editSettings(R"JS({"key":"statusToSet","input":"1"})JS");
    if (!game(true,"idle") || !game(false,"online")) return fail("original settings");
    worker.debugRun("view.unmount()");
    if (!worker.invokeLifecycle("stop")) return fail("stop");
    if (!expect(R"JS(
        fixture.games(true);
        let rejected=false;
        try { setting.getSetting(); } catch { rejected=true; }
        rejected && !BdApi.Webpack.getStore("UserSettingsProtoStore").isReady() &&
            fixture.closed===1 && !fixture.notify && fixture.calls.join()
    )JS","dnd,idle,dnd,idle,online")) return fail("cleanup");
    worker.stop();
    std::puts("PASS original AutoDNDWhilePlaying, settings API, React updates, manual override, invisible, restore and teardown");
    return true;
}
} // namespace bp::test
