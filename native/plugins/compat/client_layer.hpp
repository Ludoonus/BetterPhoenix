// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "visual_endpoint.hpp"
#include <dwmapi.h>
#include "layer_publisher.hpp"

namespace bp::compat::panel::display {
// A visual has one worker-owned HWND for hit testing and accessibility. Keep
// the legacy pixels until the owning client acknowledges a committed frame.
class ClientLayer {
    // Only a resize can require a second mapping. Publish its first frame
    // before advertising the new tag so the client can keep the current
    // visual, input window, keyboard focus and pointer capture.
    struct Channel {
        Handle mapping;
        std::shared_ptr<FrameExchange> exchange;
        std::unique_ptr<LayerPublisher> publisher;
        size_t limit{};
        HANDLE tag{};
        ~Channel() { if (exchange) exchange->disconnect(); }
    };
    Handle changed_,discover_;
    std::unique_ptr<Channel> channel_,pending_;
    HWND layer_{},client_{};
    ULONGLONG opened_{},retry_{};
    bool active_{},resizing_{},failed_{};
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
    std::unique_ptr<Channel> create(HWND layer,HWND client,size_t bytes) {
        unsigned tier=0;
        while (tier<4 && capacity(tier)<bytes) ++tier;
        if (tier==4) return {};
        auto next=std::make_unique<Channel>();
        LARGE_INTEGER time{};
        QueryPerformanceCounter(&time);
        const UINT_PTR nonce=(UINT_PTR(time.QuadPart)<<2)|tier;
        next->tag=reinterpret_cast<HANDLE>(nonce);
        next->limit=capacity(tier);
        const auto name=address(client,layer,GetCurrentProcessId(),nonce);
        next->mapping.reset(CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,
            DWORD(FrameExchange::mappingBytes(next->limit)),name.c_str()));
        if (!next->mapping || GetLastError()==ERROR_ALREADY_EXISTS) return {};
        next->exchange=std::make_shared<FrameExchange>(next->mapping.value,changed_.value,next->limit,true);
        if (!*next->exchange) return {};
        next->publisher=std::make_unique<LayerPublisher>(next->exchange);
        return next;
    }
    bool open(HWND layer,HWND client,size_t bytes,ULONGLONG now) {
        const auto base=endpoint(client);
        discover_.reset(OpenEventW(EVENT_MODIFY_STATE,FALSE,(base+L".discover").c_str()));
        if (!discover_) return false;
        changed_.reset(OpenEventW(EVENT_MODIFY_STATE,FALSE,(base+L".frame").c_str()));
        if (!changed_) return false;
        channel_=create(layer,client,bytes);
        if (!channel_) return false;
        layer_=layer;
        client_=client;
        opened_=now;
        // Giving a passive visual layerKey would register it for keyboard and pointer input.
        return (passiveOwnerKey(layer,client) || SetPropW(layer,layerKey,client)) &&
            SetPropW(layer,linkKey,channel_->tag) && SetEvent(discover_.value);
    }
public:
    ~ClientLayer(){ close(); }
    bool active() const { return active_; }
    bool firstFrame(HWND layer,HWND client,HANDLE tag) const {
        return layer && layer_==layer && client && client_==client && tag && !active_ && !failed_ &&
            !pending_ && channel_ && channel_->tag==tag && channel_->exchange->live(GetTickCount64());
    }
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
        active_=resizing_=failed_=false;
        layer_=client_=nullptr;
        pending_.reset();
        channel_.reset();
        changed_.reset();
        discover_.reset();
    }
    // Return true when the legacy layer needs a full pixel upload.
    bool prepare(HWND& layer,HWND client,size_t bytes,bool eligible,bool interactive=true,bool transition=true) {
        const auto now=GetTickCount64();
        const bool was=active_;
        if (layer_) {
            const bool live=channel_->exchange->live(now);
            if (live) resizing_=false;
            const bool expired=!live && (active_ ? !resizing_ || now-opened_>250 : now-opened_>3000);
            if ((input_?input_:layer_)!=layer || client_!=client || !eligible || failed_ || expired) {
                reset(layer);
                retry_=now+1000;
            } else if (bytes>channel_->limit && (!pending_ || bytes>pending_->limit)) {
                try { pending_=create(layer_,client,bytes); }
                catch (...) { pending_.reset(); }
                if (!pending_) { reset(layer); retry_=now+1000; }
            }
        }
        if (!layer_ && eligible && now>=retry_) {
            retry_=now+2000;
            try {
                if (!open(layer,client,bytes,now)) close();
                else retry_=0; // A new visual can replace a connected one immediately.
            }
            catch (...) { close(); }
        }
        if (layer_ && !active_ && transition && !pending_ && channel_->exchange->live(now)) {
            if (!redirect(layer,interactive)) { reset(layer); return true; }
        }
        return was && !active_;
    }
    void present(const void* pixels,RECT bounds,const Popovers& cuts,bool dirty) {
        if (pending_ && pixels && !cuts.full && !IsRectEmpty(&bounds)) {
            pending_->publisher->present(pixels,bounds,cuts,true);
            if (!SetPropW(layer_,linkKey,pending_->tag) || !SetEvent(discover_.value)) {
                failed_=true;
                return;
            }
            opened_=GetTickCount64();
            resizing_=active_;
            channel_=std::move(pending_);
        } else if (channel_) channel_->publisher->present(pixels,bounds,cuts,dirty);
    }
};
} // namespace bp::compat::panel::display
