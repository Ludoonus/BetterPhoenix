// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <chrono>

namespace bp::test {
// Verify the worker's actual bitmap, hit testing and native window dimensions.
inline bool noticeFrame(compat::JsCompatRuntime& runtime, HWND client, COLORREF expected) {
    runtime.tick();
    RECT bounds{}, layer{};
    POINT origin{};
    std::vector<uint8_t> pixels;
    int w{},h{};
    if (!GetClientRect(client,&bounds) || !ClientToScreen(client,&origin) ||
        !GetWindowRect(runtime.keyboardPanel(),&layer) || layer.left!=origin.x || layer.top!=origin.y+36 ||
        !runtime.paintCompositorSurface(pixels,w,h) || w!=bounds.right || h!=36 || layer.right-layer.left!=w) {
        std::printf("FAIL notice geometry %dx%d at %ld,%ld: %ls\n",w,h,layer.left,layer.top,runtime.lastError().c_str());
        return false;
    }
    const size_t sample=4*(2*w+8);
    return pixels[sample]==GetBValue(expected) && pixels[sample+1]==GetGValue(expected) &&
        pixels[sample+2]==GetRValue(expected) && pixels[sample+3]==255;
}

inline bool betterDiscordNotices(HWND client, const fs::path& workspace) {
    const auto source=workspace/L"NoticeActions.plugin.js";
    std::ofstream(source) << R"JS(
        /** @name NoticeActions */
        module.exports = {
            start() {
                const api = new BdApi("NoticeActions");
                globalThis.actions = [];
                let retired=0;
                const n=api.UI.showNotification({id:"one",title:"Ready",content:"Now",duration:0,onClose(){retired++;}});
                if (!n.isVisible() || !document.querySelector(".bd-notification")) throw Error("Notification not mounted");
                const m=BdApi.UI.showNotification({id:"one",title:"Replace",content:"Updated",duration:0});
                if (retired!==1 || n.isVisible() || !m.isVisible() ||
                    !document.querySelector(".bd-notification-content").textContent.includes("Updated"))
                    throw Error("Notification replacement");
                n.close();
                m.close();
                m.close();
                if (retired!==1 || m.isVisible() || document.querySelector(".bd-notification"))
                    throw Error("Notification cleanup");
                let rejected=false;
                try { api.UI.showInviteModal("https://example.com/invite/123"); } catch { rejected=true; }
                if (!rejected) throw Error("Unexpected invite destination");
                globalThis.closeFirst = api.UI.showNotice("Unsaved changes", {
                    type: "warning",
                    buttons: [null, {}, {label:"Save", onClick(close) { actions.push("saved"); close(true); }}],
                    onClose() { actions.push("closed"); }
                });
            },
            stop() { closeFirst(true); }
        };
    )JS";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.enableNativePanel();
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL notice activation: %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    const auto fail=[&](const char* test) {
        const auto message=runtime.lastError();
        const auto actions=runtime.debugRun("actions.join()");
        std::printf("FAIL notice %s visible=%d actions=%s error=%ls\n",test,int(runtime.overlayVisible()),
            actions.c_str(),message.c_str());
        return false;
    };
    if (!noticeFrame(runtime,client,RGB(250,168,26))) return fail("warning pixels");
    if (runtime.debugRun("document.querySelector('.bd-notice-content')?.textContent")!="Unsaved changes") return fail("warning text");
    if (!clickPanel(runtime,client,720,18)) return fail("save hit");
    if (runtime.debugRun("actions.join()")!="saved,closed" || runtime.overlayVisible()) return fail("save action");
    const auto start=std::chrono::steady_clock::now();
    runtime.debugRun("closeFirst(true); BdApi.UI.showNotice('Ready',{type:'success',timeout:120,onClose(){actions.push('expired')}})");
    if (!noticeFrame(runtime,client,RGB(59,165,93))) return fail("success pixels");
    // The 300 ms removal timer starts inside the 120 ms expiry callback.
    // Windows can coalesce or delay the worker tick that runs either one.
    // Require an actual dismissal and preserve the minimum lifetime.
    while (runtime.overlayVisible() && std::chrono::steady_clock::now()-start<std::chrono::seconds(2)) {
        if (!pumpPanel(runtime,25)) return fail("worker pump");
    }
    if (std::chrono::steady_clock::now()-start<std::chrono::milliseconds(420))
        return fail("premature removal");
    if (runtime.debugRun("actions.join()")!="saved,closed,expired" || runtime.overlayVisible() ||
        runtime.debugRun("!document.body.firstChild && (document.head.childNodes.length===1 && document.head.firstChild.tagName==='LINK')")!="true") return fail("timeout");
    runtime.debugRun("BdApi.UI.showNotice('Close',{type:'error',onClose(){actions.push('dismissed')}})");
    if (!noticeFrame(runtime,client,RGB(237,66,69))) return fail("error pixels");
    if (!clickPanel(runtime,client,780,18)) return fail("close hit");
    if (runtime.debugRun("actions.at(-1)")!="dismissed") return fail("close action");
    runtime.stop();
    if (runtime.overlayVisible()) return false;
    std::puts("PASS BetterDiscord notice pixels native action close timeout idempotence and shutdown");
    return true;
}

inline bool originalNotices(HWND client, const fs::path& root, const std::string& script) {
    if (script.find("@api/Notices.tsx")==std::string::npos || script.find("@utils/react.tsx")==std::string::npos)
        return false;
    const auto file=root/L"notice.vencord.js";
    std::ofstream(file,std::ios::binary)<<script;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL notice API start: %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    if (!noticeFrame(runtime,client,RGB(250,168,26)) ||
        runtime.debugRun("noticeState()")!="First:1:0" || !clickPanel(runtime,client,750,18) ||
        runtime.debugRun("noticeState()")!="Second:0:1" || !noticeFrame(runtime,client,RGB(237,66,69))) {
        std::printf("FAIL notice action: %s %ls\n",runtime.debugRun("noticeState()").c_str(),runtime.lastError().c_str());
        return false;
    }
    auto panel=runtime.keyboardPanel();
    SendMessageW(panel,WM_SETFOCUS,0,0);
    SendMessageW(panel,WM_KEYDOWN,VK_TAB,0);
    SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
    runtime.tick();
    if (runtime.debugRun("noticeState()")!="empty:0:1" || runtime.overlayVisible()) return false;
    runtime.debugRun("checkReturn()");
    if (!noticeFrame(runtime,client,RGB(60,69,165)) ||
        runtime.debugRun("noticeState().startsWith('Welcome back!') && noticeState().endsWith(':0:1')")!="true" ||
        runtime.debugRun("document.querySelector('.bp-notice-action')?.textContent")!="Exit idle" ||
        !clickPanel(runtime,client,750,18) || runtime.debugRun("JSON.stringify(idleActions)")!="[false]" ||
        runtime.overlayVisible()) {
        std::printf("FAIL unmodified idle callback: %s %ls\n",runtime.debugRun("noticeState()").c_str(),runtime.lastError().c_str());
        return false;
    }
    std::puts("PASS original CustomIdle handler deduplication action and worker-local event");
    runtime.debugRun("showAgain()");
    if (!noticeFrame(runtime,client,RGB(250,168,26)) || !runtime.invokeLifecycle("stop") ||
        runtime.debugRun("!document.body.firstChild && document.head.childNodes.length===0")!="true") return false;
    runtime.stop();
    std::puts("PASS original Vencord Notices queue UUID callback dismissal keyboard and cleanup");
    return true;
}
} // namespace bp::test
