// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "visual_endpoint.hpp"

namespace bp::test {
inline HWND toastWindow(HWND client, bool top) {
    struct Match { HWND client; const wchar_t* name; HWND found; };
    Match match{client,top ? L"BetterPhoenix.Toast.Top" : L"BetterPhoenix.Toast.Bottom",nullptr};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND window, LPARAM data)->BOOL {
        auto& target=*reinterpret_cast<Match*>(data);
        if (!IsWindowVisible(window) || GetPropW(window,L"BetterPhoenix.ToastClient")!=target.client) return TRUE;
        wchar_t title[64]{};
        if (GetWindowTextW(window,title,64) && wcscmp(title,target.name)==0) {
            target.found=window;
            return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&match));
    return match.found;
}

inline int toastHeight(HWND client, bool top) {
    const auto window=toastWindow(client,top);
    if (!window) return 0;
    RECT box{}, bounds{};
    POINT origin{};
    constexpr auto required=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE;
    if (!ClientToScreen(client,&origin) || !GetClientRect(client,&bounds) || !GetWindowRect(window,&box) ||
        GetPropW(window,L"BetterPhoenix.LayerClient") || (GetWindowLongPtrW(window,GWL_EXSTYLE)&required)!=required ||
        box.left+box.right!=2*origin.x+bounds.right ||
        (top ? box.top!=origin.y+40 : box.bottom!=origin.y+bounds.bottom-40)) return -1;
    return box.bottom-box.top;
}

// Exercise the actual plugin renderer with a local receiver. The independent
// two-process composition test verifies presentation, stacking and fallback.
struct ToastReceiver {
    compat::panel::display::Handle discover,changed,mapping;
    std::unique_ptr<compat::panel::FrameExchange> reader;

    bool listen(HWND client) {
        const auto base=compat::panel::display::endpoint(client);
        discover.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".discover").c_str()));
        changed.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".frame").c_str()));
        return discover && changed;
    }
    bool capture(HWND client,bool top) {
        using namespace compat::panel;
        const auto layer=toastWindow(client,top);
        if (!layer || GetPropW(layer,display::layerKey)) return false;
        const auto tag=reinterpret_cast<UINT_PTR>(GetPropW(layer,display::linkKey));
        if (!tag) return false;
        const auto name=display::address(client,layer,GetCurrentProcessId(),tag);
        reader.reset();
        mapping.reset(OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name.c_str()));
        if (!mapping) return false;
        reader=std::make_unique<FrameExchange>(mapping.value,changed.value,display::capacity(unsigned(tag&3)),false);
        VisualFrame frame{};
        RECT box{};
        POINT origin{};
        if (reader->receive(frame)!=FrameExchange::Result::ready || !frame.pixels ||
            !GetWindowRect(layer,&box) || !ClientToScreen(client,&origin) ||
            frame.info.x!=box.left-origin.x || frame.info.y!=box.top-origin.y ||
            frame.info.width!=unsigned(box.right-box.left) || frame.info.height!=unsigned(box.bottom-box.top)) return false;
        const auto pixels=static_cast<const BYTE*>(frame.pixels);
        for (size_t i=3;i<frame.bytes();i+=4) if (pixels[i]) return true;
        return false;
    }
};

inline bool betterDiscordToasts(HWND client, const fs::path& root) {
    ToastReceiver feedback;
    if (!feedback.listen(client)) return false;
    const auto file=root/L"Feedback.plugin.js";
    std::ofstream(file)<<R"JS(
        /** @name Feedback */
        module.exports={start() {
            const api=new BdApi("Feedback");
            const button=document.createElement("button");
            button.textContent="Test";
            button.style={height:"42px",background:"#050608"};
            button.addEventListener("click",()=>{ globalThis.clicked=true; });
            document.body.append(button);
            api.UI.showToast("Saved",{type:"success",timeout:5000});
            BdApi.UI.showToast("Warning",{icon:false,type:"warning",timeout:400});
        }};
    )JS";
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL toast load %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.tick();
    const auto panel=runtime.keyboardPanel();
    const int both=toastHeight(client,false);
    if (both<80 || !panel || runtime.takeNotice()!=L"Warning" || !clickPanel(runtime,client,12,12) ||
        runtime.debugRun("globalThis.clicked")!="true" || !pumpPanel(runtime,550)) {
        std::printf("FAIL toast stack or click height=%d panel=%d %ls\n",both,!!panel,runtime.lastError().c_str());
        return false;
    }
    runtime.tick();
    const auto single=toastHeight(client,false);
    runtime.setPanelCss(".bd-toast.toast-success{height:63px}");
    runtime.tick();
    if (single<30 || single>=both || toastHeight(client,false)!=63 || runtime.keyboardPanel()!=panel) {
        std::printf("FAIL toast expiry or CSS height=%d styled=%d\n",single,toastHeight(client,false));
        return false;
    }
    if (!feedback.capture(client,false)) { std::puts("FAIL initial toast frame"); return false; }
    compat::panel::VisualFrame unchanged{};
    runtime.tick();
    if (feedback.reader->receive(unchanged)!=compat::panel::FrameExchange::Result::empty) {
        std::puts("FAIL toast republished on idle tick"); return false;
    }
    ShowWindow(client,SW_HIDE);
    runtime.tick();
    if (toastWindow(client,false) || !feedback.reader->closed()) {
        std::puts("FAIL toast connection survived hide"); return false;
    }
    ShowWindow(client,SW_SHOWNOACTIVATE);
    runtime.tick();
    const auto window=toastWindow(client,false);
    if (!feedback.capture(client,false)) { std::puts("FAIL toast frame after restore"); return false; }
    runtime.stop();
    if (!window || IsWindow(window) || !feedback.reader->closed()) {
        std::puts("FAIL toast window or connection survived worker stop"); return false;
    }
    std::puts("PASS BetterDiscord passive toast pixels, client coordinates, idle suppression and hide");
    std::puts("PASS BetterDiscord static and bound toast stacks, Quick CSS, panel input, hide and cleanup");
    return true;
}

inline bool originalFeedback(HWND client, const fs::path& root, const std::string& script) {
    ToastReceiver feedback;
    if (!feedback.listen(client)) return false;
    const auto file=root/L"feedback.vencord.js";
    std::ofstream(file,std::ios::binary)<<script;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL upstream toast load %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.tick();
    const auto bottom=toastWindow(client,false);
    if (!bottom || runtime.takeNotice()!=L"Can't copy empty message." || toastHeight(client,false)<30 ||
        toastWindow(client,true) || runtime.keyboardPanel()) {
        std::printf("FAIL original toast %ls\n",runtime.lastError().c_str());
        return false;
    }
    runtime.setPanelCss(".bd-toast.toast-error{height:57px}");
    runtime.debugRun("topFeedback()");
    runtime.tick();
    if (toastHeight(client,true)<30 || toastHeight(client,false)!=57 || runtime.takeNotice()!=L"Ready" ||
        !feedback.capture(client,true) || !pumpPanel(runtime,450)) {
        std::printf("FAIL edge stacks top=%d bottom=%d %ls\n",toastHeight(client,true),toastHeight(client,false),
            runtime.lastError().c_str());
        return false;
    }
    runtime.tick();
    if (toastWindow(client,true) || !feedback.reader->closed() || toastWindow(client,false)!=bottom) return false;

    // Exercise the same upstream SVG through the main surface for pixel
    // readback. A solid disk must not pass if the even-odd hands disappeared.
    runtime.debugRun("renderPaths()");
    runtime.tick();
    std::vector<uint8_t> pixels;
    int w{}, h{};
    if (!runtime.paintCompositorSurface(pixels,w,h) || w<72 || h<24) return false;
    const auto alpha=[&](int x,int y){return pixels[4*(y*w+x)+3];};
    if (alpha(5,12)<220 || alpha(12,7)>80 || alpha(0,0)>10 ||
        alpha(31,10)<220 || alpha(41,10)>10 || alpha(41,20)<220 || alpha(58,10)>10) {
        std::printf("FAIL native SVG arc, fill or curve: %u %u %u %u %u %u %u\n",
            alpha(5,12),alpha(12,7),alpha(0,0),alpha(31,10),alpha(41,10),alpha(41,20),alpha(58,10));
        return false;
    }
    runtime.stop();
    if (IsWindow(bottom)) return false;
    std::puts("PASS original ViewRaw empty message toast, edge placement, icon, CSS, expiry and teardown");
    return true;
}
} // namespace bp::test
