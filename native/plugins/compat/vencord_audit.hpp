// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "source_import.hpp"
#include "js_compat.hpp"
#include "../../desktop/command_view.hpp"
#include <fstream>

namespace bp::test {

// Diagnostic only. Never run this when somebody browses/installs a plugin.
// Accept only the exact public snapshot used by the compatibility tests.
// No application profile, media session, client provider or account data.
// Successful entry and lifecycle calls are not a functional compatibility test.
inline int inspectOriginalRuntime(HWND client) {
    try {
        const auto base=fs::current_path();
        PluginArchive archive(base/L"Vencord.zip");
        if (!repository::verified(archive.bytes())) return 2;
        const auto dir=base/L"worker-audit";
        if (!fs::create_directory(dir)) return 2;
        const auto script=dir/L"original.vencord.js";
        for (const auto& entry:archive.entries()) {
            if (entry.betterDiscord || entry.label.find_first_of("\r\n\t")!=std::string::npos) return 2;
            const auto output=vencord::compile(archive,entry);
            {
                std::ofstream out(script,std::ios::binary);
                out<<output.script;
                out.close();
                if (!out) return 1;
            }
            bool registered=false;
            unsigned commandCount=0;
            compat::JsCompatRuntime runtime(client,{},script);
            runtime.setCommandWindow([&](bool visible){registered=visible;});
            std::string status="entry", settings="none";
            std::wstring reason;
            if (!runtime.start()) reason=runtime.error();
            else {
                status="start";
                if (!runtime.invokeLifecycle("start")) reason=runtime.lastError();
                else {
                    if (runtime.hasSettings()) {
                        const auto options=runtime.editSettings({});
                        if (options.empty() || options.find("\"error\":\"\"")==options.npos) settings="error";
                        else settings=options.find("\"canOpen\":true")!=options.npos ? "available" : "no-visible-fields";
                    }
                    if (registered) {
                        commands::Screen picker;
                        if (!picker.receive(runtime.commandView({})).empty() || picker.commands.empty()) return 1;
                        commandCount=static_cast<unsigned>(picker.commands.size());
                    }
                    if (runtime.invokeLifecycle("stop") && !registered) status="completed";
                    else { status="stop"; reason=registered ? L"Command registry still active after shutdown" : runtime.lastError(); }
                }
            }
            runtime.stop();
            std::string message;
            for (const auto ch:reason) {
                if (message.size()>=160) break;
                message+=ch>=32 && ch<127 ? static_cast<char>(ch) : ' ';
            }
            std::printf("%s\t%s\t%s\t%u\t%s\n",entry.label.c_str(),status.c_str(),settings.c_str(),commandCount,message.c_str());
            std::fflush(stdout);
        }
        fs::remove(script);
        fs::remove(dir);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"Original entry audit failed: %s\n",e.what());
        return 1;
    }
}
} // namespace bp::test
