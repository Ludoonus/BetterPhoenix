// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "source_import.hpp"
#include "js_compat.hpp"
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
            compat::JsCompatRuntime runtime(client,{},script);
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
                    if (runtime.invokeLifecycle("stop")) status="completed";
                    else { status="stop"; reason=runtime.lastError(); }
                }
            }
            runtime.stop();
            std::string message;
            for (const auto ch:reason) {
                if (message.size()>=160) break;
                message+=ch>=32 && ch<127 ? static_cast<char>(ch) : ' ';
            }
            std::printf("%s\t%s\t%s\t%s\n",entry.label.c_str(),status.c_str(),settings.c_str(),message.c_str());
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
