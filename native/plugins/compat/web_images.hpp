// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../../vendor/quickjs-ng/quickjs.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace bp::compat::web {
// Only the first local frame is drawn. Keep dimensions for layout, but
// cap retained pixels independently of the size of the encoded image.
struct Preview {
    static constexpr UINT limit=512;
    UINT width{},height{};
    bool full{};
    std::vector<BYTE> pixels;
    bool read(IWICImagingFactory* factory,IWICBitmapSource* input,UINT w,UINT h) {
        Microsoft::WRL::ComPtr<IWICBitmapScaler> scaler;
        const UINT longest=(std::max)(w,h);
        width=w;
        height=h;
        if (!full && longest>limit) {
            width=(std::max)(1u,(w*limit+longest/2)/longest);
            height=(std::max)(1u,(h*limit+longest/2)/longest);
            if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
                FAILED(scaler->Initialize(input,width,height,WICBitmapInterpolationModeFant))) return false;
            input=scaler.Get();
        }
        const UINT bytes=width*height*4;
        pixels.resize(bytes);
        return SUCCEEDED(input->CopyPixels(nullptr,4*width,bytes,pixels.data()));
    }
};

// Validate actual pixels on the first frame. Do not retain a decoder,
// accept a path or allocate a bitmap the size of an untrusted image.
inline bool localPixels(BYTE* data,DWORD size,UINT& width,UINT& height,Preview* preview=nullptr) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> format;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(data,size)) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&width,&height)) ||
        !width || !height || width>4096 || height>4096 || width*height>4u*1024*1024 ||
        FAILED(factory->CreateFormatConverter(&format)) ||
        FAILED(format->Initialize(frame.Get(),preview ? GUID_WICPixelFormat32bppPBGRA : GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeMedianCut))) return false;
    if (preview) return preview->read(factory.Get(),format.Get(),width,height);
    constexpr UINT batch=16;
    const UINT stride=4*width;
    std::vector<BYTE> rows(batch*stride);
    for (UINT y=0; y<height; y+=batch) {
        const auto count=(std::min)(batch,height-y);
        WICRect area{0,static_cast<INT>(y),static_cast<INT>(width),static_cast<INT>(count)};
        if (FAILED(format->CopyPixels(&area,stride,stride*count,rows.data()))) return false;
    }
    return true;
}

inline JSValue decodeLocalImage(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    int32_t mode{};
    const bool full=argc==2 && JS_IsNumber(argv[1]) && JS_ToInt32(ctx,&mode,argv[1])==0 && mode==2;
    const bool draw=full || (argc==2 && JS_IsBool(argv[1]) && JS_ToBool(ctx,argv[1])==1);
    if ((!draw && argc!=1) || !JS_IsArrayBuffer(argv[0])) return JS_ThrowTypeError(ctx,"Expected local image bytes");
    size_t length{};
    auto* data=JS_GetArrayBuffer(ctx,&length,argv[0]);
    if (!data && JS_HasException(ctx)) return JS_EXCEPTION;
    if (!data || !length || length>4u*1024*1024) return JS_ThrowRangeError(ctx,"Invalid image size");
    const auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    if (FAILED(init) && init!=RPC_E_CHANGED_MODE) return JS_ThrowInternalError(ctx,"Windows imaging unavailable");
    UINT width{}, height{};
    bool ok=false;
    Preview preview;
    preview.full=full;
    try { ok=localPixels(data,static_cast<DWORD>(length),width,height,draw ? &preview : nullptr); }
    catch (...) { ok=false; }
    if (SUCCEEDED(init)) CoUninitialize();
    if (!ok) return JS_ThrowTypeError(ctx,"This image could not be decoded within the pixel limit");
    auto out=JS_NewArray(ctx);
    if (JS_IsException(out)) return JS_EXCEPTION;
    if (JS_SetPropertyUint32(ctx,out,0,JS_NewUint32(ctx,width))<0 ||
        JS_SetPropertyUint32(ctx,out,1,JS_NewUint32(ctx,height))<0) {
        JS_FreeValue(ctx,out);
        return JS_EXCEPTION;
    }
    if (draw) {
        if (JS_SetPropertyUint32(ctx,out,2,JS_NewUint32(ctx,preview.width))<0 ||
            JS_SetPropertyUint32(ctx,out,3,JS_NewUint32(ctx,preview.height))<0) {
            JS_FreeValue(ctx,out);
            return JS_EXCEPTION;
        }
        auto bytes=JS_NewArrayBufferCopy(ctx,preview.pixels.data(),preview.pixels.size());
        if (JS_IsException(bytes) || JS_SetPropertyUint32(ctx,out,4,bytes)<0) {
            JS_FreeValue(ctx,out);
            return JS_EXCEPTION;
        }
    }
    return out;
}
} // namespace bp::compat::web
