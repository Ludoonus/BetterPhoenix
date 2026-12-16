// SPDX-License-Identifier: Apache-2.0
// Live verification of the shared compatibility adapter against the ORIGINAL
// Vencord spotifyControls bundle: real PluginHost + dummy client window +
// bounded message loop; asserts start, tick, clean stop/cleanup and reports
// CPU-time and working-set deltas honestly. Exit 0 + PASS on stdout is the
// gate; metrics are printed, never faked.
#include "../host.hpp"
#include "../../desktop/quick_css.hpp"
#include "js_compat.hpp"
#include "frame_exchange_test.hpp"
#include "player_frame_test.hpp"
#include "menu_surface_test.hpp"
#include "layer_motion_tests.hpp"
#include <objbase.h>
#include <oleacc.h>
#include <wrl/client.h>
#include <psapi.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <stdexcept>
#include <thread>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "psapi.lib")

namespace {
// Read back the same bitmap passed to UpdateLayeredWindow. Verify icon
// strokes and text in separate columns before retaining the test screenshot.
bool captureMenu(HWND popup, const bp::fs::path& file, COLORREF expected=RGB(36,36,41)) {
    RECT rc{};
    if (!GetClientRect(popup,&rc) || rc.right!=240 || rc.bottom<116 || rc.bottom>260) return false;
    const auto screen = GetDC(nullptr);
    const auto dc = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen,rc.right,rc.bottom);
    ReleaseDC(nullptr,screen);
    const auto previous = SelectObject(dc,bitmap);
    PatBlt(dc,0,0,rc.right,rc.bottom,BLACKNESS);
    SendMessageW(popup,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    auto ink = [&](int x, int end, int y) {
        int count = 0;
        for (int i=x;i<end;++i) for (int j=y;j<y+30;++j) {
            const auto pixel = GetPixel(dc,i,j);
            if (pixel!=CLR_INVALID && GetGValue(pixel)>110) ++count;
        }
        return count;
    };
    bool ok = GetPixel(dc,120,4)==expected;
    for (int y : {10,45}) if (ink(15,39,y)<15 || ink(45,222,y)<60) ok=false;
    SelectObject(dc,previous);
    CLSID encoder{};
    if (SUCCEEDED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder))) {
        Gdiplus::Bitmap image(bitmap,nullptr);
        if (image.Save(file.c_str(),&encoder,nullptr)!=Gdiplus::Ok) ok=false;
    } else ok=false;
    DeleteObject(bitmap);
    DeleteDC(dc);
    return ok;
}


unsigned long long processCpuMs() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user))
        throw std::runtime_error("GetProcessTimes failed");
    auto toMs = [](const FILETIME& ft) {
        ULARGE_INTEGER v{}; v.LowPart = ft.dwLowDateTime; v.HighPart = ft.dwHighDateTime;
        return v.QuadPart / 10000;
    };
    return toMs(kernel) + toMs(user);
}

unsigned long long workingSetKb() {
    PROCESS_MEMORY_COUNTERS pmc{}; pmc.cb = sizeof(pmc);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return pmc.WorkingSetSize / 1024;
}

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

LRESULT CALLBACK dummyProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) { return DefWindowProcW(hwnd, message, wparam, lparam); }

// Run the unchanged plugin against a second process's accessibility
// provider. Only test-owned windows move or receive hit tests.
bool accountChanges(bp::compat::JsCompatRuntime& runtime,HWND original) {
    bp::test::MotionPeer peer;
    if (!peer.start(true)) return false;
    const auto group=GetDlgItem(peer.window,77);
    if (!group || GetParent(group)!=peer.window) return false;
    runtime.setClientWindowResolver([w=peer.window]{return w;});
    runtime.tick();
    HWND layer{};
    const auto aligned=[&] {
        const auto limit=GetTickCount64()+2500;
        do {
            if (!peer.valid() || !bp::test::pumpPanel(runtime,8)) return false;
            const auto current=bp::test::panelFor(peer.window);
            RECT bounds{},controls{};
            if (!current || !GetWindowRect(current,&bounds) || !GetWindowRect(group,&controls) ||
                bounds.bottom!=controls.top || bounds.left!=controls.left || bounds.right!=controls.right) continue;
            if (!layer) layer=current;
            const auto point=MAKELPARAM((bounds.left+bounds.right)/2,bounds.bottom-4);
            return current==layer && bounds.top<bounds.bottom &&
                SendMessageW(current,WM_NCHITTEST,0,point)==HTCLIENT;
        } while (GetTickCount64()<limit);
        return false;
    };
    if (!aligned()) return false;
    for (int top:{620,720,620,720}) {
        const auto start=GetTickCount64();
        if (!peer.valid() || !MoveWindow(group,10,top,320,780-top,FALSE) || !aligned()) return false;
        std::printf("Original panel account top=%d elapsed_ms=%llu\n",top,GetTickCount64()-start);
    }
    // Keep pumping the actual plugin as well as the position follower.
    // A short move alone misses expiry of an in-flight accessibility read.
    RECT initial{};
    if (!GetWindowRect(peer.window,&initial)) return false;
    const auto cpu=[] {
        FILETIME created{},exited{},kernel{},user{};
        if (!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)) return 0ull;
        const auto ticks=[](FILETIME t) { return (static_cast<ULONGLONG>(t.dwHighDateTime)<<32)|t.dwLowDateTime; };
        return ticks(kernel)+ticks(user);
    };
    const auto startCpu=cpu();
    ULONGLONG first[3]{},began[3]{};
    unsigned translation=0;
    const auto started=GetTickCount64();
    unsigned steps=0,phase=0,matched[3]{},unsettled=0;
    while (GetTickCount64()-started<3600) {
        if (!peer.valid()) return false;
        const auto elapsed=GetTickCount64()-started;
        if ((phase==0 && elapsed>=900) || (phase==1 && elapsed>=2250)) {
            if (!matched[phase]) return false;
            const int top=phase==0 ? 620 : 720;
            ++phase;
            began[phase]=elapsed;
            if (GetParent(group)!=peer.window || !MoveWindow(group,10,top,320,780-top,FALSE)) return false;
        }
        const auto step=static_cast<LONG>(steps%160);
        if (!SetWindowPos(peer.window,nullptr,initial.left+5*(step>80 ? 160-step : step),
            initial.top+3*static_cast<LONG>(steps%37),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) ||
            !bp::test::pumpPanel(runtime,4)) return false;
        runtime.tick();
        RECT box{},controls{};
        if (bp::test::panelFor(peer.window)!=layer || !IsWindowVisible(layer) ||
            !GetWindowRect(layer,&box) || !GetWindowRect(group,&controls)) return false;
        if (box.bottom==controls.top && box.left==controls.left && box.right==controls.right) {
            if (!matched[phase]++) first[phase]=GetTickCount64()-started-began[phase];
        } else {
            ++unsettled;
            if (matched[phase]) ++translation;
        }
        ++steps;
    }
    if (steps<60 || phase!=2 || !matched[phase] || !peer.valid() ||
        !SetWindowPos(peer.window,nullptr,initial.left,initial.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) ||
        !aligned()) return false;
    std::printf("drag settle_ms=%llu / %llu / %llu movement_miss=%u cpu_ms=%.2f\n",first[0],first[1],first[2],translation,(cpu()-startCpu)/10000.0);
    std::printf("PASS original panel sustained drag samples=%u aligned=%u/%u/%u unsettled=%u missing=0\n",
                steps,matched[0],matched[1],matched[2],unsettled);
    runtime.setClientWindowResolver([original]{return original;});
    runtime.tick();
    if (!bp::test::panelFor(original) || bp::test::panelFor(peer.window) || !peer.close()) return false;
    std::puts("PASS original panel follows external account growth and collapse with live hits");
    return true;
}
} // namespace

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="--account-client") return bp::test::motionClient(true);
    if (argc==2 && std::string_view(argv[1])=="--motion-client") return bp::test::motionClient();
    if (argc < 2) { std::printf("usage: spotify-js-live-tests <workspace> [plugin-id]\n"); return 2; }
    std::wstring pluginId = L"spotify-controls-js";
    if (argc >= 3) {
        int n = MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, nullptr, 0);
        pluginId.resize(n > 0 ? n - 1 : 0);
        if (n > 0) MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, pluginId.data(), n);
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) { std::printf("FAIL: CoInitializeEx\n"); return 1; }
    const bp::fs::path workspace = bp::fs::path(argv[1]);

    WNDCLASSEXW wc{ sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = dummyProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SpotifyJsLiveClient";
    RegisterClassExW(&wc);
    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    HWND client = CreateWindowExW(WS_EX_TOOLWINDOW, L"SpotifyJsLiveClient", L"", WS_POPUP,
        0, 0, screenW, screenH, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!client) { std::printf("FAIL: client window\n"); return 1; }
    ShowWindow(client, SW_SHOWNOACTIVATE);
    SetWindowPos(client, nullptr, -32000, -32000, 800, 600, SWP_NOACTIVATE | SWP_NOZORDER);

    if (argc==2 && !bp::test::externalMovement()) {
        std::puts("FAIL separate-process client movement");
        DestroyWindow(client); CoUninitialize(); return 1;
    }
    if (!bp::test::windowReservations(client)) {
        std::puts("FAIL native stack or menu clipping");
        DestroyWindow(client); CoUninitialize(); return 1;
    }
    bp::PluginHost host(workspace, client, bp::PluginHost::MediaMode::manual);
    host.setClientWindowResolver([client] { return client; });
    if (argc == 4) {
        const auto source = bp::fs::path(argv[3]);
        try {
            if (host.installScript(source) != pluginId) throw std::runtime_error("Wrong plugin ID");
            const auto installed = host.scan();
            if (installed.size() != 1 || installed.front().enabled || !installed.front().available ||
                !installed.front().singleFile) throw std::runtime_error("Import must leave one disabled package");
            const auto backup = host.archiveScript(pluginId);
            if (!host.scan().empty() || host.installScript(backup) != pluginId)
                throw std::runtime_error("Remove or Undo failed");
            std::puts("PASS local-source-install disabled remove undo");
        } catch (const std::exception& e) {
            std::printf("FAIL source import: %s\n", e.what());
            DestroyWindow(client); CoUninitialize();
            return 1;
        }
    }
    bool found = false;
    for (const auto& p : host.scan()) if (p.id == pluginId) found = true;
    if (!found) { std::printf("FAIL: plugin not scanned\n"); return 1; }

    const auto memBaseline = workingSetKb();
    const bool enabled = host.setEnabled(pluginId, true);
    if (pluginId == L"spotify-crack-js" || pluginId == L"SpotifyCrack") {
        const bool rejected = !enabled && host.status(pluginId).find(L"webpack patches") != std::wstring::npos;
        DestroyWindow(client); CoUninitialize();
        std::puts(rejected ? "PASS unsupported-webpack-patches" : "FAIL patch-only package must be reported unsupported");
        return rejected ? 0 : 1;
    }
    if (!enabled) {
        std::wprintf(L"FAIL: host start %ls\n", host.status(pluginId).c_str());
        DestroyWindow(client); CoUninitialize();
        return 1;
    }
    const auto memAfterStart = workingSetKb();

    const auto cpuBefore = processCpuMs();
    pumpFor(std::chrono::milliseconds(2000));
    const auto cpuAfter = processCpuMs();
    const auto memSteady = workingSetKb();

    bp::compat::JsCompatRuntime* runtime = nullptr;
    for (const auto& p : host.scan()) if (p.id == pluginId)
        runtime = static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
    if (!runtime || !runtime->hasLifecycle()) return 1;
    if (runtime->mediaPlayer()) {
        std::puts("FAIL offline source test subscribed to Windows media"); return 1;
    }
    std::puts("PASS offline source fixture has no Windows media provider");
    if (argc == 4) {
        // Drive the shared host with held responses. Never forward a command
        // to a real playback session during the offline source-import gate.
        const auto started = runtime->debugRun(R"JS((() => {
            const api = VencordHost.findByProps("vcSpotifyMarker");
            const replies = [], results = [];
            BetterPhoenixMedia.request = (name, value, reply) => {
                if (name === "play") return false;
                replies.push(reply);
                return true;
            };
            for (const name of ["shuffle", "volume", "play"]) {
                api.put(null, null, {url: "https://api.spotify.com/v1/me/player/" + name,
                    query: {state: true, volume_percent: 42}}).then(
                    result => results.push([name, result.status]),
                    () => results.push([name, "declined"]));
            }
            globalThis.requestTest = {replies, results};
            return replies.length === 2 && replies.every(fn => typeof fn === "function");
        })())JS");
        runtime->tick();
        if (started != "true" || runtime->debugRun("JSON.stringify(requestTest.results)") != R"([["play","declined"]])") {
            std::puts("FAIL a queued command was treated as a successful playback action");
            return 1;
        }
        runtime->debugRun("requestTest.replies[1](false); requestTest.replies[0](true)");
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(requestTest.results)") !=
            R"([["play","declined"],["volume","declined"],["shuffle",204]])") {
            std::puts("FAIL delayed playback response");
            return 1;
        }
        runtime->debugRun("delete globalThis.requestTest");
        std::puts("PASS playback promises wait for confirmation and reject declined commands");
    }
    const auto contract = runtime->debugRun(R"JS((() => {
        const host = globalThis.VencordHost;
        const nodes = (n = document.body) => [n, ...(n.childNodes || []).flatMap(nodes)];
        const find = id => nodes().find(n => n.id === id);
        const svg = () => nodes().filter(n => n.tagName === "SVG");
        const icons = () => svg().map(n => n.props["aria-label"]).join(",");
        const actions = [];
        // A fixture never sends commands to somebody's player. The optional
        // --live test verifies these same callbacks against its own source.
        globalThis.BetterPhoenixMedia.request = (name, value, reply) => { actions.push([name, value]); reply?.(true); return true; };
        const click = name => host.event(svg().find(n => n.props["aria-label"] === name).parentNode, "onClick", {});
        const state = { type: "SPOTIFY_PLAYER_STATE", device: { is_active: true }, isPlaying: true, position: 12000,
            track: { id: "test-track", name: "Night Drive", artists: [{ name: "Mina" }], duration: 180000,
                album: { name: "Echo", image: { url: "local:cover" } } } };
        host.dispatch(state);
        if (host.name !== "SpotifyControls" || document.body.childNodes[0].slot !== "accountPanel" ||
            find("vc-spotify-song-title")?.textContent !== "Night Drive" ||
            icons() !== "shuffle,previous,pause,next,repeat" ||
            nodes().filter(n => n.tagName === "PATH" && n.props.d?.length > 30).length !== 5 ||
            !nodes().some(n => n.props?.type === "range" && n.props.value === 12000 && n.props.max === 180000))
            return "missing original controls";
        globalThis.fixture = { host, state, click, find, icons, actions, nodes };
        return true;
    })())JS");
    if (contract != "true") {
        std::printf("FAIL original component: %.220s\n", contract.c_str());
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    runtime->tick();
    const bool playerFrame=bp::test::checkPlayerFrame(*runtime, false);
    if (playerFrame && !accountChanges(*runtime,client)) {
        std::puts("FAIL original panel external account changes");
        host.stopAll(); DestroyWindow(client); CoUninitialize(); return 1;
    }
    if (!playerFrame || !bp::test::accountListAccess(bp::test::panelFor(client)) ||
        !bp::test::followClientMoves(*runtime,client,bp::test::panelFor(client)) ||
        !bp::test::clickPanel(*runtime, client, 160, 127)) {
        std::puts(playerFrame ? "FAIL original player pause hit test" : "FAIL original player frame");
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    const auto titleProbe = [&]() -> bool {
        const auto panel=bp::test::panelFor(client);
        if (!panel) return false;
        for (const auto& [y,label] : {std::pair{16,L"Night Drive"},std::pair{34,L"Mina"},std::pair{50,L"Echo"}}) {
            SendMessageW(panel,WM_MOUSEMOVE,0,MAKELPARAM(78,y));
            runtime->tick();
            // The worker shows titles on the first idle tick after 450 ms.
            // Check both sides of the delay without relying on one sample.
            const auto start=GetTickCount64();
            HWND title{};
            while (!(title=bp::test::tooltipFor(panel)) && GetTickCount64()-start < 1200) {
                if (!bp::test::pumpPanel(*runtime,15)) return false;
            }
            const auto elapsed=GetTickCount64()-start;
            if (elapsed < 400 || !bp::test::checkTooltip(title,label) ||
                (y==16 && !bp::test::followClientMoves(*runtime,client,panel,title))) {
                std::printf("FAIL tooltip title at y=%d delay=%llu present=%d\n",y,elapsed,title!=nullptr);
                return false;
            }
            SendMessageW(panel,WM_MOUSELEAVE,0,0);
            runtime->tick();
            if (IsWindow(title)) return false;
        }
        return true;
    };
    if (!titleProbe()) {
        std::puts("FAIL original title hover");
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    std::puts("PASS original title tooltips track artist album delay pixels leave");
    const auto keyboardProbe = [&]() -> const char* {
        const auto panel = runtime->keyboardPanel();
        if (!panel || panel!=bp::test::panelFor(client)) return "missing panel";
        Microsoft::WRL::ComPtr<IAccessible> reader;
        if (FAILED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader)))) return "MSAA provider";
        long count{};
        if (FAILED(reader->get_accChildCount(&count)) || count<7 || count>24) return "control count";
        long pause=0, ranges=0;
        for (long i=1;i<=count;++i) {
            VARIANT child{},role{};
            child.vt=VT_I4; child.lVal=i;
            if (FAILED(reader->get_accRole(child,&role)) || role.vt!=VT_I4) return "role";
            BSTR label{};
            reader->get_accName(child,&label);
            const std::wstring name=label?label:L"";
            SysFreeString(label);
            if (role.lVal==ROLE_SYSTEM_SLIDER) {
                BSTR value{};
                reader->get_accValue(child,&value);
                if (value && *value) ++ranges;
                SysFreeString(value);
            }
            if (name!=L"pause") continue;
            if (role.lVal!=ROLE_SYSTEM_PUSHBUTTON) return "pause role";
            pause=i;
            long x{},y{},w{},h{};
            POINT pt{160,127};
            if (!ClientToScreen(panel,&pt) || reader->accLocation(&x,&y,&w,&h,child)!=S_OK ||
                pt.x<x || pt.y<y || pt.x>=x+w || pt.y>=y+h) {
                std::printf("Pause control relative to expected center: %ld,%ld %ldx%ld\n",x-pt.x,y-pt.y,w,h);
                return "accessible bounds";
            }
            VARIANT picked{};
            if (reader->accHitTest(pt.x,pt.y,&picked)!=S_OK || picked.vt!=VT_I4 || picked.lVal!=i)
                return "accessible hit";
        }
        if (!pause || ranges!=1) return "SVG name or timeline value";
        // Deliver only to the test layer. Keep the offscreen fixture passive.
        SendMessageW(panel,WM_SETFOCUS,0,0);
        runtime->tick();
        if (runtime->debugRun("document.activeElement?.props?.alt")!="Album Image") return "initial focus";
        SendMessageW(panel,WM_KEYDOWN,VK_APPS,0);
        runtime->tick();
        HWND popup=bp::test::popupFor(panel);
        if (!popup) return "keyboard menu";
        SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
        runtime->tick();
        if (IsWindow(popup)) return "keyboard dismiss";
        for (long i=1;i<pause;++i) SendMessageW(panel,WM_KEYDOWN,VK_TAB,0);
        runtime->tick();
        if (runtime->debugRun("document.activeElement?.firstChild?.props?.['aria-label']")!="pause") return "tab order";
        SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
        SendMessageW(panel,WM_KEYDOWN,VK_RETURN,1LL<<30);
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(fixture.actions)")!="[[\"pause\",0],[\"pause\",0]]") return "repeat";
        runtime->debugRun("fixture.actions.pop()");
        SendMessageW(panel,WM_KEYDOWN,VK_ESCAPE,0);
        runtime->tick();
        if (runtime->debugRun("document.activeElement===document.body")!="true") return "escape";
        return nullptr;
    };
    if (const auto* failure=keyboardProbe()) {
        std::printf("FAIL original keyboard: %s\n",failure);
        host.stopAll(); DestroyWindow(client); CoUninitialize(); return 1;
    }
    std::puts("PASS original keyboard SVG names MSAA bounds timeline menu Tab Enter repeat Escape");
    // While playing, the original component advances its own progress text
    // every second. Compare whole images in a real paused state, including
    // across a timer boundary. Resume before testing playback and hover.
    if (runtime->debugRun("fixture.host.dispatch({...fixture.state,isPlaying:false});true")!="true") return 1;
    runtime->tick();
    if (runtime->debugRun("fixture.icons()")!="shuffle,previous,play,next,repeat") {
        std::puts("FAIL static frame did not enter paused state"); return 1;
    }
    // Let effects and CSS transitions from the keyboard probe settle before
    // comparing paused frames. Keep the separate post-clear timer check.
    if (!bp::test::pumpPanel(*runtime,250)) return 1;
    // The unmodified component reads a Discord variable from its inherited
    // environment. A mode and a named container must reach the same native
    // pixels as an equivalent root declaration, without editing the plugin.
    const auto inheritedIcons=[&] {
        auto frame=[&](const std::string& sheet) {
            host.setPanelCss(sheet);
            runtime->tick();
            int w{},h{};
            std::vector<uint8_t> pixels;
            if (!runtime->paintCompositorSurface(pixels,w,h) || w!=320 || h!=156) pixels.clear();
            return pixels;
        };
        const auto original=frame("");
        const auto quick=frame(":root{--background-base-lower:#293a4b;--background-secondary-alt:#427362;}");
        const auto nested=frame(bp::quick_css::compile(bp::preset(0),R"CSS(
            :root{--surface:#427362}
            #app-mount .panels_Ab12Cd { background:var(--surface) }
            .plugin .panels_Ab12Cd { background: red !important }
        )CSS").panelCss);
        const auto clearPanel=frame(bp::quick_css::compile(bp::preset(0),R"CSS(
            :root {--background-base-lower:#427362; --background-secondary-alt:#293a4b}
            [class^="panels_"] {background:transparent}
        )CSS").panelCss);
        if (quick.size()!=320*156*4 || quick[0]!=0x62 || quick[1]!=0x73 || quick[2]!=0x42 ||
            quick[3]!=255 || quick==original || nested!=quick || clearPanel!=quick) {
            std::puts("FAIL account host selector or base-layer palette");
            constexpr size_t dimensionalOffset=4*(320*6+7);
            for (const auto* image:{&original,&quick,&nested,&clearPanel}) {
                std::printf("account snapshot %zu",image->size());
                if (image->size()>dimensionalOffset) {
                    for (const size_t index:{size_t(0),dimensionalOffset-4})
                        std::printf(" %02x%02x%02x%02x",(*image)[index+2],(*image)[index+1],(*image)[index],(*image)[index+3]);
                }
                std::puts("");
            }
            return false;
        }
        std::puts("PASS original account surface fallback, scoped class, transparent host and variable pixels");
        const auto reference=frame(":root{--interactive-icon-default:#18db82;}");
        const auto legacy=frame(":root{--interactive-normal:#18db82;}");
        const auto inherited=frame(bp::quick_css::compile(bp::preset(0),
            ":root{--accent-ink:#18db82;--interactive-normal:var(--accent-ink);}").panelCss);
        const auto both=frame(":root{--interactive-icon-default:#18db82;--interactive-normal:#de6140;}");
        const auto opposite=frame(":root{--interactive-normal:#de6140;--interactive-icon-default:#18db82;}");
        const auto exactCase=frame(":root{--Interactive-normal:#18db82;}");
        const auto forward=frame(":root{--interactive-icon-active:#118af0;--text-strong:#b491fd;--text-default:#e0c8fd;}");
        const auto back=frame(":root{--interactive-active:#118af0;--header-primary:#b491fd;--text-normal:#e0c8fd;}");
        if (reference==original || legacy!=reference || inherited!=reference || both!=reference ||
            opposite!=reference || exactCase!=original || forward==original || forward!=back || frame("")!=original) {
            std::printf("FAIL original control theme names direct=%d compiled=%d explicit=%d case=%d colors=%d\n",
                legacy==reference,inherited==reference,both==reference && opposite==reference,
                exactCase==original,forward==back && forward!=original);
            return false;
        }
        std::puts("PASS original control colors with legacy theme variables, explicit names and reset");
        // The paused fixture uses the original plugin's title. No network,
        // desktop capture, or control of the user's playback is involved.
        auto styledTitle=frame(bp::quick_css::compile(bp::preset(0),R"CSS(
            #vc-spotify-song-title { text-shadow:0 0 3px #b873ff, 0 1px 5px #894aff; }
        )CSS").panelCss);
        if (styledTitle.size()!=original.size()) return false;
        unsigned changedText=0,outsideText=0;
        for (int y=0;y<156;++y) for (int x=0;x<320;++x) {
            const auto offset=4*(320*y+x);
            if (!std::memcmp(styledTitle.data()+offset,original.data()+offset,4)) continue;
            if (x<54 || x>=240 || y<2 || y>=44) ++outsideText;
            if (styledTitle[offset]>original[offset] && styledTitle[offset]>styledTitle[offset+1]) ++changedText;
        }
        if (changedText<100 || outsideText || frame("")!=original) {
            std::printf("FAIL title shadow ink=%u outside=%u\n",changedText,outsideText);
            return false;
        }
        const auto capture=[&](const wchar_t* name,std::vector<uint8_t> pixels) {
            const auto path=workspace/name;
            CLSID encoder{};
            if (bp::fs::exists(path) ||
                FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder))) return false;
            Gdiplus::Bitmap image(320,156,320*4,PixelFormat32bppPARGB,pixels.data());
            return image.Save(path.c_str(),&encoder,nullptr)==Gdiplus::Ok;
        };
        if (!capture(L"player-base.png",original) || !capture(L"player-title.png",styledTitle)) {
            std::puts("FAIL player title capture");
            return false;
        }
        std::printf("PASS original title text shadow, isolated pixels and exact clear changed=%u outside=%u\n",
            changedText,outsideText);
        // Select the original button by its child. Only the ring should
        // change. The icon, neighboring buttons and full frame must survive.
        const auto glow=frame(bp::quick_css::compile(bp::preset(0),R"CSS(
            :root{--ring:0 0 0 2px #19e0a4}
            button:has([aria-label=play]){box-shadow:var(--ring)!important}
        )CSS").panelCss);
        if (glow.size()!=original.size()) return false;
        unsigned ring=0,escaped=0;
        for (int y=0;y<156;++y) for (int x=0;x<320;++x) {
            const auto index=4*(320*y+x);
            const auto* ink=glow.data()+index;
            if (std::memcmp(ink,original.data()+index,4)==0) continue;
            if (x<138 || x>=182 || y<104 || y>=150 || (x>=150 && x<170 && y>=118 && y<138)) ++escaped;
            if (ink[0]==0xa4 && ink[1]==0xe0 && ink[2]==0x19 && ink[3]==0xff) ++ring;
        }
        if (ring<100 || escaped || frame("")!=original) {
            std::printf("FAIL original control shadow ring=%u escaped=%u\n",ring,escaped);
            return false;
        }
        std::puts("PASS original button Quick CSS shadow, scoped pixels, unaffected icon and exact clear");
        // The account host is the ancestor of the original component.
        // Test both short stylesheets and the selector index used by real themes.
        auto scopedFrame=[&](const std::string& rule) {
            return frame(bp::quick_css::compile(bp::preset(0),rule).panelCss);
        };
        std::string padding;
        for (unsigned n=0;n<72;++n)
            padding+=".unused"+std::to_string(n)+"{color: red;}\n";
        const auto scopedInk=scopedFrame(R"CSS(
            #app-mount .panels__5e434 { --interactive-normal: #18db82; }
        )CSS");
        const auto indexedInk=scopedFrame(padding+R"CSS(
            #app-mount > .panels_aB12-Z { --interactive-icon-default: #18db82; }
        )CSS");
        const auto descendant=scopedFrame(R"CSS(
            [class^="panels_"] > #vc-spotify-player { --interactive-normal:#18db82; }
        )CSS");
        const auto noAlias=scopedFrame(R"CSS(
            .panels_brokenlong .vc-spotify-button { --interactive-icon-default:#de6140; }
            .other .panels_aB12-Z { --interactive-icon-default:#de6140 !important; }
            [class$="panels_"] { --interactive-icon-default:#de6140; }
        )CSS");
        const auto hostOnly=scopedFrame(R"CSS(
            .panels__5e434 { width: 46px; margin: 18px; padding: 8px;
                background: rgba(24,38,70,.4); --interactive-normal: #18db82; }
        )CSS");
        const auto paintedOnce=frame(":root{--bp-account-surface:#18264666;--interactive-icon-default:#18db82;}");
        const bool cleanDom=runtime->debugRun(R"JS(
            !document.querySelector('.panels__5e434') && !document.querySelector('.bp-panels') &&
            !document.querySelector('[class^="panels_"]')
        )JS")=="true";
        if (scopedInk!=reference || indexedInk!=reference || descendant!=reference || noAlias!=original ||
            hostOnly!=paintedOnce || paintedOnce==reference || !cleanDom || frame("")!=original) {
            std::printf("FAIL account inheritance simple=%d indexed=%d descendant=%d misses=%d host=%d dom=%d\n",
                scopedInk==reference,indexedInk==reference,descendant==reference,noAlias==original,
                hostOnly==paintedOnce && paintedOnce!=reference,cleanDom);
            return false;
        }
        std::puts("PASS account host style inheritance, scoped descendants, native dimensions and single background");
        auto variant=bp::preset(0);
        const auto source=R"CSS(
            @container page style(--controls: yes) {
                body { --interactive-icon-default:var(--ink); }
            }
            :root { container-name:page; --controls:yes; }
            :is(.theme-dark,.theme-light .theme-dark) { --ink:#18db82; }
            .theme-light { --ink:#de6140; }
        )CSS";
        const auto dark=frame(bp::quick_css::compile(variant,source).panelCss);
        variant.cssMode=L"light";
        const auto light=frame(bp::quick_css::compile(variant,source).panelCss);
        const auto alternate=frame(":root{--interactive-icon-default:#de6140;}");
        const auto cleared=frame("");
        auto compare=[](const char* name,const auto& actual,const auto& expected) {
            if (actual==expected) return true;
            int x1=320,x2=-1,y1=156,y2=-1,count=0;
            if (actual.size()==expected.size()) {
                for (int i=0;i<int(actual.size()/4);++i) {
                    if (!std::memcmp(actual.data()+4*i,expected.data()+4*i,4)) continue;
                    x1=std::min(x1,i%320); x2=std::max(x2,i%320);
                    y1=std::min(y1,i/320); y2=std::max(y2,i/320);
                    ++count;
                }
            }
            std::printf("Frame mismatch %s bytes=%zu,%zu pixels=%d rect=%d,%d %d,%d\n",
                name,actual.size(),expected.size(),count,x1,y1,x2,y2);
            return false;
        };
        const bool restored=compare("cleared",cleared,original);
        const bool modeDark=compare("dark",dark,reference);
        const bool modeLight=compare("light",light,alternate);
        if (original.empty() || !restored || !modeDark || !modeLight ||
            reference.size()!=original.size() || alternate.size()!=original.size() || light==dark) return false;
        int changed=0;
        for (int y=115;y<139;++y) for (int x=148;x<172;++x) {
            const size_t offset=4*(320*y+x);
            if (std::memcmp(&dark[offset],&original[offset],4)!=0 && dark[offset+1]>190) ++changed;
        }
        if (changed<25) std::printf("Expected green icon pixels, saw %d\n",changed);
        return changed>=25;
    };
    if (!inheritedIcons()) { std::puts("FAIL theme variable inheritance in original controls"); return 1; }
    std::puts("PASS original controls inherit theme variables exact dark light and restored pixels");
    // Mutating a runtime stylesheet must change the native pixels without
    // replacing the component, changing its SVG path, or rebuilding a bundle.
    const auto css = runtime->debugRun(R"JS((() => {
        const style = document.createElement("style");
        style.textContent = ".vc-spotify-button-icon { color: #ff00ee }";
        document.head.appendChild(style);
        globalThis.fixture.style = style;
        return true;
    })())JS");
    std::vector<uint8_t> tinted;
    int width = 0, height = 0, accents = 0;
    if (css == "true" && runtime->paintCompositorSurface(tinted, width, height) &&
        width == 320 && height == 156 && tinted.size() == 320u*156*4) {
        for (int y = 115; y < 139; ++y) for (int x = 148; x < 172; ++x) {
            const auto p = &tinted[4*(320*y+x)];
            if (p[2] > 200 && p[1] < 40 && p[0] > 190) ++accents;
        }
    }
    if (accents < 25) {
        std::puts("FAIL CSS edit did not recolor the original play paths");
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    // A user stylesheet can target one original SVG without changing the
    // plugin document, its callbacks, its neighbors, or the native window.
    const auto baseline=tinted;
    const HWND originalPanel=runtime->keyboardPanel();
    host.setPanelCss(R"CSS(:root{--TestInk:#18db82;}
        [aria-label="play"]{color:var(--missing,var(--TestInk,#ff0000))!important;}
        #vc-spotify-player .vc-spotify-button-icon{color:#ff00ee;})CSS");
    runtime->tick();
    const auto verifyOverride=[&] {
        if (!runtime->paintCompositorSurface(tinted,width,height) || width!=320 || height!=156 ||
            tinted.size()!=baseline.size() || !originalPanel || originalPanel!=runtime->keyboardPanel()) return false;
        int green=0;
        for (int y=115;y<139;++y) for (int x=0;x<320;++x) {
            const int offset=4*(320*y+x);
            const auto* p=tinted.data()+offset;
            if (x<148 || x>=172) {
                if (std::memcmp(p,baseline.data()+offset,4)!=0) return false;
            } else if (p[1]>190 && p[2]<45 && p[0]<155) ++green;
        }
        return green>=25;
    };
    if (!verifyOverride()) {
        std::puts("FAIL Quick CSS SVG scope, priority or custom property"); return 1;
    }
    const auto greenPixels=tinted;
    {
        bp::test::PublishedFrames frames(*runtime,greenPixels.size());
        if (!frames.next(320,156,greenPixels.data())) {
            std::puts("FAIL shared player pixels differ from original CSS frame"); return 1;
        }
        frames.detach();
        if (!frames.next(0,0)) return 1;
        std::puts("PASS panel composition channel exact CSS pixels and detach");
    }
    // Use the same selector for plugin queries and the desktop compiler.
    const auto scoped=bp::quick_css::compile(bp::preset(0),R"CSS(
        :where([id^="vc-spotify-"]) :is([aria-label^="PL" i],.absent)[aria-label$=ay]:not([disabled],.inactive)
        { color:#18db82!important; }
    )CSS");
    host.setPanelCss(scoped.panelCss);
    runtime->tick();
    if (runtime->debugRun(R"JS((()=>{
        const matches=document.querySelectorAll(':where([id^="vc-spotify-"]) :is([aria-label^="PL" i],.absent)[aria-label$=ay]:not([disabled],.inactive)');
        return matches.length===1 && matches[0].getAttribute("aria-label")==="play" &&
            matches[0].closest('[id$="-player"]')===document.getElementById("vc-spotify-player");
    })())JS")!="true" || !verifyOverride() || tinted!=greenPixels) {
        std::puts("FAIL selector query and original SVG pixel disagreement"); return 1;
    }
    std::puts("PASS original player grouped Quick CSS and DOM query agree on one icon exact pixels");
    for (const auto* style : {
            R"CSS(:root{--tone:.7848714 .18878064 155.37418;}[aria-label="play"]{color:oklch(var(--tone))!important;})CSS",
            R"CSS([aria-label="play"]{color:oklab(.7848714 -.17161074 .0786631)!important;})CSS",
            R"CSS(:root{--channels:24 219 130;}[aria-label="play"]{color:rgb(var(--channels))!important;})CSS",
            R"CSS(:root{--Source:#18db82;}[aria-label="play"]{color:hsl(from var(--Source) h s l/alpha)!important;})CSS",
            R"CSS([aria-label="play"]{color:rgb(from #0cdb82 calc(r * 2) g b)!important;})CSS",
            R"CSS([aria-label="play"]{--alias:var(--absent);color:var(--alias,#18db82)!important;})CSS",
            R"CSS([aria-label="play"]{--a:var(--b,#f00);--b:var(--a);color:var(--a,#18db82)!important;})CSS",
            R"CSS([aria-label="play"]{color:var(--missing,rgba(var(--ink,24,219,130),1))!important;})CSS"}) {
        host.setPanelCss(style);
        runtime->tick();
        if (!verifyOverride() || tinted!=greenPixels) {
            std::puts("FAIL functional channel override differs from the equivalent hex color"); return 1;
        }
    }
    std::puts("PASS original SVG OKLab OKLCH channel variables and nested RGB fallback exact pixels");
    host.setPanelCss("");
    runtime->tick();
    if (!bp::test::pumpPanel(*runtime,1100) ||
        !runtime->paintCompositorSurface(tinted,width,height) || width!=320 || height!=156 ||
        tinted.size()!=baseline.size()) {
        std::puts("FAIL missing native frame after clearing Quick CSS"); return 1;
    }
    if (tinted!=baseline) {
        const auto pixel=(std::mismatch(tinted.begin(),tinted.end(),baseline.begin()).first-tinted.begin())/4;
        std::printf("FAIL clearing Quick CSS changed pixel at %d,%d\n",int(pixel%320),int(pixel/320)); return 1;
    }
    if (runtime->debugRun("fixture.style.textContent")!=".vc-spotify-button-icon { color: #ff00ee }") {
        std::puts("FAIL clearing Quick CSS mutated the plugin stylesheet"); return 1;
    }
    std::puts("PASS original SVG Quick CSS scoped pixels important nested fallback clear");
    if (runtime->debugRun("fixture.host.dispatch(fixture.state);true")!="true") return 1;
    runtime->tick();
    if (runtime->debugRun("fixture.icons()")!="shuffle,previous,pause,next,repeat") return 1;
    const auto hoverFrame = [&] {
        runtime->tick();
        HWND layer = bp::test::panelFor(client);
        const auto heightOf = [&] {
            RECT rect{};
            return GetWindowRect(layer,&rect) ? rect.bottom-rect.top : 0L;
        };
        const auto fail = [&](const char* phase) {
            std::printf("FAIL hover %s height=%ld frames=%llu\n", phase, heightOf(), runtime->framesRendered());
            return false;
        };
        if (!layer || heightOf()!=124) return fail("collapsed");
        POINT point{270,64};
        if (!ClientToScreen(layer,&point) ||
            SendMessageW(layer,WM_NCHITTEST,0,MAKELPARAM(point.x,point.y))!=HTCLIENT) return fail("hit-test");
        const auto before=runtime->framesRendered();
        SendMessageW(layer,WM_MOUSEMOVE,0,MAKELPARAM(270,64));
        runtime->tick();
        const bool animate=bp::test::motionEnabled();
        if (heightOf()!=(animate ? 124 : 156)) return fail("initial");
        // Observe the transition across frames. A single 75 ms sample can
        // miss a delayed first timer when Windows is under load.
        LONG middle = 0, previous = heightOf();
        const auto started = GetTickCount64();
        while (GetTickCount64() - started < 275) {
            if (!bp::test::pumpPanel(*runtime,12)) return fail("timer");
            const auto height = heightOf();
            if (height < previous || height > 156) return fail("nonmonotonic");
            if (height > 124 && height < 156 && (!middle || abs(height-140) < abs(middle-140))) middle = height;
            previous = height;
        }
        if (animate && !middle) return fail("no intermediate frame");
        if (layer!=bp::test::panelFor(client) || heightOf()!=156 ||
            !bp::test::checkPlayerFrame(*runtime,false)) return fail("expanded");
        const auto frames=runtime->framesRendered()-before;
        if (animate && frames<3) return fail("frame count");
        SendMessageW(layer,WM_MOUSELEAVE,0,0);
        runtime->tick();
        if (!bp::test::pumpPanel(*runtime,275) || layer!=bp::test::panelFor(client) || heightOf()!=124) return fail("restored");
        std::printf("PASS original CSS timed reveal reduced=%d heights=124,%ld,156,124 frames=%llu\n",
                    animate ? 0 : 1, animate ? middle : 156L, frames);
        return true;
    };
    // Drive the same settings entry point as the desktop worker. No player
    // behavior is simulated here: the upstream callback chooses the route.
    const auto options = host.editSettings(pluginId, {});
    const auto edit = [&](const char* key, bool value) {
        const auto request = std::string("{\"key\":\"") + key + "\",\"input\":\"" + (value ? "true" : "false") + "\"}";
        return host.editSettings(pluginId, request).find("\"error\":\"\"") != std::string::npos;
    };
    if (options.find("previousButtonRestartsTrack") == std::string::npos ||
        !edit("hoverControls", true) ||
        runtime->debugRun("document.head.childNodes.some(n => n.textContent.includes('transition-property: height'))") != "true" ||
        !hoverFrame() ||
        !edit("hoverControls", false) ||
        runtime->debugRun("document.head.childNodes.some(n => n.textContent.includes('transition-property: height'))") != "false" ||
        !edit("previousButtonRestartsTrack", false) ||
        runtime->debugRun("fixture.click('previous'); JSON.stringify(fixture.actions.pop())") != "[\"previous\",0]" ||
        !edit("previousButtonRestartsTrack", true)) {
        std::printf("FAIL plugin-defined settings or callback: %.160s\n", options.c_str());
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    std::puts("PASS original settings change managed CSS, native hover size, pixels and previous action");
    // Exercise the real Slider subclass and unchanged CSS. The Windows
    // pointer leaves the track vertically while the drag is captured.
    const auto slider = [&]() -> const char* {
        runtime->tick();
        const HWND layer = bp::test::panelFor(client);
        if (!layer) return "layer";
        const auto pixelCount = [&](int left, int right, int top, int bottom, int rgb) {
            std::vector<uint8_t> image;
            int w{},h{},count{};
            if (!runtime->paintCompositorSurface(image,w,h) || w!=320 || h!=156) return -1;
            for (int y=top;y<bottom;++y) for (int x=left;x<right;++x) {
                const auto* p = &image[4*(y*w+x)];
                if ((p[2]*65536+p[1]*256+p[0])==rgb && p[3]==255) ++count;
            }
            return count;
        };
        // A theme targets Discord's component roles, with a CSS module hash
        // unrelated to this host. Use enough selectors to exercise the index.
        std::string moduleSheet;
        for (unsigned n=0;n<68;++n) moduleSheet+=".absent"+std::to_string(n)+"{color:red;}\n";
        moduleSheet+=R"CSS(
            @container area style(--custom: yes) {
                #app-mount .slider_Hh86-r {
                    &:has(> .bar_Hh86-r + .barFill_Hh86-r):has(input[type=range]) {
                        > .bar_Hh86-r:nth-of-type(1) {
                            height:18px!important; top:1px!important; background:#12d89f!important;
                        }
                    }
                }
                #app-mount .grabber_xyZ7Lk {visibility:hidden;}
            }
            body {container-name:area; --custom:yes;}
        )CSS";
        const auto compiled=bp::quick_css::compile(bp::preset(0),moduleSheet);
        host.setPanelCss(compiled.panelCss);
        runtime->tick();
        if (pixelCount(260,290,70,85,0x12d89f)<360 ||
            runtime->debugRun("document.querySelector('.bar_Hh86-r') === null")!="true")
            return "scoped relational CSS module match or unexpected DOM mutation";
        auto missing=moduleSheet;
        missing.replace(missing.find("input[type=range]"),17,"input[type=text]");
        host.setPanelCss(bp::quick_css::compile(bp::preset(0),missing).panelCss);
        runtime->tick();
        if (pixelCount(260,290,70,85,0x12d89f)!=0) return "relative selector matched the wrong input type";
        host.setPanelCss(bp::quick_css::compile(bp::preset(0),moduleSheet+"body{--custom:no}").panelCss);
        runtime->tick();
        if (pixelCount(260,290,70,85,0x12d89f)!=0) return "disabled style query";
        host.setPanelCss("");
        runtime->tick();
        if (pixelCount(16,155,76,84,0x1db954)!=0) return "unexpected resting fill";
        SendMessageW(layer,WM_MOUSEMOVE,0,MAKELPARAM(86,80));
        runtime->tick();
        // Finish the hover fade before starting a continuous drag. Waiting
        // during the drag would intentionally fire the plugin debounce.
        if (!bp::test::pumpPanel(*runtime,155)) return "hover timer";
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(86,80));
        for (int x=90;x<=160;x++)
            SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,80));
        runtime->tick();
        const auto position=runtime->debugRun("fixture.nodes().find(n=>n.props?.type==='range').props.value");
        if (position!="90000") {
            std::printf("Slider midpoint expected 90000, received %.48s\n",position.c_str());
            return "intermediate value";
        }
        if (pixelCount(20,145,76,84,0x1db954)<120) return "hover stylesheet";
        if (pixelCount(152,168,71,89,0xf2f3f5)<150) return "visible thumb";
        // A 16px circle has narrow end rows. A fixed 4px radius left
        // nearly the full width at both edges even at this larger size.
        const auto footprint=[&]{ return pixelCount(148,172,68,92,0xf2f3f5); };
        if (footprint()>200) return "round slider thumb";
        if (runtime->debugRun("fixture.previousCss = fixture.style.textContent; fixture.style.textContent += ' #vc-spotify-player { --spotify: #b510da; }'; true")!="true" ||
            pixelCount(20,145,76,84,0xb510da)<120) return "theme override";
        host.setPanelCss("#app-mount .grabber_Ab3Cd9 {border-radius:0!important;}");
        if (footprint()<220) return "theme slider radius";
        host.setPanelCss("");
        if (footprint()>200) return "restored slider radius";
        SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(234,105));
        SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(234,105));
        runtime->tick();
        Sleep(140);
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(fixture.actions.pop())")!="[\"seek\",135000]") return "final seek";
        if (runtime->debugRun("fixture.host.dispatch(fixture.state);true")!="true") return "session readback";
        SendMessageW(layer,WM_MOUSELEAVE,0,0);
        runtime->tick();
        if (pixelCount(20,145,76,84,0xb510da)!=0) return "hover cleanup";
        if (runtime->debugRun("fixture.style.textContent=fixture.previousCss; true")!="true") return "restore CSS";
        return nullptr;
    };
    // A playing component advances its local timeline every second. Start
    // with a paused source, then repeat immediately after the first test's
    // playback readback starts a fresh interval. Keep both exact midpoints.
    if (runtime->debugRun("fixture.host.dispatch({...fixture.state,isPlaying:false});true")!="true") return 1;
    for (const bool playing : {false,true}) {
        const auto icons=runtime->debugRun("fixture.icons()");
        if (icons!=(playing ? "shuffle,previous,pause,next,repeat" : "shuffle,previous,play,next,repeat"))
            return 1;
        if (const auto* failure = slider()) {
            std::printf("FAIL native slider (%s): %s\n",playing ? "playing" : "paused",failure);
            host.stopAll(); DestroyWindow(client); CoUninitialize(); return 1;
        }
    }
    std::puts("PASS original slider CSS hover thumb override captured-drag seek");
    const auto menus = [&]() -> const char* {
        // Route requests to test-owned collectors, preserving the plugin's
        // original callbacks without changing the user's clipboard or apps.
        if (runtime->debugRun(R"JS((() => {
            if (BetterPhoenixUI.copy("denied") || BetterPhoenixUI.open("https://example.invalid")) return false;
            const output = fixture.output = [];
            BetterPhoenixUI.copy = s => { output.push(s); return true; };
            BetterPhoenixUI.open = s => { output.push(s); return true; };
            fixture.menu = () => fixture.nodes(document.popup);
            return true;
        })())JS") != "true") return "desktop action guard";
        runtime->tick();
        HWND popup = bp::test::openMenu(*runtime,client,104,21);
        if (!popup) return "song menu window";
        if (!bp::test::followClientMoves(*runtime,client,bp::test::panelFor(client),popup)) return "moving menu";
        host.setPanelCss(".bp-menu{background-color:#162650;}");
        runtime->tick();
        if (popup!=bp::test::popupFor(runtime->keyboardPanel()) ||
            !captureMenu(popup,workspace / L"quick-css-menu.png",RGB(22,38,80))) return "menu Quick CSS";
        host.setPanelCss("");
        runtime->tick();
        if (!captureMenu(popup, workspace / L"song-menu.png")) return "song pixels";
        if (runtime->debugRun("fixture.menu().filter(n=>n.tagName==='SVG').length") != "3" ||
            runtime->debugRun("fixture.menu().some(n=>n.textContent==='Copy Song Link')") != "true")
            return "song menu icons or labels";
        SendMessageW(popup,WM_KEYDOWN,VK_DOWN,0);
        SendMessageW(popup,WM_KEYDOWN,VK_RETURN,0);
        runtime->tick();
        if (IsWindow(popup) || runtime->debugRun("fixture.output.pop()") != "Night Drive") return "copy song name";
        popup = bp::test::openMenu(*runtime,client,104,21);
        if (!popup) return "reopen";
        bp::test::chooseMenuItem(*runtime,popup,100,57);
        if (IsWindow(popup) || runtime->debugRun("fixture.output.pop()") != "https://open.spotify.com/track/test-track")
            return "copy link";
        popup = bp::test::openMenu(*runtime,client,104,21);
        if (!popup) return "open link";
        bp::test::chooseMenuItem(*runtime,popup,100,94);
        if (IsWindow(popup) || runtime->debugRun("fixture.output.pop()") != "https://open.spotify.com/track/test-track")
            return "open URL";
        if (!edit("useSpotifyUris", true)) return "URI setting";
        popup = bp::test::openMenu(*runtime,client,104,21);
        if (!popup) return "open URI";
        bp::test::chooseMenuItem(*runtime,popup,100,94);
        if (runtime->debugRun("fixture.output.pop()") != "spotify:track:test-track" ||
            !edit("useSpotifyUris", false)) return "original URI preference";
        popup = bp::test::openMenu(*runtime,client,28,26);
        if (!popup || runtime->debugRun("fixture.menu().some(n=>n.id==='spotify-volume')") != "true") return "album menu";
        RECT bounds{};
        if (!GetWindowRect(popup,&bounds) || bounds.right-bounds.left!=240 || bounds.bottom-bounds.top<132)
            return "album dimensions";
        if (!captureMenu(popup, workspace / L"album-menu.png")) return "album pixels";
        bp::test::chooseMenuItem(*runtime,popup,120,116);
        Sleep(130);
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(fixture.actions.pop())") != "[\"volume\",50]") return "volume";
        SendMessageW(popup,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(120,116));
        SendMessageW(popup,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(171,116));
        runtime->tick();
        // Preview must survive the original callback's debounce without
        // changing volume. Release outside the track commits just once.
        Sleep(130);
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(fixture.actions)") != R"([["pause",0]])")
            return "volume changed while dragging";
        SendMessageW(popup,WM_LBUTTONUP,0,MAKELPARAM(171,160));
        runtime->tick(); // Deliver release before waiting for the plugin.
        Sleep(130);
        runtime->tick();
        if (runtime->debugRun("JSON.stringify(fixture.actions.pop())") != "[\"volume\",75]") return "drag";
        SendMessageW(popup,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(171,116));
        SendMessageW(popup,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(70,121));
        ReleaseCapture();
        runtime->tick();
        Sleep(130);
        runtime->tick();
        if (const auto remaining=runtime->debugRun("JSON.stringify(fixture.actions)"); remaining!="[[\"pause\",0]]") {
            std::printf("FAIL unexpected actions: %.160s\n", remaining.c_str());
            return "canceled drag";
        }
        SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
        runtime->tick();
        if (IsWindow(popup) || runtime->debugRun("typeof document.popup") != "undefined") return "cancel";
        // Use the same source and menu callbacks after the panel switches
        // from its fallback window to the connected input window.
        bp::test::FrameReceiver panelFrames,menuFrames;
        if (!panelFrames.listen(client) || !menuFrames.listen(client)) return "menu receiver";
        const auto legacy=bp::test::panelFor(client);
        const auto until=GetTickCount64()+3000;
        do {
            runtime->tick();
            if (GetPropW(legacy,bp::compat::panel::display::linkKey)) break;
            Sleep(32);
        } while (GetTickCount64()<until);
        if (!panelFrames.capture(client,legacy)) return "menu client connection";
        panelFrames.reader->acknowledge(GetTickCount64());
        runtime->tick();
        const auto panel=bp::test::panelFor(client);
        if (!panel || panel==legacy) return "menu parent redirect";
        bool resized=false;
        for (const UINT dpi:{120u,144u,192u,96u}) {
            panelFrames.reader->acknowledge(GetTickCount64());
            runtime->setPanelDpiResolver([dpi](HWND) { return dpi; });
            runtime->tick();
            if (bp::test::panelFor(client)!=panel) return "resize changed input window";
            if (panelFrames.reader->closed()) {
                if (resized || !panelFrames.capture(client,legacy,panel)) return "resize channel";
                panelFrames.reader->acknowledge(GetTickCount64());
                resized=true;
            }
            const auto px=[dpi](int value){return MulDiv(value,dpi,96);};
            const auto started=GetTickCount64();
            const auto opened=bp::test::openMenu(*runtime,client,px(104),px(21));
            RECT box{};
            const bool linked=opened && (GetWindowLongPtrW(opened,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP);
            const bool measured=opened && GetClientRect(opened,&box);
            if (!linked || !measured || box.right!=px(240)) {
                const auto current=bp::test::panelFor(client);
                POINT click{px(104),px(21)};
                const bool hit=current && ClientToScreen(current,&click) &&
                    SendMessageW(current,WM_NCHITTEST,0,MAKELPARAM(click.x,click.y))==HTCLIENT;
                std::printf("FAIL menu dpi=%u elapsed=%llu open=%d linked=%d measured=%d width=%ld expected=%d sameParent=%d hit=%d live=%d %ls\n",
                    dpi,GetTickCount64()-started,!!opened,int(linked),int(measured),box.right,px(240),
                    int(current==panel),int(hit),int(panelFrames.reader->live(GetTickCount64())),runtime->lastError().c_str());
                return !opened ? "scaled menu open" : !linked ? "scaled menu connection" : "scaled menu bounds";
            }
            const auto image=bp::test::menuImage(opened);
            if (!menuFrames.capture(client,image) || menuFrames.frame.info.width!=unsigned(px(240)))
                return "scaled menu client pixels";
            if (dpi==96) {
                panelFrames.reader->acknowledge(0);
                menuFrames.reader->acknowledge(GetTickCount64());
                runtime->tick();
                if (bp::test::panelFor(client)!=legacy || bp::test::popupFor(legacy)!=opened ||
                    !panelFrames.reader->closed()) return "menu parent fallback";
            }
            bp::test::chooseMenuItem(*runtime,opened,px(100),px(57));
            if (IsWindow(opened) || IsWindow(image) || !menuFrames.reader->closed() ||
                runtime->debugRun("fixture.output.pop()")!="https://open.spotify.com/track/test-track")
                return "scaled menu click or retirement";
        }
        runtime->setPanelDpiResolver({});
        if (!resized) return "missing resize";
        std::puts("PASS original menu connected pixels, copy callbacks and cleanup at 120 144 192 96 DPI");
        return nullptr;
    };
    if (const auto* failure = menus()) {
        std::printf("FAIL original context menu: %s\n",failure);
        host.stopAll(); DestroyWindow(client); CoUninitialize(); return 1;
    }
    std::puts("PASS original context menus mouse keyboard icons labels copy link volume escape");
    const auto events = runtime->debugRun(R"JS((() => {
        const {host, state, click, find, icons, actions, nodes} = globalThis.fixture;
        document.head.removeChild(globalThis.fixture.style);
        delete globalThis.fixture;
        click("previous"); click("next"); click("repeat"); click("shuffle");
        host.dispatch({ ...state, isPlaying: false, actual_repeat: "track", shuffle: true });
        if (icons() !== "shuffle,previous,play,next,repeat" ||
            !nodes().some(n => n.className?.includes("vc-spotify-shuffle-on"))) return "state update failed";
        click("play");
        if (JSON.stringify(actions) !== '[["pause",0],["seek",0],["next",0],["repeat",1],["shuffle",1],["play",0]]')
            return "callback request mismatch "+JSON.stringify(actions);
        if (!host.event(find("vc-spotify-album-image"), "onClick", {}) || !find("vc-spotify-album-expanded-wrapper"))
            return "original cover click failed";
        host.dispatch({ ...state, track: null, device: null });
        return !find("vc-spotify-player") && document.head.childNodes.some(n => n.textContent.includes("#vc-spotify-player {"));
    })())JS");
    if (events != "true") {
        std::printf("FAIL original component events: %.220s\n", events.c_str());
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    runtime->tick();
    if (bp::test::panelFor(client)) {
        std::puts("FAIL player layer survived retirement");
        host.stopAll(); DestroyWindow(client); CoUninitialize();
        return 1;
    }
    host.stop(pluginId);
    const auto memAfterStop = workingSetKb();
    bool stoppedClean = false;
    for (const auto& p : host.scan()) if (p.id == pluginId) stoppedClean = !p.running;
    if (!stoppedClean) { std::printf("FAIL: cleanup (still running after stop)\n"); DestroyWindow(client); CoUninitialize(); return 1; }

    DestroyWindow(client);
    CoUninitialize();

    std::printf("PASS spotify-js-live original-tree css svg events retirement pixels native-input cpu_ms=%llu mem_baseline_kb=%llu mem_after_start_kb=%llu "
                "mem_steady_kb=%llu mem_after_stop_kb=%llu (single-instant working-set samples)\n",
        cpuAfter - cpuBefore, memBaseline, memAfterStart, memSteady, memAfterStop);
    return 0;
}