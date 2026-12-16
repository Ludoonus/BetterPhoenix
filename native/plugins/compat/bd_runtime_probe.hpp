// SPDX-License-Identifier: Apache-2.0
#pragma once
// Test binary only. Each invocation receives one verified, offline source in
// its own process. No account, command, clipboard gesture, installed catalog,
// network, persistent storage, shortcut, speech or media provider is attached.
// Keep untrusted console output and exception messages out of the report.
namespace bp::test {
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
    if (!runtime.invokeLifecycle("stop")) return finish("stop",runtimeCause(runtime.lastError()),settings);
    pending=waiting;
    return finish(waiting ? "waiting" : "completed","none",settings);
}

// This is a separate process and a fresh profile. Exercise Configure while the
// plugin is disabled, even if the original start() would fail on this client.
// Never invoke start(), grant a provider or activate a plugin control.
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
    // The renderer may schedule a React commit after handling the close
    // message. Process ordinary worker turns before checking retirement.
    SendMessageW(panel,WM_CLOSE,0,0);
    for (int pass=0;pass<5;++pass) {
        if (pass) Sleep(10);
        runtime.tick();
        if (!runtime.settingsDialogOpen() && !runtime.keyboardPanel() && !dialogShade(client))
            return finish(count>1 ? "controls" : text ? "text" : "empty");
    }
    return finish("close");
}
} // namespace bp::test
