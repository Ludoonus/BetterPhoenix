// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "application_start.hpp"

namespace bp::test {
// The original page is compiled from the same pinned, verified local archive
// as the runtime inventory. Deterministic input proves the units and columns.
inline bool originalTimingPage(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag"))
        return false;
    const auto file=root/L"timing.vencord.js";
    if (fs::exists(file)) return false;
    try {
        PluginArchive archive(root/L"Vencord.zip");
        if (!repository::verified(archive.bytes())) return false;
        for (const auto& entry:archive.entries()) {
            if (entry.label!="startupTimings") continue;
            const auto source=vencord::compile(archive,entry);
            std::ofstream(file,std::ios::binary)<<source.script;
        }
    } catch (const std::exception& e) {
        std::printf("FAIL timing archive %s\n",e.what()); return false;
    }
    startup::begin();
    startup::mark(startup::Phase::update); // No out-of-order marks.
    if (startup::trace.complete() || startup::trace.micros.back()) return false;
    for (size_t i=1;i<startup::phases;++i) startup::mark(static_cast<startup::Phase>(i));
    const auto finished=startup::trace;
    startup::mark(startup::Phase::update);
    if (!finished.complete() || startup::trace.micros!=finished.micros) return false;
    startup::trace={};
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    const auto fail=[&](const char* step) {
        std::printf("FAIL timing page %s %ls %ls %.420s\n",step,runtime.error().c_str(),
            runtime.lastError().c_str(),runtime.debugRun(
                "JSON.stringify([VencordHost.settingsSource?.customEntries?.length,document.bpDialog?.textContent])").c_str());
        return false;
    };
    if (!runtime.start() || runtime.hasSettings() || !runtime.invokeLifecycle("start") || !runtime.hasSettings())
        return fail("registration");
    const auto options=runtime.editSettings({});
    if (options.find("\"canOpen\":true")==options.npos || options.find("\"needsSource\":true")!=options.npos)
        return fail("available");
    for (size_t i=0;i<startup::phases;++i)
        startup::trace.micros[i]=1767207600000000LL+20000*static_cast<std::int64_t>(i);
    RECT r{};
    if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
        !centeredDialog(runtime,client,560,r)) return fail("open");
    const auto text=runtime.debugRun("document.bpDialog.textContent");
    if (text.find("0.140s")==text.npos || text.find("0.020s")==text.npos ||
        text.find("BetterPhoenix")==text.npos || text.find("Loading...")!=text.npos)
        return fail("timestamps");
    for (auto name:startup::names) if (text.find(name)==text.npos) return fail("event");
    if (runtime.debugRun(R"JS((() => {
        const cells=document.bpDialog.querySelectorAll("code > div > span");
        if (cells.length!==36) return false;
        const boxes=Array.from(cells, c=>c.getBoundingClientRect());
        return boxes.every((b,i)=>b.width>0 && b.height>0 && (i%4===0 || b.left>=boxes[i-1].right) &&
            (i<4 || (b.left===boxes[i%4].left && b.top>=boxes[i-4].bottom)));
    })())JS")!="true" || !saveDialog(runtime,r,root/L"timing.png")) return fail("four columns");
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.settingsDialogOpen() || runtime.overlayVisible() || !runtime.invokeLifecycle("stop") ||
        runtime.hasSettings() || runtime.debugRun("VencordHost.settingsSource.customEntries.length")!="0")
        return fail("dismiss and remove");
    runtime.stop();
    std::puts("PASS original StartupTimings registered page four columns event deltas Escape and cleanup");
    return true;
}
} // namespace bp::test
