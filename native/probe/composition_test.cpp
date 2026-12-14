// SPDX-License-Identifier: Apache-2.0
#include "../plugins/compat/client_layer.hpp"
#include "../plugins/worker.hpp"
#include "../desktop/navigation_bounds.hpp"
#include "../desktop/navigation_surface.hpp"
#include "../plugins/compat/panel_tooltip.hpp"
#include "../plugins/compat/menu_surface.hpp"
#include "../plugins/compat/dialog_frame.hpp"
#include "../plugins/compat/dialog_backdrop.hpp"
#include "../plugins/compat/composition_service.hpp"
#include <thread>
#include <atomic>
// Pass --visible explicitly to sample only the small test-owned marker strip.
// No Discord window, client data, installed plugin or audio session is used.
#include "../plugins/compat/composition_layer.hpp"
#include "../plugins/compat/layer_publisher.hpp"
#include <dwmapi.h>
#include <psapi.h>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <vector>
#include <chrono>

using namespace bp::compat::panel;
using Microsoft::WRL::ComPtr;
namespace {
constexpr int marker=32, strip=208, height=20;
constexpr DWORD primary=0xff5ce2ac, secondary=0xfff7a083, changed=0xff90a1ff;
constexpr size_t capacity=marker*6*sizeof(DWORD);
struct Handle {
    HANDLE value{};
    explicit Handle(HANDLE handle=nullptr):value(handle) {}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle(){ if (value) CloseHandle(value); }
};

int produce(HANDLE mapping,HANDLE ready,HANDLE advance) {
    FrameExchange out(mapping,ready,capacity,true);
    std::array<DWORD,marker*6> pixels{};
    const auto send=[&](unsigned seq,unsigned width,DWORD color) {
        pixels.fill(color);
        return out.publish({{seq,0,9,width,6},pixels.data()});
    };
    if (!out || out.publish({{1,0,9,marker+1,6},pixels.data()}) ||
        out.publish({{1,0,9,UINT_MAX,UINT_MAX},pixels.data()})) return 2;
    // The client deliberately consumes none of the first 999 frames.
    for (unsigned n=1;n<=1000;++n) if (!send(n,marker,n==1000 ? secondary : n)) return 3;
    if (WaitForSingleObject(advance,15000)!=WAIT_OBJECT_0 || !send(1001,marker/2,changed)) return 4;
    if (WaitForSingleObject(advance,3000)!=WAIT_OBJECT_0 || !out.publish({{1002},nullptr})) return 5;
    if (WaitForSingleObject(advance,3000)!=WAIT_OBJECT_0 || !send(1003,marker,secondary)) return 6;
    // Leave a pending repaint on exit. A dead producer must never be able
    // to replace the panel that the client is retiring.
    return WaitForSingleObject(advance,3000)==WAIT_OBJECT_0 && send(1004,marker,changed) ? 0 : 7;
}

struct Worker {
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle mapping{CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,
        DWORD(FrameExchange::mappingBytes(capacity)),nullptr)};
    Handle ready{CreateEventW(&sa,FALSE,FALSE,nullptr)};
    Handle advance{CreateEventW(&sa,FALSE,FALSE,nullptr)};
    Handle process;
    DWORD threadId{};
    FrameExchange input{mapping.value,ready.value,capacity,false};
    bool start(HWND client=nullptr,bool modal=false) {
        return launch(client,client ? (modal?L"--modal":L"--layer") : L"--produce");
    }
    bool launch(HWND client,const wchar_t* action) {
        if (!input || !advance.value) return false;
        wchar_t exe[4096]{},args[144]{};
        const auto n=GetModuleFileNameW(nullptr,exe,4096);
        if (!n || n>=4096) return false;
        HANDLE handles[]{mapping.value,ready.value,advance.value};
        swprintf_s(args,L"worker %ls %llu %llu %llu",action,
            client ? reinterpret_cast<UINT_PTR>(client) : reinterpret_cast<UINT_PTR>(mapping.value),
            reinterpret_cast<UINT_PTR>(ready.value),reinterpret_cast<UINT_PTR>(advance.value));
        STARTUPINFOEXW si{};
        si.StartupInfo.cb=sizeof(si);
        SIZE_T size{};
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        std::vector<BYTE> storage(size);
        si.lpAttributeList=reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&size)) return false;
        PROCESS_INFORMATION child{};
        const bool ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            handles,sizeof(handles),nullptr,nullptr) && CreateProcessW(exe,args,nullptr,nullptr,TRUE,
            CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&child);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!ok) return false;
        CloseHandle(child.hThread);
        process.value=child.hProcess;
        threadId=child.dwThreadId;
        return true;
    }
    bool expect(VisualFrame& frame,unsigned sequence,unsigned width,DWORD color) {
        if (sequence!=1000 && !SetEvent(advance.value)) return false;
        const HANDLE waits[]{ready.value,process.value};
        const auto start=GetTickCount64();
        while (GetTickCount64()-start<3000) {
            if (WaitForMultipleObjects(2,waits,FALSE,2000)!=WAIT_OBJECT_0) return false;
            const auto state=input.receive(frame);
            if (state==FrameExchange::Result::invalid) return false;
            if (state==FrameExchange::Result::empty || frame.info.sequence<sequence) continue;
            if (frame.info.sequence!=sequence || frame.info.width!=width ||
                input.receive(frame)!=FrameExchange::Result::empty) return false;
            if (!width) return !frame.pixels;
            if (frame.info.height!=6 || frame.info.x!=0 || frame.info.y!=9) return false;
            const auto* p=static_cast<const DWORD*>(frame.pixels);
            return std::all_of(p,p+width*6,[&](DWORD v){ return v==color; });
        }
        return false;
    }
    bool stop() {
        DWORD code{};
        return SetEvent(advance.value) && WaitForSingleObject(process.value,3000)==WAIT_OBJECT_0 &&
            GetExitCodeProcess(process.value,&code) && code==0;
    }
    ~Worker() {
        if (process.value) for (int n=0;n<5 && WaitForSingleObject(process.value,20)==WAIT_TIMEOUT;++n)
            SetEvent(advance.value);
    }
};

bool clipping() {
    Worker peer;
    auto sender=std::make_shared<FrameExchange>(peer.mapping.value,peer.ready.value,capacity,true);
    if (!peer.input || !*sender || sender->live(1000)) return false;
    if (sender->acknowledge(1000) || !peer.input.acknowledge(1000) || peer.input.acknowledge(1000)) return false;
    if (!sender->live(984) || !sender->live(2600) || sender->live(2601) || sender->live(900)) return false;
    if (peer.input.acknowledge(0) || sender->live(1000) || !peer.input.acknowledge(1001) ||
        peer.input.acknowledge(0)) return false;
    LayerPublisher output(sender);
    const RECT slot{14,71,14+marker,77};
    std::array<DWORD,marker*6> pixels{};
    pixels.fill(secondary);
    Popovers holes;
    holes.add({11,0,marker,6});
    holes.add({8,3,16,9});
    VisualFrame frame;
    output.present(pixels.data(),slot,holes,true);
    if (peer.input.receive(frame)!=FrameExchange::Result::ready ||
        frame.info.x!=slot.left || frame.info.y!=slot.top || frame.bytes()!=capacity) return false;
    for (int y=0;y<6;++y) for (int x=0;x<marker;++x) {
        const bool covered=x>=11 || (x>=8 && y>=3);
        if (static_cast<const DWORD*>(frame.pixels)[y*marker+x]!=(covered?0u:secondary)) return false;
    }
    output.present(pixels.data(),slot,holes,false);
    if (peer.input.receive(frame)!=FrameExchange::Result::empty) return false;
    output.present(pixels.data(),slot,{},false);
    if (peer.input.receive(frame)!=FrameExchange::Result::ready || frame.info.sequence!=2 ||
        std::memcmp(frame.pixels,pixels.data(),capacity)) return false;
    holes.full=true;
    output.present(pixels.data(),slot,holes,false);
    if (peer.input.receive(frame)!=FrameExchange::Result::ready || frame.pixels) return false;
    output.hide();
    if (peer.input.receive(frame)!=FrameExchange::Result::empty) return false;
    output.present(pixels.data(),slot,{},false);
    if (peer.input.receive(frame)!=FrameExchange::Result::ready || frame.info.sequence!=4 ||
        std::memcmp(frame.pixels,pixels.data(),capacity)) return false;
    return true;
}

bool translatedLink() {
    bp::navigation::LinkBounds link;
    RECT first{200,120,920,600},after{-1250,264,-530,744},box{};
    if (link.sample(first,false,10,box)) return false;
    link.observe(first,{214,150,369,182},20);
    RECT expected{-1236,294,-1081,326};
    for (int i=1;i<=32;++i) {
        OffsetRect(&after,27,-3);
        OffsetRect(&expected,27,-3);
        if (!link.sample(after,true,20+125*i,box) || !EqualRect(&box,&expected)) return false;
    }
    if (!link.sample(after,false,4145,box) || link.sample(after,false,4521,box)) return false;
    link.observe(first,{214,150,369,182},5100);
    ++after.right;
    if (link.sample(after,true,5110,box)) return false;
    link.clear();
    return !link.sample(first,true,5112,box);
}

int transport() {
    if (!translatedLink()) return 84;
    std::puts("PASS client-local outline survives continuous drag and rejects resize, expiry and removal");
    if (!clipping()) return 9;
    std::puts("PASS shared popup holes, unchanged frame, full occlusion and recovery");
    Worker worker;
    VisualFrame frame;
    if (!worker.start() || !worker.expect(frame,1000,marker,secondary) ||
        !worker.expect(frame,1001,marker/2,changed) || !worker.expect(frame,1002,0,0) ||
        !worker.expect(frame,1003,marker,secondary) || !worker.stop()) return 10;
    if (worker.input.receive(frame)!=FrameExchange::Result::ready || frame.info.sequence!=1004) return 8;
    std::puts("PASS cross-process composition frames, size bounds, latest pixels, resize, clear and exit");
    return 0;
}
struct Window {
    HWND hwnd{};
    ~Window(){ if (hwnd) DestroyWindow(hwnd); }
    // The host needs normal z-order and SS_NOTIFY for real hit testing.
    // A plain STATIC would pass clicks to an unrelated desktop window.
    bool create(int x,int y,int w,DWORD style,bool input=false) {
        hwnd=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|(input?0:WS_EX_TOPMOST)|style,L"Static",L"",
            WS_POPUP|(input?SS_NOTIFY:0),x,y,w,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!hwnd) return false;
        ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        return true;
    }
};
struct Sampler {
    HDC dc=GetDC(nullptr);
    HDC mem=CreateCompatibleDC(dc);
    DWORD* bits{};
    HBITMAP bmp{};
    HGDIOBJ old{};
    ~Sampler() {
        if (old) SelectObject(mem,old);
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        if (dc) ReleaseDC(nullptr,dc);
    }
    bool open() {
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),strip,-height,1,32,BI_RGB};
        bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,reinterpret_cast<void**>(&bits),nullptr,0);
        if (!mem || !bmp || !bits) return false;
        old=SelectObject(mem,bmp);
        return old!=nullptr;
    }
    bool sample(int x,int y) {
        return SUCCEEDED(DwmFlush()) && BitBlt(mem,0,0,strip,height,dc,x,y,SRCCOPY|CAPTUREBLT) && GdiFlush();
    }
    int locate(int row,DWORD rgb,int len) const {
        int start=-1,count=0;
        for (int x=0;x<strip;++x) {
            const auto pixel=bits[row*strip+x];
            bool match=true;
            for (int c=0;c<24;c+=8) if (std::abs(int((pixel>>c)&255)-int((rgb>>c)&255))>4) match=false;
            if (match) { if (start<0) start=x; ++count; }
            else if (count && count<len) return -1;
        }
        return count==len ? start : -1;
    }
};

#define CHECK_CALL(action) do { const auto result=(action); if (FAILED(result)) { \
    std::printf("FAIL line=%d HRESULT=%08lx\n",__LINE__,result); return 21; } } while(0)
int visible() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RECT work{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0)) return 11;
    const int x=work.right-strip-16,y=work.bottom-height-12;
    Window background,client;
    if (!background.create(x,y,strip,0) || !client.create(x,y,marker,WS_EX_NOREDIRECTIONBITMAP)) return 12;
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
    CompositionLayer clientContent(comp.Get(),root.Get()),plugin(comp.Get(),root.Get());
    std::array<DWORD,marker*height> base{};
    base.fill(primary);
    CHECK_CALL(clientContent.submit(ctx.Get(),{{1,0,0,marker,height},base.data()}));
    Worker worker;
    VisualFrame frame;
    if (!worker.start() || !worker.expect(frame,1000,marker,secondary)) return 13;
    CHECK_CALL(plugin.submit(ctx.Get(),frame));
    if (plugin.submit(ctx.Get(),frame)!=S_FALSE) return 14;
    CHECK_CALL(comp->Commit());
    CHECK_CALL(comp->WaitForCommitCompletion());
    Sampler read;
    if (!read.open()) return 15;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    int samples=0,missing=0,moved=0,drift=0,last=-1;
    // The worker is blocked and the host never resubmits a frame during motion.
    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        const auto us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
        if (us>=3200000) break;
        constexpr int span=strip-marker;
        const auto offset=int(us*4/5000)%(span*2);
        if (!SetWindowPos(client.hwnd,nullptr,x+(offset<=span?offset:span*2-offset),y,0,0,
                SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE) || !read.sample(x,y)) return 16;
        if (us<200000) continue;
        const int a=read.locate(3,primary,marker),b=read.locate(12,secondary,marker);
        if (a<0 || b<0) { ++missing; continue; }
        ++samples;
        if (last!=a) ++moved;
        last=a;
        drift=std::max(drift,std::abs(a-b));
    }
    std::printf("Client visual frames=%d missing=%d positions=%d maximum drift=%d px\n",samples,missing,moved,drift);
    if (samples<60 || moved<50 || missing>samples/10 || drift) return 17;
    const auto verify=[&](DWORD color,int len) {
        if (FAILED(comp->Commit()) || FAILED(comp->WaitForCommitCompletion())) return false;
        for (int i=0;i<12;++i) {
            if (!read.sample(x,y)) return false;
            const int a=read.locate(3,primary,marker);
            if (a>=0 && a==read.locate(12,color,len) &&
                (len==marker || read.locate(12,primary,marker-len)==a+len)) return true;
        }
        return false;
    };
    if (!worker.expect(frame,1001,marker/2,changed)) return 18;
    CHECK_CALL(plugin.submit(ctx.Get(),frame));
    if (!verify(changed,marker/2)) return 19;
    if (!worker.expect(frame,1002,0,0)) return 20;
    CHECK_CALL(plugin.submit(ctx.Get(),frame));
    if (!verify(primary,marker)) return 22;
    if (!SetEvent(worker.advance.value) || WaitForSingleObject(worker.ready.value,3000)!=WAIT_OBJECT_0) return 23;
    if (plugin.consume(ctx.Get(),worker.input,worker.process.value)!=S_OK) return 26;
    if (!verify(secondary,marker) || !worker.stop()) return 24;
    if (plugin.consume(ctx.Get(),worker.input,worker.process.value)!=S_OK) return 27;
    if (!verify(primary,marker) || plugin.consume(ctx.Get(),worker.input,worker.process.value)!=S_FALSE) return 25;
    std::puts("PASS client visual follows movement, shrinks, clears and retires without a client redraw");
    return 0;
}
// Sample only our test label. A cloaked HWND proves that the fallback
// window cannot supply the observed pixels.
HWND composedLabel(HWND client,DWORD threadId,LPCWSTR key=display::tooltipKey) {
    struct Match { HWND client,window; LPCWSTR key; } found{client,nullptr,key};
    EnumThreadWindows(threadId,[](HWND window,LPARAM lp)->BOOL {
        auto& match=*reinterpret_cast<Match*>(lp);
        if (GetPropW(window,match.key)!=match.client) return TRUE;
        DWORD cloak{};
        if (SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloak,sizeof(cloak))) && (cloak&DWM_CLOAKED_APP)) {
            match.window=window;
            return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&found));
    return found.window;
}
constexpr int labelWidth=208, labelHeight=180;
constexpr UINT outlineMenu=WM_APP+21;
constexpr DWORD menuColor=0xffffbe38, resizedColor=0xffd156b6, borderColor=0xff36b2ee;

int presentWorker(HWND client,HANDLE acknowledged,HANDLE close) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    POINT origin{};
    if (!ClientToScreen(client,&origin)) return 31;
    Window layer;
    if (!layer.create(origin.x,origin.y,marker,WS_EX_LAYERED)) return 32;
    if (!SetPropW(layer.hwnd,display::layerKey,client)) return 33;
    HDC dc=CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader={sizeof(BITMAPINFOHEADER),marker,-6,1,32,BI_RGB};
    DWORD* bits{};
    auto bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,reinterpret_cast<void**>(&bits),nullptr,0);
    if (!dc || !bits || !bitmap) return 34;
    auto old=SelectObject(dc,bitmap);
    std::fill(bits,bits+marker*6,secondary);
    POINT dst{origin.x,origin.y+9},zero{};
    SIZE size{marker,6};
    BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(layer.hwnd,nullptr,&dst,&size,dc,&zero,0,&blend,ULW_ALPHA)) return 35;
    // The top three rows of the plugin are covered by a passive notification.
    // Leave its worker HWND stationary during the move just like the main layer.
    Window toast;
    if (!toast.create(origin.x,origin.y+9,marker,WS_EX_LAYERED|WS_EX_TRANSPARENT) ||
        !SetPropW(toast.hwnd,display::toastKey,client)) return 39;
    std::array<DWORD,marker*3> feedback{};
    feedback.fill(changed);
    // Reuse the bitmap for the passive fallback, then restore the panel source.
    std::copy(feedback.begin(),feedback.end(),bits);
    SIZE toastSize{marker,3};
    if (!UpdateLayeredWindow(toast.hwnd,nullptr,&dst,&toastSize,dc,&zero,0,&blend,ULW_ALPHA) || !GdiFlush()) return 57;
    std::fill(bits,bits+marker*6,secondary);
    // Open a menu before the notification is connected. Two opaque rows
    // straddle a transparent gap. Row 9 competes with the notification and
    // panel. The empty row 10 must still reach the underlying panel.
    Window menuInput;
    MenuSurface menu;
    std::vector<uint8_t> menuPixels(marker*4*4);
    std::array<DWORD,marker> band{};
    band.fill(menuColor);
    for (int row:{0,2}) std::memcpy(menuPixels.data()+row*marker*4,band.data(),sizeof(band));
    if (!menuInput.create(origin.x,origin.y+7,marker,WS_EX_NOREDIRECTIONBITMAP) ||
        !menu.begin(menuInput.hwnd,client) ||
        !menu.place(menuInput.hwnd,client,origin,{origin.x,origin.y+7},marker,4,menuPixels,true) ||
        !menu.clip(menuInput.hwnd,client,{},menuPixels)) return 60;
    display::ClientLayer output,notice;
    bp::navigation::OutlineSurface outline;
    Popovers covers;
    Tooltip label;
    const Hint hint{{60,16,148,20},L"Sync","bottom","info"};
    bool signaled=false,resized=false;
    std::array<DWORD,marker*6> larger{};
    larger.fill(resizedColor);
    HWND original=layer.hwnd;
    size_t reserved=capacity;
    const auto start=GetTickCount64();
    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if (msg.message==outlineMenu) {
                covers={};
                if (msg.wParam) covers.add({0,1,6,2});
            } else DispatchMessageW(&msg);
        }
        if (!menu.clip(menuInput.hwnd,client,{},menuPixels)) return 61;
        notice.prepare(toast.hwnd,client,sizeof(feedback),true,false);
        notice.present(feedback.data(),{0,9,marker,12},{},false);
        if (GetPropW(toast.hwnd,display::layerKey)) return 56;
        if (output.prepare(layer.hwnd,client,reserved,true)) {
            label.close();
            if (!signaled || output.active() || !(GetWindowLongPtrW(layer.hwnd,GWL_EXSTYLE)&WS_EX_LAYERED)) return 36;
            ShowWindow(layer.hwnd,SW_SHOWNOACTIVATE);
            signaled=false;
            SetEvent(acknowledged);
        }
        if (output.active() && !resized) {
            // A DPI increase crossed a mapping tier. Publish a different
            // color with sequence one to prove the old surface was replaced.
            const auto input=layer.hwnd;
            const auto previous=GetPropW(original,display::linkKey);
            reserved=display::capacity(0)+1;
            if (output.prepare(layer.hwnd,client,reserved,true) || !output.active() ||
                layer.hwnd!=input || GetPropW(original,display::linkKey)!=previous) return 67;
            output.present(larger.data(),{0,9,marker,15},{},true);
            if (GetPropW(original,display::linkKey)==previous) return 68;
            resized=true;
        } else output.present(resized ? larger.data() : bits,{0,9,marker,15},{},false);
        // Register the outline last. Its bottom edge overlaps the panel,
        // and the two vertical edges must leave the middle fully clear.
        const RECT link{origin.x,origin.y+1,origin.x+marker,origin.y+15};
        if (!outline.draw(client,link,origin,{1,RGB(0x36,0xb2,0xee)},96,covers)) return 85;
        if (output.active() && notice.active() && !signaled) {
            ShowWindow(layer.hwnd,SW_SHOWNOACTIVATE);
            label.update(layer.hwnd,origin,hint,client,origin,{labelWidth,labelHeight});
            if (!label.yieldToNative({})) return 58;
            if (composedLabel(client,GetCurrentThreadId(),display::navigationKey) &&
                composedLabel(client,GetCurrentThreadId()) &&
                composedLabel(client,GetCurrentThreadId(),display::menuKey)) {
                signaled=true;
                SetEvent(acknowledged);
            }
        }
        if (GetTickCount64()-start>12000) return 37;
        if (MsgWaitForMultipleObjectsEx(1,&close,12,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0) break;
    }
    outline.reset();
    menu.reset();
    label.close();
    notice.reset(toast.hwnd);
    output.reset(layer.hwnd);
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return signaled?0:38;
}

int modalWorker(HWND client,HANDLE acknowledged,HANDLE close) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Window panel;
    if (!panel.create(0,0,marker,WS_EX_NOREDIRECTIONBITMAP)) return 70;
    Sampler buffer;
    if (!buffer.open()) return 71;
    std::fill(buffer.bits,buffer.bits+strip*height,menuColor);
    DialogFrame frame;
    DialogBackdrop backdrop([]{});
    bool connected=false,first=true;
    const auto start=GetTickCount64();
    for (;;) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        RECT view{};
        POINT origin{};
        if (!GetClientRect(client,&view) || !ClientToScreen(client,&origin)) return 72;
        const LONG x=(view.right-marker)/2,y=(view.bottom-height)/2;
        POINT target{origin.x+x,origin.y+y};
        if (!SetWindowPos(panel.hwnd,nullptr,target.x,target.y,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOZORDER) ||
            !frame.present(panel.hwnd,client,target,origin,{view.right,view.bottom},{x,y,x+marker,y+height},
                buffer.mem,buffer.bits,first,{}) ||
            !backdrop.present(panel.hwnd,client,origin,view.right,view.bottom,true,frame.active())) return 73;
        first=false;
        if (connected!=frame.active()) {
            connected=frame.active();
            SetEvent(acknowledged);
        }
        if (GetTickCount64()-start>12000) return 74;
        if (MsgWaitForMultipleObjectsEx(1,&close,12,QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0) break;
    }
    return connected ? 0 : 75;
}

int connection() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RECT work{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0)) return 40;
    const int x=work.right-labelWidth-116,y=work.bottom-labelHeight-12;
    Window background,client;
    if (!background.create(x,y,strip,0,true) || !client.create(x,y,labelWidth,WS_EX_NOREDIRECTIONBITMAP,true) ||
        !SetWindowPos(client.hwnd,nullptr,0,0,labelWidth,labelHeight,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) return 41;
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
    CompositionLayer baseLayer(comp.Get(),root.Get());
    std::array<DWORD,marker*height> base{};
    base.fill(primary);
    CHECK_CALL(baseLayer.submit(ctx.Get(),{{1,0,0,marker,height},base.data()}));
    CHECK_CALL(comp->Commit());
    wchar_t exe[4096]{};
    if (!GetModuleFileNameW(nullptr,exe,4096)) return 42;
    display::Scene scene;
    scene.bind(client.hwnd,root.Get());
    struct Listener {
        std::atomic<bool> stop{},suspend{};
        std::thread thread;
        ~Listener(){stop=true;thread.join();}
    } listener;
    listener.thread=std::thread([&] {
        while (!listener.stop) {
            if (listener.suspend) { Sleep(10); continue; }
            display::Service service(scene,exe);
            while (!listener.stop && !listener.suspend) service.wait(40);
        }
    });
    Worker worker;
    if (!worker.start(client.hwnd)) return 43;
    const auto transition=[&](Worker& child) {
        const auto start=GetTickCount64();
        while (GetTickCount64()-start<6000) {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            const auto ticket=scene.prepare();
            scene.committed(ticket,comp->Commit());
            const HANDLE waits[]{child.ready.value,child.process.value};
            const auto result=WaitForMultipleObjects(2,waits,FALSE,10);
            if (result!=WAIT_TIMEOUT) return result==WAIT_OBJECT_0;
        }
        return false;
    };
    if (!transition(worker)) return 44;
    Sampler read;
    if (!read.open()) return 45;
    const auto sample=[&](int offset,bool active,bool connected=true,bool clipped=false) {
        for (int i=0;i<24;++i) {
            if (!read.sample(x,y)) return false;
            const int edge=active ? 1 : 0;
            const int cut=clipped ? 6 : 0;
            const auto line=read.locate(1,active ? borderColor : primary,marker-cut);
            if (clipped && read.locate(1,primary,cut)!=offset) continue;
            const auto top=read.locate(3,primary,marker-2*edge);
            const auto overlap=read.locate(14,active ? resizedColor : primary,marker);
            const auto bottom=read.locate(12,active ? connected ? resizedColor : secondary : primary,marker);
            const auto middle=read.locate(10,active ? changed : primary,marker);
            const auto menuTop=read.locate(7,active ? menuColor : primary,marker);
            const auto menuBottom=read.locate(9,active ? menuColor : primary,marker);
            const auto gap=read.locate(8,primary,marker-2*edge);
            if (line==offset+cut && top==offset+edge && bottom==offset && middle==offset && gap==offset+edge &&
                (!connected || overlap==offset) &&
                menuTop==offset && (!connected || menuBottom==offset)) return true;
        }
        return false;
    };
    const auto outline=composedLabel(client.hwnd,worker.threadId,display::navigationKey);
    RECT fixed{};
    if (!outline || !GetWindowRect(outline,&fixed) || GetPropW(outline,display::layerKey) ||
        GetPropW(outline,display::toastKey) || WindowFromPoint({x+12,y+1})!=client.hwnd) return 86;
    const auto menu=composedLabel(client.hwnd,worker.threadId,display::menuKey);
    if (!menu) return 62;
    const auto tip=composedLabel(client.hwnd,worker.threadId);
    RECT labelBox{};
    if (!tip || !GetWindowRect(tip,&labelBox)) return 59;
    const auto labelVisible=[&](int offset) {
        for (int i=0;i<12;++i) {
            if (FAILED(DwmFlush())) return false;
            const auto pixel=GetPixel(read.dc,(labelBox.left+labelBox.right)/2+offset,labelBox.top+3);
            if (std::abs(int(GetRValue(pixel))-66)<=4 && std::abs(int(GetGValue(pixel))-80)<=4 &&
                std::abs(int(GetBValue(pixel))-198)<=4) return true;
        }
        return false;
    };
    if (!sample(0,true) || !labelVisible(0)) return 46;
    const auto popup=[&](int offset,bool connected,bool open) {
        return PostThreadMessageW(worker.threadId,outlineMenu,open,0) && sample(offset,true,connected,open);
    };
    if (!popup(0,true,true)) return 90;
    const POINT hit{x+12,y+10};
    auto overlay=WindowFromPoint(hit);
    DWORD pid{};
    if (!GetWindowThreadProcessId(overlay,&pid) || pid!=GetProcessId(worker.process.value)) return 47;
    const auto menuHit=WindowFromPoint({x+12,y+9});
    if (menuHit==overlay || GetWindowThreadProcessId(menuHit,nullptr)!=worker.threadId ||
        !(GetWindowLongPtrW(menuHit,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)) return 63;
    if (!SetWindowPos(client.hwnd,nullptr,x+100,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER)) return 48;
    if (!sample(100,true,true,true) || !popup(100,true,false) || !labelVisible(100) || composedLabel(client.hwnd,worker.threadId)!=tip) return 49;
    if (composedLabel(client.hwnd,worker.threadId,display::menuKey)!=menu) return 64;
    RECT still{};
    if (composedLabel(client.hwnd,worker.threadId,display::navigationKey)!=outline ||
        !GetWindowRect(outline,&still) || !EqualRect(&fixed,&still) ||
        WindowFromPoint({x+112,y+1})!=client.hwnd) return 87;
    if (!SetWindowPos(client.hwnd,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER)) return 51;
    listener.suspend=true;
    if (!transition(worker) || !sample(0,true,false)) return 52;
    if (composedLabel(client.hwnd,worker.threadId,display::menuKey)) return 65;
    if (composedLabel(client.hwnd,worker.threadId,display::navigationKey)) return 88;
    if (!popup(0,false,true) || !popup(0,false,false)) return 91;
    auto fallback=WindowFromPoint(hit);
    if (!GetWindowThreadProcessId(fallback,&pid) || pid!=GetProcessId(worker.process.value) ||
        !(GetWindowLongPtrW(fallback,GWL_EXSTYLE)&WS_EX_LAYERED)) return 53;
    listener.suspend=false;
    if (!transition(worker) || !sample(0,true) || !labelVisible(0)) return 54;
    overlay=WindowFromPoint(hit);
    if (!GetWindowThreadProcessId(overlay,&pid) || pid!=GetProcessId(worker.process.value) ||
        !(GetWindowLongPtrW(overlay,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)) return 55;
    const auto restored=composedLabel(client.hwnd,worker.threadId);
    if (composedLabel(client.hwnd,worker.threadId,display::menuKey)!=menu ||
        WindowFromPoint({x+12,y+9})!=menuHit) return 66;
    if (composedLabel(client.hwnd,worker.threadId,display::navigationKey)!=outline) return 89;
    if (!restored || !worker.stop() || IsWindow(outline) || !sample(0,false) || IsWindow(restored) ||
        IsWindow(menu) || IsWindow(menuHit)) return 50;
    std::vector<DWORD> fill(labelWidth*labelHeight,primary);
    CHECK_CALL(baseLayer.submit(ctx.Get(),{{2,0,0,labelWidth,labelHeight},fill.data()}));
    CHECK_CALL(comp->Commit());
    Worker dialog;
    if (!dialog.start(client.hwnd,true) || !transition(dialog)) return 76;
    const auto visibleModal=[&](int offset,int width,int h,bool shown=true) {
        const auto pixel=[&](int dx,int dy,DWORD expected) {
            const auto got=GetPixel(read.dc,x+offset+dx,y+dy);
            if (got==CLR_INVALID) return false;
            return std::abs(int(GetRValue(got))-int((expected>>16)&255))<=4 &&
                std::abs(int(GetGValue(got))-int((expected>>8)&255))<=4 &&
                std::abs(int(GetBValue(got))-int(expected&255))<=4;
        };
        // The black backing pixel at 135/255 opacity leaves 120/255 of
        // the background. Sample both corners to check the scale transform.
        const auto shade=shown ? 0xff2b6a51u : primary;
        for (int i=0;i<32;++i) {
            if (FAILED(DwmFlush())) return false;
            if (pixel(3,3,shade) && pixel(width-4,h-4,shade) &&
                pixel(width/2,h/2,shown ? menuColor : primary)) return true;
        }
        return false;
    };
    const auto image=composedLabel(client.hwnd,dialog.threadId,display::dialogKey);
    if (!image || !visibleModal(0,labelWidth,labelHeight)) return 77;
    const auto shadeHit=WindowFromPoint({x+5,y+5});
    const auto inputHit=WindowFromPoint({x+labelWidth/2,y+labelHeight/2});
    if (GetPropW(shadeHit,L"BetterPhoenix.DialogClient")!=client.hwnd ||
        GetWindowThreadProcessId(inputHit,nullptr)!=dialog.threadId || inputHit==image || shadeHit==inputHit) return 78;
    if (!SetWindowPos(client.hwnd,nullptr,x+100,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER) ||
        !visibleModal(100,labelWidth,labelHeight)) return 79;
    if (!SetWindowPos(client.hwnd,nullptr,x,y,labelWidth-28,labelHeight-36,SWP_NOACTIVATE|SWP_NOZORDER) ||
        !visibleModal(0,labelWidth-28,labelHeight-36)) return 80;
    listener.suspend=true;
    if (!transition(dialog) || !visibleModal(0,labelWidth-28,labelHeight-36) ||
        composedLabel(client.hwnd,dialog.threadId,display::dialogKey) ||
        WindowFromPoint({x+5,y+5})!=shadeHit) return 81;
    listener.suspend=false;
    if (!transition(dialog) || !visibleModal(0,labelWidth-28,labelHeight-36) ||
        composedLabel(client.hwnd,dialog.threadId,display::dialogKey)!=image ||
        WindowFromPoint({x+90,y+72})!=inputHit) return 82;
    if (!dialog.stop() || IsWindow(image) || IsWindow(inputHit) || IsWindow(shadeHit) ||
        !visibleModal(0,labelWidth-28,labelHeight-36,false)) return 83;
    std::puts("PASS popup clips the current link during movement, restores it and also clips the fallback");
    std::puts("PASS current link tracks client with stationary fallback, below panels, click-through, reconnect and removal");
    std::puts("PASS modal pixels, dimmer corners, movement, resize, fallback, input identity and cleanup");
    std::puts("PASS live surface resize keeps input, commits new pixels and preserves visual order");
    std::puts("PASS menu above notification and panel, gap hit testing, client motion, fallback and reconnect");
    std::puts("PASS visible native tooltip pixels move with client, reconnect and retire");
    std::puts("PASS passive visual above interactive panel, click-through, synchronized motion and retirement");
    std::puts("PASS worker handoff, transparent input window, client-only motion, fallback, reconnection and retirement");
    return 0;
}
#include "packaged_visuals.inc"
} // namespace

int wmain(int argc,wchar_t** argv) {
    if (argc==1) return transport();
    if (argc==2 && !wcscmp(argv[1],L"--packaged-visuals")) return packagedVisuals();
    if (argc==2 && !wcscmp(argv[1],L"--packaged-controls")) return packagedVisuals(false,nullptr,nullptr,true);
    if (argc==2 && !wcscmp(argv[1],L"--restart-workers")) return packagedVisuals(true);
    if (argc==2 && !wcscmp(argv[1],L"--restart-controls")) return packagedVisuals(true,nullptr,nullptr,true);
    if (argc==2 && !wcscmp(argv[1],L"--connection")) return connection();
    if (argc==5 && (!wcscmp(argv[1],L"--layer") || !wcscmp(argv[1],L"--modal"))) {
        const auto number=[](const wchar_t* s){return _wcstoui64(s,nullptr,10);};
        const auto worker=!wcscmp(argv[1],L"--modal") ? modalWorker : presentWorker;
        return worker(reinterpret_cast<HWND>(number(argv[2])),reinterpret_cast<HANDLE>(number(argv[3])),reinterpret_cast<HANDLE>(number(argv[4])));
    }
    if (argc==2 && !wcscmp(argv[1],L"--visible")) return visible();
    if (argc==5 && (!wcscmp(argv[1],L"--produce") || !wcscmp(argv[1],L"--restart-host"))) {
        const auto handle=[](const wchar_t* s){ return reinterpret_cast<HANDLE>(_wcstoui64(s,nullptr,10)); };
        if (!wcscmp(argv[1],L"--restart-host")) return packagedVisuals(false,handle(argv[3]),handle(argv[4]));
        return produce(handle(argv[2]),handle(argv[3]),handle(argv[4]));
    }
    return 1;
}
