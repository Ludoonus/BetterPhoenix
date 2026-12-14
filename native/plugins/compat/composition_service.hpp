// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "visual_endpoint.hpp"
#include "composition_scene.hpp"
#include "composition_layer.hpp"
#include <array>
#include <memory>
#include <vector>

namespace bp::compat::panel::display {
class Service {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Peer {
        HWND layer{};
        HANDLE tag{};
        const wchar_t* ownerKey{};
        Handle worker,mapping;
        std::unique_ptr<FrameExchange> input;
        Ptr<IDCompositionVisual> dialogs,modal;
        std::unique_ptr<CompositionLayer> visual,shade;
        bool presented{};
        ~Peer() {
            if (input) input->acknowledge(0);
            if (modal && dialogs) dialogs->RemoveVisual(modal.Get());
        }
    };
    static constexpr size_t maxPeers=16;
    Scene& scene_;
    const std::wstring workerPath_;
    HWND window_{};
    unsigned generation_{};
    Handle discover_,changed_;
    Ptr<ID3D11Device> gpu_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<IDCompositionDevice> device_;
    Ptr<IDCompositionVisual> group_,feedback_,dialogs_,panels_,decoration_;
    std::vector<std::unique_ptr<Peer>> peers_;
    bool failed_{};
    ULONGLONG idleSince_{};

    bool initialize() {
        if (group_) return true;
        Ptr<IDXGIDevice> dxgi;
        if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,&gpu_,nullptr,&context_)) || FAILED(gpu_.As(&dxgi)) ||
            FAILED(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&device_))) ||
            FAILED(device_->CreateVisual(&group_)) || FAILED(device_->CreateVisual(&feedback_)) ||
            FAILED(device_->CreateVisual(&dialogs_)) || FAILED(device_->CreateVisual(&panels_)) ||
            FAILED(device_->CreateVisual(&decoration_)) || FAILED(group_->AddVisual(decoration_.Get(),FALSE,nullptr)) ||
            FAILED(group_->AddVisual(panels_.Get(),FALSE,nullptr)) ||
            FAILED(group_->AddVisual(dialogs_.Get(),FALSE,nullptr)) ||
            FAILED(group_->AddVisual(feedback_.Get(),FALSE,nullptr)) || !scene_.request(generation_,group_.Get())) return false;
        // Request one client paint to install the group. No more client
        // frames are needed for updates, retirement or desktop motion.
        InvalidateRect(window_,nullptr,FALSE);
        return true;
    }
    void releaseGraphics() {
        idleSince_=0;
        peers_.clear();
        if (device_) device_->Commit();
        if (group_) {
            scene_.retire(generation_,group_.Get());
            if (window_ && IsWindow(window_)) InvalidateRect(window_,nullptr,FALSE);
        }
        decoration_.Reset();
        panels_.Reset();
        dialogs_.Reset();
        feedback_.Reset();
        group_.Reset();
        device_.Reset();
        context_.Reset();
        gpu_.Reset();
    }
    void release() {
        releaseGraphics();
        discover_.reset();
        changed_.reset();
        window_=nullptr;
    }
    bool connect() {
        unsigned generation{};
        auto w=scene_.current(generation);
        if (generation==generation_ && (!window_ || !IsWindow(window_))) {
            if (window_) release();
            return false;
        }
        if (generation!=generation_) {
            release();
            generation_=generation;
            failed_=false;
            if (!w || !IsWindow(w)) return false;
            const auto base=endpoint(w);
            changed_.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".frame").c_str()));
            if (!changed_ || GetLastError()==ERROR_ALREADY_EXISTS) return false;
            discover_.reset(CreateEventW(nullptr,FALSE,FALSE,(base+L".discover").c_str()));
            if (!discover_ || GetLastError()==ERROR_ALREADY_EXISTS) return false;
            window_=w;
        }
        return !failed_;
    }
    bool bindFrames(Peer& peer,HANDLE tag,DWORD pid) {
        const auto id=reinterpret_cast<UINT_PTR>(tag);
        const auto name=address(window_,peer.layer,pid,id);
        peer.mapping.reset(OpenFileMappingW(FILE_MAP_WRITE|FILE_MAP_READ,FALSE,name.c_str()));
        if (!peer.mapping) return false;
        auto input=std::make_unique<FrameExchange>(peer.mapping.value,changed_.value,capacity(unsigned(id&3)),false);
        if (!*input || input->closed()) return false;
        if (peer.input) peer.input->acknowledge(0);
        if (peer.visual) peer.visual->restartSequence();
        peer.input=std::move(input);
        peer.tag=tag;
        peer.presented=false;
        return true;
    }
    bool current(Peer& peer) {
        HANDLE tag=GetPropW(peer.layer,linkKey);
        if (!tag || GetPropW(peer.layer,peer.ownerKey)!=window_ ||
            WaitForSingleObject(peer.worker.value,0)!=WAIT_TIMEOUT) return false;
        if (tag==peer.tag) {
            if (!peer.input->closed()) return true;
            tag=GetPropW(peer.layer,linkKey);
            if (!tag || tag==peer.tag) return false;
        }
        // Rebind only the very same worker and owner. A size change must
        // neither remove the visual for a commit nor create a second peer.
        DWORD pid{};
        return GetWindowThreadProcessId(peer.layer,&pid) && pid==GetProcessId(peer.worker.value) &&
            bindFrames(peer,tag,pid);
    }
    void enroll(HWND layer) {
        if (peers_.size()>=maxPeers) return;
        const HANDLE tag=GetPropW(layer,linkKey);
        DWORD pid{};
        if (!tag || !GetWindowThreadProcessId(layer,&pid) || pid==GetCurrentProcessId()) return;
        for (const auto& p:peers_) if (p->layer==layer && GetPropW(layer,p->ownerKey)==window_ &&
            GetProcessId(p->worker.value)==pid) return; // update() handles a replacement tag.
        const auto passive=passiveOwnerKey(layer,window_);
        if (!passive && GetPropW(layer,layerKey)!=window_) return;
        auto p=std::make_unique<Peer>();
        p->ownerKey=passive ? passive : layerKey;
        p->worker.reset(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
        wchar_t exe[4096]{};
        DWORD size=4096;
        if (!p->worker || !QueryFullProcessImageNameW(p->worker.value,0,exe,&size) ||
            _wcsicmp(exe,workerPath_.c_str()) || WaitForSingleObject(p->worker.value,0)!=WAIT_TIMEOUT) return;
        p->layer=layer;
        if (!bindFrames(*p,tag,pid)) return;
        if (!initialize()) { failed_=true; return; }
        // Client decoration stays beneath controls even if it registers last.
        // Menus stay above feedback and every persistent group.
        auto* root=passive==menuKey ? group_.Get() : passive==navigationKey ? decoration_.Get() :
            passive ? feedback_.Get() : panels_.Get();
        if (passive==dialogKey) {
            // Keep each dialog paired with its own dimmer. A newer dialog
            // can cover an earlier one without hiding menus or toast stacks.
            p->dialogs=dialogs_;
            if (FAILED(device_->CreateVisual(&p->modal)) ||
                FAILED(dialogs_->AddVisual(p->modal.Get(),FALSE,nullptr))) return;
            root=p->modal.Get();
            p->shade=std::make_unique<CompositionLayer>(device_.Get(),root);
        }
        p->visual=std::make_unique<CompositionLayer>(device_.Get(),root);
        peers_.push_back(std::move(p));
    }
    static BOOL CALLBACK findLayer(HWND w,LPARAM data) {
        auto& self=*reinterpret_cast<Service*>(data);
        try { self.enroll(w); } catch (...) { self.failed_=true; }
        return !self.failed_;
    }
    static void notifyFirstFrame(const Peer& peer) {
        // Only a registered endpoint on the verified layer's own worker
        // thread may receive the notification. The tag is an opaque value.
        const auto target=static_cast<HWND>(GetPropW(peer.layer,firstFrameTarget));
        if (!target || GetPropW(peer.layer,linkKey)!=peer.tag) return;
        DWORD pid{};
        const auto thread=GetWindowThreadProcessId(peer.layer,&pid);
        wchar_t name[64]{};
        if (!thread || pid!=GetProcessId(peer.worker.value) || GetWindowThreadProcessId(target,nullptr)!=thread ||
            !GetClassNameW(target,name,64) || wcscmp(name,workerClass)) return;
        PostMessageW(target,firstFrameMessage,reinterpret_cast<WPARAM>(peer.layer),reinterpret_cast<LPARAM>(peer.tag));
    }
    void update() {
        bool dirty=false;
        const bool attached=scene_.ready(generation_);
        for (auto it=peers_.begin();it!=peers_.end();) {
            auto& p=**it;
            if (!current(p)) {
                it=peers_.erase(it);
                dirty=true;
                continue;
            }
            if (attached) {
                const auto hr=p.visual->consume(context_.Get(),*p.input,p.worker.value);
                if (FAILED(hr)) { it=peers_.erase(it); dirty=true; continue; }
                if (hr==S_OK) { dirty=true; p.presented=true; }
                if (p.shade) {
                    const auto dim=p.visual->visible() ? p.shade->dim(context_.Get(),window_,dialogShade) : p.shade->clear();
                    if (FAILED(dim)) { it=peers_.erase(it); dirty=true; continue; }
                    if (dim==S_OK) dirty=true;
                }
            }
            ++it;
        }
        if (dirty && FAILED(device_->Commit())) { failed_=true; return; }
        const auto now=GetTickCount64();
        if (attached) for (auto& p:peers_) {
            if (p->presented && p->input->acknowledge(now)) notifyFirstFrame(*p);
        }
        // Keep the device across short hides and source changes. Do not keep
        // a second graphics device alive for an entire plugin-free session.
        if (!peers_.empty()) idleSince_=0;
        else if (group_) {
            if (!idleSince_) idleSince_=now;
            else if (now-idleSince_>=3000) releaseGraphics();
        }
    }
public:
    Service(Scene& scene,std::wstring workerPath):scene_(scene),workerPath_(std::move(workerPath)) {}
    ~Service(){ release(); }
    size_t active() const {
        size_t count=0;
        for (auto& peer:peers_) if (peer->presented) ++count;
        return count;
    }
    // Replace the status worker's existing sleep. Never poll the UI thread.
    void wait(DWORD duration) noexcept {
        const auto until=GetTickCount64()+duration;
        try {
            while (connect()) {
                const auto now=GetTickCount64();
                if (now>=until) return;
                std::array<HANDLE,maxPeers+2> handles{discover_.value,changed_.value};
                DWORD n=2;
                for (auto& p:peers_) handles[n++]=p->worker.value;
                const DWORD timeout=DWORD(until-now);
                const auto result=WaitForMultipleObjects(n,handles.data(),FALSE,
                    n>2 && !scene_.ready(generation_) && timeout>20 ? 20 : timeout);
                if (result==WAIT_FAILED) { failed_=true; break; }
                if (result==WAIT_OBJECT_0) EnumWindows(findLayer,reinterpret_cast<LPARAM>(this));
                if (failed_) break;
                update();
                if (failed_) break;
            }
        } catch (...) { failed_=true; }
        if (failed_) release();
        const auto now=GetTickCount64();
        if (until>now) Sleep(DWORD(until-now));
    }
};
} // namespace bp::compat::panel::display
