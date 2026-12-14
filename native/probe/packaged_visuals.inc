// SPDX-License-Identifier: Apache-2.0
// Run only inside a fresh, verified portable extraction. The client below
// belongs to this test. Never use a Discord or user-supplied window.
#include "packaged_restarts.inc"
int packagedVisuals(bool restarts=false,HANDLE ready=nullptr,HANDLE quit=nullptr) {
    namespace fs=std::filesystem;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto dir=fs::current_path(),app=dir/L"betterphoenix.exe",workspace=dir/L"data";
    const auto assets=workspace/L".local/bundled/oneko-js";
    if (!dir.filename().wstring().starts_with(L"portable-") || fs::canonical(dir)!=dir ||
        !fs::is_regular_file(dir/L"portable.flag") || !fs::is_regular_file(app) || fs::canonical(app)!=app ||
        !fs::is_regular_file(assets/L"plugin.json") || fs::canonical(assets)!=assets) return 92;
    bp::PluginInfo plugin;
    plugin.id=L"oneko-js";
    plugin.capabilities=BPH_CAP_OVERLAY;
    plugin.entryFile=assets/L"assets/oneko-original.js";
    plugin.runtime=L"js";
    if (restarts) return restartWorkers(app,workspace,plugin);
    Window client;
    if (!client.create(-15000,-15000,640,WS_EX_NOREDIRECTIONBITMAP,true) ||
        !SetWindowPos(client.hwnd,nullptr,0,0,640,480,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) return 93;
    bp::addon::Worker worker;
    if (!ready && !worker.launch(app,workspace,plugin,client.hwnd,"",{})) {
        std::fwprintf(stderr,L"Could not start the packaged sprite: %ls\n",plugin.status.c_str());
        return 94;
    }
    using bp::VisualState;
    using enum bp::VisualState;
    static_assert(bp::combineVisuals(separate,attached)==mixed);
    static_assert(bp::combineVisuals(none,attached)==attached);
    static_assert(bp::combineVisuals(separate,separate)==separate);
    Window other;
    if (!other.create(-16500,-16500,64,0,true)) return 95;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    CHECK_CALL(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDCompositionDevice> comp;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> root;
    CHECK_CALL(dev.As(&dxgi));
    CHECK_CALL(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&comp)));
    CHECK_CALL(comp->CreateTargetForHwnd(client.hwnd,TRUE,&target));
    CHECK_CALL(comp->CreateVisual(&root));
    CHECK_CALL(target->SetRoot(root.Get()));
    CHECK_CALL(comp->Commit());
    display::Scene scene;
    scene.bind(client.hwnd,root.Get());
    std::unique_ptr<display::Service> service;
    const auto pump=[&](bool commit) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        if (service) service->wait(16);
        else Sleep(16);
        if (commit) {
            const auto ticket=scene.prepare();
            scene.committed(ticket,comp->Commit());
        }
        return ready || (worker.healthy(client.hwnd) && worker.visuals(other.hwnd)==none);
    };
    const auto layer=[&] { return packagedLayer(client.hwnd); };
    const auto cloaked=layerCloaked;
    if (ready) {
        service=std::make_unique<display::Service>(scene,app.wstring());
        if (!SetPropW(client.hwnd,testClientKey,client.hwnd) || !pump(true) || !SetEvent(ready)) return 114;
        unsigned generation{};
        if (scene.current(generation)!=client.hwnd) return 115;
        const auto until=[&](auto done) {
            const auto deadline=GetTickCount64()+8500;
            do {
                if (WaitForSingleObject(quit,0)!=WAIT_TIMEOUT || !pump(true)) return false;
                if (done()) return true;
            } while (GetTickCount64()<deadline);
            return false;
        };
        for (int i=-warmupCount;i<measuredCount;++i) {
            if (!until([&]{return service->active()==1 && scene.ready(generation);})) return 116;
            if (!until([&] {
                unsigned count{};
                packagedLayer(client.hwnd,&count);
                return !service->active() && !count;
            })) return 117;
            // The shared device stays cached during short pauses. Compare
            // idle readings only after the group has left the root visual.
            if ((i==-1 || i==measuredCount-1) &&
                (!until([&]{return !scene.ready(generation);}) || FAILED(comp->WaitForCommitCompletion()))) return 118;
            if (!SetEvent(ready)) return 119;
        }
        RemovePropW(client.hwnd,testClientKey);
        return WaitForSingleObject(quit,8000)==WAIT_OBJECT_0 ? 0 : 120;
    }
    const auto wait=[&](VisualState wanted) {
        const auto deadline=GetTickCount64()+6500;
        do {
            if (!pump(true)) return false;
            if (worker.visuals(client.hwnd)==wanted &&
                (wanted!=none || (!layer() && service && !service->active())) &&
                (wanted!=separate || (layer() && !cloaked(layer()))) &&
                (wanted!=attached || (service && service->active()==1 && cloaked(layer())))) return true;
        } while (GetTickCount64()<deadline);
        std::fprintf(stderr,"expected mode %u got %u with %zu visuals\n",static_cast<unsigned>(wanted),
            static_cast<unsigned>(worker.visuals(client.hwnd)),service?service->active():0);
        return false;
    };
    if (!wait(separate)) return 96;
    service=std::make_unique<display::Service>(scene,app.wstring());
    // Opening a service is insufficient. Withhold the host commit until
    // the worker has tried to publish a surface on the new connection.
    const auto fallback=layer();
    ULONGLONG offered{};
    for (auto until=GetTickCount64()+5000;GetTickCount64()<until;) {
        if (!pump(false) || worker.visuals(client.hwnd)!=separate || service->active() ||
            !fallback || cloaked(fallback)) return 97;
        if (!GetPropW(fallback,display::linkKey)) continue;
        const auto now=GetTickCount64();
        if (!offered) offered=now;
        if (now-offered>=650) break;
    }
    if (!offered || GetTickCount64()-offered<650) return 104;
    if (!wait(attached)) return 98;
    for (int n=0;n<64;++n) {
        if (!SetWindowPos(client.hwnd,nullptr,-15000+5*n,-15000-2*n,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) ||
            !pump(true) || worker.visuals(client.hwnd)!=attached || service->active()!=1 ||
            !cloaked(fallback)) return 99;
    }
    ShowWindow(client.hwnd,SW_HIDE);
    if (!wait(none)) return 100;
    ShowWindow(client.hwnd,SW_SHOWNOACTIVATE);
    if (!wait(attached)) return 101;
    service.reset();
    if (!wait(separate)) return 102;
    service=std::make_unique<display::Service>(scene,app.wstring());
    if (!wait(attached)) return 103;
    std::puts("PASS packaged worker confirms client frames, 64 moves, hidden, restored, disconnected and reattached");
    return 0;
}
