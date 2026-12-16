// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "source_import.hpp"
#include "js_compat.hpp"
#include "modal_tests.hpp"
#include <winrt/Windows.Data.Json.h>
#include <oleacc.h>
#include <wrl/client.h>
#include "../../desktop/command_view.hpp"
#include <fstream>

namespace bp::test {

// Open a second, clean JS realm. Never reuse the state or registrations from
// the lifecycle probe. A declaration alone is not evidence of a usable UI.
inline const char* inspectConfiguration(HWND client,const fs::path& script,const std::string& name) {
    using winrt::Windows::Data::Json::JsonObject;
    compat::JsCompatRuntime editor(client,{},script);
    editor.setPanelDpiResolver([](HWND){return 96u;});
    editor.enableSettingsOnly();
    const auto failed=[&](const char* step) {
        std::fprintf(stderr,"Configuration %s failed at %s. %.140ls %.140ls\n",name.c_str(),step,
            editor.error().c_str(),editor.lastError().c_str());
        return "error";
    };
    if (!editor.start() || !editor.hasSettings()) return failed("evaluation");
    editor.tick();
    try {
        const auto response=editor.editSettings({});
        if (response.empty() || response.size()>=65536) return failed("settings reply");
        const auto form=JsonObject::Parse(winrt::to_hstring(response));
        if (!form.GetNamedString(L"error").empty()) return failed("settings read");
        if (!form.GetNamedBoolean(L"canOpen",false)) return "no-visible-fields";
        if (form.GetNamedBoolean(L"needsSource",false)) return "needs-source";
        const auto opened=JsonObject::Parse(winrt::to_hstring(editor.editSettings("dialog")));
        if (!opened.GetNamedBoolean(L"dialog",false) || !opened.GetNamedString(L"error").empty()) return failed("dialog request");
        editor.tick();
        const HWND panel=editor.keyboardPanel();
        RECT bounds{};
        if (!panel || !editor.settingsDialogOpen() || !dialogShade(client) ||
            !GetClientRect(panel,&bounds) || bounds.right!=560 || bounds.bottom<=60) return failed("native layout");
        Microsoft::WRL::ComPtr<IAccessible> reader;
        long count{};
        if (FAILED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader))) ||
            reader->get_accChildCount(&count)!=S_OK || count<1) return failed("accessibility");
        reader.Reset();
        const auto clean=editor.debugRun("!!document.bpDialog && !document.bpDialog.querySelector('.vc-plugins-setting-error')");
        dialogKey(editor,VK_ESCAPE);
        if (editor.settingsDialogOpen() || editor.overlayVisible() || dialogShade(client)) return failed("dismissal");
        // The modal's own Close button is always present. Do not count it as
        // an editor control. A fallback in any field rules out a clean pass.
        const auto& log=editor.pluginLog();
        const bool caught=std::any_of(log.begin(),log.end(),[](const auto& line) {
            return line.starts_with("error: React render:");
        });
        if (clean!="true" || caught) return count>1 ? "partial" : "error";
        return count>1 ? "controls" : "no-controls";
    } catch (const winrt::hresult_error&) { return failed("reply parse"); }
}

// Diagnostic only. Never run this when somebody browses/installs a plugin.
// Exercise only typed reference callbacks with test-owned input. Host copy
// items, disabled actions and successful registration are not plugin items.
// No action is invoked. A visible item still needs a separate interaction test.
inline std::string inspectReferenceMenus(compat::JsCompatRuntime& runtime) {
    return runtime.debugRun(R"JS((() => {
        const api=globalThis.VencordHost;
        if (typeof api?.referenceMenu!=="function") return "draft";
        const input=document.createElement("textarea");
        const samples=[
            ["user-context","[@sample](https://discord.com/users/123456789012345678)"],
            ["guild-context","https://discord.com/channels/123456789012345678"],
            ["channel-context","<#123456789012345678>"],
            ["guild-settings-role-context","<@&123456789012345678>"],
            ["expression-picker","<:wave:123456789012345678>"],
            ["image-context","https://example.org/example.png"]
        ];
        let tested=false,visible=false;
        for (const [id,text] of samples) {
            if (!api.referenceMenu(id)) continue;
            tested=true;
            try {
                api.selectionMenu({type:"contextmenu",target:input},undefined,text);
                api.flushMenu();
                for (const item of document.popup?.querySelectorAll('[role="menuitem"]') ?? []) {
                    const key=item.props?.id ?? item.id;
                    if (key && key!=="copy-reference" && key!=="copy-native-link" &&
                        item.textContent && typeof item.props?.onClick==="function") visible=true;
                }
            } finally { api.clearMenus(); }
        }
        return tested && !visible ? "registered" : "draft";
    })())JS");
}

// Accept only the exact public snapshot used by the compatibility tests.
// No application profile, media session, client provider or account data.
// Successful entry and lifecycle calls are not a functional compatibility test.
inline int inspectOriginalRuntime(HWND client) {
    std::string stage="source archive";
    ULONGLONG began=GetTickCount64();
    try {
        const auto base=fs::current_path();
        PluginArchive archive(base/L"Vencord.zip");
        if (!repository::verified(archive.bytes())) return 2;
        const auto dir=base/L"worker-audit";
        if (!fs::create_directory(dir)) return 2;
        const auto script=dir/L"original.vencord.js";
        ShowWindow(client,SW_SHOWNOACTIVATE);
        for (const auto& entry:archive.entries()) {
            if (entry.betterDiscord || entry.label.find_first_of("\r\n\t")!=std::string::npos) return 2;
            stage="compiling "+entry.label;
            began=GetTickCount64();
            const auto output=vencord::compile(archive,entry);
            stage="checking "+entry.label;
            began=GetTickCount64();
            {
                std::ofstream out(script,std::ios::binary);
                out<<output.script;
                out.close();
                if (!out) return 1;
            }
            bool registered=false,localDraft=false;
            unsigned commandCount=0;
            compat::JsCompatRuntime runtime(client,{},script);
            runtime.setCommandWindow([&](bool visible,bool){registered=visible;});
            // Mirror a worker with no active foreground ticket. An installed
            // listener is a separate result from a functional keypress test.
            runtime.setSettingsShortcut([] { return false; });
            std::string status="entry", settings="none";
            std::wstring reason;
            bool declared=false;
            if (!runtime.start()) reason=runtime.error();
            else {
                declared=runtime.hasSettings();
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
                        for (const auto& choice:picker.commands) {
                            if (choice.localDraft) localDraft=true;
                            else ++commandCount;
                        }
                    }
                    const bool listening=runtime.shortcut();
                    const bool voice=runtime.debugRun(
                        "document.body.firstChild?.slot==='voiceStatus' && typeof document.body.firstChild?.bpSetAvailable==='function'")=="true";
                    const bool toolbar=runtime.debugRun(
                        "document.body.firstChild?.slot==='titlebarTrailing'")=="true";
                    const auto draft=localDraft ? inspectReferenceMenus(runtime) : std::string{};
                    if (localDraft && draft!="draft" && draft!="registered") return 1;
                    const bool stopped=runtime.invokeLifecycle("stop");
                    if (stopped && !registered && !runtime.shortcut())
                        status=localDraft ? draft : listening ? "shortcut" :
                            voice ? "voice" : toolbar ? "toolbar" : "completed";
                    else {
                        status="stop";
                        reason=registered ? L"Command registry still active after shutdown" :
                            stopped ? L"Document keyboard listener still active after shutdown" : runtime.lastError();
                    }
                }
            }
            runtime.stop();
            const auto configuration=declared ? inspectConfiguration(client,script,entry.label) : "none";
            std::string message;
            for (const auto ch:reason) {
                if (message.size()>=160) break;
                message+=ch>=32 && ch<127 ? static_cast<char>(ch) : ' ';
            }
            std::printf("%s\t%s\t%s\t%u\t%s\t%s\n",entry.label.c_str(),status.c_str(),settings.c_str(),commandCount,configuration,message.c_str());
            std::fflush(stdout);
        }
        stage="cleaning up";
        began=GetTickCount64();
        fs::remove(script);
        fs::remove(dir);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"Original entry audit failed while %s after %llu ms: %s\n",
            stage.c_str(),GetTickCount64()-began,e.what());
        return 1;
    }
}
} // namespace bp::test
