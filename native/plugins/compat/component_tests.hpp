// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "notification_tests.hpp"
#include "modal_tests.hpp"

namespace bp::test {
// check-portable builds this small repository from pinned, unmodified
// upstream component files and an independent plugin that consumes them.
inline bool originalComponents(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag")) return false;
    try {
        PluginArchive archive(root/L"components.zip");
        if (archive.entries().size()!=13) return false;
        const auto reject=[](auto compile,const char* expected) {
            try { compile(); } catch (const std::runtime_error& e) {
                return std::string(e.what()).find(expected)!=std::string::npos;
            }
            return false;
        };
        if (!reject([&]{vencord::compile(root/L"src/plugins/probe");},"full Vencord repository ZIP")) {
            std::puts("FAIL standalone component isolation"); return false;
        }
        std::string script, notices, alerts, feedback, dialogs;
        for (const auto& e:archive.entries()) {
            if (e.label=="probe") {
                script=vencord::compile(archive,e).script;
                const auto used=archive.translationBytes();
                PluginArchive fresh(root/L"components.zip");
                if (!used || used>2*1024*1024 || fresh.translationBytes() ||
                    vencord::compile(archive,e).script!=script || archive.translationBytes()!=used ||
                    vencord::compile(fresh,e).script!=script) {
                    std::puts("FAIL archive translation isolation"); return false;
                }
                std::puts("PASS identical cold, repeated and reopened repository imports");
            }
            else if (e.label=="feedback") feedback=vencord::compile(archive,e).script;
            else if (e.label=="alerts") alerts=vencord::compile(archive,e).script;
            else if (e.label=="dialogs") dialogs=vencord::compile(archive,e).script;
            else if (e.label=="notice") notices=vencord::compile(archive,e).script;
            else if (e.label=="provider" || e.label=="imageFilename" || e.label=="fixImagesQuality" ||
                     e.label=="noBlockedMessages") continue;
            else if (!reject([&]{vencord::compile(archive,e);},"leaves the selected")) {
                std::puts("FAIL component root traversal"); return false;
            }
        }
        if (!originalNotices(client,root,notices) || !originalNotifications(client,root,alerts) ||
            !originalFeedback(client,root,feedback) || !originalModalApi(client,root,dialogs)) return false;
        if (script.find("@api/DataStore/index.ts")==std::string::npos ||
            script.find("@plugins/imageFilename/index.ts")==std::string::npos ||
            script.find("@plugins/noBlockedMessages/index.ts")==std::string::npos ||
            script.find("@components/Button.tsx")==std::string::npos ||
            script.find("@components/Button.css")==std::string::npos ||
            script.find("@components/Icons.tsx")==std::string::npos ||
            script.find("unrelated-source")!=std::string::npos) return false;
        const auto file=root/L"components.vencord.js";
        std::ofstream(file,std::ios::binary) << script;
        compat::JsCompatRuntime runtime(client,{},file);
        runtime.enableNativePanel();
        ShowWindow(client,SW_SHOWNOACTIVATE);
        if (!runtime.start() || !runtime.invokeLifecycle("start")) {
            std::printf("FAIL component start %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        }
        runtime.tick();
        if (runtime.debugRun("globalThis.imageUrlChecks")!="true") return false;
        std::puts("PASS original ImageFilename and FixImagesQuality URL helpers");
        std::puts("PASS repository sibling identity, settings migration and lifecycle isolation");
        if (runtime.debugRun("globalThis.databaseResult")!="ok") {
            std::printf("FAIL original DataStore %.140s\n",runtime.debugRun("globalThis.databaseResult").c_str());
            return false;
        }
        std::puts("PASS original DataStore transactions, key order, clone and quota rollback");
        const auto panel=runtime.keyboardPanel();
        const auto blue=[&]() -> int {
            std::vector<uint8_t> image;
            int w{}, h{};
            if (!runtime.paintCompositorSurface(image,w,h) || w!=320 || h!=124) return -1;
            return image[4*(w*15+280)];
        };
        const auto label=[&]{return runtime.debugRun("document.querySelector('.vc-btn-primary')?.firstChild?.textContent");};
        if (!panel || label()!="Count 0" || blue()!=0x78 ||
            runtime.debugRun("document.querySelector('.vc-btn-medium')?.props['data-mana-component']")!="button") {
            std::printf("FAIL original component panel=%d label=%s blue=%d %ls\n",!!panel,label().c_str(),blue(),runtime.lastError().c_str());
            return false;
        }
        SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(36,15));
        runtime.tick();
        if (blue()!=0xcc || !clickPanel(runtime,client,36,15) || label()!="Count 1") {
            std::printf("FAIL component hover/input blue=%d label=%s\n",blue(),label().c_str()); return false;
        }
        // The opaque account slot must block the native row underneath.
        // A disabled button still cannot capture the mouse or run callbacks.
        POINT disabled{36,55};
        if (!ClientToScreen(panel,&disabled) ||
            SendMessageW(panel,WM_NCHITTEST,0,MAKELPARAM(disabled.x,disabled.y))!=HTCLIENT) {
            std::puts("FAIL disabled control leaked clicks to a covered row"); return false;
        }
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(36,55));
        const bool captured=GetCapture()==panel;
        SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(36,55));
        runtime.tick();
        if (captured || label()!="Count 1" || runtime.debugRun("globalThis.disabledClick")!="false") {
            std::puts("FAIL disabled component captured the pointer or triggered a callback"); return false;
        }
        std::puts("PASS disabled control blocks clicks behind it without capture or callback");
        // The same unmodified vote rules must tint only the hovered row.
        // The account panel composites each tint over its opaque #1c1c1f backdrop.
        const auto tints=[&](int y) {
            SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(36,y));
            runtime.tick();
            std::vector<uint8_t> image;
            int w{},h{};
            if (!runtime.paintCompositorSurface(image,w,h) || w!=320 || h!=124) return false;
            const auto pixel=[&](int row) {
                unsigned value{};
                std::memcpy(&value,image.data()+4*(w*row+36),4);
                return value;
            };
            const auto folder=pixel(84), up=pixel(100), down=pixel(116);
            if (folder==0xff111179u && up==(y==100 ? 0xff183c1bu : 0xff1c1c1fu) &&
                down==(y==116 ? 0xff3c181bu : 0xff1c1c1fu)) return true;
            std::printf("FAIL mixed pixels at %d: %08x %08x %08x\n",y,folder,up,down);
            return false;
        };
        if (!tints(100) || !tints(116) || !tints(84)) return false;
        std::puts("PASS original PlainFolderIcon and ReviewDB color-mix pixels hover and restore");
        SendMessageW(panel,WM_SETFOCUS,0,0);
        SendMessageW(panel,WM_KEYDOWN,VK_TAB,0);
        SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
        runtime.tick();
        if (label()!="Count 2" || runtime.debugRun("globalThis.disabledClick")!="false") {
            std::printf("FAIL component keyboard or disabled state %s\n",label().c_str()); return false;
        }
        if (!runtime.invokeLifecycle("stop") ||
            runtime.debugRun("!document.head.firstChild && !document.querySelector('.vc-btn-base')")!="true") return false;
        runtime.stop();
        std::puts("PASS original repository components TSX CSS nested hover mouse keyboard disabled isolation teardown");
        return true;
    } catch (const std::exception& e) {
        std::printf("FAIL original components: %s\n",e.what()); return false;
    }
}
} // namespace bp::test
