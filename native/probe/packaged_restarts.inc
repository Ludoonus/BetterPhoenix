// SPDX-License-Identifier: Apache-2.0
// Keep the test manager and native composition host in distinct processes.
// The launcher passes anonymous events only to another copy of this probe.
constexpr wchar_t testClientKey[]=L"BetterPhoenix.Test.CompositionClient";
constexpr int warmupCount=5,measuredCount=100;

HWND packagedLayer(HWND client,unsigned* count=nullptr) {
    struct Layer { HWND client,window{}; unsigned count{}; };
    Layer result{client};
    EnumWindows([](HWND window,LPARAM data)->BOOL {
        auto& item=*reinterpret_cast<Layer*>(data);
        if (GetPropW(window,display::layerKey)==item.client && IsWindowVisible(window)) {
            item.window=window;
            ++item.count;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    if (count) *count=result.count;
    return result.count==1 ? result.window : nullptr;
}
bool layerCloaked(HWND window) {
    DWORD flags{};
    return window && SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&flags,sizeof(flags))) &&
        (flags&DWM_CLOAKED_APP);
}

struct ProcessUsage {
    DWORD handles{},user{},gdi{};
    SIZE_T bytes{};
    bool sample(HANDLE self) {
        PROCESS_MEMORY_COUNTERS_EX mem{};
        if (!GetProcessHandleCount(self,&handles) ||
            !GetProcessMemoryInfo(self,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem))) return false;
        bytes=mem.PrivateUsage;
        user=GetGuiResources(self,GR_USEROBJECTS);
        gdi=GetGuiResources(self,GR_GDIOBJECTS);
        return user!=0 && bytes!=0;
    }
    void include(const ProcessUsage& other) {
        handles=std::max(handles,other.handles);
        user=std::max(user,other.user);
        gdi=std::max(gdi,other.gdi);
        bytes=std::max(bytes,other.bytes);
    }
};

struct LifecycleUsage {
    ProcessUsage initial,peak,last;
    bool record(HANDLE process,int cycle) {
        if (!last.sample(process)) return false;
        if (cycle==-1) initial=peak=last;
        if (cycle>=0) peak.include(last);
        return true;
    }
    void print(const char* owner) const {
        std::printf("%s idle_start/peak/idle_end handles=%lu/%lu/%lu user=%lu/%lu/%lu gdi=%lu/%lu/%lu private=%zu/%zu/%zu\n",
            owner,initial.handles,peak.handles,last.handles,initial.user,peak.user,last.user,
            initial.gdi,peak.gdi,last.gdi,initial.bytes,peak.bytes,last.bytes);
    }
};

int restartWorkers(const std::filesystem::path& app,const std::filesystem::path& workspace,bp::PluginInfo& plugin) {
    namespace fs=std::filesystem;
    using Clock=std::chrono::steady_clock;
    Window other;
    if (!other.create(-16500,-16500,64,0,true)) return 95;
    Worker host;
    if (!host.launch(nullptr,L"--restart-host")) return 121;
    const auto ready=[&] {
        const HANDLE events[]{host.ready.value,host.process.value};
        return WaitForMultipleObjects(2,events,FALSE,10000)==WAIT_OBJECT_0;
    };
    if (!ready()) return 122;
    HWND client{};
    EnumThreadWindows(host.threadId,[](HWND w,LPARAM data)->BOOL {
        if (GetPropW(w,testClientKey)!=w) return TRUE;
        *reinterpret_cast<HWND*>(data)=w;
        return FALSE;
    },reinterpret_cast<LPARAM>(&client));
    DWORD owner{};
    if (!client || !GetWindowThreadProcessId(client,&owner) || owner!=GetProcessId(host.process.value)) return 123;

    LifecycleUsage manager,renderer;
    std::vector<double> frames,status;
    frames.reserve(measuredCount);
    status.reserve(measuredCount);
    for (int i=-warmupCount;i<measuredCount;++i) {
        const auto started=Clock::now();
        const auto elapsed=[&] { return std::chrono::duration<double,std::milli>(Clock::now()-started).count(); };
        HWND panel{};
        Handle child;
        {
            bp::addon::Worker worker;
            if (!worker.launch(app,workspace,plugin,client,"",{})) return 94;
            // Only a committed frame can cloak the fallback window. Status
            // follows on the worker heartbeat, so measure it independently.
            const auto wait=[&](auto done) {
                do {
                    MSG msg{};
                    while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
                    if (!worker.healthy(client) || worker.visuals(other.hwnd)!=bp::VisualState::none) return false;
                    if (done()) return true;
                    if (WaitForSingleObject(host.process.value,10)!=WAIT_TIMEOUT) return false;
                } while (elapsed()<6500);
                return false;
            };
            if (!wait([&]{panel=packagedLayer(client);return layerCloaked(panel);})) return 105;
            if (i>=0) frames.push_back(elapsed());
            if (!wait([&]{return worker.visuals(client)==bp::VisualState::attached;}) ||
                packagedLayer(client)!=panel || !layerCloaked(panel)) return 106;
            if (i>=0) status.push_back(elapsed());
            DWORD pid{};
            if (!GetWindowThreadProcessId(panel,&pid) || !pid || pid==GetCurrentProcessId() || pid==owner) return 107;
            child.value=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
            std::array<wchar_t,32768> image{};
            DWORD length=static_cast<DWORD>(image.size());
            if (!child.value || !QueryFullProcessImageNameW(child.value,0,image.data(),&length) ||
                !fs::equivalent(app,fs::path(image.data())) || WaitForSingleObject(child.value,0)!=WAIT_TIMEOUT) return 108;
        }
        DWORD code{};
        if (WaitForSingleObject(child.value,1000)!=WAIT_OBJECT_0 ||
            !GetExitCodeProcess(child.value,&code) || code || !ready()) {
            std::fprintf(stderr,"worker cycle %d did not retire cleanly, exit=%lu\n",i,code);
            return 109;
        }
        if (!CloseHandle(child.value)) return 109;
        child.value=nullptr;
        unsigned layers{};
        packagedLayer(client,&layers);
        if (IsWindow(panel) || layers) return 110;
        if (!manager.record(GetCurrentProcess(),i) || !renderer.record(host.process.value,i)) return 111;
        if ((i+1)%10==0) {
            const auto& result=manager.last;
            std::printf("%s %d handles=%lu user=%lu gdi=%lu private=%zu\n",i<0?"warmup":"retired",
                i<0?warmupCount:i+1,result.handles,result.user,result.gdi,result.bytes);
            std::fflush(stdout);
        }
    }
    if (!host.stop() || IsWindow(client)) return 112;
    std::sort(frames.begin(),frames.end());
    std::sort(status.begin(),status.end());
    std::printf("process_first_frame_ms median=%.2f p95=%.2f status_ms median=%.2f p95=%.2f\n",
        frames[49],frames[94],status[49],status[94]);
    manager.print("manager");
    renderer.print("renderer");
    const auto& first=manager.initial;
    const auto& last=manager.last;
    if (last.handles>first.handles+3 || last.user>first.user || last.gdi>first.gdi ||
        last.bytes>first.bytes+8*1024*1024) return 113;
    // The renderer owns the driver thread pool, which can add Windows
    // message queues. Its raw figures are reported separately. Require its
    // visual tree to retire and the host process to exit on every run.
    std::puts("PASS 100 packaged worker processes presented, exited normally and retired their windows and visuals");
    return 0;
}
