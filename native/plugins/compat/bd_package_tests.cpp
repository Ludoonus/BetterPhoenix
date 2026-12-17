// SPDX-License-Identifier: Apache-2.0
// Gate for the shared BD/Vencord package contract: a manifest.json + index.js
// package is discovered generically, the shared runtime provides console /
// timers / localStorage on the message-queue tick, and unsupported contracts
// (BdApi) fail with an actionable error. A retained original TypeScript source
// (Vencord oneko wrapper) must fail honestly, never silently.
#include "../host.hpp"
#include "dependency_tests.hpp"
#include "../plugin_store.hpp"
#include "panel_local_file.hpp"
#include "panel_flow_tests.hpp"
#include "panel_font_tests.hpp"
#include "panel_svg_tests.hpp"
#include "panel_image_tests.hpp"
#include "panel_clip_tests.hpp"
#include "panel_shadow_tests.hpp"
#include "panel_logical_tests.hpp"
#include "panel_radial.hpp"
#include "panel_press_tests.hpp"
#include "document_pointer_tests.hpp"
#include "media_query_tests.hpp"
#include "runtime_heap_tests.hpp"
#include "turn_budget.hpp"
#include "../package_files.hpp"
#include "../commonjs_check.hpp"
#include "../panel_limits.hpp"
#include "js_compat.hpp"
#include "source_import.hpp"
#include "player_frame_test.hpp"
#include "menu_patch_tests.hpp"
#include "notice_tests.hpp"
#include "modal_tests.hpp"
#include "titlebar_tests.hpp"
#include "bd_settings_tests.hpp"
#include "vencord_settings_tests.hpp"
#include "command_tests.hpp"
#include "bd_react_tests.hpp"
#include "bd_drag_tests.hpp"
#include "vencord_audit.hpp"
#include "module_tests.hpp"
#include "speech_tests.hpp"
#include "audio_tests.hpp"
#include "toast_tests.hpp"
#include "tooltip_tests.hpp"
#include "menu_surface_test.hpp"
#include "bd_utils_tests.hpp"
#include "bd_log_tests.hpp"
#include "bd_export_tests.hpp"
#include "async_tests.hpp"
#include "net_tests.hpp"
#include "mutation_tests.hpp"
#include "sprite_tests.hpp"
#include "passive_view_tests.hpp"
#include "component_tests.hpp"
#include "composer_tests.hpp"
#include "bd_selection_tests.hpp"
#include "bd_library_menu_tests.hpp"
#include "application_start_tests.hpp"
#include "server_list_tests.hpp"
#include "user_settings_tests.hpp"
#include <objbase.h>
#include <winsqlite/winsqlite3.h>
#pragma comment(lib, "winsqlite3.lib")
#include <oleacc.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <charconv>
#include <chrono>
#include <thread>
#include <set>

#pragma comment(lib, "user32.lib")

namespace {
LRESULT CALLBACK dummyProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) { return DefWindowProcW(hwnd, message, wparam, lparam); }
void pumpFor(std::chrono::milliseconds duration) {
    const auto deadline = std::chrono::steady_clock::now() + duration;
    MSG msg;
    while (std::chrono::steady_clock::now() < deadline) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
} // namespace

#include "bd_theme_tests.hpp"
#include "vencord_shortcut_tests.hpp"
#include "selection_worker_tests.hpp"
#include "voice_status_tests.hpp"
#include "panel_identity_tests.hpp"
#include "bd_config_tests.hpp"
#include "bd_runtime_probe.hpp"

int main(int argc, char** argv) try {
    if (argc==2 && std::strcmp(argv[1],"--account-client")==0) return bp::test::motionClient(true);
    if (argc==4 && std::strcmp(argv[1],"--inspect-test-dialog")==0)
        return bp::test::inspectTestDialog(argv[2],argv[3]) ? 0 : 1;
    // Hosted runs capture stdout through a pipe. Keep the last successful
    // check visible even if a native dependency terminates the process.
    unsigned seconds=0;
    if (argc>=2 && std::strcmp(argv[1],"--soak-vencord-settings")==0) {
        seconds=3600;
        if (argc==3) {
            const auto end=argv[2]+std::strlen(argv[2]);
            const auto result=std::from_chars(argv[2],end,seconds);
            if (result.ec!=std::errc{} || result.ptr!=end || seconds<30 || seconds>3600) return 2;
        } else if (argc!=2) return 2;
    }
    if (argc>=3 || seconds) std::setvbuf(stdout,nullptr,_IONBF,0);
    using bp::vencord::Source;
    static_assert(Source::budget(4*1024*1024,1)==1800);
    static_assert(Source::budget(256*1024,100)==1800);
    static_assert(Source::budget(384*1024,64)==2824);
    static_assert(Source::budget(Source::sourceLimit,160)==3600);
    using bp::compat::panel::local_file::suggestion;
    if (suggestion(L"test-2026.json")!=L"test-2026.json" ||
        suggestion(L"C:\\other.json")!=L"export.json" || suggestion(L"..\\remote.json")!=L"export.json" ||
        suggestion(L"Nul.json")!=L"export.json" || suggestion(L"coM3.json")!=L"export.json" ||
        suggestion(L"run.cmd")!=L"export.json" || suggestion(L".json")!=L"export.json") {
        std::puts("FAIL local JSON name isolation"); return 1;
    }
    static_assert([] {
        using namespace std::chrono_literals;
        bp::compat::TextTime elapsed;
        for (unsigned i=0;i<8;++i) {
            if (elapsed.add(650us)!=0 || elapsed.add(350us)!=1) return false;
        }
        if (elapsed.add(-1ms)!=0 || elapsed.add(1500us)!=1 || elapsed.add(350ms)!=291 ||
            elapsed.add(100ms)!=0) return false;
        elapsed={};
        return elapsed.add(999us)==0 && elapsed.add(1us)==1;
    }());
    using bp::compat::TurnBudget;
    static_assert(!TurnBudget::exhausted(0,100,100));
    static_assert(!TurnBudget::exhausted(99,100,500099));
    static_assert(TurnBudget::exhausted(0,100,500100));
    static_assert(TurnBudget::exhausted(100,100,100));
    static_assert(TurnBudget::exhausted(0,100,99));
    static_assert(TurnBudget::exhausted(0,100,~ULONGLONG{0}));
    static_assert(!TurnBudget::exhausted(1,100,600100,true,16));
    static_assert(TurnBudget::exhausted(1,100,600100,true,17));
    static_assert(TurnBudget::exhausted(1,100,600100,false,1));
    // A hosted Windows run reached the fifth interrupt 650 ms late
    // after 109 ms on CPU. It must finish a small dialog, but it cannot
    // extend regular events, a long-running script or a second deadline.
    static_assert(!TurnBudget::exhausted(100,100,600100,true,1));
    static_assert(!TurnBudget::exhausted(650,100,1090100,true,5));
    static_assert(TurnBudget::exhausted(650,100,1090100,false,5));
    static_assert(TurnBudget::exhausted(650,100,1090100,true,17));
    static_assert(!TurnBudget::exhausted(1099,100,1500099,true,16));
    static_assert(TurnBudget::exhausted(1100,100,100,true,1));
    static_assert(TurnBudget::exhausted(650,100,1500100,true,1));
    static_assert(TurnBudget::exhausted(0,100,99,true,1));
    static_assert(TurnBudget::exhausted(0,100,~ULONGLONG{0},true,1));
    // Simulate the fixed trailer of a Git-generated ZIP without depending on Git.
    for (const auto length : {40u, 64u}) {
        const std::string id(length, 'b');
        std::string trailer("PK\x05\x06");
        trailer.resize(22);
        trailer[20] = static_cast<char>(length);
        trailer += id;
        using bp::vencord::archiveRevision;
        if (archiveRevision("zip data" + trailer) != id || !archiveRevision(trailer.substr(1)).empty() ||
            !archiveRevision(trailer + "x").empty()) return 1;
        trailer[20] = 0;
        if (!archiveRevision(trailer).empty()) return 1;
        trailer[20] = static_cast<char>(length);
        trailer.back() = '"';
        if (!archiveRevision(trailer).empty()) return 1;
    }
    if (argc==3 && std::strcmp(argv[1],"--check-bd-source")==0) {
        // Use exactly the same immutable bytes for both checks. The staged
        // filename has no effect on plugin code, which is never evaluated.
        const auto bytes=std::make_shared<const std::string>(bp::package::readFile(
            bp::fs::absolute(argv[2]).lexically_normal(),8u*1024*1024));
        const auto info=bp::PluginHost::inspectScript({L"entry.plugin.js",bytes});
        const bool syntax=bp::package::parses(*bytes,bp::package::CommonJs::betterDiscord);
        std::printf("{\"metadata\":%s,\"syntax\":%s}\n",info.available?"true":"false",syntax?"true":"false");
        return 0;
    }
    const bool folders=argc==2 && std::strcmp(argv[1],"--audit-vencord-folders")==0;
    const bool cachedFiles=folders || (argc==2 && std::strcmp(argv[1],"--audit-vencord-library")==0);
    const bool singleFiles=!folders && (cachedFiles || (argc==2 && std::strcmp(argv[1],"--audit-vencord-files")==0));
    if (folders || singleFiles || (argc==2 && std::strcmp(argv[1],"--audit-vencord-zip")==0)) {
        // The portable check verifies the digest before using this directory.
        // Compile only. Do not publish, activate, or evaluate plugin code.
        try {
            bp::PluginArchive archive(bp::fs::current_path()/L"Vencord.zip");
            const auto shared=cachedFiles ? bp::PluginHost::cachedVencord(bp::fs::current_path()) : nullptr;
            if (cachedFiles && !shared) throw std::runtime_error("Missing or invalid pinned Vencord source cache.");
            const auto library=bp::fs::current_path()/L"userplugins";
            if (folders && (!bp::repository::verified(archive.bytes()) || !bp::fs::is_directory(library) ||
                    bp::fs::canonical(library)!=library)) return 2;
            if (singleFiles && !bp::fs::create_directory(library))
                throw std::runtime_error("Use a fresh test directory for the standalone file check.");
            size_t serial=0;
            for (const auto& entry : archive.entries()) {
                if (entry.betterDiscord || entry.label.find_first_of("\r\n\t")!=std::string::npos) return 2;
                bp::fs::path standalone;
                if (singleFiles) {
                    const auto ext=bp::fs::path(entry.key).extension();
                    if (ext!=L".ts" && ext!=L".tsx") return 2;
                    const auto body=archive.read(entry.key,1024*1024);
                    if (!body) return 2;
                    standalone=library/(L"Source-"+std::to_wstring(++serial)+ext.wstring());
                    std::ofstream copy(standalone,std::ios::binary);
                    copy.write(body->data(),static_cast<std::streamsize>(body->size()));
                    copy.close();
                    if (!copy) return 2;
                }
                try {
                    if (singleFiles || folders) {
                        const auto script=bp::PluginHost::reviewVencord(folders ? library/entry.label : standalone,shared.get());
                        const auto info=bp::PluginHost::inspectScript(script);
                        if (!info.available || !script.bytes || script.bytes->empty()) return 1;
                        if (folders) {
                            // Compare the complete generated program and metadata,
                            // including linked modules, styles and capabilities.
                            const auto original=bp::vencord::compile(archive,entry);
                            if (original.script!=*script.bytes)
                                throw std::runtime_error("The reviewed folder differs from the original repository.");
                        }
                    } else if (bp::vencord::compile(archive,entry).script.empty()) return 1;
                    std::printf("%s\tcompiled\n",entry.label.c_str());
                } catch (const std::runtime_error& error) {
                    std::string reason(error.what());
                    for (char& c:reason) if (c=='\t' || c=='\r' || c=='\n') c=' ';
                    std::printf("%s\tblocked\t%s\n",entry.label.c_str(),reason.c_str());
                }
                if (singleFiles && !bp::fs::remove(standalone)) return 2;
            }
            if (singleFiles && !bp::fs::remove(library)) return 2;
            return 0;
        } catch (const std::exception& error) {
            std::fprintf(stderr,"Catalogue failed: %s\n",error.what());
            return 1;
        }
    }
    if (argc < 2) { std::printf("usage: bd-package-tests <workspace>\n"); return 2; }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) { std::printf("FAIL: CoInitializeEx\n"); return 1; }
    const bp::fs::path workspace = bp::fs::path(argv[1]);

    // Other invocations use argv[1] as a probe selector, not a workspace.
    if (argc >= 3 && bp::fs::path(argv[1]).is_absolute()) {
        std::puts("Checking repository packaging and source discovery");
        const auto backups=workspace/L"backup collision";
        if (!bp::fs::create_directory(backups)) return 1;
        const auto first=bp::package::reserveBackup(backups,123);
        std::ofstream(first/L"original.txt")<<"first";
        const auto occupied=backups/(first.filename().wstring()+L"-1");
        std::ofstream(occupied)<<"file";
        const auto second=bp::package::reserveBackup(backups,123);
        const auto third=bp::package::reserveBackup(backups,123);
        if (first==second || first==third || second==third ||
            bp::package::readFile(first/L"original.txt",32)!="first" ||
            bp::package::readFile(occupied,32)!="file" ||
            !bp::fs::is_empty(second) || !bp::fs::is_empty(third)) return 1;
        std::puts("PASS same-tick removal backups preserve prior directories and files");
        const auto root = workspace / L"source repo";
        if (!bp::fs::create_directory(root)) {
            std::puts("FAIL expected a fresh repository workspace"); return 1;
        }
        const auto item = root / L"src/plugins/example/index.ts";
        bp::fs::create_directories(item.parent_path());
        bp::fs::create_directories(root / L"src/plugins/sibling");
        bp::fs::create_directories(root / L"src/plugins/node_modules");
        std::ofstream(root / L"src/plugins/node_modules/index.ts") << "throw Error('never run');";
        std::ofstream(item) << "import a from '@plugins/sibling'; export default definePlugin({name:'Local', a});";
        const auto sibling = root / L"src/plugins/sibling/index.ts";
        std::ofstream(sibling) << "export default { name:'Other' };";
        bp::PluginArchive folder(root);
        if (!folder.isFolder() || folder.entries().size()!=2 ||
            bp::vencord::compile(folder,folder.entries().front()).script.find("@plugins/sibling/index.ts")==std::string::npos)
            return 1;
        std::ofstream(sibling) << "export default { name:'RevisedSibling' };";
        if (folder.translationBytes() ||
            bp::vencord::compile(folder,folder.entries().front()).script.find("RevisedSibling")==std::string::npos) {
            std::puts("FAIL repository folder reused an older translation"); return 1;
        }
        const auto outside = root / L"outside.ts";
        std::ofstream(outside) << "export default 12;";
        bp::fs::remove(sibling);
        bp::fs::create_hard_link(outside,sibling);
        try {
            bp::vencord::compile(folder,folder.entries().front());
            std::puts("FAIL repository linked file accepted"); return 1;
        } catch (const std::runtime_error& e) {
            if (std::string(e.what()).find("unlinked files")==std::string::npos) return 1;
        }
        std::puts("PASS repository folder sibling discovery and linked source rejection");
    }

    // Dummy client window (overlay coordinates resolve to a real rect).
    WNDCLASSEXW wc{ sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = dummyProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"BdPackageClient";
    RegisterClassExW(&wc);
    HWND client = CreateWindowExW(WS_EX_TOOLWINDOW, L"BdPackageClient", L"", WS_POPUP,
        -30000, -30000, 800, 600, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!client) { std::printf("FAIL: client window\n"); return 1; }

    if (argc==2 && std::strcmp(argv[1],"--paint-community-panels")==0) {
        const bool ok=bp::test::paintCommunityPanels(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-local-audio")==0) {
        const bool ok=bp::test::audioLifecycle(client,bp::fs::canonical(bp::fs::current_path()),true);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-document-pointer")==0) {
        const bool ok=bp::test::liveDocumentPointer(client,bp::fs::canonical(bp::fs::current_path()));
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==3 && std::strcmp(argv[1],"--test-configured-switch")==0) {
        const int result=bp::test::probeConfiguredSwitch(client,bp::fs::absolute(argv[2]).lexically_normal());
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && std::strcmp(argv[1],"--test-running-switch")==0) {
        const int result=bp::test::probeConfiguredSwitch(client,bp::fs::absolute(argv[2]).lexically_normal(),true);
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && (std::strcmp(argv[1],"--test-library-search")==0 || std::strcmp(argv[1],"--test-library-note")==0)) {
        const int result=bp::test::probeLibraryMenus(client,bp::fs::absolute(argv[2]).lexically_normal(),
            std::strcmp(argv[1],"--test-library-note")==0);
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && (std::strcmp(argv[1],"--test-library-submit")==0 || std::strcmp(argv[1],"--test-library-editor")==0)) {
        const int result=bp::test::probeLibraryDraft(client,bp::fs::absolute(argv[2]).lexically_normal(),
            std::strcmp(argv[1],"--test-library-submit")==0);
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && std::strcmp(argv[1],"--inspect-bd-menus")==0) {
        const int result=bp::test::inspectDraftMenus(client,bp::fs::absolute(argv[2]).lexically_normal());
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && std::strcmp(argv[1],"--test-artwork-palette")==0) {
        const int result=bp::test::probeArtwork(client,bp::fs::absolute(argv[2]).lexically_normal());
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==3 && (std::strcmp(argv[1],"--inspect-bd-runtime")==0 || std::strcmp(argv[1],"--inspect-bd-settings")==0)) {
        const auto file=bp::fs::absolute(argv[2]).lexically_normal();
        const int result=std::strcmp(argv[1],"--inspect-bd-settings")==0 ?
            bp::test::inspectBetterDiscordSettings(client,file) : bp::test::inspectBetterDiscord(client,file);
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==2 && std::strcmp(argv[1],"--inspect-vencord-runtime")==0) {
        const int result=bp::test::inspectOriginalRuntime(client);
        DestroyWindow(client);
        CoUninitialize();
        return result;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-async-original")==0) {
        const bool ok=bp::test::originalAsyncFailure(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-control-retirement")==0) {
        const auto root=bp::fs::canonical(bp::fs::current_path());
        const bool ok=bp::fs::is_regular_file(root/L"portable.flag") &&
            bp::test::retainedPanelAction(client,root);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-voice-stack")==0) {
        const bool ok=bp::test::originalVoiceStack();
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-bd-voice")==0) {
        const bool ok=bp::test::originalVoiceCounter();
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-voice-status")==0) {
        const bool ok=bp::test::originalVoiceStatus();
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-reviewed-selection")==0) {
        const bool ok=bp::test::originalSelectionWorker();
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-document-shortcut")==0) {
        const bool ok=bp::test::originalShortcutWorker(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-theme-shortcut")==0) {
        const bool ok=bp::test::originalThemeShortcut(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    const bool pickFile=argc==2 && std::strcmp(argv[1],"--test-settings-picker")==0;
    if (pickFile || (argc==2 && std::strcmp(argv[1],"--test-settings-demo")==0)) {
        const auto ok=bp::test::originalSettingsDemo(client,pickFile);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-bd-selection")==0) {
        const auto ok=bp::test::originalTextActions(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (argc==2 && std::strcmp(argv[1],"--test-reply-factory")==0) {
        const auto ok=bp::test::originalReplyFactory(client);
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    const bool stressSettings=seconds || (argc==2 && std::strcmp(argv[1],"--stress-vencord-settings")==0);
    const bool fileDialogs=argc==2 && std::strcmp(argv[1],"--test-vencord-files")==0;
    const bool themedSettings=argc==2 && std::strcmp(argv[1],"--test-themed-settings")==0;
    const bool settingViews=themedSettings || fileDialogs || stressSettings || (argc==2 && std::strcmp(argv[1],"--test-vencord-settings")==0);
    const bool components=argc==2 && std::strcmp(argv[1],"--test-components")==0;
    const bool timingPage=argc==2 && std::strcmp(argv[1],"--test-timing-page")==0;
    const bool editorComponent=argc==2 && std::strcmp(argv[1],"--test-editor-component")==0;
    const bool drafts=argc==2 && std::strcmp(argv[1],"--test-local-drafts")==0;
    const bool composer=argc==2 && std::strcmp(argv[1],"--test-composer")==0;
    const bool serverList=argc==2 && std::strcmp(argv[1],"--test-server-list")==0;
    const bool userSettings=argc==2 && std::strcmp(argv[1],"--test-user-settings")==0;
    if (settingViews || components || composer || drafts || editorComponent || timingPage || serverList || userSettings || (argc == 2 && std::strcmp(argv[1],"--test-search-menu")==0)) {
        const bool ok=settingViews ? bp::test::originalSettingViews(client,stressSettings,seconds,fileDialogs,themedSettings) :
            userSettings ? bp::test::originalUserSettings(client) :
            serverList ? bp::test::originalServerList(client) :
            timingPage ? bp::test::originalTimingPage(client) :
            editorComponent ? bp::test::originalEditor(client) :
            drafts ? bp::test::originalLocalDrafts(client) :
            composer ? (bp::test::originalChatButton(client) && bp::test::originalLocalDrafts(client)) : components ? bp::test::originalComponents(client) :
            (bp::test::originalSearchMenu(client) && bp::test::originalMessageDialog(client));
        DestroyWindow(client);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    if (!bp::test::trailingControlSpace()) { std::puts("FAIL native title bar control bounds"); return 1; }
    std::puts("PASS native title bar scales, occupied slots and missing controls");
    if (!bp::test::heapLifetimes()) { std::puts("FAIL worker heap lifetimes"); return 1; }
    if (argc>=3) std::puts("Checking disabled editor process and profile");
    if (argc>=3 && !bp::test::settingsOnlyWorker(client,workspace,bp::fs::absolute(argv[2]))) return 1;
    if (argc>=3 && !bp::test::navigationWorker(client,workspace,bp::fs::absolute(argv[2]))) return 1;
    if (argc>=3 && !bp::test::themeWorker(client,workspace,bp::fs::path(argv[2]))) {
        std::puts("FAIL theme worker contract"); return 1;
    }
    if (!bp::test::formattingContracts(client,workspace) || !bp::test::sharedStoreContracts(client,workspace)) return 1;
    if (!bp::test::moduleSubscriptions(client,workspace) || !bp::test::speechLifecycle(client,workspace) ||
        !bp::test::audioLifecycle(client,workspace)) return 1;
    if (!bp::test::spriteStyles(client,workspace)) {
        std::puts("FAIL CSS sprite style contract"); return 1;
    }
    if (!bp::test::localFetch(client,workspace) || !bp::test::localFetchData(client,workspace) ||
        !bp::test::webWorkers(client,workspace) || !bp::test::workerReloads(client,workspace)) {
        std::puts("FAIL background worker contract"); return 1;
    }
    if (!bp::test::pluginMutations(client,workspace)) {
        std::puts("FAIL plugin-owned mutation observer lifecycle"); return 1;
    }
    if (!bp::test::asyncLifecycle(client,workspace)) {
        std::puts("FAIL asynchronous plugin lifecycle"); return 1;
    }
    if (!bp::test::betterDiscordExports(client,workspace)) return 1;

    // ---- Generic discovery: BD/Vencord-style packages are found by the
    // ---- shared scanner, not a Oneko-specific loader.
    bp::PluginHost host(workspace, client);
    bool jsPackageFound = false;
    for (const auto& p : host.scan()) {
        if (p.id == L"SharedContractProbe" && p.runtime == L"js") jsPackageFound = true;
    }
    if (!jsPackageFound) { std::printf("FAIL: BD-style package not discovered\n"); return 1; }

    if (!bp::test::betterDiscordLog(client,workspace)) {
        std::puts("FAIL BetterDiscord log limits"); return 1;
    }
    if (!bp::test::betterDiscordUtils(client,workspace)) {
        std::puts("FAIL BetterDiscord utilities"); return 1;
    }
    if (!bp::test::betterDiscordToasts(client,workspace) || !bp::test::stackedToasts(client,workspace)) {
        std::puts("FAIL BetterDiscord toast UI"); return 1;
    }
    if (!bp::test::betterDiscordDialogs(client,workspace)) {
        std::puts("FAIL BetterDiscord modal UI"); return 1;
    }
    if (!bp::test::calendarFields(client) || !bp::test::betterDiscordSettings(client,workspace) ||
        !bp::test::settingsGuildChoices(client,workspace) ||
        !bp::test::sharedFormControls(client,workspace) || !bp::test::sharedInputs(client,workspace) ||
        !bp::test::editableTables(client,workspace) ||
        !bp::test::librarySettings(client,workspace)) return 1;
    if (!bp::test::localCommandApi(client,workspace)) return 1;
    if (!bp::test::reactUtilities(client,workspace)) return 1;
    if (!bp::test::panelDrag(client,workspace)) return 1;
    if (!bp::test::betterDiscordNotices(client,workspace)) {
        std::puts("FAIL BetterDiscord notice UI"); return 1;
    }

    // ---- Shared contracts on the original fixture source (no sprite).
    {
        bp::compat::JsCompatRuntime probe(client, bp::fs::path(),
            workspace / L"plugins/bd-probe/index.js");
        probe.setClientWindowResolver([client] { return client; });
        if (!probe.start()) { std::printf("FAIL: probe start: %ls\n", probe.error().c_str()); return 1; }
        pumpFor(std::chrono::milliseconds(700));
        if (probe.debugRun(R"JS((() => {
            const encoder = new window.TextEncoder();
            if (encoder.encoding !== "utf-8" || encoder.encode().length ||
                encoder.encode("A\u00e9\u20ac\ud83d\ude3a\ud800").join() !== "65,195,169,226,130,172,240,159,152,186,239,191,189")
                return false;
            const target = new Uint8Array(7).fill(42);
            const a = encoder.encodeInto("x\ud83d\ude3a", target.subarray(1,5));
            if (a.read !== 1 || a.written !== 1 || target.join() !== "42,120,42,42,42,42,42") return false;
            const b = encoder.encodeInto("\ud83d\ude3a",target.subarray(2,6));
            return b.read === 2 && b.written === 4 && target.join() === "42,120,240,159,152,186,42";
        })())JS") != "true") { std::puts("FAIL UTF-8 TextEncoder"); return 1; }
        std::puts("PASS BetterDiscord TextEncoder Unicode, malformed input and partial output");
        if (probe.debugRun(R"JS((() => {
            const bus=BdApi.Webpack.getByKeys("register","dispatch","subscribe");
            const marks=[];
            let cyclic=false,late=false,outside=false,bad=false;
            const first=bus.register(event=>{
                bus.waitFor([other,other]);
                marks.push("first-"+event.type);
                if (event.type==="ONE") bus.dispatch({type:"TWO"});
            });
            const other=bus.register(event=>{
                try { bus.waitFor([first]); } catch { cyclic=true; }
                try { bus.waitFor(["missing"]); } catch { bad=true; }
                marks.push("other-"+event.type);
            });
            bus.dispatch({type:"ONE"});
            bus.unregister(first);
            bus.unregister(other);
            try { bus.waitFor([other]); } catch { outside=true; }
            try { bus.unregister(other); } catch { late=true; }
            bus.dispatch({type:"THREE"});
            return cyclic && late && outside && bad && !bus.isDispatching() &&
                marks.join(",")==="other-ONE,first-ONE,other-TWO,first-TWO";
        })())JS")!="true") { std::puts("FAIL local Flux registration and token dependencies"); return 1; }
        std::puts("PASS Flux dispatch tokens, dependencies, cycles, nested actions and removal");
        if (probe.debugRun(R"JS((() => {
            const W=BdApi.Webpack;
            const filter=W.Filters.byKeys("dispatch","subscribe");
            const none=()=>false;
            const [dispatchers,missing,aliases,scalar]=W.getBulk(
                {filter,all:true,raw:true},{filter:none,all:true},
                {filter:none,map:{foo:()=>true}},{filter:none});
            const bus=W.getByKeys("dispatch","subscribe");
            if (dispatchers.length!==1 || dispatchers[0].exports!==bus ||
                !Array.isArray(missing) || missing.length || Object.keys(aliases).length || scalar!==undefined)
                return "shape";
            const keyed=W.getBulkKeyed({
                callback:{filter:m=>m===bus.dispatch,searchExports:true,withKey:true},
                mapped:{filter,map:{send:v=>v===bus.dispatch}},
                parameter:{filter:()=>true,firstId:"channel-types",raw:true},
                many:{filter:()=>true,all:true}
            });
            const [owner,key]=keyed.callback;
            if (owner!==bus || key!=="dispatch" || keyed.mapped.send!==bus.dispatch ||
                keyed.parameter.id!=="channel-types" || keyed.many.length<2) return "keyed";
            const target={first:1,second:2};
            const [container,name]=W.getWithKey(value=>value===2,{target});
            if (container!==target || name!=="second" ||
                W.getModule(()=>true,{firstId:"react"})!==BdApi.React ||
                W.getModule(filter,{declarationFilter:()=>true})!==undefined ||
                W.getBulk({filter,firstId:"not-available"})[0]!==bus) return "selection";
            const zero=W.getBulk();
            if (zero.length || Object.keys(W.getBulkKeyed({})).length) return "empty";
            let failures=0;
            for (const method of [
                ()=>W.getBulk({filter:none,all:true,fatal:true}),
                ()=>W.getBulkKeyed({a:{filter:none,map:{},fatal:true}}),
                ()=>W.getModules(none,{fatal:true})])
                try { method(); } catch { ++failures; }
            return failures===3;
        })())JS")!="true") { std::puts("FAIL Webpack module collections"); return 1; }
        std::puts("PASS Webpack bulk lists, keyed mappings, targeted exports, missing and fatal results");
        if (probe.debugRun(R"JS((() => {
            const W=BdApi.Webpack;
            const owner=W.getById("routing",{raw:true});
            if (!owner?.exports.Link || owner.declarations.Link!==owner.exports.Link) return false;
            const target=owner.exports.Link;
            const filter=value=>value===target;
            const declarationFilter=m=>m?.render===target.render;
            const query={filter,searchExports:true,declarationFilter};
            const [found,keys,absent]=W.getBulk(query,{...query,withKey:true},
                {...query,declarationFilter:()=>false});
            const mapped=W.getMangled(x=>x===owner.exports,{component:filter},{mapDeclarations:true});
            return found===target && keys[0]===owner.declarations && keys[1]==="Link" &&
                mapped.component===target && absent===undefined &&
                W.getModule(x=>x===owner.exports,{declarationFilter})===target &&
                W.getModules(filter,{searchExports:true,declarationFilter}).length===1 &&
                W.getModule(filter,{searchExports:true,declarationFilter:()=>{throw Error("ignore");}})===undefined;
        })())JS")!="true") { std::puts("FAIL native component bindings"); return 1; }
        std::puts("PASS native component binding identity, declared alias mappings, keyed selection and missing bindings");
        const auto renderStore=probe.debugRun(R"JS((() => {
            const { React, ReactDOM, Webpack }=BdApi;
            const {create, subscribeWithSelector}=Webpack.getByKeys("createStore","useStore","subscribeWithSelector");
            const useCount=create(subscribeWithSelector(set=>({
                count:3, other:0, increment:()=>set(current=>({count:current.count+1}))
            })));
            const host=document.createElement("div"), root=ReactDOM.createRoot(host);
            let renders=0;
            function Counter() {
                renders++;
                const state=useCount(value=>({value:value.count}), (a,b)=>a.value===b.value);
                return React.createElement("button", {onClick:useCount.getState().increment}, String(state.value));
            }
            root.render(React.createElement(Counter));
            ReactDOM.flushSync(()=>useCount.setState({other:1}));
            if (renders!==1 || host.textContent!=="3") return "selection";
            ReactDOM.flushSync(()=>useCount.getState().increment());
            if (renders!==2 || host.textContent!=="4" || useCount.getInitialState().count!==3) return "update";
            root.unmount();
            ReactDOM.flushSync(()=>useCount.getState().increment());
            return renders===2 && host.childNodes.length===0 ? "ok" : "cleanup";
        })())JS");
        if (renderStore!="ok") { std::printf("FAIL external store %.120s\n",renderStore.c_str()); return 1; }
        std::puts("PASS worker-local store selector, equality, React re-render and unmount");

        if (probe.debugRun(R"JS((() => {
            if (typeof structuredClone!=="function" || structuredClone!==window.structuredClone) return false;
            const bytes = new Uint8Array([7,11,12]);
            const state = { label:"原", bytes, more:bytes.subarray(1) };
            state.loop=state;
            const copy=structuredClone(state,{transfer:[bytes.buffer]});
            if (bytes.buffer.byteLength || copy===state || copy.loop!==copy || copy.label!=="原" ||
                copy.bytes.join()!=="7,11,12" || copy.more[1]!==12 || copy.more.buffer!==copy.bytes.buffer) return false;
            const kept = new Uint8Array([21]);
            try { structuredClone({bad:()=>{}},{transfer:[kept.buffer]}); return false; }
            catch(e) { if (e.name!=="DataCloneError" || kept[0]!==21) return false; }
            const bus=new EventTarget(), messages=[];
            const controller=new AbortController();
            bus.addEventListener("data", {handleEvent:e=>messages.push(e.detail)}, {signal:controller.signal});
            bus.addEventListener("data", e=>{messages.push(e.detail+1);e.preventDefault();},{once:true});
            const event=new CustomEvent("data",{detail:4,cancelable:true});
            if (bus.dispatchEvent(event) || messages.join()!=="4,5" || event.target!==bus || event.currentTarget) return false;
            controller.abort();
            bus.dispatchEvent(new Event("data"));
            const { LocaleStore, UserStore }=BdApi.Webpack.Stores;
            return messages.length===2 && window.navigator===navigator && !!navigator.language &&
                navigator.language===LocaleStore.locale && navigator.languages[0]===LocaleStore.getLocale() &&
                Object.isFrozen(navigator.languages) && !navigator.clipboard.readText &&
                !BetterPhoenixUI.copy("no gesture") && UserStore._dispatcher===BdApi.Webpack.getByKeys("dispatch","subscribe") &&
                new BdApi().Data===BdApi.Data && new BdApi("scoped").Data!==BdApi.Data;
        })())JS")!="true") { std::puts("FAIL shared events, clone, locale or action scope"); return 1; }
        std::puts("PASS shared event bus, transfers, worker locale, unbound API and action scope");

        const auto urlResult = probe.debugRun(R"JS((() => {
            if (location!==document.location || location!==window.location || String(location)!=="about:blank" ||
                document.URL!==location.href || document.documentURI!==document.URL ||
                document.baseURI!==location.href || location.origin!=="null") return "address";
            const local=new URL(location.href);
            for (const field of ["href","origin","protocol","host","hostname","pathname","port","search","hash"])
                if (local[field]!==location[field]) return "location "+field;
            for (const change of [()=>{location.href="about:blank#x";},()=>{window.location="about:blank#y";},
                ()=>location.assign("about:blank#z"),()=>location.replace("about:blank"),()=>location.reload()]) {
                let denied=false;
                try { change(); } catch (error) { denied=error.message.includes("navigation"); }
                if (!denied || location.href!==document.URL) return "unexpected navigation";
            }
            const entries = new window.URLSearchParams([["tag","a b"],["tag","a+b"]]);
            if (entries.getAll("tag").join("|") !== "a b|a+b" ||
                String(entries) !== "tag=a+b&tag=a%2Bb") return "duplicates";
            if (window.URL !== URL || window.URLSearchParams !== URLSearchParams) return "realm";
            const link = new URL("../image.png?" + entries + "#x", "https://EXAMPLE.org:443/path/file");
            if (link.origin !== "https://example.org" || link.pathname !== "/image.png") return "base";
            const params = link.searchParams;
            params.set("tag","\u2603");
            if (link.href !== "https://example.org/image.png?tag=%E2%98%83#x") return "set";
            link.search = "?name=one+two&n=1";
            if (params !== link.searchParams || params.get("name") !== "one two") return "live";
            params.delete("name");
            if (link.search !== "?n=1" || !URL.canParse("/a",link) || URL.parse("bad") !== null)
                return "static";
            try { new URL("relative"); } catch (e) { return e instanceof TypeError ? "ok" : "error type"; }
            return "invalid";
        })())JS");
        if (urlResult != "ok") {
            std::printf("FAIL BetterDiscord URL %.140s %ls\n",urlResult.c_str(),probe.lastError().c_str());
            return 1;
        }
        std::puts("PASS BetterDiscord URL and URLSearchParams base duplicates Unicode live edits and invalid input");
        // Repeated input frames cannot advance a debounce deadline.
        probe.debugRun("globalThis.timerResult = 0; setTimeout(()=>timerResult++,200)");
        const auto then = std::chrono::steady_clock::now();
        for (int frame=0;frame<12;++frame) probe.tick();
        if (std::chrono::steady_clock::now()-then<std::chrono::milliseconds(170) &&
            probe.debugRun("timerResult")!="0") { std::puts("FAIL input advanced clock"); return 1; }
        pumpFor(std::chrono::milliseconds(350));
        if (probe.debugRun("timerResult")!="1") { std::puts("FAIL elapsed timer"); return 1; }
        std::puts("PASS elapsed timer independent of input frames");
        // Timer callbacks must see the original values, including mutable
        // objects. Cancellation uses one ID space across both entry points.
        const auto scheduled = probe.debugRun(R"JS((() => {
            const ref = { count: 0 }, token = Symbol("timer");
            globalThis.timerOrder = [];
            setTimeout(function(value, marker, unused, nil) {
                timerOrder.push(this === globalThis && arguments.length === 4 &&
                    value === ref && value.count === 1 && marker === token &&
                    unused === undefined && nil === null ? "once" : "lost");
            }, 0, ref, token, undefined, null);
            const repeat = window.setInterval(function(value, marker) {
                window.clearTimeout(repeat);
                timerOrder.push(value === ref && marker === token ? "every" : "lost");
            }, 0, ref, token);
            const skip = window.setTimeout(v => timerOrder.push(v), 0, "cancelled");
            clearInterval(skip);
            ref.count++;
            window.queueMicrotask(() => timerOrder.push("micro"));
            for (const schedule of [setTimeout, window.setInterval]) {
                try { schedule("timerOrder = []", 0, ref); return "accepted code"; }
                catch (e) { if (!(e instanceof TypeError)) return "wrong exception"; }
            }
            return !timerOrder.length && window.setTimeout === setTimeout &&
                window.clearInterval === clearInterval ? "ok" : "invalid aliases";
        })())JS");
        if (scheduled != "ok") {
            std::printf("FAIL timer setup %.120s\n", scheduled.c_str());
            return 1;
        }
        probe.tick();
        probe.tick();
        const auto completed = probe.debugRun("timerOrder.join(',')");
        if (completed != "micro,once,every") {
            std::printf("FAIL timer arguments %.120s\n", completed.c_str());
            return 1;
        }
        std::puts("PASS worker timers retain arguments, microtask order and cross-cancellation");
        if (probe.takeNotice() != L"Ready") return 1;
        if (probe.debugRun(R"JS((() => {
            const a = new BdApi("First").Logger, b = new BdApi("Second").Logger;
            a.debug("one", 2);
            b.warn("two");
            BdApi.Logger.info("Global", "three");
            a.stacktrace("trace", new Error("broken"));
            BdApi.Logger.stacktrace("Global", "stack", new Error("cause"));
            console.log({ toString() { throw Error("bad string"); } }, "alive");
            console.log("after\0null\nnext");
            return Object.isFrozen(a) && Object.isFrozen(BdApi.Logger);
        })())JS") != "true") return 1;
        const auto& entries = probe.pluginLog();
        auto contains = [&](const char* prefix) {
            return std::any_of(entries.begin(),entries.end(),[&](const auto& line){return line.starts_with(prefix);});
        };
        if (!contains("debug: [First] one 2") || !contains("warn: [Second] two") ||
            !contains("info: [Global] three") || !contains("error: [First] trace Error: broken") ||
            !contains("error: [Global] stack Error: cause") || !contains("log: ? alive") ||
            !contains("log: after null next")) {
            std::puts("FAIL bound or global logger");
            return 1;
        }
        probe.stop();
        if (probe.lastError() != L"") { std::printf("FAIL: probe error: %ls\n", probe.lastError().c_str()); return 1; }
        const auto& log = probe.pluginLog();
        bool hasStart = false, hasStore = false, hasTimer = false, hasReject = false;
        for (const auto& line : log) {
            if (line.find("log: contract-probe-start") != std::string::npos) hasStart = true;
            if (line.find("log: stored:ok") != std::string::npos) hasStore = true;
            if (line.find("log: timer-fired") != std::string::npos) hasTimer = true;
            if (line.find("log: bdapi:accepted") != std::string::npos) hasReject = true;
        }
        if (!hasStart) { std::printf("FAIL: console.log not observed\n"); return 1; }
        if (!hasStore) { std::printf("FAIL: localStorage round trip not observed\n"); return 1; }
        if (!hasTimer) { std::printf("FAIL: setTimeout did not fire on the tick\n"); return 1; }
        if (!hasReject) { std::printf("FAIL: BdApi object not exposed\n"); return 1; }
        // Exercise eviction in a fresh realm so the earlier lifecycle evidence
        // cannot be displaced. Do not show an unrelated plugin's log.
        bp::compat::JsCompatRuntime ring(client, {}, workspace / L"plugins/bd-probe/index.js");
        if (!ring.start()) return 1;
        ring.debugRun("for(let i=0;i<270;i++) console.info(i)");
        const auto& recent = ring.pluginLog();
        if (recent.size()!=256 || recent.front()!="info: 14" || recent.back()!="info: 269") return 1;
        ring.debugRun("for(let i=0;i<20;i++) console.warn('a'.repeat(4088)+'\\u2603');console.error('latest')");
        size_t total=0;
        for (const auto& line:recent) {
            total+=line.size()+2;
            if (line.size()>4096 || line.ends_with("\xe2\x98")) return 1;
        }
        if (total>60*1024 || recent.back()!="error: latest" || contains("error: latest")) return 1;
        ring.stop();
        std::puts("PASS shared plugin log bound global stacktrace unicode eviction isolation");
        bool hasDataStore = false, hasDelete = false, hasNotice = false;
        for (const auto& line : log) {
            if (line.find("log: datastore:7") != std::string::npos) hasDataStore = true;
            if (line.find("log: after-delete:undefined") != std::string::npos) hasDelete = true;
            if (line.find("log: ui:accepted") != std::string::npos) hasNotice = true;
        }
        if (!hasDataStore) { std::printf("FAIL: BdApi.DataStore.set/get not observed\n"); return 1; }
        if (!hasDelete) { std::printf("FAIL: BdApi.DataStore.delete not observed\n"); return 1; }
        if (!hasNotice) { std::printf("FAIL: BdApi.UI.showToast did not run\n"); return 1; }
    }

    // ---- Original TypeScript source fails honestly (no silent no-op).
    {
        bp::compat::JsCompatRuntime ts(client, bp::fs::path(),
            workspace / L"plugins/ts-fixture/index.ts");
        ts.setClientWindowResolver([client] { return client; });
        if (ts.start()) { std::printf("FAIL: TypeScript fixture unexpectedly started\n"); return 1; }
        if (ts.error().empty()) { std::printf("FAIL: TypeScript fixture gave no error\n"); return 1; }
    }

    // ---- BD lifecycle contract: module.exports {start,stop} is invoked by
    // ---- the host around the run.
    {
        bp::compat::JsCompatRuntime lifecycle(client, bp::fs::path(),
            workspace / L"plugins/bd-lifecycle/index.js");
        lifecycle.setClientWindowResolver([client] { return client; });
        if (!lifecycle.start()) { std::printf("FAIL: lifecycle start: %ls\n", lifecycle.error().c_str()); return 1; }
        if (!lifecycle.hasLifecycle()) { std::printf("FAIL: lifecycle not detected from module.exports\n"); return 1; }
        if (!lifecycle.invokeLifecycle("start")) { std::printf("FAIL: lifecycle start threw: %ls\n", lifecycle.lastError().c_str()); return 1; }
        bool sawStart = false;
        for (const auto& line : lifecycle.pluginLog())
            if (line.find("log: bd-lifecycle-start") != std::string::npos) sawStart = true;
        if (!sawStart) { std::printf("FAIL: lifecycle start not observed\n"); return 1; }
        if (!lifecycle.invokeLifecycle("stop")) { std::printf("FAIL: lifecycle stop threw: %ls\n", lifecycle.lastError().c_str()); return 1; }
        bool sawStop = false;
        for (const auto& line : lifecycle.pluginLog())
            if (line.find("log: bd-lifecycle-stop") != std::string::npos) sawStop = true;
        if (!sawStop) { std::printf("FAIL: lifecycle stop not observed\n"); return 1; }
        lifecycle.stop();
    }

    // ---- The same package runs through PluginHost (host-driven lifecycle).
    {
        bp::PluginHost host2(workspace, client);
        host2.scan();
        if (!host2.start(L"bd-lifecycle-probe")) { std::printf("FAIL: host did not start lifecycle package\n"); return 1; }
        void* original = nullptr;
        for (int n = 0; n < 100; ++n) {
            bool found = false;
            for (const auto& p : host2.scan()) if (p.id == L"bd-lifecycle-probe") {
                if (!original) original = p.jsRuntime;
                found = p.running && original && p.jsRuntime == original;
            }
            if (!found) { std::printf("FAIL: scan lost the active JS runtime\n"); return 1; }
        }
        auto* timed = static_cast<bp::compat::JsCompatRuntime*>(original);
        if (timed->debugRun("try{localStorage.setItem('a', 'a'.repeat(65537));false}catch(e){true}") != "true") {
            std::printf("FAIL: unbounded local storage\n"); return 1;
        }
        const auto started = GetTickCount64();
        timed->debugRun("for (;;) {}");
        if (!timed->timedOut() || GetTickCount64() - started > 3000 || host2.stopTimedOut().empty()) {
            std::printf("FAIL: timed-out runtime was not stopped\n"); return 1;
        }
        for (const auto& p : host2.scan()) if (p.id == L"bd-lifecycle-probe" && (p.running || p.enabled || p.jsRuntime)) {
            std::printf("FAIL: interrupted runtime still active\n"); return 1;
        }

        for (int n = 0; n < 100; ++n) {
            if (!host2.setEnabled(L"bd-lifecycle-probe", true)) return 1;
            host2.scan();
            if (!host2.setEnabled(L"bd-lifecycle-probe", false)) return 1;
        }
    }

    if (argc>=4) {
        // Exercise the SDK example verbatim, including the styles it requires
        // from disk. Read a native background pixel and send a window click.
        bp::PluginHost counter(workspace,client);
        ShowWindow(client,SW_SHOWNOACTIVATE);
        counter.setClientWindowResolver([client]{return client;});
        const auto id=counter.installScript(bp::fs::path(argv[3]));
        counter.scan();
        if (!counter.setEnabled(id,true)) {
            std::printf("FAIL counter start %ls\n",counter.status(id).c_str()); return 1;
        }
        const auto script=[&]() -> bp::compat::JsCompatRuntime* {
            for (const auto& p : counter.scan())
                if (p.id==id && p.running) return static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
            return nullptr;
        };
        auto* runtime=script();
        if (!runtime || runtime->tickCount() || runtime->framesRendered()) return 1;
        // Dispatch only app messages for this runtime. Neither the 100 ms
        // timer nor a synchronous paint in a plugin lifecycle can pass.
        HWND target=bp::test::messageWindowFor(*runtime);
        if (!target) return 1;
        MSG queued{};
        for (int count=0;count<8 && PeekMessageW(&queued,target,WM_APP,0xbfff,PM_REMOVE);++count)
            DispatchMessageW(&queued);
        if (runtime->tickCount()!=1 || runtime->framesRendered()!=1 || !bp::test::panelFor(client)) {
            std::puts("FAIL first frame must arrive on one queued turn without a timer"); return 1;
        }
        std::puts("PASS first visual after activation uses one posted turn without a timer");
        std::vector<uint8_t> frame;
        int width{},height{};
        if (!runtime->paintCompositorSurface(frame,width,height) || width!=320 || height!=38 ||
            frame[4*(320*15+270)]!=0x4b ||
            runtime->debugRun("document.body.firstChild.textContent")!="0 clicks" ||
            !bp::test::clickPanel(*runtime,client,36,19) ||
            runtime->debugRun("document.body.firstChild.textContent")!="1 click" ||
            counter.takeNotice().find(L"1 click")==std::wstring::npos) {
            std::printf("FAIL folder example view or click %dx%d %ls\n",width,height,runtime->lastError().c_str());
            return 1;
        }
        if (!counter.reload(id) || !(runtime=script()) ||
            runtime->debugRun("document.body.firstChild.textContent")!="1 click" ||
            !counter.setEnabled(id,false) || bp::test::panelFor(client)) {
            std::puts("FAIL folder example reload or stop"); return 1;
        }
        ShowWindow(client,SW_HIDE);
        std::puts("PASS folder example original CSS pixels click notice persisted count cleanup");
    }

    // A real directory with a nested cycle, multiple aliases for the same
    // module, a JSON dependency and a CSS import. No source transformation.
    {
        namespace fs=bp::fs;
        const auto root=workspace / L"folder source";
        const auto installed=workspace / L"plugins" / root.filename();
        fs::create_directories(root / L"lib");
        std::ofstream(root/L"manifest.json") << R"({"meta":{"name":"nested"},"name":"FolderTest","version":"2","author":"Fixture"})";
        std::ofstream(root/L"index.js") << R"JS(
            const api=require("./lib");
            const css=require("./ui.css");
            if (api.events!==require("events") || api.utility!==module.require("node:util") ||
                require.resolve("util")!=="util" || require.resolve("node:events")!=="node:events" ||
                api.utility.format("%s/%d","loaded",api.flag)!=="loaded/42" ||
                new api.events().listenerCount("changed")!==0) throw Error("folder utility module identity");
            if (api!==require("./lib/index.js") || api.flag!==42 || !api.cycle ||
                require.resolve("./lib/info")!=="lib/info.json" || css.trim()!==".test{color:#bee}")
                throw Error("module resolution or caching failed");
            for (const request of ["../other","./lib/../../other","node:fs","./missing","./.hidden","./node_modules/test"]) {
                let rejected=false;
                try { require(request); } catch { rejected=true; }
                if (!rejected) throw Error("unexpected module "+request);
            }
            module.exports=class {
                start() {
                    const n=Number(localStorage.getItem("runs")||0)+1;
                    localStorage.setItem("runs",String(n));
                    BdApi.UI.showToast("module run "+n);
                }
                stop() {}
            };
        )JS";
        std::ofstream(root/L"lib/index.js") << R"JS(
            exports.first=true;
            exports.cycle=require("../cycle").seen;
            exports.flag=require("./info").answer;
            exports.events=require("node:events");
            exports.utility=require("util");
        )JS";
        std::ofstream(root/L"cycle.cjs") << "exports.seen=require('./lib').first;";
        std::ofstream(root/L"lib/info.json") << R"({"answer":42})";
        std::ofstream(root/L"ui.css") << ".test{color:#bee}";
        std::ofstream(root/L".hidden.js") << "module.exports=1";
        std::ofstream(root/L"LICENSE") << "Test license";
        fs::create_directories(root/L"node_modules");
        std::ofstream(root/L"node_modules/test.js") << "module.exports=1";
        bp::PluginHost app(workspace,client);
        const auto id=app.installScript(root/L"manifest.json");
        auto disabled=[&] {
            for (const auto& p : app.scan()) if (p.id==id)
                return p.removable() && p.folderPackage && p.version==L"2" && p.author==L"Fixture" && !p.enabled && !p.running;
            return false;
        };
        const auto rejected=[&](const fs::path& source) {
            try { app.installScript(source); } catch (const std::exception&) { return true; }
            return false;
        };
        if (id!=L"FolderTest" || !disabled() || !rejected(root/L"index.js") || fs::exists(installed/L".hidden.js") ||
            fs::exists(installed/L"node_modules") || !fs::is_regular_file(installed/L"LICENSE")) {
            std::puts("FAIL folder installation or duplicate"); return 1;
        }
        std::ofstream(root/L"lib/index.js") << "throw Error('read external copy')";
        if (!app.setEnabled(id,true) || app.takeNotice().find(L"module run 1")==std::wstring::npos ||
            !app.reload(id) || app.takeNotice().find(L"module run 2")==std::wstring::npos) {
            std::printf("FAIL folder activation or reload %ls\n",app.status(id).c_str()); return 1;
        }
        std::ofstream(installed/L".workbench") << "private edit";
        const auto backup=app.archiveScript(id);
        if (fs::exists(installed) || !fs::is_regular_file(backup/L"lib/info.json")) return 1;
        fs::create_directory(installed);
        std::ofstream(installed/L"keep.txt") << "untouched";
        bool refused=false;
        try { app.installScript(backup,true); } catch (const std::exception&) { refused=true; }
        if (!refused || !fs::exists(backup) || fs::file_size(installed/L"keep.txt")!=9) return 1;
        fs::rename(installed,workspace/L"other folder");
        if (app.installScript(backup,true)!=id || fs::exists(backup) || fs::file_size(installed/L".workbench")!=12 ||
            !disabled() || !app.setEnabled(id,true) ||
            app.takeNotice().find(L"module run 3")==std::wstring::npos || !app.setEnabled(id,false)) {
            std::puts("FAIL folder restore or settings"); return 1;
        }
        const auto invalid=workspace/L"bad folder";
        fs::create_directory(invalid);
        std::ofstream(invalid/L"index.js") << "throw Error('never execute during import')";
        for (const char* json : {"{",R"({"id":"Test","runtime":"js","entry":"../other.js"})",
                R"({"id":"Test","runtime":"js","entry":"index.js","api":88})",
                R"({"id":"Test","runtime":"dll","entry":"index.js"})",
                R"({"id":"Test","runtime":"js","entry":"index.js","capabilities":999})"}) {
            std::ofstream(invalid/L"plugin.json") << json;
            if (!rejected(invalid) || fs::exists(workspace/L"plugins"/invalid.filename())) {
                std::puts("FAIL invalid package was installed"); return 1;
            }
        }
        std::ofstream(invalid/L"plugin.json") << R"({"id":"syntax","runtime":"js","entry":"index.js"})";
        std::ofstream(invalid/L"index.js") << "module.exports = {";
        if (!rejected(invalid) || fs::exists(workspace/L"plugins"/invalid.filename())) return 1;
        std::ofstream(invalid/L"index.js") << "throw Error('only on enable')";
        std::ofstream(invalid/L"oversize.js") << " ";
        fs::resize_file(invalid/L"oversize.js",8u*1024*1024+1);
        if (!rejected(invalid) || fs::exists(workspace/L"plugins"/invalid.filename())) return 1;
        fs::rename(invalid/L"oversize.js",workspace/L"oversize.js");
        std::ofstream(invalid/L"unsupported.exe") << "plain text";
        if (!rejected(invalid) || fs::exists(workspace/L"plugins"/invalid.filename())) return 1;
        fs::rename(invalid/L"unsupported.exe",workspace/L"invalid-file.txt");
        const auto pending=app.installScript(invalid/L"plugin.json");
        app.scan();
        if (pending!=L"syntax" || app.setEnabled(pending,true) ||
            app.status(pending).find(L"only on enable")==std::wstring::npos) return 1;
        app.archiveScript(pending);
        std::puts("PASS folder modules cache cycles JSON CSS disabled local copy limits reload archive undo");
    }

    // Import a package unrelated to any built-in. Its top-level code would
    // throw if the installer tried to evaluate it in the compiler realm.
    {
        const auto root = workspace / L"source-sample";
        bp::fs::create_directories(root / L"library");
        const auto entry = root / L"index.ts";
        bp::PluginHost imported(workspace, client);
        std::ofstream(root / L"library" / L"message.ts") << "export const value: number = 42;";
        for (const auto* file:{L"one.css",L"two.css"})
            std::ofstream(root / file) << "[--item]{color:red}";
        std::ofstream(entry) << R"TS(
            import definePlugin from "@utils/types";
            import { value } from "./library/message";
            import { classNameFactory, createAndAppendStyle } from "@utils/css";
            import { managedStyleRootNode, isStyleEnabled, enableStyle, disableStyle, toggleStyle,
                     requireStyle, setStyleClassNames, compileStyle } from "@api/Styles";
            import a from "./one.css?managed";
            import b from "./two.css?managed";
            function checkStyles() {
                const classes = classNameFactory("test-")("item", ["item", "row"], { active:true, muted:false });
                if (classes !== "test-item test-row test-active" || a === b || isStyleEnabled(a))
                    throw Error("Managed style identity or initial state");
                setStyleClassNames(a, {item:classes});
                if (!enableStyle(a) || enableStyle(a) || !toggleStyle(b) || !isStyleEnabled(b))
                    throw Error("Style activation");
                const sheet = requireStyle(a);
                const before = ".test-item.test-row.test-active{color:red}";
                if (sheet.dom.textContent !== before || requireStyle(b).dom.textContent !== "[--item]{color:red}")
                    throw Error("Stylesheets with matching bytes shared class substitutions");
                setStyleClassNames(a, {item:"next"}, false);
                if (sheet.dom.textContent !== before) throw Error("Premature recompile");
                compileStyle(sheet);
                if (sheet.dom.textContent !== ".next{color:red}") throw Error("Explicit recompile");
                setStyleClassNames(a, {item:"updated"});
                if (sheet.dom.textContent !== ".updated{color:red}" || !toggleStyle(a) || disableStyle(a) ||
                    isStyleEnabled(a) || !isStyleEnabled(b)) throw Error("Style update or removal");
                const tag = createAndAppendStyle("dynamic", managedStyleRootNode);
                tag.textContent = ".dynamic{color:blue}";
                if (document.getElementById("dynamic") !== tag) throw Error("Style detached");
                tag.remove();
                if (tag.isConnected) throw Error("Style retained");
            }
            import { hash, XXH64 } from "@intrnl/xxhash64";
            if (hash("") !== 0xef46db3751d8e999n || hash("Pi\u00f1ata \ud83d\ude3a") !== 0x79abca33e4d78bafn ||
                hash("a".repeat(120), 17) !== 0x985bd76a26eec7dan ||
                new XXH64(17).update("a".repeat(32)).update("a".repeat(32)).digest() !== 0x2b1dfdb51e75bae4n)
                throw Error("Shared hash dependency failed");
            import { isPluginEnabled, plugins, isSettingHidden, isSettingDisabled, hasAnyVisibleSettings,
                pluginRequiresRestart } from "@api/PluginManager";
            import Plugins, { PluginMeta, ExcludedPlugins } from "~plugins";
            import { Shadow } from "types-only-module";
            import { Type as Mixed, value as runtimeValue } from "./library/message";
            import { deflateSync, inflateSync } from "fflate";
            import { GIFEncoder, applyPalette, nearestColorIndex, quantize } from "gifenc";
            import limit from "p-limit";
            const Shadow: Shadow = 7;
            const Mixed: Mixed = { counter: 2 };
            if (Shadow + Mixed.counter !== 9 || runtimeValue !== value ||
                plugins !== Plugins || plugins !== globalThis.Vencord.Plugins.plugins)
                throw Error("Type/value binding or runtime registry identity");
            function testPackages() {
                const input = Uint8Array.of(82, 85, 83, 84, 0, 1, 2, 3, 4);
                if (inflateSync(deflateSync(input)).join() !== input.join()) throw Error("DEFLATE");
                const rgba = Uint8Array.of(255, 0, 0, 255, 0, 255, 0, 255);
                const palette = quantize(rgba, 2);
                const pixels = applyPalette(rgba, palette);
                const gif = GIFEncoder();
                gif.writeFrame(pixels, 2, 1, {palette});
                gif.finish();
                const bytes = gif.bytes();
                if (pixels.length !== 2 || pixels[0] === pixels[1] ||
                    nearestColorIndex(palette, [255, 0, 0]) !== pixels[0] ||
                    String.fromCharCode(...bytes.slice(0, 3)) !== "GIF" || bytes.at(-1) !== 59)
                    throw Error("GIF output");
                const queue = limit(1);
                const seen = [];
                Promise.all([1,2,3].map(n => queue(async () => {
                    seen.push(n);
                    await Promise.resolve();
                    seen.push(-n);
                }))).then(() => {
                    globalThis.queueOrder = seen.join();
                    if (queue.pendingCount || queue.activeCount) throw Error("Queue did not drain");
                });
            }
            if (!isPluginEnabled("SourceSample") || isPluginEnabled("Absent")) throw Error("Registry unavailable");
            if (!globalThis.document) throw Error("Importer ran the plugin");
            export default definePlugin({
                name: "SourceSample",
                PanelWrapper() { throw Error("No placement declared"); },
                start() {
                    if (Plugins[this.name] !== this || Plugins[this.name].start !== this.start ||
                        Object.keys(Plugins).filter(p => p === this.name).length !== 1 ||
                        PluginMeta[this.name].folderName !== "source-sample" || !PluginMeta[this.name].userPlugin ||
                        !Object.isFrozen(PluginMeta[this.name]) || !Object.isFrozen(ExcludedPlugins) ||
                        "Absent" in Plugins || Plugins["__proto__"] || Reflect.deleteProperty(Plugins, this.name))
                        throw Error("The original export or metadata is missing");
                    const setting = { hide: true, def: { a: { hidden() { return this.hide; }, disabled: true } } };
                    if (!isSettingHidden(setting, setting.def.a) || !isSettingDisabled(setting, setting.def.a) ||
                        hasAnyVisibleSettings({settings: setting}) || pluginRequiresRestart(this) ||
                        !pluginRequiresRestart({patches: [{}]}) || pluginRequiresRestart({requiresRestart:false, patches:[{}]}))
                        throw Error("Plugin Manager predicates");
                    setting.hide = false;
                    if (!hasAnyVisibleSettings({settings: setting})) throw Error("Dynamic setting still hidden");
                    testPackages();
                    checkStyles();
                    globalThis.localValue = value;
                },
                stop() { delete globalThis.localValue; }
            });
        )TS";
        const auto id = imported.installScript(root);
        if (id != L"SourceSample") return 1;
        bool duplicate = false;
        try { imported.installScript(entry); } catch (const std::exception&) { duplicate = true; }
        if (!duplicate) return 1;
        std::ofstream(root / L"library" / L"message.ts") << "throw Error('Unexpected external read');";
        imported.scan();
        if (!imported.setEnabled(id, true)) {
            std::printf("FAIL enabled source package: %ls\n", imported.status(id).c_str());
            return 1;
        }
        bp::compat::JsCompatRuntime* script = nullptr;
        for (const auto& plugin : imported.scan()) if (plugin.id == id && plugin.running)
            script = static_cast<bp::compat::JsCompatRuntime*>(plugin.jsRuntime);
        if (!script || script->debugRun("localValue") != "42" ||
            script->debugRun("typeof BetterPhoenixMedia") != "undefined") return 1;
        if (script->debugRun("document.head.childNodes.some(n=>n.textContent==='[--item]{color:red}')") != "true" ||
            script->debugRun("VencordHost.clearStyles(); (document.head.childNodes.length===1 && document.head.firstChild.tagName==='LINK')") != "true") {
            std::puts("FAIL managed stylesheet teardown");
            return 1;
        }
        {
            std::string source;
            if (!script->takeStyleSource(source) || !source.empty() || script->takeStyleSource(source))
                return 1;
            if (script->debugRun(R"JS((()=>{
                const links=document.querySelectorAll('link[rel="stylesheet"]');
                if (links.length!==1 || links[0].href!=="betterphoenix:styles/tokens.css") return false;
                globalThis.demoStyle=document.createElement("style");
                demoStyle.textContent=":root { --bg-primary: #012345; }";
                document.head.append(demoStyle);
                const custom=document.createElement("div");
            custom.data={owner:custom};
            if (!Object.hasOwn(custom,"data") || custom.data.owner!==custom ||
                !Object.hasOwn(demoStyle.firstChild,"data")) return false;
            demoStyle.firstChild.data=":root { --bg-primary: #112233; }";
                return true;
            })())JS")!="true" || !script->takeStyleSource(source) ||
                source!=":root { --bg-primary: #112233; }" || script->takeStyleSource(source)) {
                std::puts("FAIL native style readback"); return 1;
            }
            if (script->debugRun("demoStyle.disabled=true; true")!="true" ||
                !script->takeStyleSource(source) || !source.empty()) return 1;
            if (script->debugRun("demoStyle.disabled=false; demoStyle.textContent='a'.repeat(65537); true")!="true" ||
                !script->takeStyleSource(source) || !source.empty()) return 1;
            if (script->debugRun("demoStyle.remove(); true")!="true" ||
                !script->takeStyleSource(source) || !source.empty() || script->takeStyleSource(source)) return 1;
            std::puts("PASS native style sheet link, change coalescing, disabled styles, size bound and removal");
        }
        std::puts("PASS Vencord managed CSS independent identity class changes toggles dynamic tags and teardown");
        for (unsigned frame=0;frame<10;++frame) script->tick();
        if (script->debugRun("globalThis.queueOrder") != "1,-1,2,-2,3,-3") {
            std::puts("FAIL task ordering in p-limit"); return 1;
        }
        std::puts("PASS Vencord registry identity predicates type shadows GIF DEFLATE and queued work");
        std::puts("PASS Vencord upstream xxHash64 Unicode and seeded incremental input");
        imported.archiveScript(id);
        for (const auto spec : {"../other", "./missing", "@api/Unknown", "node:fs", "https://invalid.example/module.js"}) {
            std::ofstream(entry) << "import '" << spec << "'; export default definePlugin({name:'Unsupported'});";
            bool rejected = false;
            try { imported.installScript(root); } catch (const std::exception&) { rejected = true; }
            if (!rejected || bp::fs::exists(workspace / L"plugins/vc-Unsupported.vencord.js")) return 1;
        }
        std::puts("PASS source-graph independent local-only duplicate rejection cached-modules");
    }

    {
        const auto work = workspace / L"store-permissions";
        const auto source = work / L"source";
        bp::fs::create_directories(source);
        bp::PluginHost imports(work, client);
        const auto checkAccess = [&](const wchar_t* name, const char* code, bool read) {
            std::ofstream(source / L"index.ts") << "import definePlugin from '@utils/types';\n" << code;
            if (imports.installScript(source) != name) return false;
            for (const auto& plugin : imports.scan()) if (plugin.id == name)
                return !plugin.enabled && !(plugin.capabilities & BPH_CAP_MEDIA_CONTROL) &&
                    bool(plugin.capabilities & BPH_CAP_MEDIA_READ) == read;
            return false;
        };
        if (!checkAccess(L"Direct", R"TS(
                import { SpotifyStore as Music } from "@webpack/common";
                export default definePlugin({name:"Direct", start(){ Music.getTrack(); }});
            )TS", true) || !checkAccess(L"Lazy", R"TS(
                import { findStoreLazy } from "@webpack";
                const store = findStoreLazy("SpotifyStore");
                export default definePlugin({name:"Lazy", start(){ store.getTrack(); }});
            )TS", true) || !checkAccess(L"Unrelated", R"TS(
                import { FluxDispatcher as SpotifyStore } from "@webpack/common";
                // findStore("SpotifyStore")
                export default definePlugin({name:"Unrelated", start(){ SpotifyStore.isDispatching(); }});
            )TS", false) || !checkAccess(L"TwoCommands", R"TS(
                import { findOption } from "@api/Commands";
                const run = options => findOption(options, "value", "none");
                export default definePlugin({name:"TwoCommands", commands:[
                    {name:"first",execute:run}, {name:"first",execute:run}
                ]});
            )TS", false) || !checkAccess(L"RecoverPanel", R"TS(
                import { FluxDispatcher } from "@webpack/common";
                globalThis.counters = {commands:0, events:0, stops:0};
                globalThis.pulse = () => FluxDispatcher.dispatch({type:"PULSE"});
                export default definePlugin({
                    name:"RecoverPanel",
                    commands:[{name:"pulse", execute(){}}],
                    flux:{ PULSE(){ globalThis.counters.events++; } },
                    stop(){ globalThis.counters.stops++; },
                    patches:[{
                        find:"#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
                        replacement:{match:/(original)/, replace:"$self.Wrapper,{Original:$1,"}
                    }],
                    Wrapper(){
                        if (!globalThis.ready) throw Error("Panel unavailable");
                        return null;
                    }
                });
            )TS", false)) {
            std::puts("FAIL store capability inference"); return 1;
        }
        bp::compat::JsCompatRuntime commands(client, {}, work / L"plugins/vc-TwoCommands.vencord.js");
        if (!commands.start() || commands.invokeLifecycle("start") ||
            commands.lastError().find(L"composer") == std::wstring::npos ||
            commands.debugRun(R"JS(
                globalThis.removed = 0;
                globalThis.BetterPhoenixComposer = {
                    register(command) {
                        if (command.execute([{name:"value",value:false}]) !== false) throw Error("Lost false");
                        return () => removed++;
                    }
                };
                true
            )JS") != "true" || commands.invokeLifecycle("start") ||
            commands.lastError().find(L"Duplicate command") == std::wstring::npos ||
            commands.debugRun("removed") != "1") {
            std::printf("FAIL commands %ls\n", commands.lastError().c_str()); return 1;
        }
        bp::compat::JsCompatRuntime retry(client, {}, work / L"plugins/vc-RecoverPanel.vencord.js");
        if (!retry.start() || retry.debugRun(R"JS(
                globalThis.BetterPhoenixComposer = {register(){
                    counters.commands++;
                    return () => counters.commands--;
                }};
                globalThis.inspect = () => {
                    pulse();
                    return [counters.commands, counters.events, counters.stops, document.body.childNodes.length,
                        document.head.childNodes.filter(n=>n.tagName==="LINK").length].join();
                };
                true
            )JS") != "true" || retry.invokeLifecycle("start") ||
            retry.lastError().find(L"Panel unavailable") == std::wstring::npos ||
            retry.debugRun("globalThis.ready=true; inspect()") != "0,0,1,0,0" ||
            !retry.invokeLifecycle("start") || retry.debugRun("inspect()") != "1,1,1,1,1" ||
            !retry.invokeLifecycle("stop") || retry.debugRun("inspect()") != "0,1,2,0,0") {
            std::printf("FAIL command mount rollback %ls\n", retry.lastError().c_str()); return 1;
        }
    }

    if (argc >= 5) {
        namespace fs = bp::fs;
        const auto input = fs::path(argv[4]);
        const auto folder = workspace / L"events";
        fs::create_directory(folder);
        bp::PluginHost install(folder);
        const auto vc = install.installScript(input / L"vencord");
        const auto bd = install.installScript(input / L"betterdiscord");
        const auto found = install.scan();
        if (vc != L"FluxObserver" || bd != L"DispatcherObserver" || found.size() != 2) return 1;
        for (const auto& plugin : found) {
            if (!plugin.available || plugin.enabled || plugin.running ||
                !(plugin.capabilities & BPH_CAP_MEDIA_READ) || (plugin.capabilities & BPH_CAP_MEDIA_CONTROL)) {
                std::puts("FAIL read-only event access"); return 1;
            }
        }
        bp::compat::JsCompatRuntime a(client, {}, folder / L"plugins/vc-FluxObserver.vencord.js");
        bp::compat::JsCompatRuntime b(client, {}, folder / L"plugins/betterdiscord/index.js");
        if (!a.start() || !b.start() || !a.invokeLifecycle("start") || !b.invokeLifecycle("start")) {
            std::printf("FAIL Flux startup %ls %ls %ls %ls\n", a.error().c_str(), b.error().c_str(),
                        a.lastError().c_str(), b.lastError().c_str()); return 1;
        }
        const auto vcModules = a.debugRun("testModules()");
        const auto bdModules = b.debugRun("testModules()");
        if (vcModules != "ok" || bdModules != "ok" ||
            a.debugRun("BdApi.React.workerTag = 1; BdApi.Webpack.getByKeys('createElement').workerTag") != "1" ||
            b.debugRun("typeof BdApi.React.workerTag") != "undefined") {
            std::printf("FAIL module discovery Vencord %.160s BetterDiscord %.160s\n",
                        vcModules.c_str(), bdModules.c_str());
            return 1;
        }
        std::puts("PASS shared module discovery Vencord lazy hooks BetterDiscord keyed patch bulk missing and isolation");
        const auto vcStores = a.debugRun("testStores()");
        const auto bdStores = b.debugRun("testStores()");
        if (vcStores != "ok" || bdStores != "ok") {
            std::printf("FAIL reactive stores VC %.180s BD %.180s\n", vcStores.c_str(), bdStores.c_str());
            return 1;
        }
        const auto sequence = a.debugRun(R"JS(
            emitLocal({type:"THROW_SYNC"});
            emitLocal({type:"THROW_ASYNC"});
            emitLocal({type:"LOCAL_TEST",value:7});
            JSON.stringify(observed);
        )JS");
        if (sequence != R"([["FluxObserver",7,true],["follow",8],["wait",false]])" ||
            b.debugRun("observed.length") != "0") {
            std::printf("FAIL Flux ordering or isolation %.200s\n",sequence.c_str()); return 1;
        }
        a.tick();
        const auto logged = [&](const std::string& value) {
            for (const auto& entry : a.pluginLog()) if (entry.find(value) != entry.npos) return true;
            return false;
        };
        if (!logged("THROW_SYNC") || !logged("THROW_ASYNC")) { std::puts("FAIL Flux error reporting"); return 1; }
        if (b.debugRun("emitLocal({type:'LOCAL_TEST'});emitLocal({eventType:'LOCAL_TEST'});observed.join()") !=
            "first,second,second,later") { std::puts("FAIL listener mutation"); return 1; }
        if (a.debugRun(R"JS((() => {
                const track = {name:"Local",duration:10,artists:[{name:"Example"}],album:{name:"Album"}};
                let before;
                BdApi.Webpack.getByKeys("dispatch").subscribe("SPOTIFY_PLAYER_STATE",
                    () => before = mediaStore.getTrack());
                for (const position of [1,2]) emitLocal({type:"SPOTIFY_PLAYER_STATE", position, track});
                track.artists[0].name = "changed";
                return mediaChanges.length === 1 && before === mediaChanges[0] &&
                    before.artists[0].name === "Example" && Object.isFrozen(before.artists[0]) && before.id === null;
            })())JS") != "true" || b.debugRun("mediaStore.getTrack() === null && mediaChanges.length === 0") != "true") {
            std::puts("FAIL store ordering, deduplication or isolation"); return 1;
        }
        const char* player = "observed.length=0;emitLocal({type:'SPOTIFY_PLAYER_STATE',track:null,isPlaying:false});JSON.stringify(observed)";
        if (a.debugRun(player) != R"([["FluxObserver",null,false]])" ||
            b.debugRun(player) != R"([["DispatcherObserver",null,false]])") {
            std::puts("FAIL duplicate Flux callbacks"); return 1;
        }
        a.debugRun("globalThis.failStop=true");
        if (a.invokeLifecycle("stop") || a.lastError().find(L"stop fixture error") == std::wstring::npos ||
            !b.invokeLifecycle("stop") || a.debugRun(player) != "[]" || b.debugRun(player) != "[]" ||
            b.debugRun("emitLocal({type:'LOCAL_TEST'});observed.length") != "0") {
            std::puts("FAIL cleanup on throwing or normal stop"); return 1;
        }
        a.debugRun("globalThis.failStop=false");
        if (!a.invokeLifecycle("start") || a.debugRun(player) != R"([["FluxObserver",null,false]])" ||
            !a.invokeLifecycle("stop")) { std::puts("FAIL Flux restart"); return 1; }
        if (b.debugRun(R"JS(
                mediaChanges.length = 0;
                emitLocal({type:"SPOTIFY_PLAYER_STATE",track:{name:"retired"}});
                mediaChanges.length
            )JS") != "0" || a.debugRun("mediaStore.getTrack() === null") != "true") {
            std::puts("FAIL store cleanup"); return 1;
        }
        std::puts("PASS native store identity isolation immutable track stop read-only imports command rejection rollback");
        std::puts("PASS Flux declarations shared lookup order mutation isolation errors cleanup restart read-only media");
    }

    if (argc >= 6) {
        const auto sample = bp::fs::path(argv[5]);
        ShowWindow(client, SW_SHOWNOACTIVATE);
        // Install the actual example. A press changes storage, which must
        // update both the label and the native surface without a rerender call.
        bp::PluginHost timers(workspace, client);
        timers.setClientWindowResolver([client] { return client; });
        const auto id = timers.installScript(sample);
        timers.scan();
        if (!timers.setEnabled(id, true)) {
            std::printf("FAIL timer startup %ls\n", timers.status(id).c_str()); return 1;
        }
        const auto locate = [&]() -> bp::compat::JsCompatRuntime* {
            for (const auto& plugin : timers.scan())
                if (plugin.id == id && plugin.running)
                    return static_cast<bp::compat::JsCompatRuntime*>(plugin.jsRuntime);
            return nullptr;
        };
        auto* timer = locate();
        const auto shown = [&](bool running) {
            if (!timer) return false;
            timer->tick();
            std::vector<uint8_t> image;
            int w{}, h{};
            const auto text = timer->debugRun("document.querySelector('.focus-button')?.textContent");
            if (!timer->paintCompositorSurface(image, w, h) || w != 320 || h != (running ? 58 : 36) ||
                text != (running ? "Cancel focus timer" : "Focus for 25 minutes") ||
                image[4*(320*(h-8)+290)] != (running ? 0x29 : 0x43)) {
                std::printf("FAIL timer view %dx%d %.80s %ls\n", w, h, text.c_str(), timer->lastError().c_str());
                return false;
            }
            return true;
        };
        if (!shown(false) || !bp::test::clickPanel(*timer, client, 18, 14) || !shown(true)) return 1;
        const auto deadline = timer->debugRun("BdApi.Data.load('FocusTimer','deadline')");
        if (!timers.reload(id) || !(timer = locate()) || !shown(true) ||
            timer->debugRun("BdApi.Data.load('FocusTimer','deadline')") != deadline) {
            std::puts("FAIL timer deadline after reload"); return 1;
        }
        // Shorten the saved deadline through the public API for the expiry test.
        timer->debugRun("BdApi.Data.save('FocusTimer','deadline',Date.now()+80)");
        pumpFor(std::chrono::milliseconds(320));
        if (!shown(false) || timers.takeNotice().find(L"finished") == std::wstring::npos ||
            !timers.setEnabled(id, false) || bp::test::panelFor(client)) {
            std::puts("FAIL timer expiry or cleanup"); return 1;
        }

        bp::PluginHost isolated(workspace, client);
        isolated.setClientWindowResolver([client] { return client; });
        isolated.isolateScripts(bp::fs::path(argv[2]));
        isolated.scan();
        const auto panel = [&](int height) -> HWND {
            for (int i=0; i<80; ++i) {
                pumpFor(std::chrono::milliseconds(40));
                if (!isolated.stopTimedOut().empty()) break;
                HWND current = isolated.keyboardPanel(id);
                RECT r{};
                DWORD pid{};
                if (current && GetWindowThreadProcessId(current, &pid) && pid != GetCurrentProcessId() &&
                    GetClientRect(current, &r) && r.bottom == height) return current;
            }
            std::printf("FAIL timer worker expected height %d %ls\n", height, isolated.status(id).c_str());
            return nullptr;
        };
        const auto press = [](HWND window) {
            return window && SendMessageTimeoutW(window, WM_SETFOCUS, 0, 0, SMTO_ABORTIFHUNG, 1000, nullptr) &&
                SendMessageTimeoutW(window, WM_KEYDOWN, VK_SPACE, 0, SMTO_ABORTIFHUNG, 1000, nullptr);
        };
        const auto failWorker = [&](const char* phase) {
            std::printf("FAIL timer isolated worker %s %ls\n",phase,isolated.status(id).c_str());
            return 1;
        };
        if (!isolated.setEnabled(id,true)) return failWorker("start");
        if (!press(panel(36)) || !panel(58)) return failWorker("first key");
        if (!isolated.reload(id)) return failWorker("reload");
        if (!press(panel(58)) || !panel(36)) return failWorker("second key");
        if (!isolated.setEnabled(id,false) || isolated.keyboardPanel(id)) return failWorker("disable");
        ShowWindow(client, SW_HIDE);
        std::puts("PASS reactive hooks single update equality key switch cleanup timer native click expiry worker reload");
    }

    // Dependency order is independent of discovery order. Import a real
    // module graph and exercise the same workers used by the desktop.
    if (argc >= 3) {
        namespace fs = bp::fs;
        const auto data = workspace / L"linked";
        fs::create_directory(data);
        bp::PluginHost linked(data);
        linked.isolateScripts(fs::path(argv[2]));
        const auto add = [&](const std::string& name, const std::string& deps, const std::string& start = "") {
            const auto folder = data / name;
            fs::create_directory(folder);
            std::ofstream(folder / L"index.ts")
                << "import definePlugin from '@utils/types';\n"
                   "import {isPluginEnabled} from '@api/PluginManager';\n"
                   "// definePlugin({name:'Decoy', dependencies:['Bogus']})\n"
                   "export default definePlugin({metadata:{dependencies:['Nested']}, name:'" << name <<
                   "', dependencies: " << deps << ", start() {" << start << "}, stop() {} });";
            return linked.installScript(folder);
        };
        const auto root = add("AConsumer", "['Middle', /*shared*/ 'ZBase (shared)', 'Middle',]",
            "if(!isPluginEnabled('ZBase (shared)') || !isPluginEnabled('Middle')) throw Error('Incomplete registry');");
        linked.scan();
        if (linked.setEnabled(root, true) || linked.status(root).find(L"needs Middle") == std::wstring::npos)
            { std::puts("FAIL missing dependency diagnostic"); return 1; }
        const auto mid = add("Middle", "[\"ZBase (shared)\"]");
        const auto base = add("ZBase (shared)", "[]");
        const auto bad = add("BrokenStart", "['Middle']", "throw Error('intentional failure');");
        const auto first = add("CycleOne", "['CycleTwo']");
        add("CycleTwo", "['CycleOne']");
        bool rejected = false;
        try { add("Dynamic", "['Middle'].slice()"); } catch (const std::exception&) { rejected = true; }
        if (!rejected || fs::exists(data / L"plugins/vc-Dynamic.vencord.js")) return 1;
        for (const auto invalid:{"BadPath","BadSeparator"}) {
            bool refused=false;
            try { add(invalid,std::string(invalid)=="BadPath" ? "['../Peer']" : "['One,Two']"); }
            catch (const std::exception&) { refused=true; }
            if (!refused) { std::puts("FAIL unsafe dependency name"); return 1; }
        }
        const auto active = [&]() {
            std::set<std::wstring> names;
            for (const auto& item : linked.scan()) {
                if (item.running != item.enabled) return std::set<std::wstring>{L"inconsistent"};
                if (item.running) names.insert(item.id);
            }
            return names;
        };
        const std::vector<std::wstring> prerequisites{base, mid};
        const std::set<std::wstring> all{root, mid, base};
        if (!active().empty() || linked.plan(root, true).also != prerequisites ||
            linked.plan(root, true).order != std::vector<std::wstring>{base, mid, root} ||
            linked.plan(first, true).error.find(L"cycle") == std::wstring::npos ||
            linked.setEnabled(first, true) || linked.setEnabled(root, true) || !active().empty()) {
            std::puts("FAIL dependency plan, cycle detection or confirmation"); return 1;
        }
        if (!linked.setEnabled(base, true) || linked.setEnabled(bad, true, {mid}) ||
            linked.status(bad).find(L"intentional failure") == std::wstring::npos ||
            active() != std::set<std::wstring>{base} || !linked.setEnabled(base, false)) {
            std::printf("FAIL dependency rollback %ls\n", linked.status(bad).c_str()); return 1;
        }
        // Fail on the last switch after both prerequisites have been written.
        // A fresh scan must see no partial group, and all new workers must exit.
        sqlite3* database{};
        if (sqlite3_open16((data / L".local/plugins.sqlite3").c_str(), &database) != SQLITE_OK) return 1;
        const auto sql = [&](const char* statement) {
            return sqlite3_exec(database, statement, nullptr, nullptr, nullptr) == SQLITE_OK;
        };
        // The plugin has just saved a setting. A disable should wait for
        // that short writer, without relaxing the failed-transaction check below.
        if (!linked.setEnabled(base,true) || !sql("BEGIN IMMEDIATE")) return 1;
        bool released=false;
        bool disabled=false;
        {
            std::jthread writer([&] { Sleep(245); released=sql("ROLLBACK"); });
            disabled=linked.setEnabled(base,false);
        }
        if (!released || !disabled || !active().empty()) {
            std::puts("FAIL disable during worker save"); return 1;
        }
        std::puts("PASS plugin disabled after concurrent database writer released");
        // SQLite can hold an exclusive lock while flushing the worker's
        // final writes. This blocks schema inspection before BEGIN.
        for (auto [statement,hold] : {std::pair{"BEGIN EXCLUSIVE",350u},
                                      std::pair{"BEGIN IMMEDIATE",800u}}) {
            if (!linked.setEnabled(base,true) || !sql(statement)) return 1;
            released=false;
            {
                std::jthread writer([&] { Sleep(hold); released=sql("ROLLBACK"); });
                disabled=linked.setEnabled(base,false);
            }
            if (!released || !disabled || !active().empty()) {
                std::printf("FAIL plugin switch after %s %u ms\n",statement,hold); return 1;
            }
        }
        std::puts("PASS plugin switch waits for schema and writer locks and retires worker");
        if (!sql("CREATE TRIGGER refuse_consumer BEFORE INSERT ON plugin_values_v1 "
                 "WHEN instr(NEW.owner, ':AConsumer:') > 0 BEGIN SELECT RAISE(ABORT,'test switch'); END;")) return 1;
        const bool denied = !linked.setEnabled(root, true, prerequisites) &&
            linked.status(root).find(L"Could not save") != std::wstring::npos;
        if (!sql("DROP TRIGGER refuse_consumer") || sqlite3_close(database) != SQLITE_OK ||
            !denied || !active().empty()) { std::puts("FAIL atomic plugin switch rollback"); return 1; }
        if (!linked.setEnabled(root, true, prerequisites) || active() != all ||
            linked.setEnabled(base, false) || active() != all) {
            std::printf("FAIL dependency startup %ls\n", linked.status(root).c_str()); return 1;
        }
        linked.stopAll();
        linked.scan();
        linked.startEnabled();
        const std::vector<std::wstring> consumers{root, mid};
        if (active() != all || linked.plan(base, false).also != consumers ||
            !linked.setEnabled(base, false, consumers) || !active().empty()) {
            std::puts("FAIL dependency restart or reverse shutdown"); return 1;
        }
        if (!linked.setEnabled(root, true, prerequisites)) return 1;
        fs::rename(data / L"plugins/vc-ZBase (shared).vencord.js", data / L"retired.js");
        if (!active().empty()) { std::puts("FAIL missing dependency after refresh"); return 1; }
        std::puts("PASS linked plugins metadata missing cycle approval rollback restart reverse shutdown removal");
        if (!bp::test::dependencyVersions(workspace,bp::fs::path(argv[2]))) return 1;
    }

    // Both formats see enabled peers before their entry point runs. Observe
    // transitions from a second process using only public plugin APIs.
    if (argc >= 3) {
        const auto watcher = workspace / L"Observe.plugin.js";
        std::ofstream(watcher) << R"JS(/**
             * @name Observer
             * @author Worker test
             * @version 2.3
             * @description Local metadata
             */
            const { Plugins: plugins, Webpack } = new BdApi("Observer");
            const [owner, key] = Webpack.getWithKey(m => m === BdApi.React.createElement, {searchExports:true});
            if (owner !== BdApi.React || key !== "createElement") throw Error("Wrong React owner");
            owner.worker = "observer";
            if (!BdApi.Plugins.isEnabled("Observer") || !plugins.isEnabled("Observe.plugin.js") ||
                plugins.isEnabled("Observer\0suffix") || plugins.isEnabled("../Observe.plugin.js") ||
                plugins.isEnabled("missing") || plugins.isEnabled(null))
                throw Error("Bad registry during module initialization");
            const self = plugins.get("Observer");
            const records = BdApi.Plugins.getAll();
            if (!self || self !== BdApi.Plugins.get("Observe.plugin.js") ||
                self.id !== "Observer" || self.name !== "Observer" || self.filename !== "Observe.plugin.js" ||
                self.author !== "Worker test" || self.version !== "2.3" || self.description !== "Local metadata" ||
                !Object.isFrozen(self) || "instance" in self || "path" in self ||
                records.filter(row => row === self).length !== 1 || !records.includes(plugins.get("IndependentPeer")) ||
                plugins.get("../Observe.plugin.js") || plugins.get(null) || plugins.get("Observer\0suffix"))
                throw Error("Bad installed plugin metadata");
            records.length = 0;
            if (!plugins.getAll().includes(self)) throw Error("Mutable plugin list");
            let extra = false;
            let previous;
            const check = () => {
                const discovered = plugins.get("Extra.plugin.js");
                if (!!discovered !== extra) {
                    extra = !!discovered;
                    if (discovered !== plugins.get("DisabledPeer") || plugins.isEnabled("DisabledPeer") ||
                        plugins.getAll().some(row => row.id === "DisabledPeer") !== extra)
                        throw Error("Inconsistent disabled plugin lookup");
                    BdApi.UI.showToast(extra ? "extra-added" : "extra-removed");
                }
                const enabled = plugins.isEnabled("IndependentPeer");
                if (enabled !== previous) BdApi.UI.showToast(enabled ? "peer-on" : "peer-off");
                previous = enabled;
            };
            module.exports = {
                start() { check(); this.timer = setInterval(check, 30); },
                stop() { clearInterval(this.timer); }
            };
        )JS";
        const auto root = workspace / L"registry-peer";
        bp::fs::create_directory(root);
        std::ofstream(root / L"index.ts") << R"TS(
            import definePlugin from "@utils/types";
            import { isPluginEnabled } from "@api/PluginManager";
            import Plugins, { PluginMeta } from "~plugins";
            import PeerId from "@plugins/openInApp";
            import AnotherId from "@plugins/showHiddenChannels";
            import { findByPropsLazy, findBulk, filters } from "@webpack";
            import { React, FluxDispatcher } from "@webpack/common";
            import * as Webpack from "@webpack";
            import * as Common from "@webpack/common";
            const globalApi = globalThis.Vencord.Webpack;
            if (globalApi !== Webpack || globalApi.Common !== Common ||
                globalApi.Common.React !== React || globalApi.Common.FluxDispatcher !== FluxDispatcher ||
                globalApi.filters !== filters || typeof globalApi.Common.React.PureComponent !== "function")
                throw Error("Vencord namespaces created a second module graph");
            const keys = findByPropsLazy("key", "combo");
            const classes = Webpack.findCssClasses("key", "combo");
            if (keys.key !== "bp-keycap" || keys.combo !== "bp-key-combo" ||
                classes.key !== keys.key || classes.combo !== keys.combo ||
                Webpack.findByProps("key", "missing-combo-field"))
                throw Error("Keyboard styles should resolve from one CSS module");
            const ui = findByPropsLazy("createElement", "useState");
            const [dispatcher, library] = findBulk(filters.byProps("subscribe", "dispatch"), filters.byProps("useMemo"));
            if (dispatcher !== FluxDispatcher || library !== React || ui.createElement !== React.createElement || ui.worker)
                throw Error("Wrong modules in Vencord worker");
            if (PeerId.name !== "OpenInApp" || AnotherId.name !== "ShowHiddenChannels" ||
                isPluginEnabled(PeerId.name) || isPluginEnabled(AnotherId.name))
                throw Error("Expected the original catalog IDs without activating a sibling");
            const ready = isPluginEnabled("IndependentPeer") && isPluginEnabled("Observer");
            export default definePlugin({
                name: "IndependentPeer",
                start() {
                    if (!ready || isPluginEnabled("Absent")) throw Error("Missing peer");
                    if (Plugins[this.name] !== this || Plugins.Observer || Plugins[PeerId.name] ||
                        !Object.isFrozen(Plugins.Dormant) || Plugins.Dormant?.name !== "Dormant" ||
                        Plugins.Dormant.start || Plugins.Dormant.settings || !PluginMeta.Dormant.userPlugin ||
                        isPluginEnabled("Dormant") || !Object.keys(Plugins).includes("Dormant"))
                        throw Error("Registry executed a peer, exposed a BD file, or invented an installation");
                },
                stop() {}
            });
        )TS";
        bp::PluginHost registry(workspace, client);
        registry.setClientWindowResolver([client] { return client; });
        ShowWindow(client, SW_SHOWNOACTIVATE);
        registry.isolateScripts(bp::fs::path(argv[2]));
        const auto observer = registry.installScript(watcher);
        const auto peer = registry.installScript(root);
        const auto dormant = workspace / L"dormant";
        bp::fs::create_directory(dormant);
        std::ofstream(dormant / L"index.ts") <<
            "import definePlugin from '@utils/types'; throw Error('Disabled module was evaluated');"
            "export default definePlugin({name:'Dormant', start() {throw Error('Disabled plugin started');}});";
        const auto inactive = registry.installScript(dormant);
        registry.scan();
        const auto notice = [&](const wchar_t* expected) {
            for (int i = 0; i < 80; ++i) {
                pumpFor(std::chrono::milliseconds(40));
                if (!registry.stopTimedOut().empty()) return false;
                const auto text = registry.takeNotice();
                if (!text.empty()) return text.find(expected) != std::wstring::npos;
            }
            return false;
        };
        // A rejected start cannot leave the enabled switch set.
        if (registry.setEnabled(peer, true) || registry.status(peer).find(L"Missing peer") == std::wstring::npos ||
            !registry.setEnabled(observer, true) || !notice(L"peer-off") ||
            !registry.setEnabled(peer, true) || !notice(L"peer-on") ||
            !registry.setEnabled(peer, false) || !notice(L"peer-off") ||
            !registry.setEnabled(peer, true) || !notice(L"peer-on")) {
            std::printf("FAIL plugin registry %ls / %ls\n", registry.status(observer).c_str(), registry.status(peer).c_str());
            return 1;
        }
        const auto extra = workspace / L"Extra.plugin.js";
        std::ofstream(extra) << "/** @name DisabledPeer */\nthrow Error('Discovery must never run this file');";
        const auto extraId = registry.installScript(extra);
        registry.scan();
        if (!notice(L"extra-added")) { std::puts("FAIL disabled registry addition"); return 1; }
        registry.archiveScript(extraId);
        registry.scan();
        if (!notice(L"extra-removed")) { std::puts("FAIL disabled registry removal"); return 1; }
        std::puts("PASS installed plugin metadata aliases immutable list disabled discovery and removal");
        registry.stopAll();
        registry.scan();
        // Start the Vencord worker first. The observer is enabled but has
        // not started yet. No cross-process object or plugin data is shared.
        if (!registry.start(peer) || !registry.start(observer) || !notice(L"peer-on")) {
            std::puts("FAIL registry restart order"); return 1;
        }
        ShowWindow(client, SW_HIDE);
        registry.archiveScript(peer);
        pumpFor(std::chrono::milliseconds(260));
        if (!registry.takeNotice().empty()) { std::puts("FAIL unexpected hidden callback"); return 1; }
        ShowWindow(client, SW_SHOWNOACTIVATE);
        if (!notice(L"peer-off")) { std::puts("FAIL registry removal"); return 1; }
        registry.archiveScript(observer);
        registry.archiveScript(inactive);
        ShowWindow(client, SW_HIDE);
        std::puts("PASS isolated BetterDiscord and Vencord registry startup rollback toggles restart removal");
    }

    if (argc >= 3) {
        const auto source = workspace / L"PatcherProbe.plugin.js";
        bp::fs::copy_file(workspace / L"plugins/bd-probe/patcher.js", source);
        bp::PluginHost hostWithPatches(workspace, client);
        hostWithPatches.isolateScripts(bp::fs::path(argv[2]));
        const auto id = hostWithPatches.installScript(source);
        hostWithPatches.scan();
        const auto passed = [&] {
            for (int i = 0; i < 80; ++i) {
                pumpFor(std::chrono::milliseconds(40));
                if (hostWithPatches.takeNotice().find(L"PatcherProbe passed") != std::wstring::npos) return true;
            }
            return false;
        };
        if (id.empty() || !hostWithPatches.setEnabled(id, true) || !passed() ||
            !hostWithPatches.reload(id) || !passed()) {
            std::printf("FAIL worker patcher: %ls\n", hostWithPatches.status(id).c_str());
            return 1;
        }
        bp::compat::JsCompatRuntime first(client, {}, source), second(client, {}, source);
        if (!first.start() || !second.start() || !first.invokeLifecycle("start") ||
            first.debugRun("BdApi.Webpack.getByKeys('dispatch').isDispatching()") != "true" ||
            second.debugRun("BdApi.Webpack.getByKeys('dispatch').isDispatching()") != "false" ||
            second.debugRun(R"JS((() => {
                const p = new BdApi("Boundary").Patcher;
                const base = { read() { return 3; } };
                const child = Object.create(base);
                const revert = p.after(child, "read", () => 4);
                if (child.read() !== 4 || base.read() !== 3) return false;
                revert();
                if (Object.hasOwn(child, "read")) return false;
                p.after(child, "read", () => 5);
                child.read = () => 6;
                p.unpatchAll();
                if (child.read() !== 6 || p.after(Object.freeze(base), "read", () => 0) !== null) return false;
                const undo = p.after(child, "componentDidMount", () => 1);
                if (child.componentDidMount() !== 1) return false;
                undo();
                return !("componentDidMount" in child);
            })())JS") != "true") {
            std::puts("FAIL Patcher isolation or method restoration"); return 1;
        }
        first.stop();
        second.stop();
        if (!hostWithPatches.setEnabled(id, false) || !hostWithPatches.stopTimedOut().empty()) return 1;
        hostWithPatches.archiveScript(id);
        std::puts("PASS BetterDiscord Patcher bound static ordering dispatcher cleanup isolation reload");
    }

    // Exercise BetterDiscord without importing any Vencord plugin or media.
    {
        const auto source = workspace / L"Counter.plugin.js";
        std::ofstream(source) << R"JS(/** @name Counter */
        module.exports = {
            start() {
                const api = new BdApi("Counter");
                const { React, ReactDOM, DOM } = api;
                if (React !== BdApi.React || ReactDOM !== BdApi.Webpack.getByKeys("createRoot") ||
                    api.Webpack.getByKeys("unknownModule") !== undefined)
                    throw Error("Incorrect module resolution");
                const el = DOM.createElement("div", {id:"counter-root"});
                const portal = document.createElement("div");
                const tmp = document.createElement("div");
                document.body.append(el, tmp, portal);
                el.appendChild(tmp);
                document.body.insertBefore(tmp, el);
                tmp.classList.add("example");
                if (!tmp.isConnected || tmp.nextSibling !== el || el.contains(tmp) ||
                    document.querySelector(".example") !== tmp) throw Error("Incorrect node move");
                const selector = 'body > #counter-root :is(.example, .other)[data-action^="open" i][data-action$="menu"]:not(.muted,[disabled])';
                tmp.dataset.action = "Open, menu";
                el.append(tmp);
                if (tmp.closest("body > :where(#counter-root, .outer)") !== el || !tmp.matches(selector) ||
                    document.querySelectorAll(selector + ", .example").length !== 1 ||
                    !tmp.hasAttribute("data-action") || tmp.matches(".example:not(:unsupported)"))
                    throw Error("Compound query or closest");
                const a = document.createElement("b"), b = document.createElement("i");
                el.append(" ", a, " ", b, " ");
                if (tmp.nextSibling.nodeType !== 3 || tmp.nextElementSibling !== a ||
                    b.previousSibling.nodeType !== 3 || b.previousElementSibling !== a ||
                    !b.matches("#counter-root > :first-child + b + i:last-child") ||
                    !b.matches(".example~:is(i,b)") || b.matches(".example + i") ||
                    a.matches(":first-child,:last-child") || tmp.matches(":only-child") ||
                    b.matches("b + + i") || b.matches(":not(.x ~ )") ||
                    el.querySelectorAll(".example ~ *").length !== 2)
                    throw Error("Element sibling selectors");
                if (document.querySelector("body > #counter-root:has(> .example + b + i)")!==el ||
                    !a.matches("b:nth-child(even):nth-last-child(2):only-of-type") ||
                    el.querySelectorAll(":nth-child(2n + 1)").length!==2 ||
                    tmp.closest(":has(> b)")!==el || !a.matches("b:has(+ i)") || !tmp.matches(":has(~ i)") ||
                    b.matches(":has(+ *)") || tmp.matches(":not(:has(:has(.invalid)))"))
                    throw Error("Relative selector anchor, branch or sibling");
                el.insertBefore(b,tmp);
                if (a.matches(":has(+ i)") || !b.matches(":has(+ div.example)") ||
                    document.querySelectorAll("#counter-root:has(> .example + b + i)").length)
                    throw Error("Stale relative selector after reorder");
                if (!tmp.matches("i:first-child + div:not(:only-child)") ||
                    b.matches(".example ~ i") || b.previousElementSibling !== null)
                    throw Error("Stale sibling position");
                a.remove();
                b.remove();
                if (!tmp.matches(":only-child:first-child:last-child") || tmp.nextElementSibling)
                    throw Error("Text nodes counted as element siblings");
                for (const node of [...el.childNodes]) if (node !== tmp) node.remove();
                tmp.classList.add("muted");
                if (tmp.matches(selector)) throw Error("Stale class match");
                tmp.classList.remove("muted");
                document.body.insertBefore(tmp, el);
                if (tmp.matches(selector)) throw Error("Stale ancestor match");
                let errors = 0;
                try { tmp.appendChild(document.body); } catch { errors++; }
                try { el.removeChild(tmp); } catch { errors++; }
                tmp.remove();
                if (tmp.isConnected || errors !== 2) throw Error("Incorrect tree validation");
                fetch("https://invalid.example/resource").catch(() => globalThis.offline = true);
                DOM.addStyle(".counter{height:4px}");
                DOM.addStyle(".counter:where(:only-child){height:38px;background:#123456}.active{background:#aabbcc}" +
                    ":where(#counter-root + div:last-child) > .portal{height:22px}" +
                    ":where(#counter-root ~ div) > .portal:where(:only-child){background:#334455}");
                BdApi.DOM.addStyle("temporary", ".counter{display:none}");
                BdApi.DOM.removeStyle("temporary");
                const h = (...args) => React.createElement(...args);
                globalThis.cleanups = 0;
                function Counter({label}) {
                    const [n, set] = React.useState(0);
                    React.useEffect(() => () => { globalThis.cleanups++; }, []);
                    return h(React.Fragment, null,
                        h("button", {className:n ? "counter active" : "counter","data-count":n,"aria-pressed":!!n,onClick:()=>set(n+1)}, label+n),
                        ReactDOM.createPortal(h("div", {className:"portal"}, String(n)), portal));
                }
                const root = ReactDOM.createRoot(el);
                globalThis.rerender = label => root.render(h(Counter,{label}));
                globalThis.unmount = () => root.unmount();
                rerender("Count ");
            },
            stop() {} // Deliberately leave a live root and style for host cleanup.
        };
        )JS";
        ShowWindow(client, SW_SHOWNOACTIVATE);
        bp::compat::JsCompatRuntime probe(client, {}, source);
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) {
            std::printf("FAIL React start: %ls / %ls\n",probe.error().c_str(),probe.lastError().c_str()); return 1;
        }
        probe.tick();
        const auto pixels = [&](int blue) {
            std::vector<uint8_t> image;
            int w{}, h{};
            if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h!=60) {
                std::printf("FAIL React surface %dx%d: %ls\n",w,h,probe.lastError().c_str()); return false;
            }
            return image[4*(320*8+295)]==blue && image[4*(320*48+295)]==0x55;
        };
        const auto state = [&] {
            return probe.debugRun("[document.querySelector('.counter')?.textContent,document.querySelector('.portal')?.textContent,"
                "document.head.childNodes.filter(node=>node.tagName==='STYLE').length,cleanups,typeof VencordHost,globalThis.offline].join('|')");
        };
        if (probe.debugRun("!!document.querySelector('button[data-count=0][aria-pressed=false]:not(.active)')")!="true" ||
            state()!="Count 0|0|1|0|undefined|true" || !pixels(0x56) ||
            !bp::test::clickPanel(probe,client,12,15) ||
            probe.debugRun("!!document.querySelector('#counter-root > button[class~=active][data-count=1][aria-pressed=true]')")!="true" ||
            state()!="Count 1|1|1|0|undefined|true" || !pixels(0xcc)) {
            std::printf("FAIL React input or CSS: %s\n",state().c_str()); return 1;
        }
        if (probe.debugRun(R"JS((() => {
            const react = BdApi.Webpack.getByKeys("createElement", "useState");
            if (react !== BdApi.React || react.default !== react) return false;
            const cancel = new BdApi("Label").Patcher.before(react, "createElement", (_, args) => {
                if (args[0] !== "button") return;
                args[1].className = "counter";
                args[2] = "Changed " + args[2];
            });
            if (!cancel) return false;
            rerender("Value ");
            cancel();
            return true;
        })())JS")!="true" || state()!="Changed Value 1|1|1|0|undefined|true" || !pixels(0x56)) {
            std::printf("FAIL React patched render: %s\n",state().c_str()); return 1;
        }
        probe.debugRun("rerender('Value ')");
        if (state()!="Value 1|1|1|0|undefined|true" || !pixels(0xcc)) {
            std::puts("FAIL React patch restoration"); return 1;
        }
        std::puts("PASS BetterDiscord React Patcher button text pixels state restoration");
        if (!bp::test::documentFlow(client,source,probe)) { std::puts("FAIL document flow"); return 1; }
        // Exercise injected CSS without going through the desktop normalizer.
        const auto colorPixel = [&](const char* expression, unsigned expected) {
            probe.debugRun(expression);
            probe.tick();
            std::vector<uint8_t> image;
            int w{}, h{};
            if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h!=60) return false;
            unsigned pixel{};
            std::memcpy(&pixel,image.data()+4*(320*8+295),4);
            if (pixel!=expected) std::printf("FAIL color pixel %08x expected %08x\n",pixel,expected);
            return pixel==expected;
        };
        {
            bp::PanelAppearance palette;
            palette.hasColors=1;
            palette.custom=(1u<<2) | (1u<<4);
            palette.colors[2]=0x183652;
            palette.colors[4]=0x123456;
            probe.setPanelAppearance(palette);
            if (!colorPixel(R"JS(BdApi.DOM.addStyle("tokens",".counter{background:var(--control-primary-background-default)}"))JS",0xff123456) ||
                !colorPixel(R"JS(BdApi.DOM.addStyle("tokens",".counter{background:var(--background-primary)}"))JS",0xff183652))
                return 1;
            palette.colors[2]=0x804020;
            palette.alpha[2]=128;
            probe.setPanelAppearance(palette);
            if (!colorPixel("void 0",0x80402010) ||
                !colorPixel(R"JS(BdApi.DOM.addStyle("tokens",":root{--background-primary:#bbaadd}.counter{background:var(--background-primary)}"))JS",
                    0xffbbaadd)) return 1;
            palette.overrides=1u<<2;
            if (palette.valid()) return 1; // A custom color must be opaque.
            palette.alpha[2]=255;
            palette.overrides=1u<<1;
            if (palette.valid()) return 1; // No corresponding palette slot.
            palette.overrides=1u<<2;
            probe.setPanelAppearance(palette);
            if (!colorPixel("void 0",0xff804020) ||
                !colorPixel(R"JS(BdApi.DOM.addStyle("tokens",":root{--background-primary:#bbaadd!important}.counter{background:var(--background-base-low)}"))JS",
                    0xff804020) ||
                !colorPixel(R"JS(BdApi.DOM.addStyle("tokens",":root{--background-primary:#bbaadd!important}.counter{--background-primary:#abc123;background:var(--background-primary)}"))JS",
                    0xffabc123)) return 1;
            palette.overrides=0;
            probe.setPanelAppearance(palette);
            if (!colorPixel(R"JS(BdApi.DOM.addStyle("tokens",":root{--background-primary:#bbaadd!important}.counter{background:var(--background-primary)}"))JS",
                    0xffbbaadd)) return 1;
            std::puts("PASS personal palette root precedence descendant CSS retained live reset and invalid packets");
            probe.setPanelAppearance({});
            if (!colorPixel(R"JS(BdApi.DOM.addStyle("tokens",".counter{background:var(--control-primary-background-default)}"))JS",0xff5865f2) ||
                !colorPixel(R"JS(BdApi.DOM.removeStyle("tokens"))JS",0xffaabbcc)) return 1;
            std::puts("PASS palette aliases native pixels live alpha plugin precedence and reset");
            constexpr std::pair<const char*,const char*> names[]{
                {"--interactive-normal","--interactive-icon-default"},
                {"--interactive-hover","--interactive-icon-hover"},
                {"--interactive-active","--interactive-icon-active"},
                {"--text-normal","--text-default"},
                {"--header-primary","--text-strong"},
                {"--text-muted","--text-subtle"},
                {"--background-primary","--background-base-low"},
                {"--background-secondary","--background-base-lower"},
                {"--background-tertiary","--background-base-lowest"},
                {"--background-floating","--background-surface-high"},
                {"--brand-experiment","--brand-500"}
            };
            for (const auto& [older,current]:names) {
                const auto paint=[&](const char* source,const char* target) {
                    const std::string scope=std::string(":root{")+source+":#2891de}.counter{background:var("+target+")}";
                    const std::string local=std::string(".counter{background:var(--ink);--ink:var(")+target+");"+source+":#613edf}";
                    const auto apply=[](const std::string& css) { return "BdApi.DOM.addStyle('peers','"+css+"')"; };
                    return colorPixel(apply(scope).c_str(),0xff2891de) && colorPixel(apply(local).c_str(),0xff613edf);
                };
                if (!paint(older,current) || !paint(current,older)) {
                    std::printf("FAIL color variables %s and %s\n",older,current);
                    return 1;
                }
            }
            if (!colorPixel(R"JS(BdApi.DOM.addStyle("peers",":root{--interactive-icon-default:#052341}.counter{--interactive-normal:var(--interactive-icon-default);background:var(--interactive-normal)}"))JS",0xff052341) ||
                !colorPixel(R"JS(BdApi.DOM.addStyle("peers",".counter{--text-default:#b122f0;--text-normal:#761200!important;background:var(--text-default)}"))JS",0xffb122f0) ||
                !colorPixel(R"JS(BdApi.DOM.removeStyle("peers"))JS",0xffaabbcc)) return 1;
            std::puts("PASS bidirectional legacy palette names inherit, resolve in scope, preserve explicit colors and reset");
        }
        if (!colorPixel(R"JS(BdApi.DOM.addStyle("channels",":root{--ink:240 100% 50%}.counter{background:hsl(var(--ink) / 50%)}"))JS",0x80000080) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background:var(--miss,rgba(var(--raw, 17, 34, 51),1))}"))JS",0xff112233) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--tone:75% 0.1 215;background:oklch(var(--tone))}"))JS",0xff58bed5) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background:oklab(.6 -.1 .1)}"))JS",0xff599233) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background-color:rebeccapurple}"))JS",0xff663399) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--x:blue;background:hsl(from var(--x) calc(h + 120) s l/50%)}"))JS",0x80800000) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background:rgb(from #123 b calc(g * 2) r)}"))JS",0xff334411) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--x:#f00;background:color-mix(in srgb,var(--x) 14%,transparent)}"))JS",0x24240000) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background-color:color-mix(in oklab,var(--missing,var(--blue,#00f)) 40%,transparent)}"))JS",0x66000066) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{background:color-mix(in hsl,#f00,#00f)}"))JS",0xffff00ff) ||
            // Interactive pixels retain alpha 1 so Windows still hit-tests the button.
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--a:var(--absent);background:var(--a,#123456)}"))JS",0xff123456) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--a:var(--b,#abc);--b:var(--a,#def);background:var(--a,#fedcba)}"))JS",0xfffedcba) ||
            !colorPixel(R"JS(BdApi.DOM.addStyle("channels",".counter{--a:var(--a);background:rgb(var(--a))}"))JS",0x01000000) ||
            !colorPixel(R"JS(BdApi.DOM.removeStyle("channels"))JS",0xffaabbcc)) return 1;
        std::puts("PASS BetterDiscord computed RGB HSL OKLab OKLCH channels alpha cycle and removal pixels");
        const auto gradientRow=[&](const char* script,unsigned left,unsigned middle,unsigned right) {
            probe.debugRun(script);
            probe.tick();
            std::vector<uint8_t> image;
            int w{},h{};
            if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h!=60) return false;
            const auto matches=[&](int x,unsigned expected) {
                unsigned pixel{};
                std::memcpy(&pixel,image.data()+4*(w*4+x),4);
                for (int shift=0;shift<=24;shift+=8) {
                    if (std::abs(int((pixel>>shift)&255)-int((expected>>shift)&255))>3) {
                        std::printf("FAIL gradient x=%d pixel %08x expected %08x\n",x,pixel,expected);
                        return false;
                    }
                }
                return true;
            };
            return matches(80,left) && matches(160,middle) && matches(240,right);
        };
        if (!gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{--ink:255,0,0;--direction:0.25turn;--fill:linear-gradient(var(--direction),rgb(var(--ink)),blue);background:var(--fill)}"))JS",
                0xffbf0040,0xff800080,0xff4000bf) ||
            !gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{background-color:blue;background-image:linear-gradient(to left,red,transparent)}"))JS",
                0xff4000bf,0xff800080,0xffbf0040) ||
            !gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{background:linear-gradient(90deg,red 0% 35%,#0f0 35% 65%,blue 65%)}"))JS",
                0xffff0000,0xff00ff00,0xff0000ff) ||
            !gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{background-image:linear-gradient(#000,#fff);background:#4488cc}"))JS",
                0xff4488cc,0xff4488cc,0xff4488cc) ||
            !colorPixel(R"JS(BdApi.DOM.removeStyle("paint"))JS",0xffaabbcc)) return 1;
        std::puts("PASS BetterDiscord linear gradients CSS variables direction alpha hard stops shorthand reset and removal pixels");
        {
            using bp::compat::panel::RadialCache;
            RadialCache cache;
            RadialCache::Frame frame;
            auto& budget=frame.remaining;
            const std::string css="radial-gradient(circle,red,blue)";
            const auto fill=bp::css::gradient(css);
            if (!fill || !cache.image(css,*fill,100,40,1,frame) || budget!=RadialCache::maxPixels-4000) return 1;
            auto remaining=budget;
            if (!cache.image(css,*fill,100,40,1,frame) || budget!=remaining ||
                !cache.image(css,*fill,100,40,2,frame) || budget!=remaining-16000) return 1;
            if (cache.image(css,*fill,8192,8192,1,frame)) return 1;
            budget=RadialCache::maxPixels;
            const auto* large=cache.image(css,*fill,8192,8192,1,frame);
            if (!large || large->width!=512 || large->height!=512 || budget ||
                cache.image(css,*fill,100,40,1,frame) || !cache.image(css,*fill,8192,8192,1,frame)) return 1;
            frame={RadialCache::maxPixels,4};
            for (int i=0;i<4;++i) {
                const auto* smaller=cache.image(css,*fill,4096.f+i,4096,1,frame);
                if (!smaller || smaller->pixels.empty() ||
                    smaller->pixels.size()>RadialCache::maxPixels/4) return 1;
            }
            frame={RadialCache::maxPixels,4096};
            const auto* thin=cache.image(css,*fill,16000,.25f,5,frame);
            if (!thin || thin->pixels.size()>64) return 1;
        }
        if (!gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{--g:circle 80px at 50% 4px;--ink:red;background:radial-gradient(var(--g),var(--ink) 45%,blue 45%)}"))JS",
                0xff0000ff,0xffff0000,0xff0000ff) ||
            !gradientRow(R"JS(BdApi.DOM.addStyle("paint",".counter{background-color:blue;background-image:radial-gradient(ellipse 25% 80% at 25% 4px,#ff000080 70%,transparent 70%)}"))JS",
                0xff80007f,0xff0000ff,0xff0000ff) ||
            !colorPixel(R"JS(BdApi.DOM.removeStyle("paint"))JS",0xffaabbcc)) return 1;
        std::puts("PASS native radial gradients source, center, alpha, removal, density, cache budget and eviction");
        // Exercise the actual JS declaration API, measured style and output
        // pixel independently. A style read must not force another layout.
        if (!colorPixel(R"JS((()=>{
            const node=document.querySelector("#counter-root .counter");
            if (!node || document.getElementById("")) return;
            globalThis.testCounterStyle = getComputedStyle(node);
            node.style.setProperty("--Accent", "#6b3388");
            node.style.setProperty("background-color", "var(--Accent)", "important");
        })())JS",0xff6b3388)) return 1;
        if (probe.debugRun(R"JS(testCounterStyle.backgroundColor==="rgb(107, 51, 136)" &&
                testCounterStyle.getPropertyValue("--Accent")==="#6b3388" &&
                testCounterStyle.height==="38px")JS")!="true") {
            std::puts("FAIL computed counter declarations");
            return 1;
        }
        if (!colorPixel(R"JS((()=>{
            const style=document.querySelector("#counter-root .counter").style;
            style.removeProperty("background-color");
            style.removeProperty("--Accent");
        })())JS",0xffaabbcc) || probe.debugRun(R"JS(
            testCounterStyle.backgroundColor==="rgb(170, 187, 204)")JS")!="true") return 1;
        std::puts("PASS original inline CSS declarations, variable cascade, native computed style, pixels and removal");
        {
            // Reuse the already mounted counter. Observe its actual measured
            // geometry, including changes from an imported style sheet.
            if (probe.debugRun(R"JS((() => {
                const node = document.querySelector("#counter-root .counter");
                const state = globalThis.observedBox = { widths:[], visibility:[] };
                state.size = new ResizeObserver(([row]) => {
                    if (row.target===node) state.widths.push(row.borderBoxSize[0].inlineSize);
                });
                state.view = new IntersectionObserver(([row]) => {
                    if (row.target===node) state.visibility.push(row.isIntersecting);
                });
                state.size.observe(node,{box:"border-box"});
                state.view.observe(node);
                return node.getBoundingClientRect().width;
            })())JS")!="320") { std::puts("FAIL initial observed native box"); return 1; }
            probe.tick();
            if (probe.debugRun("observedBox.widths.join()+'|'+observedBox.visibility.join()")!="320|true") {
                std::puts("FAIL initial native layout delivery");
                return 1;
            }
        }
        {
            // A decorated auto-sized container must move an existing button,
            // shrink its hit box and push its following sibling down. The
            // button's own explicit height remains border-box.
            const auto edges=[&](const char* css,int height,std::initializer_list<std::array<unsigned,3>> samples) {
                probe.debugRun(css);
                probe.tick();
                std::vector<uint8_t> image;
                int w{},h{};
                if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h!=height) {
                    std::printf("FAIL border layout %d x %d, expected 320 x %d\n",w,h,height);
                    return false;
                }
                for (auto [x,y,expected]:samples) {
                    if (x>=static_cast<unsigned>(w) || y>=static_cast<unsigned>(h)) return false;
                    unsigned pixel{};
                    std::memcpy(&pixel,image.data()+4*(w*y+x),4);
                    if (pixel!=expected) {
                        std::printf("FAIL border at %u,%u: %08x expected %08x\n",x,y,pixel,expected);
                        return false;
                    }
                }
                return true;
            };
            if (!edges(R"JS(BdApi.DOM.addStyle("edges",
                ":root{--a:4px solid rgb(9 25 40);--pair:rgb(255 0 0) #0f0 blue transparent}"+
                "#counter-root{--edge:var(--a);border:var(--edge);border-color:var(--pair);"+
                    "border-left:6px solid currentColor!important;color:#5818ed;border-left-color:#eee}"+
                ".counter{border-bottom:2px solid rgb(222 88 10)}"))JS",68,
                {{200,0,0xffff0000},{200,3,0xffff0000},{200,4,0xffaabbcc},
                 {315,10,0xffaabbcc},{316,10,0xff00ff00},{319,10,0xff00ff00},
                 {5,15,0xff5818ed},{6,15,0xffaabbcc},{295,39,0xffaabbcc},
                 {295,40,0xffde580a},{295,41,0xffde580a},{295,42,0xff0000ff},
                 {295,45,0xff0000ff},{295,46,0xff334455}})) return 1;
            probe.tick();
            const auto delivered = probe.debugRun(R"JS((() => {
                const state = globalThis.observedBox;
                state.size.disconnect();
                state.view.disconnect();
                delete globalThis.observedBox;
                return state.widths.join()+"|"+state.visibility.join();
            })())JS");
            if (delivered!="320,310|true") {
                std::printf("FAIL changed native observed box %.90s\n",delivered.c_str());
                return 1;
            }
            std::puts("PASS native resize, intersection, border reflow and stable observer delivery");
            const auto hit=[&](int x,int y) {
                auto panel=bp::test::panelFor(client);
                POINT pt{x,y};
                return panel && ClientToScreen(panel,&pt) &&
                    SendMessageW(panel,WM_NCHITTEST,0,MAKELPARAM(pt.x,pt.y))==HTCLIENT;
            };
            if (hit(5,15) || !hit(6,15) || hit(200,3) || !hit(200,4) || !hit(200,41) || hit(200,42)) {
                std::puts("FAIL border geometry and hit box disagree");
                return 1;
            }
            if (!edges(R"JS(BdApi.DOM.addStyle("edges",
                "#counter-root{border:var(--missing,3px solid #eaff10);border-style:none solid hidden;"+
                    "border-right-color:transparent;background:#211a33}"))JS",60,
                {{0,15,0xffeaff10},{3,2,0xffaabbcc},{316,15,0xffaabbcc},{317,15,0xff211a33},
                 {295,38,0xff334455}}) ||
                !edges(R"JS(BdApi.DOM.addStyle("edges",
                    ".counter{border:solid .25rem rgba(255,0,0,.5);border-radius:12px}"))JS",60,
                    {{0,0,0x01000000},{315,16,0xffaabbcc},{295,4,0xffaabbcc},{295,3,0xffd55d66}}) ||
                !edges(R"JS(BdApi.DOM.addStyle("edges",
                    "#counter-root{border:5px solid red;border:none}"))JS",60,{{2,2,0xffaabbcc}}) ||
                !edges(R"JS(BdApi.DOM.removeStyle("edges"))JS",60,{{2,2,0xffaabbcc},{295,39,0xff334455}}) ||
                !hit(2,2)) return 1;
            std::puts("PASS BetterDiscord borders shorthand cascade nested variables sides radius hit box reflow and removal");
            if (!edges(R"JS(BdApi.DOM.addStyle("ring",
                    "#counter-root{padding:8px;background:#11142a;--ring:3px solid #aa9281}"+
                    ".counter{outline:var(--ring);outline-offset:2px;outline-color:currentColor!important;"+
                    "outline-color:#ff0000;color:#119966}"))JS",76,
                    {{200,2,0xff11142a},{200,3,0xff119966},{200,5,0xff119966},
                     {200,6,0xff11142a},{200,8,0xffaabbcc},{3,18,0xff119966},{7,18,0xff11142a}}) ||
                hit(3,18) || hit(200,7) || !hit(200,8) ||
                !edges(R"JS(BdApi.DOM.addStyle("ring",
                    ".counter{outline:4px solid red;outline-color:var(--missing,#41aff0);outline-offset:-6px}"))JS",60,
                    {{200,1,0xffaabbcc},{200,2,0xff41aff0},{200,5,0xff41aff0},{200,6,0xffaabbcc}}) ||
                !hit(2,2) || !edges(R"JS(BdApi.DOM.addStyle("ring",
                    ".counter{outline:3px solid red;outline-offset:-3px;outline:none}"))JS",60,
                    {{200,2,0xffaabbcc}}) ||
                !edges(R"JS(BdApi.DOM.removeStyle("ring"))JS",60,{{200,2,0xffaabbcc}})) return 1;
            std::puts("PASS native outlines positive and negative offset, currentColor, cascade and original hit boxes");
        }
        if (!bp::test::panelFonts(client,probe)) { std::puts("FAIL native font test"); return 1; }
        if (!bp::test::panelVectorPaint(client,probe)) return 1;
        if (!bp::test::localImages(probe)) { std::puts("FAIL shared local images"); return 1; }
        if (!bp::test::canvasLabels(probe)) { std::puts("FAIL shared canvas text"); return 1; }
        if (!bp::test::canvasImages(probe)) { std::puts("FAIL shared canvas"); return 1; }
        if (!bp::test::panelOverflow(client,probe)) return 1;
        if (!bp::test::panelPress(client,probe)) { std::puts("FAIL panel button activation"); return 1; }
        if (!bp::test::logicalBoxes(client,probe)) { std::puts("FAIL logical box rendering"); return 1; }
        if (!bp::test::panelTextShadows(client,probe)) return 1;
        if (!bp::test::panelShadows(client,probe)) { std::puts("FAIL panel shadows"); return 1; }
        if (!bp::test::responsivePanel(client,probe)) return 1;
        // An independent BetterDiscord root uses the same native SVG renderer.
        if (probe.debugRun(R"JS(
            const hostIcon = document.createElement("div");
            document.body.insertBefore(hostIcon,document.body.firstChild);
            const iconRoot = BdApi.ReactDOM.createRoot(hostIcon);
            const elIcon = BdApi.React.createElement;
            iconRoot.render(elIcon("svg",{viewBox:"0 0 24 24",width:24,height:24,
                    style:{width:"24px",height:"24px",scale:"0.5","--icon-ink":"#abcdef"}},
                elIcon("mask",{id:"stripe"},
                    elIcon("path",{fill:"#fff",d:"M0 0H24V24H0Z"}),
                    elIcon("path",{stroke:"#000",strokeWidth:6,d:"M12 0V24"})),
                elIcon("path",{fill:"var(--icon-ink)",mask:"url(#stripe)",d:"M0 0H24V24H0Z"})));
            true
        )JS")!="true") return 1;
        probe.tick();
        std::vector<uint8_t> glyph;
        int gw{},gh{};
        if (!probe.paintCompositorSurface(glyph,gw,gh) || gw!=320 || gh<24) return 1;
        const auto sample=[&](int x) {
            unsigned ink{};
            std::memcpy(&ink,glyph.data()+4*(gw*12+x),4);
            return ink;
        };
        if (sample(3)!=0 || sample(8)!=0xffabcdef || sample(12)!=0 || sample(16)!=0xffabcdef) {
            std::printf("FAIL SVG scale or mask %08x %08x %08x %08x\n",sample(3),sample(8),sample(12),sample(16));
            return 1;
        }
        if (probe.debugRun("iconRoot.unmount();hostIcon.remove();true")!="true") return 1;
        std::puts("PASS BetterDiscord SVG variable scale and monochrome stroke mask");
        if (probe.debugRun("unmount();unmount();cleanups")!="1" ||
            probe.debugRun("document.querySelector('.portal') === null")!="true" ||
            !probe.invokeLifecycle("stop") || probe.debugRun("document.head.childNodes.length")!="0" ||
            !probe.invokeLifecycle("start") ||
            probe.debugRun("document.head.childNodes.filter(n=>n.tagName==='LINK').length")!="1" ||
            !probe.invokeLifecycle("stop") ||
            probe.debugRun("cleanups===1 && document.head.childNodes.length===0 && !document.querySelector('.counter') && !document.querySelector('.portal')")!="true") {
            std::puts("FAIL React cleanup or update"); return 1;
        }
        probe.stop();
        ShowWindow(client,SW_HIDE);
        std::puts("PASS betterdiscord-react native-click state CSS portal rerender effect-cleanup");
    }

    {
        bp::test::FrameReceiver panelOutput,hintOutput;
        if (!panelOutput.listen(client) || !hintOutput.listen(client)) return 1;
        const auto source=workspace / L"HoverHints.plugin.js";
        std::ofstream(source) << R"JS(/** @name HoverHints */
            module.exports = {
                start() {
                    const {DOM,UI}=new BdApi("HoverHints");
                    const node=DOM.createElement("button",{textContent:"Play"});
                    const other=DOM.createElement("div",{textContent:"Dismiss"});
                    document.body.append(node,other);
                    globalThis.hints=[];
                    node.addEventListener("mouseenter",()=>hints.push("in"));
                    node.addEventListener("mouseleave",()=>hints.push("out"));
                    globalThis.tip=UI.createTooltip(node,"Play & resume",{side:"bottom",style:"success"});
                    globalThis.manual=BdApi.UI.createTooltip(other,"Paused",{disabled:true});
                }, stop() {}
            };
        )JS";
        ShowWindow(client,SW_SHOWNOACTIVATE);
        bp::compat::JsCompatRuntime probe(client,{},source);
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) { std::puts("FAIL tooltip startup"); return 1; }
        probe.tick();
        const auto legacy=bp::test::panelFor(client);
        if (!panelOutput.capture(client,legacy)) { std::puts("FAIL tooltip panel frame"); return 1; }
        namespace display=bp::compat::panel::display;
        const auto target=bp::test::messageWindowFor(probe);
        const auto token=reinterpret_cast<LPARAM>(GetPropW(legacy,display::linkKey));
        const auto signal=[&](HWND layer,LPARAM tag) {
            return SendMessageW(target,display::firstFrameMessage,reinterpret_cast<WPARAM>(layer),tag);
        };
        const auto ticks=probe.tickCount(),frames=probe.framesRendered();
        bp::compat::panel::VisualFrame repeat{};
        if (!target || !token || GetPropW(legacy,display::firstFrameTarget)!=target ||
            signal(legacy,token) || !panelOutput.reader->acknowledge(GetTickCount64()) ||
            panelOutput.reader->acknowledge(GetTickCount64()) ||
            signal(client,token) || signal(legacy,token^1) || bp::test::panelFor(client)!=legacy ||
            !signal(legacy,token) || signal(legacy,token) || probe.tickCount()!=ticks ||
            probe.framesRendered()!=frames ||
            panelOutput.reader->receive(repeat)!=bp::compat::panel::FrameExchange::Result::empty) {
            std::puts("FAIL first frame notification identity, receipt or repeated work"); return 1;
        }
        std::puts("PASS first committed frame ignores early, stale and duplicate notices without a script tick or upload");
        const auto panel=bp::test::panelFor(client);
        if (!panel || panel==legacy) { std::puts("FAIL tooltip panel handoff"); return 1; }
        const auto move=[&](int y) {
            SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(20,y));
            probe.tick();
            return bp::test::tooltipFor(panel);
        };
        const auto first=move(8);
        RECT a{}, b{};
        if (!bp::test::checkTooltip(first,L"Play & resume",RGB(27,116,76)) ||
            !GetWindowRect(panel,&a) || !GetWindowRect(first,&b) || b.top<=a.top+20 || move(9)!=first ||
            probe.debugRun("tip.active && hints.join()")!="in") {
            std::puts("FAIL BetterDiscord hover placement pixels or duplicate events"); return 1;
        }
        if (GetPropW(first,bp::compat::panel::display::layerKey) ||
            GetPropW(first,bp::compat::panel::display::tooltipKey)!=client || !hintOutput.capture(client,first)) {
            std::puts("FAIL tooltip passive frame or owner"); return 1;
        }
        const auto pixels=static_cast<const DWORD*>(hintOutput.frame.pixels);
        const auto count=hintOutput.frame.bytes()/sizeof(DWORD);
        const auto ink=std::count_if(pixels,pixels+count,[](DWORD pixel) {
            return (pixel>>24)==255 && ((pixel>>16)&255)>190 && ((pixel>>8)&255)>190 && (pixel&255)>190;
        });
        if (pixels[0]!=0 || pixels[count-1]!=0 || ink<5 ||
            std::count(pixels,pixels+count,0xff1b744cu)<100) {
            std::puts("FAIL tooltip alpha, text or background"); return 1;
        }
        bp::compat::panel::VisualFrame idle{};
        if (move(9)!=first || hintOutput.reader->receive(idle)!=bp::compat::panel::FrameExchange::Result::empty) {
            std::puts("FAIL tooltip repainted on idle tick"); return 1;
        }
        if (move(32) || IsWindow(first) || !hintOutput.reader->closed() ||
            probe.debugRun("!tip.active && !manual.active && hints.join()")!="in,out") {
            std::puts("FAIL disabled tooltip or leave"); return 1;
        }
        probe.debugRun("manual.show()");
        probe.tick();
        const auto second=bp::test::tooltipFor(panel);
        if (!bp::test::checkTooltip(second,L"Paused")) { std::puts("FAIL manual tooltip"); return 1; }
        probe.debugRun("manual.hide()");
        probe.tick();
        if (IsWindow(second)) return 1;
        probe.debugRun("manual.show();manual.node.remove()");
        probe.tick();
        if (bp::test::tooltipFor(panel) || probe.debugRun("manual.active")!="false") return 1;
        const auto last=move(8);
        if (!last || !probe.invokeLifecycle("stop")) return 1;
        probe.stop();
        if (IsWindow(last)) return 1;
        if (!bp::test::tooltipClipping(client)) { std::puts("FAIL tooltip clipping or fallback"); return 1; }
        ShowWindow(client,SW_HIDE);
        std::puts("PASS tooltip native menu clipping, client edge fallback and resume");
        std::puts("PASS tooltip client frame alpha text background idle suppression and retirement");
        std::puts("PASS BetterDiscord tooltips enter leave disabled manual placement pixels removal cleanup");
    }

    if (!bp::test::documentPointer(client,workspace)) return 1;
    if (!bp::test::passiveViewport(client,workspace)) return 1;

    // Compare actual BGRA at fixed times. No real-time tolerances and no
    // per-plugin callback should be needed to animate a CSS declaration.
    {
        const auto file=workspace/L"Keyframes.plugin.js";
        std::ofstream(file)<<R"JS(/** @name Keyframes */
            module.exports = {
                start() {
                    const {DOM}=new BdApi("Frames");
                    DOM.addStyle("@keyframes Fade{from{opacity:0}to{opacity:1}}" +
                        "#box{height:32px;background:#ff0000;animation:Fade 1s linear 2 alternate both}");
                    document.body.append(DOM.createElement("div",{id:"box"}));
                },stop() {}
            };
        )JS";
        double now=1000;
        bool reduced=false;
        bp::compat::JsCompatRuntime probe(client,{},file);
        probe.enableNativePanel();
        probe.setAnimationClock([&]{return now;});
        probe.setMotionPreference([&]{return reduced;});
        if (!probe.start() || !probe.invokeLifecycle("start")) return 1;
        const auto check=[&](double stamp,int alpha,bool tick=false) {
            now=stamp;
            std::vector<uint8_t> out;
            int w{},h{};
            if (!probe.paintCompositorSurface(out,w,h,tick) || w<12 || h<12) {
                std::printf("FAIL keyframe paint %f %ls\n",now,probe.lastError().c_str());
                return false;
            }
            const auto px=&out[4*(w*6+6)];
            if (std::abs(int(px[3])-alpha)>1 || px[2]!=px[3]) {
                std::printf("FAIL keyframe at %.0f ms got %d instead of %d\n",now,px[3],alpha);
                return false;
            }
            return true;
        };
        if (!check(1000,0) || !check(1250,64,true) || !check(2000,255,true) ||
            !check(2700,77,true) || !check(3200,0,true) || probe.animationPending()) return 1;
        // A newly selected sheet can override an existing keyframe by name.
        probe.setPanelCss("@keyframes Fade{0%,100%{opacity:1}50%{opacity:0}}"
                          "#box{animation:Fade 2s linear -1s infinite}");
        if (!check(3300,0) || !probe.animationPending() || !check(3800,128,true)) return 1;
        reduced=true;
        if (!check(3900,255) || probe.animationPending()) return 1;
        reduced=false;
        probe.setPanelCss("#box{animation:Missing 1s infinite}");
        if (!check(4000,255) || probe.animationPending()) return 1;
        probe.stop();
        std::puts("PASS native keyframes, alternate, negative delay, stylesheet replacement, reduced motion and idle");
    }

    // An unrelated BetterDiscord plugin animates nested, overlapping
    // backgrounds. The outer fade must apply once across the group.
    {
        const auto source=workspace / L"Motion.plugin.js";
        std::ofstream(source) << R"JS(/** @name Motion */
            module.exports = {
                start() {
                    const {DOM} = new BdApi("Motion");
                    DOM.addStyle(
                        "#motion {height:30px;background:#ff0000;opacity:0.25;transition:height 300ms linear,opacity 300ms linear}" +
                        "#motion:hover {height:90px;opacity:1}" +
                        "#motion span {height:20px;background:#0000ff;width:80px}"
                    );
                    const group=DOM.createElement("div",{id:"motion"});
                    group.appendChild(DOM.createElement("span"));
                    document.body.appendChild(group);
                }, stop() {}
            };
        )JS";
        ShowWindow(client, SW_SHOWNOACTIVATE);
        bp::compat::JsCompatRuntime probe(client, {}, source);
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) return 1;
        probe.tick();
        const bool animate=bp::test::motionEnabled();
        const auto preferences=probe.debugRun(R"JS([
            matchMedia("(prefers-reduced-motion: reduce)").matches,
            window.matchMedia("(prefers-reduced-motion: no-preference)").matches,
            matchMedia("(unsupported)").matches
        ].join())JS");
        const HWND panel=bp::test::panelFor(client);
        const auto size=[&] {
            RECT rect{};
            return GetWindowRect(panel,&rect) ? rect.bottom-rect.top : 0L;
        };
        const auto pixels=[&](int alpha) {
            std::vector<uint8_t> image;
            int w{}, h{};
            if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h<30) return false;
            const auto* blue=&image[4*(320*8+10)];
            const auto* red=&image[4*(320*8+250)];
            return blue[3]==alpha && red[3]==alpha && blue[0]==alpha && red[2]==alpha && !blue[2] && !red[0];
        };
        if (!panel || size()!=30 || !pixels(64) || preferences!=(animate?"false,true,false":"true,false,false")) {
            std::printf("FAIL CSS initial group or motion preferences %ld %s\n",size(),preferences.c_str()); return 1;
        }
        SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(10,8));
        probe.tick();
        if (!bp::test::pumpPanel(probe,110)) return 1;
        const long partial=size();
        if (animate && (partial<=30 || partial>=90)) { std::printf("FAIL CSS intermediate %ld\n",partial); return 1; }
        SendMessageW(panel,WM_MOUSELEAVE,0,0);
        probe.tick();
        if (animate && (size()<=30 || size()>=90)) { std::puts("FAIL CSS reverse"); return 1; }
        if (!bp::test::pumpPanel(probe,360) || size()!=30 || !pixels(64)) return 1;
        SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(10,8));
        probe.tick();
        if (!bp::test::pumpPanel(probe,360) || size()!=90 || !pixels(255)) return 1;
        const auto idle=probe.framesRendered(), ticks=probe.tickCount();
        if (!bp::test::pumpPanel(probe,320) || probe.framesRendered()!=idle || probe.tickCount()-ticks>5) {
            std::puts("FAIL CSS animation did not return to idle"); return 1;
        }
        // Exercise the application's timer queue, not a tight loop of manual
        // ticks. A 100 ms idle timer cannot complete eight frames in 400 ms.
        if (probe.debugRun(R"JS((()=>{
            const motion = new BdApi("FrameCheck").DOM;
            const bar = document.body.querySelector("#motion span");
            globalThis.points=[];
            globalThis.startedMs=performance.now();
            globalThis.canceled=0;
            const stop=motion.animate(()=>++canceled,250);
            stop(); stop();
            const stopInside=motion.animate(()=>{ ++canceled; stopInside(); },250);
            motion.animate(p=>{
                points.push([performance.now()-startedMs,p]);
                bar.style.width=(20+Math.round(150*p))+"px";
            },400,{timing:f=>f*f});
            return true;
        })())JS")!="true") return 1;
        const auto before=probe.framesRendered();
        if (!bp::test::pumpPanel(probe,575)) return 1;
        const auto active=probe.framesRendered()-before;
        const auto result=probe.debugRun(R"JS((()=>{
            if (canceled!==1 || points.length<8 || points.at(-1)[1]!==1 ||
                !points.every(([t,v],i)=>t>=0 && v>=0 && v<=1 && (!i || points[i-1][1]<=v)) ||
                !points.some(([t,p])=>t>80 && t<300 && Math.abs((t/400)**2-p)<0.1)) return "bad";
            return "ok";
        })())JS");
        std::printf("script_motion samples=%s renders=%llu\n",probe.debugRun("points.length").c_str(),active);
        if (result!="ok" || active<6) { std::puts("FAIL script frame pacing or cancellation"); return 1; }
        const auto done=probe.tickCount();
        if (!bp::test::pumpPanel(probe,310) || probe.tickCount()-done>5) {
            std::puts("FAIL script frame timer stayed active"); return 1;
        }
        if (probe.debugRun("globalThis.hiddenFrames=0; BdApi.DOM.animate(()=>++hiddenFrames,160); true")!="true")
            return 1;
        ShowWindow(client,SW_HIDE);
        probe.tick();
        const auto hiddenTicks=probe.tickCount();
        if (!bp::test::pumpPanel(probe,310) || probe.tickCount()-hiddenTicks>5 ||
            probe.debugRun("hiddenFrames")!="0") { std::puts("FAIL hidden script frames"); return 1; }
        ShowWindow(client,SW_SHOWNOACTIVATE);
        probe.tick();
        if (!bp::test::pumpPanel(probe,100) || probe.debugRun("hiddenFrames")!="1")
            { std::puts("FAIL script frame resume"); return 1; }
        std::puts("PASS BetterDiscord scripted frames timing cancellation visible progress hidden pause and idle return");
        // Timer callbacks stay suspended with a hidden client. A resumed
        // callback must invalidate the live sheet exactly once.
        std::string timerSheet;
        (void)probe.takeStyleSource(timerSheet);
        if (probe.debugRun(R"JS((()=>{
            const { DOM }=new BdApi("DebounceStyle");
            DOM.addStyle(":root{--brand-500:#123456}");
            setTimeout(()=>DOM.addStyle(":root{--brand-500:#16cdbe}"),150);
            return true;
        })())JS")!="true" || !probe.takeStyleSource(timerSheet) ||
            timerSheet.find("#123456")==timerSheet.npos) return 1;
        ShowWindow(client,SW_HIDE);
        if (!bp::test::pumpPanel(probe,280) || probe.takeStyleSource(timerSheet))
            { std::puts("FAIL style timeout advanced while hidden"); return 1; }
        ShowWindow(client,SW_SHOWNOACTIVATE);
        probe.tick();
        if (!probe.takeStyleSource(timerSheet) || timerSheet.find("#16cdbe")==timerSheet.npos ||
            timerSheet.find("#123456")!=timerSheet.npos || probe.takeStyleSource(timerSheet))
            { std::puts("FAIL resumed style timeout"); return 1; }
        std::puts("PASS BetterDiscord delayed styles pause when hidden and update once on resume");
        probe.stop();
        ShowWindow(client,SW_HIDE);
        std::puts("PASS BetterDiscord CSS grouped opacity reversal preferences idle timer cleanup");
    }

    // A separate BetterDiscord script supplies its own bindings. In particular
    // Enter must not click when the plugin cancels the keydown event.
    {
        const auto source=workspace / L"KeyboardProbe.plugin.js";
        std::ofstream(source) << R"JS(/** @name KeyboardProbe */
        module.exports = {
            start() {
                const el=BdApi.DOM.createElement;
                globalThis.calls=[];
                const button=el("button",{textContent:"Apply",tabIndex:1});
                button.addEventListener("keydown",e=>{
                    if(e.key==="Enter") { calls.push("handled"); e.preventDefault(); }
                });
                button.addEventListener("click",()=>{ calls.push("apply"); BdApi.UI.showToast("Applied by plugin"); });
                const range=el("input",{type:"range",min:10,max:50,step:5,value:"20"});
                range.addEventListener("input",()=>calls.push(range.value));
                const skip=el("button",{disabled:true});
                const hidden=el("div",{"aria-hidden":true},el("button",{}));
                BdApi.DOM.addStyle("focus","button{height:32px;background-color:#112233}button:focus-visible{background-color:#bb5522}");
                document.body.replaceChildren(button,skip,hidden,range);
            },
            stop() { document.body.replaceChildren(); }
        };
        )JS";
        ShowWindow(client,SW_SHOWNOACTIVATE);
        bp::compat::JsCompatRuntime probe(client,{},source);
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) return 1;
        probe.tick();
        const auto panel=probe.keyboardPanel();
        if (!panel) { std::puts("FAIL keyboard panel"); return 1; }
        const auto background=[&]() -> int {
            std::vector<uint8_t> image;
            int w{},h{};
            if (!probe.paintCompositorSurface(image,w,h) || w!=320 || h<32) return -1;
            return image[4*(320*15+280)];
        };
        if (background()!=0x33) { std::puts("FAIL initial CSS"); return 1; }
        SendMessageW(panel,WM_SETFOCUS,0,0);
        probe.tick();
        if (background()!=0x22) { std::puts("FAIL focus CSS"); return 1; }
        for (auto key : {VK_RETURN,VK_SPACE,VK_TAB,VK_RIGHT,VK_END,VK_HOME,VK_ESCAPE}) {
            SendMessageW(panel,WM_KEYDOWN,key,0);
            probe.tick();
        }
        if (probe.debugRun("calls.join()")!="handled,apply,25,50,10" || background()!=0x33 ||
            probe.debugRun("document.activeElement===document.body")!="true") {
            std::printf("FAIL plugin keyboard callbacks %s\n",probe.debugRun("calls.join()").c_str()); return 1;
        }
        Microsoft::WRL::ComPtr<IAccessible> reader;
        if (FAILED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader)))) return 1;
        VARIANT first{};
        first.vt=VT_I4; first.lVal=1;
        long count{};
        if (reader->get_accChildCount(&count)!=S_OK || count!=2 || reader->accDoDefaultAction(first)!=S_OK) return 1;
        pumpFor(std::chrono::milliseconds(120));
        probe.tick();
        if (probe.debugRun("calls.join()")!="handled,apply,25,50,10,apply") return 1;
        if (reader->accDoDefaultAction(first)!=S_OK) return 1;
        probe.debugRun("document.body.replaceChildren(BdApi.DOM.createElement('button',{onclick:()=>calls.push('wrong')}))");
        probe.tick();
        pumpFor(std::chrono::milliseconds(120));
        if (probe.debugRun("calls.length")!="6" || !probe.invokeLifecycle("stop")) return 1;
        probe.stop();
        if (probe.keyboardPanel() || (SUCCEEDED(reader->get_accChildCount(&count)) && count)) return 1;
        std::puts("PASS BetterDiscord key cancellation focus CSS range accessibility replacement cleanup");
        if (!bp::test::retainedPanelAction(client,workspace)) return 1;

        if (argc>=3) {
            bp::PluginHost isolated(workspace,client);
            isolated.setClientWindowResolver([client]{return client;});
            isolated.isolateScripts(bp::fs::path(argv[2]));
            isolated.setPanelCss("button{height:40px;}");
            const auto id=isolated.installScript(source);
            isolated.scan();
            if (!isolated.setEnabled(id,true)) {
                std::printf("FAIL keyboard worker start %ls\n",isolated.status(id).c_str()); return 1;
            }
            const auto waitFor=[&](auto ready) {
                for (int i=0;i<80;++i) {
                    pumpFor(std::chrono::milliseconds(40));
                    if (const auto stopped=isolated.stopTimedOut(); !stopped.empty()) {
                        std::printf("Worker stopped: %ls\n",stopped.c_str());
                        return false;
                    }
                    if (ready()) return true;
                }
                return false;
            };
            HWND remote{};
            DWORD pid{};
            if (!waitFor([&]{return (remote=isolated.keyboardPanel(id))!=nullptr;}) ||
                !GetWindowThreadProcessId(remote,&pid) || pid==GetCurrentProcessId()) {
                std::puts("FAIL worker panel lookup"); return 1;
            }
            const auto sizeIs=[&](int height) {
                RECT rect{};
                return isolated.keyboardPanel(id)==remote && GetClientRect(remote,&rect) && rect.bottom==height;
            };
            if (!waitFor([&]{return sizeIs(3*40+24);})) {
                RECT rect{}; GetClientRect(remote,&rect);
                std::printf("FAIL initial worker CSS size %ld\n",rect.bottom); return 1;
            }
            std::string bulk;
            for (unsigned n=1;n<bp::maxPanelSelectors;++n)
                bulk+=".unrelated-"+std::to_string(n)+" .action:hover{border:1px solid transparent;height:92px;}\n";
            bulk+="button{height:47px;}\n";
            if (bulk.size()<=65536 || bulk.size()>bp::maxPanelCssBytes) return 1;
            const auto published=GetTickCount64();
            isolated.setPanelCss(bulk);
            if (!waitFor([&]{return sizeIs(3*47+24);})) {
                RECT rect{};
                GetClientRect(remote,&rect);
                std::printf("FAIL large worker CSS after %llu ms, same panel %d, height %ld, expected %d\n",
                    GetTickCount64()-published,isolated.keyboardPanel(id)==remote,rect.bottom,3*47+24);
                return 1;
            }
            std::puts("PASS isolated large stylesheet final selector changed the native window");
            auto countMatches=[&](unsigned size,std::string_view css) {
                auto query=isolated.requestStyles(size,bp::panel_inspection::revision(css));
                if (query.waiting.size()!=1 || !waitFor([&]{return isolated.pollStyles(query);}) ||
                    query.panels!=1 || query.unavailable || query.matches.size()!=size ||
                    query.matches.back()!=3 || !std::all_of(query.matches.begin(),query.matches.end()-1,
                        [](auto n){return n==0;})) {
                    std::printf("FAIL CSS report size=%u seen=%u unavailable=%u last=%u\n",
                        size,query.panels,query.unavailable,query.matches.empty()?0:query.matches.back());
                    return false;
                }
                return true;
            };
            if (!countMatches(bp::maxPanelSelectors,bulk) || !sizeIs(3*47+24)) return 1;
            auto stale=isolated.requestStyles(1,bp::panel_inspection::revision("button{height:40px;}"));
            if (!stale.waiting.empty() || !stale.unavailable || stale.panels) return 1;
            std::puts("PASS isolated CSS inspector 1023 unmatched selectors three buttons and stale revision");
            for (int n=0;n<30;++n) isolated.setPanelCss("button{height:"+std::to_string(20+n)+"px;}");
            if (!waitFor([&]{return sizeIs(3*49+24);})) {std::puts("FAIL worker CSS burst"); return 1;}
            if (!countMatches(1,"button{height:49px;}")) return 1;
            isolated.setPanelCss("");
            if (!waitFor([&]{return sizeIs(3*32+24);})) {std::puts("FAIL worker CSS clear"); return 1;}
            std::puts("PASS isolated Quick CSS startup coalesced preview removal same window");
            if (!SendMessageTimeoutW(remote,WM_SETFOCUS,0,0,SMTO_ABORTIFHUNG,1000,nullptr) ||
                !SendMessageTimeoutW(remote,WM_KEYDOWN,VK_SPACE,0,SMTO_ABORTIFHUNG,1000,nullptr) ||
                !waitFor([&]{return isolated.takeNotice().find(L"Applied by plugin")!=std::wstring::npos;})) {
                std::puts("FAIL worker keyboard callback"); return 1;
            }
            ShowWindow(client,SW_HIDE);
            if (isolated.keyboardPanel(id) || !isolated.setEnabled(id,false) || isolated.keyboardPanel(id) || IsWindow(remote))
                return 1;
            std::puts("PASS isolated keyboard worker callback visibility and shutdown");
        }
        ShowWindow(client,SW_HIDE);
    }

    // An ordinary DOM range has no Vencord or React dependency. A control
    // replacing it mid-drag must never receive the old pointer's release.
    {
        const auto source = workspace / L"RangeProbe.plugin.js";
        std::ofstream(source) << R"JS(/** @name RangeProbe */
        module.exports = {
            start() {
                globalThis.changes = [];
                globalThis.makeRange = () => {
                    const el = BdApi.DOM.createElement("input", {type:"range",min:10,max:50,step:5,value:"20"});
                    for (const name of ["input","change"]) el.addEventListener(name,e=>{
                        if (e.target !== el || e.currentTarget !== el) throw Error("target");
                        changes.push(e.type + ":" + e.target.valueAsNumber);
                    });
                    document.body.replaceChildren(el);
                };
                makeRange();
            },
            stop() { document.body.replaceChildren(); }
        };
        )JS";
        ShowWindow(client,SW_SHOWNOACTIVATE);
        bp::compat::JsCompatRuntime probe(client,{},source);
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) return 1;
        probe.tick();
        HWND layer = bp::test::panelFor(client);
        if (!layer || !bp::test::clickPanel(probe,client,171,10) ||
            probe.debugRun("changes.splice(0).join()")!="input:30,change:30") {
            std::puts("FAIL DOM range step or event"); return 1;
        }
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,10));
        for (int x=80;x<400;++x) SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,30));
        probe.tick();
        if (probe.debugRun("changes.splice(0).join()")!="input:50") {
            std::puts("FAIL DOM range coalescing or upper clamp"); return 1;
        }
        SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(-20,33));
        probe.tick();
        if (probe.debugRun("changes.splice(0).join()")!="input:10,change:10") {
            std::puts("FAIL DOM range release"); return 1;
        }
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,10));
        probe.debugRun("makeRange()");
        probe.tick();
        SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(256,10));
        probe.tick();
        if (probe.debugRun("changes.length===0 && document.body.firstChild.value==='20'")!="true") {
            std::puts("FAIL replacement received stale drag"); return 1;
        }
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,10));
        SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(120,10));
        SendMessageW(layer,WM_CANCELMODE,0,0);
        SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(256,10));
        probe.tick();
        if (probe.debugRun("changes.length")!="0" || !probe.invokeLifecycle("stop")) return 1;
        probe.stop();
        ShowWindow(client,SW_HIDE);
        std::puts("PASS DOM ranges input change step coalescing clamp cancellation replacement");
    }

    if (!bp::test::ownedMenuPatches(client,workspace)) return 1;

    // An independent BetterDiscord plugin declares menu items using its
    // public API, with no React, Vencord bootstrap, or player present.
    {
        bp::test::FrameReceiver parentFrames,menuFrames;
        if (!parentFrames.listen(client) || !menuFrames.listen(client) || !bp::test::menuSurfaceTest(client)) {
            std::puts("FAIL menu region, blank area, fallback or reconnect"); return 1;
        }
        std::puts("PASS menu region gaps native cutouts fallback reconnect and idle suppression");
        const auto source = workspace / L"MenuProbe.plugin.js";
        std::ofstream(source) << R"JS(/** @name MenuProbe */
        module.exports = {
            start() {
                const api = new BdApi("MenuProbe");
                this.el = document.createElement("div");
                this.el.textContent = "Independent menu";
                this.el.style.padding = "10px";
                const menu = api.ContextMenu;
                const mod = api.Webpack.getByKeys("Menu", "MenuItem", "MenuControlItem");
                if (!mod || menu.Menu !== mod.Menu || menu.Item !== mod.MenuItem ||
                    menu.CheckboxItem !== mod.MenuCheckboxItem || menu.RadioItem !== mod.MenuRadioItem ||
                    menu.Group !== mod.MenuGroup || menu.Separator !== mod.MenuSeparator ||
                    menu.ControlItem !== mod.MenuControlItem || menu.Item !== BdApi.ContextMenu.Item)
                    throw Error("Menu components have different identities");
                const built = menu.buildMenuChildren([false, null, {type:"group", items:[]},
                    {type:"item", label:"Remove item", danger:true}, {type:"radio", label:"Choice", active:true},
                    {type:"control", label:"Slider", control:()=>null}]);
                if (built.length!==3 || built[0].type!==menu.Item || built[0].props.id!=="Remove-item" ||
                    built[0].props.color!=="danger" || built[1].type!==menu.RadioItem ||
                    !built[1].props.checked || built[2].type!==menu.ControlItem)
                    throw Error("Bad menu descriptor conversion");
                const items = api.ContextMenu.buildMenu([
                    {type:"group",items:[
                        {type:"text",label:"Disabled",disabled:true,action:()=>globalThis.result="wrong"},
                        {type:"separator"},
                        {type:"toggle",id:"select-row",label:"Mark read",active:true,action:()=>globalThis.result="read"},
                        {type:"submenu",label:"More",render:[
                            {type:"text",label:"Unavailable",disabled:true,action:()=>globalThis.result="wrong"},
                            {type:"submenu",label:"Folder",items:[
                                {type:"item",label:"Move",onClick:()=>globalThis.result="moved"}
                            ]}
                        ]}
                    ]}
                ]);
                const own = { count:0, secondary:0 };
                globalThis.own = own;
                this.cancel = menu.patch("probe-*", (tree, props) => {
                    if (props.navId !== "probe-menu" || tree.props.children.length !== 1) return;
                    own.count++;
                    tree.props.children.push(menu.buildItem({type:"item",label:"From extension",disabled:true}));
                });
                const observe = (tree) => {
                    if (tree.props.children.length === 2) own.secondary++;
                };
                this.observe = menu.patch(/^probe-menu$/gi,observe);
                const Wrapper = props => {
                    const [show] = api.React.useState(true);
                    return show && api.React.createElement(items, {...props, navId:"probe-menu"});
                };
                this.open = e => api.ContextMenu.open(e,Wrapper,{onClose(){globalThis.closed=true;}});
                this.el.addEventListener("contextmenu",this.open);
                document.body.appendChild(this.el);
            },
            stop() {
                this.cancel(); this.observe();
                this.el.removeEventListener("contextmenu",this.open);
                this.el.remove();
            }
        };
        )JS";
        ShowWindow(client, SW_SHOWNOACTIVATE);
        unsigned pendingMenus=0;
        bp::compat::JsCompatRuntime probe(client, {}, source);
        probe.setPendingModules([&](unsigned count){pendingMenus=count;});
        probe.enableNativePanel();
        if (!probe.start() || !probe.invokeLifecycle("start")) return 1;
        if (pendingMenus!=2) { std::puts("FAIL pending menu count"); return 1; }
        probe.tick();
        probe.setPanelCss("#select-row{background-color:#0b4c7b!important}#select-row:active{background-color:#cb2690!important}");
        const auto popup = bp::test::openMenu(probe,client,22,14);
        if (pendingMenus || probe.debugRun("own.count===1 && own.secondary===1 && document.popup?.textContent.includes('From extension')")!="true") {
            std::puts("FAIL scoped menu patch matching"); return 1;
        }
        if (!popup || !bp::test::heldMenu(probe,popup)) { std::puts("FAIL independent context menu press"); return 1; }
        SendMessageW(popup,WM_KEYDOWN,VK_DOWN,0);
        SendMessageW(popup,WM_KEYDOWN,VK_RETURN,0);
        probe.tick();
        if (IsWindow(popup) || probe.debugRun("result==='read' && closed===true")!="true") {
            std::puts("FAIL independent context menu callback"); return 1;
        }
        const auto fallback=bp::test::panelFor(client);
        probe.setPanelCss("");
        if (!parentFrames.capture(client,fallback)) { std::puts("FAIL independent menu parent frame"); return 1; }
        parentFrames.reader->acknowledge(GetTickCount64());
        probe.tick();
        const auto nested = bp::test::openMenu(probe,client,22,14);
        if (!nested || !menuFrames.capture(client,bp::test::menuImage(nested))) {
            std::puts("FAIL independent menu connection"); return 1;
        }
        const auto popupWidth=[&] {
            RECT r{};
            return GetClientRect(nested,&r) ? r.right : 0L;
        };
        SendMessageW(nested,WM_KEYDOWN,VK_UP,0);
        SendMessageW(nested,WM_KEYDOWN,VK_RIGHT,0);
        SendMessageW(nested,WM_KEYDOWN,VK_RIGHT,0);
        probe.tick();
        if (popupWidth()!=720) { std::printf("FAIL nested menu width %ld\n",popupWidth()); return 1; }
        bp::compat::panel::VisualFrame expanded{};
        if (menuFrames.reader->receive(expanded)!=bp::compat::panel::FrameExchange::Result::ready ||
            expanded.info.width!=720 || !expanded.pixels) { std::puts("FAIL submenu client width"); return 1; }
        SendMessageW(nested,WM_KEYDOWN,VK_LEFT,0);
        probe.tick();
        if (popupWidth()!=480 || menuFrames.reader->receive(expanded)!=bp::compat::panel::FrameExchange::Result::ready ||
            expanded.info.width!=480 || !expanded.pixels) return 1;
        SendMessageW(nested,WM_KEYDOWN,VK_RETURN,0);
        SendMessageW(nested,WM_KEYDOWN,VK_RETURN,0);
        probe.tick();
        if (IsWindow(nested) || !menuFrames.reader->closed() || probe.debugRun("result")!="moved") return 1;
        std::puts("PASS BetterDiscord submenu two levels disabled skip left right enter close, components and hooks");
        const auto second = bp::test::openMenu(probe,client,22,14);
        if (!second) return 1;
        ShowWindow(client,SW_HIDE);
        probe.tick();
        if (IsWindow(second) || probe.debugRun("typeof document.popup")!="undefined") return 1;
        ShowWindow(client,SW_SHOWNOACTIVATE);
        probe.tick();
        if (probe.debugRun(R"JS((() => {
            let registered=0, retired=0, calls=0, show;
            globalThis.BetterPhoenixMenus={register(id,callback) {
                if (id!=="channel-context") throw Error("wrong provider key");
                ++registered;
                show=callback;
                return () => retired++;
            }};
            const api=BdApi.ContextMenu;
            const first=api.patch("channel-context",(menu,props,owner) => {
                if (props.channel.id!=="123" || owner!==api) throw Error("lost menu arguments");
                menu.props.children[0].props.label="Edited";
                calls++;
            });
            const second=api.patch("channel-context",tree => {
                if (tree.props.children[0].props.label==="Edited") calls++;
            });
            const item=api.buildItem({label:"Original",id:"native"});
            const render=()=>show(null,{children:item, contextMenuAPIArguments:[{channel:{id:"123"}},api]});
            render();
            const edited=document.popup?.textContent.includes("Edited");
            api.close();
            first(); first();
            if (!edited || registered!==1 || retired || item.props.label!=="Original") return false;
            render();
            const clean=document.popup?.textContent.includes("Original");
            api.close();
            second();
            render();
            delete globalThis.BetterPhoenixMenus;
            return clean && !document.popup && calls===2 && retired===1;
        })())JS")!="true" || pendingMenus) {
            std::puts("FAIL BetterDiscord provider menu registration, source isolation or stale callback"); return 1;
        }
        const auto third = bp::test::openMenu(probe,client,22,14);
        if (!third || !probe.invokeLifecycle("stop")) return 1;
        probe.stop();
        if (IsWindow(third)) return 1;
        ShowWindow(client,SW_HIDE);
        std::puts("PASS independent BetterDiscord menu group disabled toggle callbacks hide stop");
    }

    // The documented addon is copied like a user package to this isolated workspace.
    {
        bp::PluginHost clock(workspace, client);
        clock.setClientWindowResolver([client] { return client; });
        clock.scan();
        if (!clock.setEnabled(L"local-clock", true)) return 1;
        bp::compat::JsCompatRuntime* runtime = nullptr;
        for (const auto& p : clock.scan()) if (p.id == L"local-clock" && p.running)
            runtime = static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
        if (!runtime) return 1;
        ShowWindow(client, SW_SHOWNOACTIVATE);
        runtime->tick();
        const auto pixels = workspace / L".local/native/plugin-surface-local-clock.bgra";
        if (runtime->debugRun("document.body.childNodes[0].textContent.startsWith('Local time')") != "true" ||
            bp::fs::exists(pixels) || !runtime->overlayVisible() || !runtime->framesRendered()) return 1;
        const auto frames = runtime->framesRendered();
        runtime->tick();
        if (runtime->framesRendered() != frames) return 1;
        ShowWindow(client, SW_HIDE);
        runtime->tick();
        if (runtime->overlayVisible()) return 1;
        ShowWindow(client, SW_SHOWNOACTIVATE);
        runtime->tick();
        if (!runtime->overlayVisible()) return 1;
        if (!runtime->invokeLifecycle("stop") || runtime->debugRun("document.body.childNodes.length") != "0") return 1;
        runtime->tick();
        if (runtime->overlayVisible()) return 1;
        if (!runtime->invokeLifecycle("start")) return 1;
        runtime->tick();
        if (!runtime->overlayVisible() || bp::fs::exists(pixels)) return 1;
        if (!clock.setEnabled(L"local-clock", false) || bp::fs::exists(pixels)) return 1;
        ShowWindow(client, SW_HIDE);
    }

    // Package data and activation survive across hosts. The author-supplied
    // state file must never be enough to enable an installed user package.
    {
        std::ofstream(workspace / L"plugins/local-clock/state.json") << R"({"enabled":true})";
        bp::PluginHost install(workspace);
        for (const auto& p : install.scan())
            if (p.id == L"local-clock" && p.enabled) return 1;
        const auto id = install.installScript(workspace / L"WelcomeBack.plugin.js");
        if (id != L"WelcomeBack") return 1;
        bool duplicate = false;
        try { install.installScript(workspace / L"WelcomeBack.plugin.js"); }
        catch (...) { duplicate = true; }
        if (!duplicate) return 1;
        bool found = false;
        for (const auto& p : install.scan())
            if (p.id == id && p.available && !p.enabled && !p.running && p.author == L"BetterPhoenix") found = true;
        if (!found || !install.setEnabled(id, true)) return 1;
        if (install.takeNotice().find(L"Start 1") == std::wstring::npos) return 1;
        if (!install.reload(id) || install.takeNotice().find(L"Start 2") == std::wstring::npos) return 1;
        if (!install.setSetting(id, L"quotes", L"雪 \"\" \\") || !install.setSetting(id, L"empty", L"")) return 1;
    }
    {
        bp::PluginHost restored(workspace);
        restored.scan();
        restored.startEnabled();
        if (restored.takeNotice().find(L"Start 3") == std::wstring::npos) return 1;
        std::wstring value;
        if (!restored.getSetting(L"WelcomeBack", L"quotes", value) || value != L"雪 \"\" \\" ||
            !restored.getSetting(L"WelcomeBack", L"empty", value) || !value.empty()) return 1;
        if (!restored.setEnabled(L"WelcomeBack", false)) return 1;
    }
    {
        bp::addon::Store disk(workspace);
        using Values=bp::addon::Values;
        const auto id=L"image-edits";
        const Values base{{"Iphotos","hdr"},{"B0:Iphotos","red"},{"B1:Iphotos","blue"}};
        auto other=base;
        other["B0:Iphotos"]="green";
        other["B2:Iphotos"]="orange";
        other["Lpref"]="untouched";
        auto final=base;
        final["B1:Iphotos"]="purple";
        if (!disk.save(id,{},base) || !disk.save(id,base,other) || !disk.save(id,base,final)) return 1;
        final["Lpref"]="untouched";
        if (disk.load(id)!=final) { std::puts("FAIL mixed binary database revisions"); return 1; }
        std::puts("PASS concurrent binary database edits cannot mix revisions or remove unrelated keys");
    }
    {
        const auto script = workspace / L"plugins/bd-lifecycle/index.js";
        using Runtime = bp::compat::JsCompatRuntime;
        Runtime a(client, {}, script), b(client, {}, script);
        if (!a.loadStorage(workspace, L"one") || !b.loadStorage(workspace, L"two") || !a.start() || !b.start()) return 1;
        if (a.debugRun(R"JS(
            localStorage.setItem("x/y","123");
            BdApi.DataStore.set("x","y","legacy");
            BdApi.Data.save("x","y",{count:7,items:[null,"雪",false]});
            localStorage.setItem("nul\0key","value\0end");
            localStorage.length===2 && new BdApi("x").Data.load("y").count===7
        )JS") != "true") return 1;
        if (b.debugRun("localStorage.getItem('x/y')===null && BdApi.Data.load('x','y')===undefined") != "true") return 1;
        const char* database=R"JS(
            globalThis.testDb = new Promise((resolve,reject) => {
                const req = window.indexedDB.open("prefs");
                req.onupgradeneeded = () => req.result.createObjectStore("items");
                req.onsuccess = () => resolve(req.result);
                req.onerror = () => reject(req.error);
            });
            globalThis.readDb = () => testDb.then(db => {
                const req = db.transaction("items").objectStore("items").get("saved");
                req.onsuccess = () => globalThis.entry = req.result?.labels.get("id") ?? "missing";
            });
            true
        )JS";
        if (a.debugRun(database)!="true" || b.debugRun(database)!="true") return 1;
        a.debugRun(R"JS(testDb.then(db => {
            const tx = db.transaction("items","readwrite");
            const value = {labels:new Map([["id","original"]])};
            tx.objectStore("items").put(value,"saved");
            value.labels.set("id","mutated");
            tx.oncomplete = readDb;
        }))JS");
        b.debugRun("readDb()");
        a.tick(); b.tick();
        if (a.debugRun("entry")!="original" || b.debugRun("entry")!="missing") {
            std::puts("FAIL database snapshot or isolation"); return 1;
        }
        if (!a.flushStorage(true) || !b.flushStorage(true)) return 1;
        a.stop(); b.stop();
        Runtime restored(client, {}, script);
        if (!restored.loadStorage(workspace, L"one") || !restored.start()) return 1;
        if (restored.debugRun(R"JS(
            localStorage.getItem("x/y")==="123" && localStorage.getItem("nul\0key")==="value\0end" &&
            BdApi.DataStore.get("x","y")==="legacy" && BdApi.Data.load("x","y").items[1]==="雪"
        )JS") != "true") return 1;
        if (restored.debugRun("localStorage.clear(); BdApi.Data.delete('x','y'); localStorage.length===0") != "true") return 1;
        if (restored.debugRun(database)!="true") return 1;
        restored.debugRun(R"JS(testDb.then(db => {
            const tx = db.transaction("items","readwrite");
            const store = tx.objectStore("items");
            store.clear();
            store.put("x".repeat(65536), "large");
            tx.onabort = () => { globalThis.quota = tx.error instanceof RangeError; readDb(); };
        }))JS");
        restored.tick();
        if (restored.debugRun("quota && entry==='original'")!="true") {
            std::puts("FAIL persisted database transaction rollback"); return 1;
        }
        restored.debugRun(R"JS(testDb.then(db => {
            globalThis.binaryQuota = false;
            const tx = db.transaction("items","readwrite");
            const store = tx.objectStore("items");
            store.clear();
            store.put(new Blob([new Uint8Array(800000)]),"too-large");
            tx.onabort = () => { globalThis.binaryQuota = tx.error instanceof RangeError; readDb(); };
        }))JS");
        restored.tick();
        if (restored.debugRun("binaryQuota && entry==='original'")!="true") {
            std::puts("FAIL binary database quota rollback"); return 1;
        }
        restored.debugRun(R"JS(testDb.then(db => {
            const bytes=new Uint8Array(67000);
            bytes[0]=9;
            bytes[66999]=43;
            const file=new File([bytes],"sample.txt",{type:"text/plain",lastModified:1500});
            bytes.fill(0);
            const tx=db.transaction("items","readwrite");
            tx.objectStore("items").put({file,tag:["blob","user data"]},"original-file");
            tx.oncomplete=()=>{ globalThis.stored=true; };
        }))JS");
        restored.tick();
        if (restored.debugRun("stored")!="true") { std::puts("FAIL binary database commit"); return 1; }
        if (!restored.flushStorage(true)) return 1;
        restored.stop();
        Runtime failed(client, {}, script);
        if (!failed.loadStorage(workspace, L"one") || !failed.start()) return 1;
        if (failed.debugRun("localStorage.length===0 && BdApi.Data.load('x','y')===undefined && BdApi.DataStore.get('x','y')==='legacy'") != "true") return 1;
        if (failed.debugRun(database)!="true") return 1;
        failed.debugRun(R"JS(testDb.then(db => {
            const tx=db.transaction("items","readonly");
            const request=tx.objectStore("items").get("original-file");
            request.onsuccess=async () => {
                const {file,tag}=request.result;
                const bytes=await file.bytes();
                globalThis.matched=file instanceof File && file instanceof Blob && file.name==="sample.txt" &&
                    file.type==="text/plain" && file.lastModified===1500 && file.size===67000 &&
                    bytes[0]===9 && bytes[66999]===43 && tag[1]==="user data";
            };
        }))JS");
        failed.tick();
        if (failed.debugRun("matched")!="true") { std::puts("FAIL binary database restored file"); return 1; }
        std::puts("PASS structured file clone, multi-record reload and binary quota rollback");
        failed.debugRun("localStorage.setItem('bad','value')");
        failed.stop(); // no accepted lifecycle
        Runtime clean(client, {}, script);
        if (!clean.loadStorage(workspace, L"one") || !clean.start() || clean.debugRun("localStorage.getItem('bad')===null") != "true") return 1;
        if (clean.debugRun("try{for(let n=0;n<17;n++)localStorage.setItem(n,'x'.repeat(65536));false}catch(e){e instanceof RangeError}") != "true") return 1;
    }

    DestroyWindow(client);
    CoUninitialize();
    std::printf("PASS bd-package-discovery shared-contracts ts-rejection bd-lifecycle standalone-install scoped-storage reload restart\n");
    return 0;
} catch (const winrt::hresult_error& error) {
    std::fprintf(stderr,"FAIL package test Windows error 0x%08lx\n",static_cast<unsigned long>(error.code().value));
    return 1;
} catch (const std::exception& error) {
    std::fprintf(stderr,"FAIL package test setup: %.900s\n",error.what());
    return 1;
}
