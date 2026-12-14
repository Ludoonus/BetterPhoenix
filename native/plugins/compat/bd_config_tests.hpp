// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../worker.hpp"

namespace bp::test {

// Use a real child process and a disposable, initially empty profile. Recording
// the entire lifecycle in that profile catches an accidental stop during teardown.
inline bool settingsOnlyWorker(HWND client,const fs::path& base,const fs::path& app) {
    const auto dir=base/L"configuration";
    fs::create_directories(dir);
    const auto file=dir/L"Dormant.plugin.js";
    std::ofstream(file)<<R"JS(/** @name Dormant */
        function record(event) {
            localStorage.setItem("history",(localStorage.getItem("history")||"")+event);
        }
        record("loaded ");
        document.body.appendChild(document.createElement("button")).textContent="Outside editor";
        new BdApi("Dormant").Commands.register({
            id:"test",name:"test",description:"Do not run",execute(){ record("command "); }
        });
        module.exports={
            start(){ record("started "); },
            stop(){ record("stopped "); },
            getSettingsPanel(){
                record("opened ");
                return '<label><input type="checkbox">Local choice</label>';
            }
        };
    )JS";
    PluginHost host(dir,client);
    const auto id=host.installScript(file);
    const auto fail=[](const char* step) {
        std::printf("FAIL inactive settings worker %s\n",step);
        return false;
    };
    auto entries=host.scan();
    if (entries.size()!=1 || entries[0].id!=id || !entries[0].canConfigure())
        return fail("install");
    auto& info=entries[0];
    ShowWindow(client,SW_SHOWNOACTIVATE);
    using addon::Channel;
    for (int pass=0;pass<2;++pass) {
        addon::Worker worker;
        if (!worker.launch(app,dir,info,client,{},host.registrySnapshot(),true)) {
            std::fwprintf(stderr,L"Worker launch: %ls\n",info.status.c_str());
            return fail("launch");
        }
        const auto wait=[&](auto check) {
            const auto deadline=GetTickCount64()+3500;
            while (GetTickCount64()<deadline) {
                if (check()) return true;
                pumpFor(std::chrono::milliseconds(20));
            }
            return false;
        };
        pumpFor(std::chrono::milliseconds(160));
        if (!worker.hasSettings() || worker.hasRequest() || worker.commandRevision() ||
            worker.shortcut(0) || worker.keyboardPanel() || worker.dialog()!=Channel::Waiting ||
            worker.requestView("",Channel::ReadLog) || worker.requestView("",Channel::Commands))
            return fail("unexpected capability");
        std::string reply;
        if (!worker.requestView("",Channel::Edit)) return fail("request");
        if (!wait([&]{return worker.pollView(reply);})) return fail("reply timeout");
        if (reply.find("\"dialog\":true")==std::string::npos) return fail("settings did not return a dialog");
        if (!wait([&]{return worker.keyboardPanel() && worker.dialog()==Channel::Open;})) {
            std::printf("FAIL inactive window pass=%d status=%d visible=%d\n",
                pass,static_cast<int>(worker.dialog()),worker.keyboardPanel()!=nullptr);
            return fail("window timeout");
        }
        // Also exercise abandoning an editor by shutting down its owner.
        if (!pass && (!PostMessageW(worker.keyboardPanel(),WM_CLOSE,0,0) ||
            !wait([&]{return worker.dialog()==Channel::Closed && !worker.keyboardPanel();})))
            return fail("close");
    }
    ShowWindow(client,SW_HIDE);
    entries=host.scan();
    if (entries.size()!=1 || !entries[0].canConfigure()) return fail("enable state");
    const auto probe=dir/L"inspect.js";
    std::ofstream(probe)<<"module.exports={};";
    compat::JsCompatRuntime inspect(client,{},probe);
    if (!inspect.loadStorage(dir,id) || !inspect.start() ||
        inspect.debugRun("localStorage.getItem('history')")!="loaded opened loaded opened ")
        return fail("activation, shutdown or command ran");
    std::puts("PASS disabled worker settings persisted without activation, stop, commands or shortcut bindings");
    return true;
}

} // namespace bp::test
