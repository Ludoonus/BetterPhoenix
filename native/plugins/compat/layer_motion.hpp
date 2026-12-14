// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "window_event.hpp"

namespace bp::compat::panel {
// Follow the exact client window while dragging it. The callback is delivered
// to the layer's message thread. It only moves the already rendered bitmap.
// No plugin evaluation, accessibility queries, cross-process parenting or
// changes to focus or z order belong on this path.
class LayerMotion {
public:
    enum class Edge { origin, bottom, topCenter, bottomCenter, center, fill };
private:
    WindowEvent events_;
    HWND layer_{}, client_{};
    DWORD pid_{};
    POINT offset_{},screen_{};
    SIZE view_{};
    Edge edge_{};
    bool moving_{};

    void sync() {
        DWORD pid{};
        if (moving_ || !IsWindowVisible(layer_) || GetWindowThreadProcessId(layer_,nullptr)!=GetCurrentThreadId() ||
            !GetWindowThreadProcessId(client_,&pid) || pid!=pid_ || !IsWindowVisible(client_) || IsIconic(client_)) return;
        POINT to{};
        RECT rect{},view{};
        if (!ClientToScreen(client_,&to) || !GetWindowRect(layer_,&rect) || !GetClientRect(client_,&view)) return;
        to.x+=offset_.x;
        to.y+=offset_.y;
        if (edge_==Edge::center || edge_==Edge::topCenter || edge_==Edge::bottomCenter)
            to.x+=(view.right-view_.cx)/2;
        if (edge_==Edge::bottom || edge_==Edge::bottomCenter) to.y+=view.bottom-view_.cy;
        if (edge_==Edge::center) to.y+=(view.bottom-view_.cy)/2;
        const bool resize=edge_==Edge::fill &&
            (rect.right-rect.left!=view.right || rect.bottom-rect.top!=view.bottom);
        if (!resize && rect.left==to.x && rect.top==to.y) return;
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
    void reset() {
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
        }
        screen_=target;
        offset_={target.x-origin.x,target.y-origin.y};
        view_=view;
        edge_=edge;
        // Close the gap between sampling, upload and the first event subscription.
        sync();
        return true;
    }
};
} // namespace bp::compat::panel
