// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// The manager installs the original repository entry. Only this disposable
// test worker supplies a composer. No Discord messages are read or sent.
inline bool originalChatButton(HWND client) {
    const auto root = fs::current_path();
    const auto plugin = root/L"data/plugins/vc-SilentMessageToggle.vencord.js";
    if (!root.filename().wstring().starts_with(L"portable-") ||
        !fs::is_regular_file(root/L"portable.flag") || !fs::is_regular_file(plugin)) return false;
    {
        compat::JsCompatRuntime inactive(client,{},plugin);
        if (!inactive.start() || inactive.invokeLifecycle("start") ||
            inactive.lastError().find(L"composer")==std::wstring::npos) {
            std::printf("FAIL disconnected composer %ls %ls\n",inactive.error().c_str(),inactive.lastError().c_str());
            return false;
        }
    }
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int cycle=0;cycle<2;++cycle) {
        compat::JsCompatRuntime runtime(client,{},plugin);
        runtime.enableNativePanel();
        if (!runtime.start()) { std::printf("FAIL button load %ls\n",runtime.error().c_str()); return false; }
        if (runtime.debugRun(R"JS(
            globalThis.testChat = { channel: {id:"local"}, type: {analyticsName:"normal"}, isEmpty:false, disabled:false };
            globalThis.BetterPhoenixComposer = {
                settings: {uiElements:{chatBarButtons:{}}},
                bindMessageEvents(events) {
                    this.events = events;
                    return () => delete this.events;
                },
                bindChatBar(render) {
                    this.render = render;
                    render(testChat, ["native"]);
                    return () => delete this.render;
                }
            };
            globalThis.localSubmit = text => {
                const message = {content:text};
                globalThis.result = "pending";
                BetterPhoenixComposer.events.beforeSend(testChat.channel.id,message,{},{}).then(cancelled => {
                    globalThis.result = cancelled ? "cancelled" : message.content;
                });
            };
            true
        )JS")!="true" || !runtime.invokeLifecycle("start")) {
            std::printf("FAIL chat bar start %ls\n",runtime.lastError().c_str()); return false;
        }
        runtime.tick();
        const auto label=[&]{return runtime.debugRun("document.querySelector('.bp-input-button')?.props['aria-label']");};
        const auto submit=[&](const char* source){
            runtime.debugRun(source);
            runtime.tick();
            return runtime.debugRun("result");
        };
        const auto panel=runtime.keyboardPanel();
        std::vector<uint8_t> pixels;
        int w{},h{};
        if (!panel || label()!="Enable Silent Message" || !runtime.paintCompositorSurface(pixels,w,h) ||
            w!=320 || h!=32 || std::none_of(pixels.begin(),pixels.end(),[](uint8_t b){return b!=0;})) {
            std::printf("FAIL original chat bar panel=%d label=%s size=%dx%d %ls\n",
                        !!panel,label().c_str(),w,h,runtime.lastError().c_str()); return false;
        }
        const auto redPixels=[](const std::vector<uint8_t>& bytes) {
            int count=0;
            for (size_t i=0;i+3<bytes.size();i+=4)
                if (bytes[i+2]>170 && bytes[i+1]<95 && bytes[i]<95) ++count;
            return count;
        };
        std::vector<uint8_t> on;
        if (redPixels(pixels)<8) { std::printf("FAIL colored SVG pixels %d\n",redPixels(pixels)); return false; }
        if (submit("localSubmit('plain')")!="plain" || !clickPanel(runtime,client,16,16) ||
            label()!="Disable Silent Message" || !runtime.paintCompositorSurface(on,w,h) || on==pixels ||
            redPixels(on)!=0 || submit("localSubmit('one\\ntwo')")!="@silent one\ntwo" ||
            label()!="Enable Silent Message" || submit("localSubmit('next')")!="next") {
            std::printf("FAIL chat click/submit label=%s result=%s\n",label().c_str(),runtime.debugRun("result").c_str());
            return false;
        }
        SendMessageW(panel,WM_SETFOCUS,0,0);
        SendMessageW(panel,WM_KEYDOWN,VK_TAB,0);
        SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
        runtime.tick();
        if (label()!="Disable Silent Message" || submit("localSubmit('@silent once')")!="@silent once") {
            std::printf("FAIL chat keyboard label=%s\n",label().c_str()); return false;
        }
        runtime.debugRun("BetterPhoenixComposer.render({...testChat,disabled:true},['native'])");
        runtime.tick();
        if (runtime.debugRun("!!document.querySelector('.bp-input-button')")!="false") return false;
        runtime.debugRun("BetterPhoenixComposer.render(testChat,['native'])");
        runtime.tick();
        if (label()!="Enable Silent Message" || !runtime.invokeLifecycle("stop") ||
            runtime.debugRun("!BetterPhoenixComposer.render && !BetterPhoenixComposer.events && !document.body.firstChild && !document.head.firstChild && VencordHost.chatButtons.ChatBarButtonMap.size===0")!="true") {
            std::puts("FAIL chat teardown"); return false;
        }
        runtime.stop();
    }
    std::puts("PASS original chat button native input keyboard multiline submit disabled cleanup reload");
    return true;
}
} // namespace bp::test
