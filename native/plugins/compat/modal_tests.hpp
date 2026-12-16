// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_receiver_test.hpp"
#include "../../visible_order.hpp"
#include <cstring>
#include <objbase.h>
#include <dwmapi.h>
#include <gdiplus.h>

namespace bp::test {
inline HWND dialogImage(HWND input) {
    struct Match { HWND panel,bitmap; } search{input,nullptr};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM lp)->BOOL {
        auto& match=*reinterpret_cast<Match*>(lp);
        if (GetWindow(w,GW_OWNER)!=match.panel || !GetPropW(w,compat::panel::display::dialogKey)) return TRUE;
        match.bitmap=w;
        return FALSE;
    },reinterpret_cast<LPARAM>(&search));
    return search.bitmap;
}
inline HWND dialogShade(HWND client) {
    struct Find { HWND owner, found; } state{client,nullptr};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND w, LPARAM data)->BOOL {
        auto& s=*reinterpret_cast<Find*>(data);
        if (GetPropW(w,L"BetterPhoenix.DialogClient")!=s.owner || !IsWindowVisible(w)) return TRUE;
        s.found=w;
        return FALSE;
    },reinterpret_cast<LPARAM>(&state));
    return state.found;
}
inline bool centeredDialog(compat::JsCompatRuntime& runtime, HWND client, int width, RECT& size) {
    runtime.tick();
    auto panel=runtime.keyboardPanel(), shade=dialogShade(client);
    RECT view{}, background{}, screen{};
    POINT origin{};
    if (!panel || !shade || !GetWindowRect(panel,&screen) || !GetClientRect(panel,&size) ||
        !GetWindowRect(shade,&background) || !GetClientRect(client,&view) || !ClientToScreen(client,&origin) ||
        size.right!=width || size.bottom<=60 || size.bottom>view.bottom-32 ||
        screen.left!=origin.x+(view.right-size.right)/2 || screen.top!=origin.y+(view.bottom-size.bottom)/2 ||
        background.left!=origin.x || background.top!=origin.y ||
        background.right-origin.x!=view.right || background.bottom-origin.y!=view.bottom ||
        !window_order::directlyBehind(panel,shade)) {
        const auto neighbor=GetWindow(panel,GW_HWNDNEXT);
        DWORD nearPid{};
        const auto tid=GetWindowThreadProcessId(neighbor,&nearPid);
        std::printf("ERROR offsets dx=%ld dy=%ld backdrop=%ld,%ld,%ld,%ld adjacent=%d sameThread=%d sameProcess=%d visible=%d\n",
            screen.left-(origin.x+(view.right-size.right)/2),screen.top-(origin.y+(view.bottom-size.bottom)/2),
            background.left-origin.x,background.top-origin.y,background.right-origin.x-view.right,background.bottom-origin.y-view.bottom,
            int(neighbor==shade),int(tid==GetCurrentThreadId()),int(nearPid==GetCurrentProcessId()),int(IsWindowVisible(neighbor)));
        std::printf("FAIL dialog panel=%d shade=%d size=%ldx%ld expected=%d %ls\n",
            !!panel,!!shade,size.right,size.bottom,width,runtime.lastError().c_str());
        return false;
    }
    return true;
}
inline bool saveFramePng(std::vector<uint8_t>& pixels,int width,int height,const fs::path& frame) {
    if (width<=0 || height<=0 || pixels.size()!=static_cast<size_t>(width)*height*4) return false;
    CLSID encoder{};
    Gdiplus::Bitmap image(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
    return !fs::exists(frame) && SUCCEEDED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder)) &&
        image.Save(frame.c_str(),&encoder,nullptr)==Gdiplus::Ok;
}
// Capture a worker's test-owned dialog surface. No desktop pixels are read.
inline bool saveDialog(compat::JsCompatRuntime& runtime, RECT r, const fs::path& frame) {
    std::vector<uint8_t> pixels;
    int width{},height{};
    return runtime.paintCompositorSurface(pixels,width,height) && width==r.right && height==r.bottom &&
           saveFramePng(pixels,width,height,frame);
}
inline void dialogKey(compat::JsCompatRuntime& runtime, WPARAM key) {
    const auto panel=runtime.keyboardPanel();
    if (!panel) return;
    SendMessageW(panel,WM_SETFOCUS,0,0);
    SendMessageW(panel,WM_KEYDOWN,key,0);
    runtime.tick();
}

inline bool betterDiscordDialogs(HWND client, const fs::path& workspace) {
    const auto source=workspace/L"Dialogs.plugin.js";
    std::ofstream(source) << R"JS(
        /** @name Dialogs */
        module.exports = class {
            start() {
                const api = new BdApi("Dialogs"), React = api.React;
                globalThis.events = [];
                globalThis.openTest = (content, size) => api.UI.showConfirmationModal("Continue?", content, {
                    key:"question", size, danger:true, confirmText:"Apply",
                    onCancel: () => events.push("cancel"), onClose: () => events.push("close"),
                    onConfirm: () => events.push("confirm")
                });
                function Child() {
                    const [count, set] = React.useState(0);
                    return React.createElement("button", {id:"child", onClick() {
                        set(n => n + 1);
                        BdApi.alert("Details", "A second dialog");
                    }}, "Details " + count);
                }
                if (openTest(["First row", React.createElement(Child)]) !== "question" ||
                    openTest("Duplicate") !== "question") throw Error("Key mismatch");
            }
            stop() {}
        };
    )JS";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.enableNativePanel();
    UINT dpi=96;
    runtime.setPanelDpiResolver([&](HWND){ return dpi; });
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL BD dialog activation %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    RECT r{};
    const auto state=[&](const char* step) {
        std::printf("FAIL %s %s %ls\n",step,runtime.debugRun(R"JS(JSON.stringify([
            events,document.bpDialog?.dialogId,document.querySelector("#child")?.textContent,
            document.activeElement?.textContent,document.body.childNodes.length]))JS").c_str(),runtime.lastError().c_str());
        return false;
    };
    // A second worker already has a surface above this same client.
    HWND peer=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"Static",L"",WS_POPUP,
        -30000,-30000,50,50,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    // A newly created tool window may already be immediately above the
    // client. Inserting a window after itself can succeed without showing it.
    const auto predecessor=GetWindow(client,GW_HWNDPREV);
    const bool inPlace=peer && predecessor==peer;
    const HWND peerAfter=inPlace || !predecessor || (GetWindowLongPtrW(predecessor,GWL_EXSTYLE)&WS_EX_TOPMOST)
        ? HWND_TOP : predecessor;
    const UINT peerFlags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW|(inPlace?SWP_NOZORDER:0u);
    if (!peer || !SetPropW(peer,L"BetterPhoenix.ToastClient",client) ||
        !SetWindowPos(peer,peerAfter,0,0,0,0,peerFlags) || !IsWindowVisible(peer) ||
        !window_order::directlyBehind(peer,client)) {
        if (peer) DestroyWindow(peer);
        return state("visible sibling setup");
    }
    const bool stacked=centeredDialog(runtime,client,440,r) && window_order::directlyBehind(dialogShade(client),peer);
    RemovePropW(peer,L"BetterPhoenix.ToastClient");
    DestroyWindow(peer);
    {
        if (!stacked) return state("modal above peer");
        const auto panel=runtime.keyboardPanel(), shade=dialogShade(client);
        // Put a real hidden tool window in the gap. Making the very same
        // window visible must invalidate the order, then hiding it recovers.
        const auto gap=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"Static",L"",WS_POPUP,
            -30000,-30000,40,40,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        const auto place=[&](UINT flags) {
            return gap && SetWindowPos(gap,panel,0,0,0,0,
                SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|flags);
        };
        const bool checked=panel && shade && place(SWP_HIDEWINDOW) &&
            GetWindow(panel,GW_HWNDNEXT)==gap && window_order::directlyBehind(panel,shade) &&
            place(SWP_SHOWWINDOW) && window_order::directlyBehind(panel,gap) &&
            !window_order::directlyBehind(panel,shade) && place(SWP_HIDEWINDOW) &&
            window_order::directlyBehind(panel,shade) && !window_order::directlyBehind(panel,gap);
        if (gap) DestroyWindow(gap);
        if (!checked) return state("hidden and visible neighbor");
        std::puts("PASS dialog order ignores a hidden neighbor and rejects a visible neighbor");
    }
    if (runtime.debugRun("document.body.childNodes.length===1 && document.querySelector('#child').textContent==='Details 0'")!="true")
        return state("initial dialog");
    dialogKey(runtime,VK_TAB);
    dialogKey(runtime,VK_RETURN);
    if (!centeredDialog(runtime,client,440,r) ||
        runtime.debugRun("document.body.childNodes.length===2 && document.bpDialog.querySelector('.bp-dialog-title').textContent==='Details'")!="true")
        return state("nested alert");
    dialogKey(runtime,VK_ESCAPE);
    if (!centeredDialog(runtime,client,440,r) ||
        runtime.debugRun("!events.length && document.activeElement===document.querySelector('#child') && document.activeElement.textContent==='Details 1'")!="true" ||
        !clickPanel(runtime,client,340,r.bottom-32) || runtime.debugRun("events.join()")!="confirm,close" ||
        runtime.overlayVisible() || dialogShade(client)) return state("nested state or confirmation");

    dpi=144;
    runtime.debugRun("openTest('Use Escape')");
    if (!centeredDialog(runtime,client,660,r)) return false;
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.debugRun("events.join()")!="confirm,close,cancel,close" || dialogShade(client))
        return state("escape");
    dpi=96;
    runtime.debugRun("openTest('Use the background')");
    if (!centeredDialog(runtime,client,440,r)) return false;
    HWND shade=dialogShade(client);
    SendMessageW(shade,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5));
    SendMessageW(shade,WM_LBUTTONUP,0,MAKELPARAM(5,5));
    runtime.tick();
    if (runtime.debugRun("events.join()")!="confirm,close,cancel,close,cancel,close" ||
        IsWindow(shade) || runtime.overlayVisible()) return state("backdrop");
    runtime.debugRun(R"JS(openTest("Long line\n".repeat(65),"xl"))JS");
    if (!centeredDialog(runtime,client,768,r) || r.bottom!=568) return state("scroll bounds");
    HWND panel=runtime.keyboardPanel();
    if (!panel) return false;
    std::vector<uint8_t> before,after;
    int w=0,h=0;
    if (!runtime.paintCompositorSurface(before,w,h)) return false;
    SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
    runtime.tick();
    if (!runtime.paintCompositorSurface(after,w,h) || before==after) return state("scroll wheel");
    SendMessageW(panel,WM_SETFOCUS,0,0);
    SendMessageW(panel,WM_KEYDOWN,VK_NEXT,0);
    SendMessageW(panel,WM_KEYDOWN,VK_NEXT,0);
    runtime.tick();
    SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
    runtime.tick();
    if (!dialogShade(client) || runtime.debugRun("events.length")!="6") return state("hidden action");
    SendMessageW(panel,WM_KEYDOWN,VK_NEXT,0);
    SendMessageW(panel,WM_KEYDOWN,VK_NEXT,0);
    runtime.tick();
    if (!clickPanel(runtime,client,550,r.bottom-32) || runtime.debugRun("events.slice(-2).join()")!="confirm,close" ||
        dialogShade(client) || runtime.overlayVisible()) return state("scroll action");

    // Start a renderer only after verifying the standalone desktop path.
    FrameReceiver frames;
    if (!frames.listen(client)) return state("dialog listener");
    runtime.debugRun("openTest('Connected')");
    if (!centeredDialog(runtime,client,440,r)) return state("connected geometry");
    const auto input=runtime.keyboardPanel(), dimmer=dialogShade(client);
    const auto image=dialogImage(input);
    const auto visibleFallback=[&] {
        DWORD flags{};
        return image && SUCCEEDED(DwmGetWindowAttribute(image,DWMWA_CLOAKED,&flags,sizeof(flags))) &&
            !(flags&DWM_CLOAKED_APP) && IsWindowVisible(image);
    };
    if (!input || !dimmer || !visibleFallback() || GetPropW(image,compat::panel::display::layerKey) ||
        !(GetWindowLongPtrW(input,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP) ||
        !(GetWindowLongPtrW(dimmer,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP) ||
        !frames.capture(client,image,input)) return state("dialog frame or input");
    int wFrame{},hFrame{};
    std::vector<uint8_t> actual;
    if (!runtime.paintCompositorSurface(actual,wFrame,hFrame) ||
        actual.size()!=frames.frame.bytes() || std::memcmp(actual.data(),frames.frame.pixels,actual.size()))
        return state("dialog source pixels");
    frames.reader->acknowledge(GetTickCount64());
    runtime.tick();
    compat::panel::VisualFrame idle{};
    if (visibleFallback() || runtime.keyboardPanel()!=input || dialogShade(client)!=dimmer ||
        frames.reader->receive(idle)!=compat::panel::FrameExchange::Result::empty) return state("dialog handoff");
    runtime.debugRun("BdApi.alert('Nested','Keep the same input')");
    if (!centeredDialog(runtime,client,440,r) || runtime.keyboardPanel()!=input || dialogImage(input)!=image ||
        frames.reader->receive(idle)!=compat::panel::FrameExchange::Result::ready || !idle.pixels)
        return state("connected nested alert");
    dialogKey(runtime,VK_ESCAPE);
    if (!centeredDialog(runtime,client,440,r) || runtime.keyboardPanel()!=input ||
        runtime.debugRun("document.body.childNodes.length===1 && events.length===8")!="true")
        return state("connected nested escape");
    SendMessageW(dimmer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(4,4));
    frames.reader->acknowledge(0);
    runtime.tick();
    if (runtime.keyboardPanel()!=input || dialogShade(client)!=dimmer || !visibleFallback() ||
        !frames.reader->closed() || GetCapture()!=dimmer) return state("dialog disconnect and capture");
    SendMessageW(dimmer,WM_LBUTTONUP,0,MAKELPARAM(4,4));
    runtime.tick();
    if (runtime.overlayVisible() || IsWindow(image) || IsWindow(dimmer) || GetCapture()==dimmer ||
        runtime.debugRun("events.length===10 && events.slice(-2).join()==='cancel,close'")!="true")
        return state("connected backdrop dismissal");
    std::puts("PASS connected dialog exact pixels idle nested keys fallback capture and single dismissal");

    if (runtime.debugRun(R"JS((() => {
        const dialogs=BdApi.Webpack.getByKeys("openModal","closeModal","isModalOpen");
        const controls=BdApi.Webpack.getByKeys("Button","TextInput","Checkbox","Anchor");
        if (!dialogs?.ConfirmModal || !controls || controls.Button!==BdApi.Components.Button) return false;
        globalThis.checks=[];
        globalThis.openShared=()=>dialogs.openModal(props=>BdApi.React.createElement(dialogs.ConfirmModal,{
            ...props, header:"Check", confirmText:"Apply", onConfirm:()=>checks.push("confirm"),
            onCancel:()=>checks.push("cancel")
        },BdApi.React.createElement(controls.Text,null,"Pending changes")),{
            modalKey:"registry",onCloseCallback(){checks.push("close")}
        });
        globalThis.sharedActive=()=>dialogs.isModalOpen("registry");
        return openShared()==="registry" && openShared()==="registry" && sharedActive();
    })())JS")!="true" || !centeredDialog(runtime,client,440,r) ||
        runtime.debugRun("document.body.childNodes.length===1 && document.bpDialog.querySelector('.bp-dialog-title').textContent==='Check'")!="true" ||
        !clickPanel(runtime,client,340,r.bottom-32) || runtime.overlayVisible() || dialogShade(client) ||
        runtime.debugRun("!sharedActive() && checks.join()==='confirm,close' && openShared()==='registry'")!="true" ||
        !centeredDialog(runtime,client,440,r)) return state("shared dialog confirmation");
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.overlayVisible() || dialogShade(client) ||
        runtime.debugRun("!sharedActive() && checks.join()==='confirm,close,cancel,close'")!="true")
        return state("shared dialog cancellation");
    std::puts("PASS shared Webpack controls open, deduplicate, confirm and escape through native dialogs");

    // Wheel input arrives in screen pixels. A long list inside a short dialog
    // supplies its own bounds and scroll ref; the footer stays in place.
    for (const auto scale:{96u,144u}) {
        dpi=scale;
        const auto ready=runtime.debugRun(R"JS((() => {
            const list=BdApi.Webpack.getByKeys("ScrollerThin","ScrollerAuto","ScrollerNone");
            const style=BdApi.Webpack.getByKeys("thin","scrollerBase","fade");
            if (!list || !style) return "modules";
            const h=BdApi.React.createElement;
            globalThis.scrollRef=BdApi.React.createRef();
            globalThis.scrollValues=[];
            globalThis.listClicks=[];
            const rows=Array.from({length:6},(_,i)=>h("button",{
                key:i,id:"row"+i,style:{display:"block",padding:0,margin:0,width:152,height:30,
                    backgroundColor:i%2 ? "#394456" : "#18386a",border:"none",boxSizing:"border-box"},
                onClick:()=>listClicks.push(i)
            },"Option "+i));
            openTest(h(list.ScrollerThin,{ref:scrollRef,onScroll:e=>scrollValues.push(e.currentTarget.scrollTop),
                style:{width:160,height:60,padding:0,border:"none",margin:0}},...rows));
            return "ready";
        })())JS");
        if (ready!="ready" || !centeredDialog(runtime,client,MulDiv(440,scale,96),r))
            return state("scroll module or dialog");
        const auto metrics=[&] {
            return runtime.debugRun(R"JS((() => {
                const api=scrollRef.current, node=api?.getScrollerNode(), s=api?.getScrollerState();
                if (!node || !s) return "ref";
                return [node.clientHeight,s.offsetHeight,s.scrollHeight,s.scrollTop,
                    node.getBoundingClientRect().y-document.getElementById("row0").getBoundingClientRect().y,
                    api.isScrolledToTop(),api.isScrolledToBottom(),scrollValues.join("/"),listClicks.join("/")].join(",");
            })())JS");
        };
        const auto expect=[&](const char* expected) {
            const auto actual=metrics();
            if (actual==expected) return true;
            std::printf("FAIL viewport dpi=%u expected=%s got=%s\n",scale,expected,actual.c_str());
            return false;
        };
        if (!expect("60,60,180,0,0,true,false,,")) return false;
        const auto position=runtime.debugRun(R"JS((() => {
            const box=scrollRef.current.getScrollerNode().getBoundingClientRect();
            return Math.floor(box.x+100)+","+Math.floor(box.y+24);
        })())JS");
        int x{},y{};
        if (sscanf_s(position.c_str(),"%d,%d",&x,&y)!=2) return state("scroll position");
        x=MulDiv(x,scale,96);
        y=MulDiv(y,scale,96);
        POINT cursor{x,y};
        const auto inputPanel=runtime.keyboardPanel();
        if (!ClientToScreen(inputPanel,&cursor)) return state("scroll screen");
        for (int i=0;i<2;++i)
            SendMessageW(inputPanel,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA/2),MAKELPARAM(cursor.x,cursor.y));
        runtime.tick();
        if (!expect("60,60,180,54,54,false,false,54,") ||
            !clickPanel(runtime,client,x,y) || !expect("60,60,180,54,54,false,false,54,2"))
            return false;
        runtime.debugRun("scrollRef.current.scrollToBottom();true");
        runtime.tick();
        if (!expect("60,60,180,120,120,false,true,54/120,2")) return false;
        runtime.debugRun("scrollRef.current.scrollIntoViewNode({node:document.getElementById('row1')});true");
        runtime.tick();
        if (!expect("60,60,180,30,30,false,false,54/120/30,2")) return false;
        runtime.debugRun("{const view=scrollRef.current.getScrollerNode();view.scrollTo({top:38});view.scrollBy(0,-60)}true");
        runtime.tick();
        if (!expect("60,60,180,0,0,true,false,54/120/30/0,2")) return false;
        dialogKey(runtime,VK_ESCAPE);
        if (runtime.debugRun("scrollRef.current===null")!="true" || dialogShade(client))
            return state("scroll ref teardown");
    }
    dpi=96;
    std::puts("PASS nested native list wheel, geometry, click, scroll ref, event delivery and release at 100% and 150%");

    runtime.debugRun("openTest('Stop without accepting'); BdApi.UI.alert('Nested','Stop both')");
    if (!centeredDialog(runtime,client,440,r)) return false;
    ShowWindow(client,SW_HIDE);
    runtime.tick();
    if (runtime.overlayVisible() || dialogShade(client)) return state("hidden");
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!centeredDialog(runtime,client,440,r) || !runtime.invokeLifecycle("stop") ||
        runtime.debugRun("!document.bpDialog && !document.body.firstChild && document.head.childNodes.length===0 && events.length===14 && events.slice(10).join()==='cancel,close,cancel,close'")!="true")
        return state("shutdown");
    runtime.stop();
    if (dialogShade(client) || panelFor(client)) return false;
    ShowWindow(client,SW_HIDE);
    std::puts("PASS BetterDiscord dialog React state nested alert key reuse 150% DPI scroll input dismiss shutdown");
    return true;
}

inline bool originalModalApi(HWND client, const fs::path& root, const std::string& script) {
    if (script.find("@utils/modal.tsx")==std::string::npos) {
        std::puts("FAIL expected the original modal utility"); return false;
    }
    const auto file=root/L"dialogs.vencord.js";
    std::ofstream(file,std::ios::binary)<<script;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL modal API start %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    const auto expect=[&](const char* code) {
        const auto result=runtime.debugRun(code);
        if (result=="true") return true;
        std::printf("FAIL modal API %.180s returned %.130s %ls\n",code,result.c_str(),runtime.lastError().c_str());
        return false;
    };
    RECT r{};
    if (!centeredDialog(runtime,client,440,r) ||
        !expect("dialogTest.renders===1 && document.querySelector('p').textContent==='Legacy body'")) return false;
    dialogKey(runtime,VK_ESCAPE);
    if (!expect("dialogTest.requests===1 && !dialogTest.closed && !!document.bpDialog") ||
        !clickPanel(runtime,client,220,r.bottom-24) ||
        !expect("dialogTest.actions===1 && dialogTest.closed===1 && !document.bpDialog")) return false;
    runtime.debugRun("dialogTest.open(); dialogTest.load()");
    if (!centeredDialog(runtime,client,720,r) ||
        !expect("document.bpDialog.querySelector('p').textContent==='New body' && document.body.childNodes.length===2"))
        return false;
    if (!expect("dialogTest.close(); dialogTest.close(); dialogTest.closed===2 && document.body.childNodes.length===1"))
        return false;
    runtime.debugRun("dialogTest.clear(); dialogTest.cancelLoad()");
    runtime.tick();
    if (runtime.overlayVisible() || dialogShade(client) ||
        !expect("dialogTest.closed===3 && !document.bpDialog && !document.body.firstChild")) return false;
    runtime.debugRun("dialogTest.open(); dialogTest.load()");
    if (!runtime.invokeLifecycle("stop")) return false;
    runtime.tick();
    if (!expect("dialogTest.closed===3 && !document.bpDialog && !document.body.firstChild && document.head.childNodes.length===0"))
        return false;
    runtime.stop();
    std::puts("PASS original Vencord modal utility legacy exports keys lazy cancellation callbacks and stop");
    return true;
}

// Compare the install to a fresh build from the original ZIP. No Discord
// messages or global clipboard data are read or written by this probe.
inline bool originalMessageDialog(HWND client) {
    const auto root=fs::current_path();
    const auto script=root/L"data/plugins/vc-ViewRaw.vencord.js";
    if (!root.filename().wstring().starts_with(L"portable-") ||
        !fs::is_regular_file(root/L"portable.flag") || !fs::is_regular_file(script)) return false;
    PluginArchive archive(root/L"Vencord.zip");
    const auto& entries=archive.entries();
    const auto entry=std::find_if(entries.begin(),entries.end(),[](const auto& item){ return item.label=="viewRaw"; });
    std::ifstream input(script,std::ios::binary);
    const std::string installed((std::istreambuf_iterator<char>(input)),{});
    if (entry==entries.end() || installed!=vencord::compile(archive,*entry).script) return false;
    compat::JsCompatRuntime runtime(client,{},script);
    runtime.enableNativePanel();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start()) {
        std::printf("FAIL original dialog load %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    const auto probe=[&](const char* code) {
        auto result=runtime.debugRun(code);
        if (result=="true") return true;
        std::printf("FAIL original dialog %.110s returned %.200s %ls\n",code,result.c_str(),runtime.lastError().c_str());
        return false;
    };
    if (!probe(R"JS((()=>{
        globalThis.registered = new Map();
        globalThis.copies = [];
        BetterPhoenixUI.copy = text => { copies.push(text); return true; };
        globalThis.BetterPhoenixMenus = {register(id, show) {
            registered.set(id, show);
            return () => registered.delete(id);
        }};
        return true;
    })())JS") || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL original dialog start %ls\n",runtime.lastError().c_str());
        return false;
    }
    if (!probe(R"JS((()=>{
        const message = { id:"123", content:"<test> & plain text", author:{ id:"abcd" }, deleted:true };
        const render = Vencord.Plugins.plugins.ViewRaw.messagePopoverButton.render;
        globalThis.showData = () => render(message).onClick();
        showData();
        return registered.has("message") && message.deleted && !!document.bpDialog;
    })())JS")) return false;
    RECT r{};
    if (!centeredDialog(runtime,client,768,r) ||
        !probe(R"JS((()=>{
            const blocks=document.querySelectorAll("pre");
            return document.querySelector(".bp-dialog-title")?.textContent==="Raw Message Data" &&
                document.querySelector(".vc-margin-bottom-8")?.textContent==="Message Content" &&
                document.querySelector(".vc-margin-top-16")?.textContent==="Message Data" &&
                document.head.childNodes.some(node=>node.textContent?.includes(".vc-text-md{font-size:1rem;}")) &&
                blocks.length===2 && blocks[0].textContent==="<test> & plain text" &&
                JSON.parse(blocks[1].textContent).author.id==="abcd" &&
                !("deleted" in JSON.parse(blocks[1].textContent));
        })())JS")) return false;
    if (!saveDialog(runtime,r,root/L"dialog.png")) return false;
    if (!clickPanel(runtime,client,170,r.bottom-33) || !clickPanel(runtime,client,550,r.bottom-33) ||
        !probe(R"JS(copies.length===2 && copies[0]===document.querySelectorAll("pre")[1].textContent &&
            copies[1]==="<test> & plain text")JS")) return false;
    dialogKey(runtime,VK_ESCAPE);
    if (!probe("!document.bpDialog") || dialogShade(client) || runtime.overlayVisible() ||
        !probe("showData(); !!document.bpDialog") || !centeredDialog(runtime,client,768,r) ||
        !runtime.invokeLifecycle("stop") || !probe("!document.bpDialog && !registered.size")) return false;
    runtime.stop();
    if (dialogShade(client) || panelFor(client)) return false;
    std::puts("PASS original ViewRaw native modal headings code and both copy actions local message dismiss teardown");
    return true;
}
} // namespace bp::test
