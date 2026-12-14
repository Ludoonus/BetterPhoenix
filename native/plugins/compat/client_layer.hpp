// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "visual_endpoint.hpp"
#include <dwmapi.h>
#include "layer_publisher.hpp"

namespace bp::compat::panel::display {
// A visual has one worker-owned HWND for hit testing and accessibility. Keep
// the legacy pixels until the owning client acknowledges a committed frame.
class ClientLayer {
    Handle mapping_,changed_,discover_;
    std::shared_ptr<FrameExchange> exchange_;
    std::unique_ptr<LayerPublisher> publisher_;
    HWND layer_{},client_{};
    ULONGLONG opened_{},retry_{};
    size_t limit_{};
    bool active_{};
    HWND input_{};
    bool redirect(HWND& layer,bool interactive) {
        if (!interactive) {
            const BOOL hidden=TRUE;
            active_=SUCCEEDED(DwmSetWindowAttribute(layer_,DWMWA_CLOAK,&hidden,sizeof(hidden)));
            return active_;
        }
        RECT box{};
        wchar_t title[64]{};
        if (!GetWindowRect(layer_,&box)) return false;
        GetWindowTextW(layer_,title,64);
        input_=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
            L"Static",title,WS_POPUP,
            box.left,box.top,box.right-box.left,box.bottom-box.top,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!input_ || !SetPropW(input_,layerKey,client_)) return false;
        ShowWindow(layer_,SW_HIDE);
        layer=input_;
        active_=true;
        return true;
    }
    bool open(HWND layer,HWND client,size_t bytes,ULONGLONG now) {
        unsigned tier=0;
        while (tier<4 && capacity(tier)<bytes) ++tier;
        if (tier==4) return false;
        const auto base=endpoint(client);
        discover_.reset(OpenEventW(EVENT_MODIFY_STATE,FALSE,(base+L".discover").c_str()));
        if (!discover_) return false;
        changed_.reset(OpenEventW(EVENT_MODIFY_STATE,FALSE,(base+L".frame").c_str()));
        if (!changed_) return false;
        LARGE_INTEGER time{};
        QueryPerformanceCounter(&time);
        const UINT_PTR nonce=(UINT_PTR(time.QuadPart)<<2)|tier;
        limit_=capacity(tier);
        const auto name=address(client,layer,GetCurrentProcessId(),nonce);
        mapping_.reset(CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,
            DWORD(FrameExchange::mappingBytes(limit_)),name.c_str()));
        if (!mapping_ || GetLastError()==ERROR_ALREADY_EXISTS) return false;
        exchange_=std::make_shared<FrameExchange>(mapping_.value,changed_.value,limit_,true);
        if (!*exchange_) return false;
        publisher_=std::make_unique<LayerPublisher>(exchange_);
        layer_=layer;
        client_=client;
        opened_=now;
        // A toast already has its own ownership property. Adding layerKey would
        // also register it as a keyboard and pointer target.
        return (GetPropW(layer,toastKey)==client || SetPropW(layer,layerKey,client)) &&
            SetPropW(layer,linkKey,reinterpret_cast<HANDLE>(nonce)) &&
            SetEvent(discover_.value);
    }
public:
    ~ClientLayer(){ close(); }
    bool active() const { return active_; }
    void reset(HWND& layer) { if (active_) layer=layer_; close(); }
    void close() {
        if (layer_) {
            RemovePropW(layer_,linkKey);
            if (input_) DestroyWindow(input_);
            else if (active_) {
                const BOOL hidden=FALSE;
                DwmSetWindowAttribute(layer_,DWMWA_CLOAK,&hidden,sizeof(hidden));
            }
            input_=nullptr;
        }
        active_=false;
        layer_=client_=nullptr;
        publisher_.reset();
        if (exchange_) exchange_->disconnect();
        exchange_.reset();
        mapping_.reset();
        changed_.reset();
        discover_.reset();
    }
    // Return true when the legacy layer needs a full pixel upload.
    bool prepare(HWND& layer,HWND client,size_t bytes,bool eligible,bool interactive=true,bool transition=true) {
        const auto now=GetTickCount64();
        const bool was=active_;
        if (layer_ && ((input_?input_:layer_)!=layer || client_!=client || !eligible || bytes>limit_ ||
                (!exchange_->live(now) && (active_ || now-opened_>3000)))) {
            reset(layer);
            retry_=now+1000;
        }
        if (!layer_ && eligible && now>=retry_) {
            retry_=now+2000;
            try {
                if (!open(layer,client,bytes,now)) close();
                else retry_=0; // A new toast may replace a connected stack immediately.
            }
            catch (...) { close(); }
        }
        if (layer_ && !active_ && transition && exchange_->live(now)) {
            if (!redirect(layer,interactive)) { reset(layer); return true; }
        }
        return was && !active_;
    }
    void present(const void* pixels,RECT bounds,const Popovers& cuts,bool dirty) {
        if (publisher_) publisher_->present(pixels,bounds,cuts,dirty);
    }
};
} // namespace bp::compat::panel::display
