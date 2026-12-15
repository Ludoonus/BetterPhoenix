// SPDX-License-Identifier: Apache-2.0
// Live verification of the shared compatibility adapter: runs the ORIGINAL
// oneko.js through the JS runtime against the ORIGINAL sprite via the real
// PluginHost, checks observable lifecycle (ticks, rendered frames, style
// updates), start/stop/cleanup, failed-start cleanup and two-runtime
// isolation, and measures process CPU time and working set honestly.
// Exit code 0 + PASS on stdout is the gate; metrics are printed, never faked.
#include "../host.hpp"
#include "js_compat.hpp"
#include "frame_exchange_test.hpp"
#include "layer_motion_tests.hpp"
#include <string_view>
#include <objbase.h>
#include <psapi.h>
#include <cstdio>
#include <chrono>
#include <stdexcept>
#include <thread>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "psapi.lib")

namespace {

// Returns kernel+user CPU milliseconds, or throws on API failure.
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

// Working set in KB; each value is a single sampling instant (noise of a few
// hundred KB is normal), so deltas are indicative, not exact.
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

// A caller supplies one reviewed .plugin.js to the extracted desktop app.
// Discover it by file ownership. No wrapper name, DOM id or asset URL is
// required by this test. Use a test window and no system media session.
bool checkInstalledSprite(const bp::fs::path& workspace, HWND client) {
    bp::PluginHost host(workspace,client,bp::PluginHost::MediaMode::manual);
    host.setClientWindowResolver([client] { return client; });
    host.setMotionPreference([] { return false; });
    std::wstring id;
    for (const auto& p : host.scan()) {
        if (!p.singleFile || p.entryFile.parent_path()!=workspace/L"plugins") continue;
        if (!id.empty() || !p.available || p.running || p.enabled || p.spriteFile.empty() ||
            !bp::fs::is_regular_file(p.spriteFile)) return false;
        id=p.id;
    }
    if (id.empty()) return false;
    for (int pass=0;pass!=3;++pass) {
        if (!host.setEnabled(id,true)) return false;
        bp::compat::JsCompatRuntime* runtime=nullptr;
        for (const auto& p : host.scan())
            if (p.id==id && p.running) runtime=static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
        if (!runtime) return false;
        pumpFor(std::chrono::milliseconds(550));
        std::vector<uint8_t> pixels;
        int w{},h{};
        if (!runtime->overlayVisible() || !runtime->framesRendered() ||
            !runtime->paintCompositorSurface(pixels,w,h) || w<=0 || w>2048 || h<=0 || h>2048 ||
            pixels.size()!=size_t(w)*h*4 || !runtime->lastError().empty()) return false;
        size_t opaque{};
        for (size_t offset=3;offset<pixels.size();offset+=4) if (pixels[offset]) ++opaque;
        if (!opaque || opaque==size_t(w)*h) return false;
        std::printf("sprite cycle=%d size=%dx%d nonzero_alpha=%zu\n",pass+1,w,h,opaque);
        if (!runtime->invokeLifecycle("stop")) return false;
        runtime->tick();
        if (runtime->overlayVisible() || runtime->paintCompositorSurface(pixels,w,h)) return false;
        runtime->stop(); // Already invoked the script's stop callback above.
        if (!host.setEnabled(id,false)) return false;
        bool retired=false;
        for (const auto& p : host.scan()) if (p.id==id) retired=!p.enabled && !p.running && !p.jsRuntime;
        if (!retired) return false;
    }
    std::puts("PASS installed BetterDiscord sprite, three starts, transparent pixels and cleanup");
    return true;
}

// A passive, animated .plugin.js installed by the extracted app.
// Use a visible offscreen client. Show and hide it through Win32 so the
// script decides which timers to start, stop or resume.
bool checkInstalledDecoration(const bp::fs::path& workspace,HWND client,int width,int height) {
    using namespace std::chrono;
    if (!SetWindowPos(client,nullptr,-30000,-30000,width,height,SWP_NOZORDER|SWP_NOACTIVATE)) return false;
    bp::PluginHost host(workspace,client,bp::PluginHost::MediaMode::manual);
    host.setClientWindowResolver([client] { return client; });
    host.setMotionPreference([] { return false; });
    std::wstring id;
    for (const auto& p:host.scan()) {
        if (!p.singleFile || p.entryFile.parent_path()!=workspace/L"plugins") continue;
        if (!id.empty() || !p.available || p.running || p.enabled || !p.spriteFile.empty()) return false;
        id=p.id;
    }
    if (id.empty() || !host.setEnabled(id,true)) return false;
    bp::compat::JsCompatRuntime* runtime=nullptr;
    for (const auto& p:host.scan())
        if (p.id==id && p.running) runtime=static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
    if (!runtime) return false;
    const auto status=[&](const char* step) {
        std::printf("decoration %s frames=%llu visible=%d moving=%d interrupted=%d error=%ls tree=%.320s\n",
            step,runtime->framesRendered(),runtime->overlayVisible(),runtime->animationPending(),
            runtime->timedOut(),runtime->lastError().c_str(),
            runtime->debugRun("JSON.stringify([document.visibilityState,document.interactive||false,"
                "document.body.childElementCount,document.body.querySelectorAll('*').length])").c_str());
    };
    const auto show=[&](bool visible) {
        ShowWindow(client,visible ? SW_SHOWNOACTIVATE : SW_HIDE);
        runtime->tick();
        return runtime->debugRun("document.visibilityState")== (visible ? "visible" : "hidden");
    };
    if (!show(false) || !show(true)) { status("initial"); return false; }
    const auto start=steady_clock::now();
    const auto cpu=processCpuMs();
    unsigned painted=0,wide=0;
    std::vector<uint8_t> pixels;
    int w{},h{};
    for (int pass=0;pass<20;++pass) {
        pumpFor(milliseconds(240));
        if (runtime->timedOut() || !runtime->lastError().empty()) { status("script"); return false; }
        if (!runtime->overlayVisible() || !runtime->paintCompositorSurface(pixels,w,h)) continue;
        if (w<=0 || h<=0 || w>width || h>height || pixels.size()!=size_t(w)*h*4) return false;
        size_t ink=0;
        for (size_t i=3;i<pixels.size();i+=4) if (pixels[i]) ++ink;
        if (ink && ink<size_t(w)*h) {
            ++painted;
            if (w>2048 || h>2048) ++wide;
        }
    }
    const auto elapsed=duration_cast<milliseconds>(steady_clock::now()-start).count();
    std::printf("decoration samples=%u duration_ms=%lld cpu_ms=%llu working_set_kb=%llu\n",
        painted,static_cast<long long>(elapsed),processCpuMs()-cpu,workingSetKb());
    // An original plugin can choose random positions. The deterministic
    // viewport test separately requires pixels at both opposite corners.
    std::printf("decoration viewport=%dx%d wide_samples=%u\n",width,height,wide);
    status("active");
    if (painted<5 || runtime->framesRendered()<10 || !runtime->animationPending() ||
        runtime->debugRun("!document.interactive")!="true" || !show(false)) return false;
    const auto stopped=runtime->framesRendered();
    pumpFor(milliseconds(550));
    if (runtime->overlayVisible() || runtime->framesRendered()!=stopped || !show(true)) return false;
    pumpFor(milliseconds(700));
    status("resumed");
    if (!runtime->overlayVisible() || runtime->framesRendered()<=stopped || !runtime->invokeLifecycle("stop")) return false;
    runtime->tick();
    status("stopped");
    if (runtime->overlayVisible() || runtime->animationPending() ||
        runtime->paintCompositorSurface(pixels,w,h)) return false;
    runtime->stop();
    if (!host.setEnabled(id,false)) return false;
    for (const auto& p:host.scan()) if (p.id==id && !p.enabled && !p.running && !p.jsRuntime) {
        std::puts("PASS installed BetterDiscord decoration, visible pixels, native hide, resume and cleanup");
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="--motion-client") return bp::test::motionClient();
    if (argc < 2) { std::printf("usage: oneko-js-live-tests <workspace>\n"); return 2; }
    // The sprite decoder uses WIC, which requires COM on this thread.
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) { std::printf("FAIL: CoInitializeEx\n"); return 1; }
    const bp::fs::path workspace = bp::fs::path(argv[1]);
    const auto sprite = workspace / L"plugins/oneko-js/assets/oneko.gif";

    // Dummy "client" window so overlay coordinates resolve to a real screen
    // rect. The overlay clips to the client bounds (BD viewport semantics), so
    // the client must cover wherever the cat can be while visibility is
    // checked; cover the whole screen for that, then move it off-screen so
    // nothing flashes on the desktop afterwards.
    WNDCLASSEXW wc{ sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = dummyProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"OnekoJsLiveClient";
    RegisterClassExW(&wc);
    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    HWND client = CreateWindowExW(WS_EX_TOOLWINDOW, L"OnekoJsLiveClient", L"", WS_POPUP,
        -30000, -30000, screenW, screenH, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!client) { std::printf("FAIL: client window\n"); return 1; }
    // The overlay now tracks the client's visibility (BD/Vencord semantics:
    // the cat lives inside the client window), so the gate's client must be
    // shown; place it off-screen so the test never flashes on the desktop.
    ShowWindow(client, SW_SHOWNOACTIVATE);
    const bool decoration=argc==2 && std::string_view(argv[1])=="--installed-decoration";
    if (decoration || (argc==2 && std::string_view(argv[1])=="--installed-sprite")) {
        bool ok=false;
        try {
            const auto data=bp::fs::current_path()/L"data";
            ok=decoration ? checkInstalledDecoration(data,client,800,360) &&
                            checkInstalledDecoration(data,client,3840,2160) : checkInstalledSprite(data,client);
        }
        catch (const std::exception& error) { std::printf("Visual check: %s\n",error.what()); }
        DestroyWindow(client);
        CoUninitialize();
        if (!ok) std::puts("FAIL installed visual: check the approved assets and plugin lifecycle");
        return ok ? 0 : 1;
    }

    // ---- Failed-start cleanup: missing source must fail with an error and
    // ---- leave nothing registered for dispatch.
    {
        bp::compat::JsCompatRuntime broken(client, sprite, workspace / L"plugins/oneko-js/assets/does-not-exist.js");
        broken.setClientWindowResolver([client] { return client; });
        if (broken.start()) { std::printf("FAIL: missing source started\n"); return 1; }
        if (broken.error().empty()) { std::printf("FAIL: missing source gave no error\n"); return 1; }
        if (broken.tickCount() != 0) { std::printf("FAIL: failed start still ticked\n"); return 1; }
    }

    // ---- Two-runtime isolation: a second runtime with a distinct source
    // ---- must tick and style independently of the first.
    {
        bp::compat::JsCompatRuntime marker(client, sprite, workspace / L"marker.js");
        marker.setClientWindowResolver([client] { return client; });
        if (!marker.start()) { std::printf("FAIL: marker runtime start: %ls\n", marker.error().c_str()); return 1; }
        pumpFor(std::chrono::milliseconds(350));
        if (marker.tickCount() == 0) { std::printf("FAIL: marker runtime did not tick\n"); return 1; }
        if (!marker.overlayVisible()) { std::printf("FAIL: marker overlay window not visible\n"); return 1; }
        if (marker.lastError() != L"") { std::printf("FAIL: marker runtime error: %ls\n", marker.lastError().c_str()); return 1; }
        const std::wstring markerStyle = marker.styleValue("backgroundPosition");
        if (markerStyle != L"-96px -96px") { std::printf("FAIL: marker style drifted: %ls\n", markerStyle.c_str()); return 1; }
        marker.stop();
        if (marker.tickCount() == 0) { std::printf("FAIL: marker lost counters\n"); return 1; }
    }
    SetWindowPos(client, nullptr, -32000, -32000, 800, 600, SWP_NOACTIVATE | SWP_NOZORDER);

    // ---- Main lifecycle through the real PluginHost. ----
    bp::PluginHost host(workspace, client);
    host.setClientWindowResolver([client] { return client; });
    bool found = false;
    for (const auto& p : host.scan()) if (p.id == L"oneko-js") found = true;
    if (!found) { std::printf("FAIL: oneko-js not scanned\n"); return 1; }

    // The upstream script exits before creating a sprite on reduced-motion
    // desktops. Exercise both branches on every runner without touching SPI.
    host.setMotionPreference([] { return true; });
    if (!host.setEnabled(L"oneko-js", true)) return 1;
    pumpFor(std::chrono::milliseconds(350));
    bool reducedObserved = false;
    for (const auto& p : host.scan()) {
        if (p.id != L"oneko-js" || !p.running || !p.jsRuntime) continue;
        auto* quiet = static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
        reducedObserved = quiet->tickCount() && !quiet->overlayVisible() && !quiet->framesRendered() &&
            quiet->lastError().empty() && quiet->debugRun(
                "matchMedia('(prefers-reduced-motion: reduce)').matches && !document.getElementById('oneko')") == "true";
    }
    if (!reducedObserved || !host.setEnabled(L"oneko-js", false)) {
        std::puts("FAIL: reduced-motion Oneko must stay inactive"); return 1;
    }
    std::puts("PASS Oneko respects reduced motion without a sprite");
    host.setMotionPreference([] { return false; });
    const auto memBaseline = workingSetKb();
    host.setEnabled(L"oneko-js", true);
    if (!host.start(L"oneko-js")) { std::printf("FAIL: host start\n"); return 1; }
    const auto memAfterStart = workingSetKb();

    const auto cpuBefore = processCpuMs();
    pumpFor(std::chrono::milliseconds(3000));
    const auto cpuAfter = processCpuMs();
    const auto memSteady = workingSetKb();

    auto active = [&host]() -> bp::compat::JsCompatRuntime* {
        for (const auto& p : host.scan()) if (p.id == L"oneko-js" && p.running)
            return static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
        return nullptr;
    };
    auto* runtime = active();
    if (!runtime || !runtime->overlayVisible() || !runtime->framesRendered()) {
        std::printf("FAIL: enabled package did not present a sprite (active=%d ticks=%llu frames=%llu visible=%d)\n",
            runtime!=nullptr, runtime ? runtime->tickCount() : 0ull, runtime ? runtime->framesRendered() : 0ull,
            runtime && runtime->overlayVisible()); return 1;
    }
    const bool tracked=bp::test::externalMovement(runtime);
    runtime->setClientWindowResolver([client] { return client; });
    if (!tracked) { std::puts("FAIL: sprite during external client movement"); return 1; }
    runtime->tick();
    const auto frameDir = workspace / L".local/native";
    if (bp::fs::exists(frameDir / L"plugin-surface-oneko-js.json") ||
        bp::fs::exists(frameDir / L"plugin-surface-oneko-js.bgra")) {
        std::printf("FAIL: sprite used the disk channel\n"); return 1;
    }
    bp::test::PublishedFrames frames(*runtime,32*32*4);
    if (!frames.next(32,32)) { std::puts("FAIL missing shared sprite"); return 1; }
    const auto ticks = runtime->tickCount();
    ShowWindow(client, SW_HIDE);
    runtime->tick();
    if (!frames.next(0,0) || runtime->tickCount() != ticks || runtime->overlayVisible()) {
        std::printf("FAIL: hidden client kept rendering\n"); return 1;
    }
    ShowWindow(client, SW_SHOWNOACTIVATE);
    runtime->tick();
    if (runtime->tickCount() != ticks + 1 || !runtime->overlayVisible() || !frames.next(32,32)) return 1;
    frames.detach();
    if (!frames.next(0,0)) return 1;
    std::puts("PASS sprite composition channel pixels hide restore detach");
    const auto resources = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int i = 0; i < 10; ++i) {
        if (!host.setEnabled(L"oneko-js", false) || !host.setEnabled(L"oneko-js", true)) return 1;
        runtime = active();
        if (!runtime) return 1;
        runtime->tick();
        if (!runtime->overlayVisible() || runtime != active()) return 1;
    }
    if (GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) > resources + 1) {
        std::printf("FAIL: sprite GDI resources grew after ten enable/disable cycles\n"); return 1;
    }
    host.stop(L"oneko-js");
    const auto memAfterStop = workingSetKb();
    bool stoppedClean = false;
    for (const auto& p : host.scan()) if (p.id == L"oneko-js") stoppedClean = !p.running;
    if (!stoppedClean) { std::printf("FAIL: cleanup (still running after stop)\n"); return 1; }

    for (int arg=2; arg<argc; ++arg) {
        try {
            const auto id = host.installScript(bp::fs::path(argv[arg]));
            host.scan();
            if (id != (arg==2 ? L"oneko" : L"OnekoPlugin")) throw std::runtime_error("Unexpected wrapper ID");
            for (int pass = 0; pass < 3; ++pass) {
                if (!host.setEnabled(id, true)) {
                    std::printf("FAIL wrapper start: %ls\n", host.status(id).c_str()); return 1;
                }
                bp::compat::JsCompatRuntime* wrapped = nullptr;
                for (const auto& p : host.scan())
                    if (p.id == id && p.running) wrapped = static_cast<bp::compat::JsCompatRuntime*>(p.jsRuntime);
                if (!wrapped) throw std::runtime_error("Missing wrapper runtime");
                pumpFor(std::chrono::milliseconds(440));
                if (!wrapped->overlayVisible() || !wrapped->framesRendered() ||
                    wrapped->debugRun("document.getElementById('oneko')?.style.backgroundImage.includes('14bab15a755d0e35cd4ae19c931d96d306f99f42')") != "true")
                    throw std::runtime_error("Original wrapper did not show the pinned image");
                std::vector<uint8_t> spritePixels;
                int width{}, height{};
                if (!wrapped->paintCompositorSurface(spritePixels,width,height) || width!=32 || height!=32 ||
                    spritePixels.size()!=4096) throw std::runtime_error("No sprite surface");
                int visible = 0;
                for (size_t offset=3; offset<spritePixels.size(); offset+=4) if (spritePixels[offset]) ++visible;
                if (!visible || visible==1024) throw std::runtime_error("Expected transparent sprite pixels");
                if (arg==3 && wrapped->debugRun("typeof document.commitEvent + ':' + document.getElementById('oneko').style.zIndex")
                    != "undefined:9999") throw std::runtime_error("Expected the BetterDiscord wrapper without React");
                if (!wrapped->invokeLifecycle("stop") ||
                    wrapped->debugRun("document.getElementById('oneko') === null") != "true")
                    throw std::runtime_error("Wrapper left a connected sprite");
                wrapped->tick();
                if (wrapped->overlayVisible() || wrapped->paintCompositorSurface(spritePixels,width,height))
                    throw std::runtime_error("Detached sprite remained visible");
                if (!host.setEnabled(id, false)) throw std::runtime_error("Wrapper did not disable");
            }
            std::puts(arg==2 ? "PASS oneko-original-wrapper offline-fetch sprite stop reload"
                              : "PASS betterdiscord-oneko unmodified offline-fetch pixels lazy-react stop reload");
        } catch (const std::exception& e) {
            std::printf("FAIL source wrapper: %s\n", e.what());
            return 1;
        }
    }
    DestroyWindow(client);
    CoUninitialize();

    std::printf("PASS oneko-js-live cpu_ms=%llu mem_baseline_kb=%llu mem_after_start_kb=%llu "
                "mem_steady_kb=%llu mem_after_stop_kb=%llu (single-instant working-set samples)\n",
        cpuAfter - cpuBefore, memBaseline, memAfterStart, memSteady, memAfterStop);
    return 0;
}