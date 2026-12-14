// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_follower.hpp"

namespace bp::compat::panel {
// The owner listener handles resizing, ordinary windows and fallback. The
// independent listener can move a per-pixel layer while its owner is busy.
// No plugin evaluation, accessibility queries, cross-process parenting or
// changes to focus or z order belong on this path.
class LayerMotion {
public:
    using Edge=LayerEdge;
private:
    WindowEvent events_;
    HWND layer_{}, client_{};
    DWORD pid_{};
    POINT screen_{};
    LayerAnchor anchor_{};
    LayerFollower follower_;
    bool moving_{};
    // Only worker-owned input windows are enrolled. Keep the set small,
    // stable and local to the window thread, just like the WinEvent list.
    static constexpr unsigned maxInputs=16;
    inline static thread_local std::array<LayerMotion*,maxInputs> inputs_{};
    inline static thread_local unsigned count_{};
    unsigned index_=maxInputs;

    void sync() {
        DWORD pid{};
        if (moving_ || !IsWindowVisible(layer_) || GetWindowThreadProcessId(layer_,nullptr)!=GetCurrentThreadId() ||
            !GetWindowThreadProcessId(client_,&pid) || pid!=pid_ || !IsWindowVisible(client_) || IsIconic(client_)) return;
        POINT to{};
        RECT rect{},view{};
        if (!ClientToScreen(client_,&to) || !GetWindowRect(layer_,&rect) || !GetClientRect(client_,&view)) return;
        to=anchor_.at(to,view);
        const bool resize=anchor_.edge==Edge::fill &&
            (rect.right-rect.left!=view.right || rect.bottom-rect.top!=view.bottom);
        if (!resize && rect.left==to.x && rect.top==to.y) { screen_=to; return; }
        moving_=true;
        if (SetWindowPos(layer_,nullptr,to.x,to.y,view.right,view.bottom,
            SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE|SWP_NOSENDCHANGING|(resize ? 0u : SWP_NOSIZE))) screen_=to;
        moving_=false;
    }
public:
    LayerMotion()=default;
    LayerMotion(const LayerMotion&)=delete;
    LayerMotion& operator=(const LayerMotion&)=delete;
    ~LayerMotion() { reset(); }
    // No message pump, JS callbacks, painting, or polling of window geometry
    // on the steady path. Handle only a pending client location event.
    static void duringScript() {
        for (unsigned n=0;n<count_;++n) {
            auto* input=inputs_[n];
            if (input->follower_.takeMove()) input->sync();
        }
    }
    void reset() {
        if (index_<maxInputs) {
            auto* last=inputs_[--count_];
            inputs_[index_]=last;
            last->index_=index_;
            inputs_[count_]=nullptr;
            index_=maxInputs;
        }
        follower_.reset();
        events_.reset();
        layer_=client_=nullptr;
    }
    // Layout and painting may outlive a move. Preserve the client-local
    // placement, but never publish a frame at its old desktop origin.
    static bool rebase(HWND client,POINT& origin,POINT& target) {
        POINT current{};
        if (!client || !ClientToScreen(client,&current)) return false;
        target.x+=current.x-origin.x;
        target.y+=current.y-origin.y;
        origin=current;
        return true;
    }
    bool moved(POINT to) const { return !events_ || to.x!=screen_.x || to.y!=screen_.y; }
    bool follow(HWND layer,HWND client,POINT target,POINT origin,SIZE view={},Edge edge=Edge::origin) {
        if (layer_!=layer || client_!=client || !events_) {
            reset();
            if (!client || !layer || layer==client || GetWindowThreadProcessId(layer,nullptr)!=GetCurrentThreadId())
                return false;
            if (!GetWindowThreadProcessId(client,&pid_) || !events_.listen(client,EVENT_OBJECT_LOCATIONCHANGE,this,
                [](void* self,LONG object,LONG child) {
                    if (object==OBJID_WINDOW && child==CHILDID_SELF) static_cast<LayerMotion*>(self)->sync();
                })) return false;
            client_=client;
            layer_=layer;
            follower_.start(client,pid_,layer);
            if (follower_.input() && count_<maxInputs) {
                index_=count_;
                inputs_[count_++]=this;
            }
        }
        screen_=target;
        anchor_={{target.x-origin.x,target.y-origin.y},view,edge};
        follower_.publish(layer,anchor_);
        // Close the gap between sampling, upload and the first event subscription.
        sync();
        return true;
    }
};
} // namespace bp::compat::panel
