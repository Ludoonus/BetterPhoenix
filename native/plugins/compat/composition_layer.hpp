// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_exchange.hpp"
#include <d3d11.h>
#include <dcomp.h>
#include <wrl/client.h>

namespace bp::compat::panel {
// Called by the client on the owning composition thread. The caller owns
// the root, graphics context and commit. No target replacement, extra HWND,
// per-move calls, disk I/O or changes to the client's pipeline bindings.
class CompositionLayer {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<IDCompositionDevice> device_;
    Ptr<IDCompositionVisual> root_,visual_;
    Ptr<IDCompositionSurface> surface_;
    UINT width_{},height_{};
    SIZE fillSize_{};
    std::uint64_t sequence_{};
    HRESULT paint(ID3D11DeviceContext* context,IDCompositionSurface* surface,const VisualFrame& frame) {
        Ptr<IDXGISurface> update;
        POINT offset{};
        auto hr=surface->BeginDraw(nullptr,IID_PPV_ARGS(&update),&offset);
        if (FAILED(hr)) return hr;
        Ptr<ID3D11Texture2D> texture;
        hr=update.As(&texture);
        if (SUCCEEDED(hr)) {
            D3D11_TEXTURE2D_DESC desc{};
            texture->GetDesc(&desc);
            Ptr<ID3D11Device> owner,writer;
            texture->GetDevice(&owner);
            context->GetDevice(&writer);
            const auto& f=frame.info;
            if (owner.Get()!=writer.Get() || offset.x<0 || offset.y<0 ||
                UINT(offset.x)+f.width>desc.Width || UINT(offset.y)+f.height>desc.Height ||
                desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) hr=E_INVALIDARG;
            else {
                const D3D11_BOX box{UINT(offset.x),UINT(offset.y),0,
                    UINT(offset.x)+f.width,UINT(offset.y)+f.height,1};
                context->UpdateSubresource(texture.Get(),0,&box,frame.pixels,f.width*4,0);
            }
        }
        texture.Reset();
        update.Reset();
        const auto end=surface->EndDraw();
        return FAILED(hr) ? hr : end;
    }
public:
    CompositionLayer(IDCompositionDevice* device,IDCompositionVisual* root)
        : device_(device),root_(root) {}
    CompositionLayer(const CompositionLayer&)=delete;
    CompositionLayer& operator=(const CompositionLayer&)=delete;
    ~CompositionLayer() { clear(); }
    // A larger exchange starts numbering frames at one. Keep the current
    // visual and its position in the stack until the first replacement.
    void restartSequence() { sequence_=0; }
    HRESULT clear() {
        if (!visual_) return S_FALSE;
        const auto hr=root_->RemoveVisual(visual_.Get());
        if (FAILED(hr)) return hr;
        visual_.Reset();
        surface_.Reset();
        width_=height_=0;
        fillSize_={};
        return S_OK;
    }
    bool visible() const { return visual_!=nullptr; }
    // A dialog backdrop is one constant premultiplied pixel. Scale the
    // visual on resize and never copy the native client or its contents.
    HRESULT dim(ID3D11DeviceContext* context,HWND client,BYTE alpha) {
        RECT bounds{};
        if (!GetClientRect(client,&bounds)) return E_FAIL;
        if (IsRectEmpty(&bounds)) return clear();
        if (visual_ && fillSize_.cx==bounds.right && fillSize_.cy==bounds.bottom) return S_FALSE;
        HRESULT hr{};
        if (!visual_) {
            const DWORD color=DWORD(alpha)<<24;
            hr=submit(context,{{sequence_+1,0,0,1,1},&color},true);
            if (FAILED(hr)) return hr;
            hr=visual_->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            if (FAILED(hr)) return hr;
        }
        const D2D_MATRIX_3X2_F transform{float(bounds.right),0,0,float(bounds.bottom),0,0};
        hr=visual_->SetTransform(transform);
        if (SUCCEEDED(hr)) fillSize_={bounds.right,bounds.bottom};
        return hr;
    }
    // Run on either the frame event or process exit. Exit takes priority over
    // pending frames, so a dead worker cannot repaint its last panel.
    HRESULT consume(ID3D11DeviceContext* context,FrameExchange& input,HANDLE worker) {
        if (!worker) return E_INVALIDARG;
        const auto status=WaitForSingleObject(worker,0);
        if (status==WAIT_OBJECT_0) return clear();
        if (status!=WAIT_TIMEOUT) return E_HANDLE;
        VisualFrame frame;
        switch (input.receive(frame)) {
        case FrameExchange::Result::empty: return S_FALSE;
        case FrameExchange::Result::ready: return submit(context,frame);
        default: return E_INVALIDARG;
        }
    }
    HRESULT submit(ID3D11DeviceContext* context,const VisualFrame& frame,bool behind=false) {
        if (!context || !root_ || !device_ || !frame.valid(FrameExchange::maxBytes)) return E_INVALIDARG;
        const auto& f=frame.info;
        if (f.sequence<=sequence_) return S_FALSE;
        if (!frame.pixels) {
            const auto hr=clear();
            if (SUCCEEDED(hr)) sequence_=f.sequence;
            return hr;
        }
        auto next=surface_;
        if (!next || f.width!=width_ || f.height!=height_) {
            next.Reset();
            const auto hr=device_->CreateSurface(f.width,f.height,DXGI_FORMAT_B8G8R8A8_UNORM,
                DXGI_ALPHA_MODE_PREMULTIPLIED,&next);
            if (FAILED(hr)) return hr;
        }
        auto hr=paint(context,next.Get(),frame);
        if (FAILED(hr)) return hr;
        auto child=visual_;
        if (!child && FAILED(hr=device_->CreateVisual(&child))) return hr;
        if (next.Get()!=surface_.Get() && FAILED(hr=child->SetContent(next.Get()))) return hr;
        if (FAILED(hr=child->SetOffsetX(float(f.x))) || FAILED(hr=child->SetOffsetY(float(f.y)))) return hr;
        // With no reference sibling, FALSE puts the new layer above every
        // existing child. The client's own content can itself be a child.
        if (!visual_ && FAILED(hr=root_->AddVisual(child.Get(),behind ? TRUE : FALSE,nullptr))) return hr;
        visual_=child;
        surface_=next;
        width_=f.width;
        height_=f.height;
        sequence_=f.sequence;
        return S_OK;
    }
};
} // namespace bp::compat::panel
