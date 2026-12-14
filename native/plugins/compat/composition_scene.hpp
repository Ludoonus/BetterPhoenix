// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <atomic>

namespace bp::compat::panel::display {
// The UI thread owns the native root. The presentation service only owns a
// separate child group and its own device. The group is inserted at the next
// client commit and never replaces the root or changes existing siblings.
class Scene {
    using Visual=Microsoft::WRL::ComPtr<IDCompositionVisual>;
    SRWLOCK guard_=SRWLOCK_INIT;
    Visual root_,pending_,installed_;
    HWND client_{};
    DWORD thread_{};
    std::atomic<unsigned> generation_{},ready_{};
    std::atomic<bool> requested_{};
public:
    void bind(HWND window,IDCompositionVisual* root) {
        DWORD owner{};
        if (!window || !GetWindowThreadProcessId(window,&owner) || owner!=GetCurrentProcessId() ||
            GetAncestor(window,GA_ROOT)!=window) return;
        Visual old,next;
        if (root) next=root;
        AcquireSRWLockExclusive(&guard_);
        if ((client_==window && root_.Get()==root) || (!root && client_!=window) || (client_ && client_!=window && IsWindow(client_))) {
            ReleaseSRWLockExclusive(&guard_);
            return;
        }
        old.Swap(root_);
        next.Swap(root_);
        pending_.Reset();
        installed_.Reset();
        client_=root?window:nullptr;
        thread_=GetCurrentThreadId();
        requested_=false;
        ready_=0;
        ++generation_;
        ReleaseSRWLockExclusive(&guard_);
    }
    HWND current(unsigned& generation) {
        AcquireSRWLockShared(&guard_);
        generation=generation_;
        const auto w=client_;
        ReleaseSRWLockShared(&guard_);
        return w;
    }
    bool request(unsigned generation,IDCompositionVisual* child) {
        AcquireSRWLockExclusive(&guard_);
        const bool ok=generation_==generation && root_ && child && !pending_ && !ready_;
        if (ok) { pending_=child; requested_=true; }
        ReleaseSRWLockExclusive(&guard_);
        return ok;
    }
    void retire(unsigned generation,IDCompositionVisual* child) {
        AcquireSRWLockExclusive(&guard_);
        if (generation_==generation && child && (pending_.Get()==child || installed_.Get()==child)) {
            ready_=0;
            pending_.Reset();
            requested_=installed_!=nullptr;
        }
        ReleaseSRWLockExclusive(&guard_);
    }
    unsigned prepare() {
        if (!requested_ || !TryAcquireSRWLockExclusive(&guard_)) return 0;
        unsigned generation=0;
        if (requested_ && thread_==GetCurrentThreadId()) {
            if (installed_) {
                root_->RemoveVisual(installed_.Get());
                installed_.Reset();
            }
            if (pending_ && SUCCEEDED(root_->AddVisual(pending_.Get(),FALSE,nullptr))) {
                installed_.Swap(pending_);
                generation=generation_;
            }
            pending_.Reset();
            requested_=false;
        }
        ReleaseSRWLockExclusive(&guard_);
        return generation;
    }
    void committed(unsigned generation,HRESULT result) {
        if (!generation || FAILED(result)) return;
        AcquireSRWLockExclusive(&guard_);
        if (generation_==generation && installed_ && !requested_) ready_=generation;
        ReleaseSRWLockExclusive(&guard_);
    }
    bool ready(unsigned generation) const { return generation && ready_==generation && generation_==generation; }
};
} // namespace bp::compat::panel::display
