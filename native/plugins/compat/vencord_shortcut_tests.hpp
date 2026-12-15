// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// Compile the pinned source through the normal importer, then deliver chords
// through the packaged worker. This test never invokes a real client control.
inline bool originalShortcutWorker(HWND client) {
    const auto base=fs::canonical(fs::current_path());
    const auto app=base/L"betterphoenix.exe";
    const auto profile=base/L"shortcut-test";
    PluginArchive archive(base/L"Vencord.zip");
    if (!repository::verified(archive.bytes()) || !fs::is_regular_file(base/L"portable.flag") ||
        !fs::is_regular_file(app) || !fs::create_directory(profile)) return false;
    const auto& entries=archive.entries();
    const auto found=std::find_if(entries.begin(),entries.end(),[](const auto& item) {
        return !item.betterDiscord && item.label=="webKeybinds.web";
    });
    if (found==entries.end()) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    PluginHost host(profile,client);
    host.setClientWindowResolver([client]{ return client; });
    host.isolateScripts(app);
    const auto id=host.installArchive(archive,static_cast<size_t>(found-entries.begin()));
    host.scan();
    const auto fail=[&](const char* phase) {
        std::printf("FAIL original document shortcuts %s %ls\n",phase,host.status(id).c_str());
        return false;
    };
    const auto press=[&](WORD key,LONG ticket,LONG expected) {
        if (!host.shortcut(id,key,ticket)) return false;
        for (int i=0;i<100 && host.pendingShortcut();++i) pumpFor(std::chrono::milliseconds(12));
        if (host.pendingShortcut()) return false;
        const auto delivered=host.takeSettingsTicket(id);
        if (delivered!=expected) std::printf("Expected %ld received %ld on %u\n",expected,delivered,unsigned(key));
        return delivered==expected && !host.takeSettingsTicket(id);
    };
    constexpr auto comma=MAKEWORD(VK_OEM_COMMA,HOTKEYF_CONTROL);
    std::wstring previous;
    for (int pass=0;pass<2;++pass) {
        if (!host.setEnabled(id,true) || !host.shortcut(id)) return fail("start");
        const auto digest=host.shortcutSource(id);
        if (digest.size()!=64 || (!previous.empty() && previous!=digest)) return fail("source");
        previous=digest;
        if (host.takeSettingsTicket(id)) return fail("startup");
        if (!press(MAKEWORD(VK_OEM_PERIOD,HOTKEYF_CONTROL),20,0) ||
            !press(VK_OEM_COMMA,21,0) || !press(comma,0,0)) return fail("negative controls");
        if (!press(comma,32,32) || !press(VK_F9,33,0) || !press(comma,34,34)) return fail("route");
        if (!host.setEnabled(id,false) || host.shortcut(id) || host.takeSettingsTicket(id))
            return fail("disable");
    }
    std::puts("PASS original WebKeybinds document keydown, Ctrl+Comma, wrong chord, local key, one-use settings request, disable and restart");
    return true;
}
} // namespace bp::test
