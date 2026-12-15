// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_receiver_test.hpp"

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

struct ToastReceiver : FrameReceiver {
    bool capture(HWND client,bool top) {
        const auto layer=toastWindow(client,top);
        return layer && !GetPropW(layer,compat::panel::display::layerKey) && FrameReceiver::capture(client,layer);
    }
};

// Independent documents, one client. Use the actual Windows layer bounds and
// the shared frame receiver so the fallback and attached paths must agree.
inline bool stackedToasts(HWND client,const fs::path& root) {
    const auto fail=[](const char* stage) {
        std::printf("FAIL shared toast layout %s\n",stage);
        return false;
    };
    RECT original{};
    if (!GetWindowRect(client,&original)) return false;
    struct Restore {
        HWND client;
        RECT frame;
        ~Restore() {
            SetWindowPos(client,nullptr,frame.left,frame.top,frame.right-frame.left,frame.bottom-frame.top,
                         SWP_NOACTIVATE|SWP_NOZORDER);
        }
    } restore{client,original};
    FrameReceiver feedback;
    if (!feedback.listen(client)) return fail("receiver");
    const auto file=root/L"ToastStacks.plugin.js";
    std::ofstream(file)<<R"JS(
        /** @name ToastStacks */
        module.exports={start(){
            BdApi.UI.showToast("Above",{position:"top",timeout:30000});
            BdApi.UI.showToast("Below",{timeout:30000});
        }};
    )JS";
    compat::JsCompatRuntime a(client,{},file),b(client,{},file);
    const auto open=[&](auto& worker,const char* css) {
        worker.enableNativePanel();
        if (!worker.start() || !worker.invokeLifecycle("start")) return false;
        worker.setPanelCss(css);
        worker.tick();
        return true;
    };
    const auto layers=[&] {
        struct Items { HWND client; std::vector<HWND> windows; } items{client,{}};
        EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM data)->BOOL {
            auto& list=*reinterpret_cast<Items*>(data);
            if (IsWindowVisible(w) && GetPropW(w,L"BetterPhoenix.ToastClient")==list.client)
                list.windows.push_back(w);
            return TRUE;
        },reinterpret_cast<LPARAM>(&items));
        std::sort(items.windows.begin(),items.windows.end(),[](HWND x,HWND y) {
            RECT one{},two{};
            GetWindowRect(x,&one);
            GetWindowRect(y,&two);
            return one.top<two.top;
        });
        return items.windows;
    };
    const auto aligned=[&](std::initializer_list<std::pair<int,int>> expected) {
        auto group=layers();
        RECT area{};
        POINT origin{};
        if (group.size()!=expected.size() || !GetClientRect(client,&area) || !ClientToScreen(client,&origin)) return false;
        size_t i{};
        for (const auto& [y,h]:expected) {
            const auto w=group[i++];
            RECT box{};
            constexpr auto required=WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_LAYERED;
            if (!GetWindowRect(w,&box) || (GetWindowLongPtrW(w,GWL_EXSTYLE)&required)!=required ||
                GetPropW(w,L"BetterPhoenix.LayerClient") || box.left+box.right!=2*origin.x+area.right ||
                box.top-origin.y!=y || box.bottom-box.top!=h) return false;
        }
        return true;
    };
    const auto resize=[&](int h) {
        if (!SetWindowPos(client,nullptr,original.left+19,original.top-7,800,h,SWP_NOACTIVATE|SWP_NOZORDER)) return false;
        a.tick();
        b.tick();
        return true;
    };
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!open(a,".bd-toast{height:56px}") || !aligned({{40,56},{504,56}})) return fail("first");
    if (!open(b,".bd-toast{height:64px}") || !aligned({{40,56},{106,64},{430,64},{504,56}}))
        return fail("second");
    const auto all=layers();
    if (!feedback.capture(client,all[1])) return fail("initial frame");
    // Reposition just the client. No need to publish another bitmap.
    if (!resize(600) || !aligned({{40,56},{106,64},{430,64},{504,56}})) return fail("move");
    compat::panel::VisualFrame compare{};
    if (feedback.reader->receive(compare)!=compat::panel::FrameExchange::Result::empty)
        return fail("idle upload");
    // Only three stacks fit. A queued stack must not cover the other edge.
    if (!resize(280) || !aligned({{40,56},{110,64},{184,56}})) return fail("opposite edge");
    if (!resize(600) || !aligned({{40,56},{106,64},{430,64},{504,56}})) return fail("restore");
    a.setPanelCss(".bd-toast{height:72px}");
    a.tick();
    b.tick();
    if (!aligned({{40,72},{122,64},{414,64},{488,72}}) || !feedback.capture(client,all[1]))
        return fail("resize first");
    a.stop();
    b.tick();
    if (!aligned({{40,64},{496,64}}) || !feedback.capture(client,all[1])) return fail("retire");
    b.stop();
    if (!layers().empty() || !feedback.reader->closed()) return fail("cleanup");
    std::puts("PASS independent toast workers reserve and reclaim both edges, fit, movement, frames and teardown");
    return true;
}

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
