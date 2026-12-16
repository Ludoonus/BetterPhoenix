// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_paint.hpp"
#include "web_images.hpp"
#include "../../css_color.hpp"
#include <cmath>
#include <cstring>

namespace bp::compat::web::canvas {
// The retained surface is an ordinary QuickJS ArrayBuffer charged to the
// existing worker limit. Native code borrows it for one synchronous operation.
// Conversion, validation and all property access must precede borrowing.
constexpr unsigned edge=4096, maxPixels=4u*1024*1024;
inline bool dimensions(unsigned w,unsigned h) {
    return w && h && w<=edge && h<=edge && w*h<=maxPixels;
}
inline BYTE* pixels(JSContext* ctx,JSValueConst value,unsigned width,unsigned height,unsigned offset=0) {
    if (!JS_IsArrayBuffer(value) || !dimensions(width,height)) return nullptr;
    size_t size=0;
    auto* data=JS_GetArrayBuffer(ctx,&size,value);
    if (!data || offset>size || size-offset<4ull*width*height) return nullptr;
    return data+offset;
}
inline BYTE premultiply(unsigned component,unsigned alpha) {
    return static_cast<BYTE>((component*alpha+127)/255);
}
inline BYTE straight(unsigned component,unsigned alpha) {
    return alpha ? static_cast<BYTE>((std::min)(255u,(component*255+alpha/2)/alpha)) : 0;
}

// The exposed ImageData format is unpremultiplied RGBA. The panel format
// is premultiplied BGRA. Keep readback, clipped writes and dirty rectangles
// independent of the current transform, opacity and compositing operator.
inline void transfer(BYTE* dest,UINT w,UINT h,BYTE* rgba,UINT stride,int x,int y,
                     int left,int top,int right,int bottom,bool write) {
    left=(std::max)(left,-x);
    top=(std::max)(top,-y);
    right=(std::min)(right,static_cast<int>(w)-x);
    bottom=(std::min)(bottom,static_cast<int>(h)-y);
    if (right<=left || bottom<=top) return;
    for (int j=top;j<bottom;++j) {
        auto* a=dest+4*((y+j)*w+x+left);
        auto* b=rgba+4*(j*stride+left);
        for (int i=left;i<right;++i,a+=4,b+=4) {
            if (write) {
                a[0]=premultiply(b[2],b[3]);
                a[1]=premultiply(b[1],b[3]);
                a[2]=premultiply(b[0],b[3]);
                a[3]=b[3];
            } else {
                b[0]=straight(a[2],a[3]);
                b[1]=straight(a[1],a[3]);
                b[2]=straight(a[0],a[3]);
                b[3]=a[3];
            }
        }
    }
}

struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};
inline JSValue encode(JSContext* ctx,BYTE* data,UINT width,UINT height) {
    using Microsoft::WRL::ComPtr;
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> straightPixels;
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
    STATSTG info{};
    HGLOBAL memory{};
    if ((FAILED(apartment.result) && apartment.result!=RPC_E_CHANGED_MODE) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
        FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame,nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width,height)) || FAILED(frame->SetPixelFormat(&format)) ||
        !IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA) ||
        FAILED(factory->CreateBitmapFromMemory(width,height,GUID_WICPixelFormat32bppPBGRA,
            width*4,width*height*4,data,&bitmap)) ||
        FAILED(factory->CreateFormatConverter(&straightPixels)) ||
        FAILED(straightPixels->Initialize(bitmap.Get(),format,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeMedianCut)) ||
        FAILED(frame->WriteSource(straightPixels.Get(),nullptr)) || FAILED(frame->Commit()) ||
        FAILED(encoder->Commit()) || FAILED(stream->Stat(&info,STATFLAG_NONAME)) ||
        FAILED(GetHGlobalFromStream(stream.Get(),&memory)))
        return JS_ThrowInternalError(ctx,"Could not encode the local PNG");
    if (!info.cbSize.QuadPart || info.cbSize.QuadPart>4u*1024*1024)
        return JS_ThrowRangeError(ctx,"Encoded PNG exceeds 4 MiB");
    const auto* bytes=static_cast<const BYTE*>(GlobalLock(memory));
    if (!bytes) return JS_ThrowInternalError(ctx,"Could not read the local PNG");
    auto result=JS_NewArrayBufferCopy(ctx,bytes,info.cbSize.LowPart);
    GlobalUnlock(memory);
    return result;
}

// Reuse the image renderer's preview bound. A small surface needs no copy.
inline JSValue preview(JSContext* ctx,BYTE* data,UINT w,UINT h) {
    using Microsoft::WRL::ComPtr;
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmap> bitmap;
    Preview out;
    if ((FAILED(apartment.result) && apartment.result!=RPC_E_CHANGED_MODE) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateBitmapFromMemory(w,h,GUID_WICPixelFormat32bppPBGRA,w*4,w*h*4,data,&bitmap)) ||
        !out.read(factory.Get(),bitmap.Get(),w,h))
        return JS_ThrowInternalError(ctx,"Could not scale the canvas preview");
    auto frame=JS_NewArray(ctx);
    if (JS_IsException(frame)) return JS_EXCEPTION;
    const UINT dims[]{w,h,out.width,out.height};
    for (unsigned i=0;i<4;++i) if (JS_SetPropertyUint32(ctx,frame,i,JS_NewUint32(ctx,dims[i]))<0) {
        JS_FreeValue(ctx,frame);
        return JS_EXCEPTION;
    }
    auto bytes=JS_NewArrayBufferCopy(ctx,out.pixels.data(),out.pixels.size());
    if (JS_IsException(bytes) || JS_SetPropertyUint32(ctx,frame,4,bytes)<0) {
        JS_FreeValue(ctx,frame);
        return JS_EXCEPTION;
    }
    return frame;
}

// The bridge uses primitive values exclusively. It never follows object
// properties or arbitrary URLs. Even a detached view fails before drawing.
struct Arguments {
    double values[24]{};
    bool numbers(JSContext* ctx,JSValueConst* argv,int start,int end) {
        for (int i=start;i<end;++i) {
            double value{};
            if (!JS_IsNumber(argv[i]) || JS_ToFloat64(ctx,&value,argv[i]) ||
                !std::isfinite(value) || std::abs(value)>((i==12) ? 4294967295.0 : 67108864.0)) return false;
            values[i]=value;
        }
        return true;
    }
    float f(int i) const { return static_cast<float>(values[i]); }
    int n(int i) const { return static_cast<int>(values[i]); }
    unsigned u(int i) const { return static_cast<unsigned>(n(i)); }
};
// Coerce before borrowing any backing buffers. The canvas factory passes
// primitives, so a font or text object cannot run a getter during a draw.
struct Utf8 {
    JSContext* ctx;
    size_t n{};
    const char* data;
    Utf8(JSContext* c, JSValueConst v):ctx(c),data(JS_ToCStringLen(c,&n,v)) {}
    Utf8(const Utf8&)=delete;
    ~Utf8() { if (data) JS_FreeCString(ctx,data); }
    bool wide(std::wstring& result,int limit) const {
        if (!data || n>4ull*limit) return false;
        if (!n) return true;
        int count=MultiByteToWideChar(CP_UTF8,0,data,static_cast<int>(n),nullptr,0);
        if (count<=0 || count>limit) return false;
        result.resize(count);
        return MultiByteToWideChar(CP_UTF8,0,data,static_cast<int>(n),result.data(),count)==count;
    }
};
inline bool validTransform(const Arguments& p) {
    for (int i=4;i<8;++i) if (std::abs(p.f(i))>4096.f) return false;
    return true;
}
inline Gdiplus::Color inkColor(const Arguments& p) {
    const auto argb=static_cast<unsigned>(p.values[12]);
    const auto alpha=std::clamp(p.f(10),0.f,1.f);
    return Gdiplus::Color((argb&0xffffffu) | (static_cast<unsigned>(std::lround((argb>>24)*alpha))<<24));
}

// Text shares one font and glyph layout for measurement, outlines and fill.
// Keep the measuring surface independent of the current transform and canvas
// size. A zero-sized canvas is still useful for measuring text.
struct Label {
    std::wstring family,text;
    float metrics[7]{};
    bool layout(BYTE* data,UINT w,UINT h,const Arguments& p,UINT op) {
        using namespace Gdiplus;
        if (!panel::graphicsReady()) return false;
        const auto em=p.f(16);
        const auto style=p.n(17);
        FontFamily requested(family.c_str());
        const FontFamily* face=&requested;
        if (requested.GetLastStatus()!=Ok || !requested.IsStyleAvailable(style))
            face=FontFamily::GenericSansSerif();
        if (!face || !face->IsStyleAvailable(style)) return false;
        auto units=face->GetEmHeight(style);
        if (!units) return false;
        const float ascent=em*face->GetCellAscent(style)/units;
        const float descent=em*face->GetCellDescent(style)/units;
        const float offsets[]{ascent,0,.2f*ascent,.5f*(ascent+descent),ascent+descent,ascent+descent};
        const auto baseline=offsets[p.u(19)];
        metrics[5]=baseline; metrics[6]=ascent+descent-baseline;
        if (text.empty()) return true;
        Bitmap sample(1,1,PixelFormat32bppPARGB);
        Graphics ruler(&sample);
        Font font(face,em,style,UnitPixel);
        StringFormat format(StringFormat::GenericTypographic());
        auto flags=format.GetFormatFlags()|StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces;
        if (p.n(21)) flags|=StringFormatFlagsDirectionRightToLeft;
        if (format.SetFormatFlags(flags)!=Ok || font.GetLastStatus()!=Ok) return false;
        const auto size=static_cast<int>(text.size());
        RectF box{};
        if (ruler.MeasureString(text.data(),size,&font,PointF(0,0),&format,&box)!=Ok) return false;
        const float width=metrics[0]=box.Width;
        const float start=width*p.f(18);
        GraphicsPath path;
        const PointF origin((p.n(21)?width:0)-start,-baseline);
        if (path.AddString(text.data(),size,face,style,em,origin,&format)!=Ok) return false;
        if (!path.GetPointCount()) return true;
        RectF bounds{};
        if (path.GetBounds(&bounds)!=Ok) return false;
        metrics[1]=-bounds.X; metrics[2]=bounds.X+bounds.Width;
        metrics[3]=-bounds.Y; metrics[4]=bounds.Y+bounds.Height;
        if (op==9) return true;
        const auto scale=p.f(15)>0 && width>p.f(15) ? p.f(15)/width : 1.f;
        Bitmap target(w,h,w*4,PixelFormat32bppPARGB,data);
        if (target.GetLastStatus()!=Ok) return false;
        Graphics g(&target);
        Matrix m(p.f(4),p.f(5),p.f(6),p.f(7),p.f(8),p.f(9));
        if (!m.IsInvertible()) return true;
        if (m.Translate(p.f(13),p.f(14))!=Ok || m.Scale(scale,1.f)!=Ok ||
            g.SetTransform(&m)!=Ok || g.SetSmoothingMode(SmoothingModeAntiAlias)!=Ok) return false;
        if (p.n(11)==1 && g.Clear(Color(0u))!=Ok) return false;
        if (op==11) {
            Pen outline(inkColor(p),p.f(20));
            outline.SetLineJoin(LineJoinRound);
            return g.DrawPath(&outline,&path)==Ok;
        }
        SolidBrush brush(inkColor(p));
        return g.FillPath(&brush,&path)==Ok;
    }
};
inline bool render(BYTE* data,UINT w,UINT h,const Arguments& p,UINT op,BYTE* source) {
    using namespace Gdiplus;
    if (!panel::graphicsReady()) return false;
    Bitmap target(w,h,w*4,PixelFormat32bppPARGB,data);
    if (target.GetLastStatus()!=Ok) return false;
    Graphics g(&target);
    Matrix m(p.f(4),p.f(5),p.f(6),p.f(7),p.f(8),p.f(9));
    if (!m.IsInvertible()) return true;
    if (g.SetTransform(&m)!=Ok || g.SetPixelOffsetMode(PixelOffsetModeHalf)!=Ok) return false;
    const auto alpha=std::clamp(p.f(10),0.f,1.f);
    if (op!=6 && p.n(11)==1 && g.Clear(Color(0u))!=Ok) return false;
    const RectF rect(p.f(13),p.f(14),p.f(15),p.f(16));
    if (op==8) {
        if (!source || source==data || !dimensions(p.u(21),p.u(22))) return false;
        Bitmap image(p.n(21),p.n(22),p.n(21)*4,PixelFormat32bppPARGB,source);
        if (image.GetLastStatus()!=Ok) return false;
        ImageAttributes attr;
        if (attr.SetWrapMode(WrapModeTileFlipXY)!=Ok) return false;
        if (alpha<1) {
            ColorMatrix opacity{};
            for (unsigned i=0;i<5;++i) opacity.m[i][i]=i==3 ? alpha : 1.f;
            if (attr.SetColorMatrix(&opacity)!=Ok) return false;
        }
        g.SetInterpolationMode(p.n(12) ? InterpolationModeBilinear : InterpolationModeNearestNeighbor);
        return g.DrawImage(&image,rect,p.f(17),p.f(18),p.f(19),p.f(20),UnitPixel,&attr)==Ok;
    }
    Color ink=inkColor(p);
    if (op==7) {
        Pen pen(ink,p.f(17));
        return g.DrawRectangle(&pen,rect)==Ok;
    }
    if (op==6) {
        if (g.SetCompositingMode(CompositingModeSourceCopy)!=Ok) return false;
        ink=Color(0u);
    }
    SolidBrush brush(ink);
    return g.FillRectangle(&brush,rect)==Ok;
}
inline JSValue call(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto invalid=[&] { return JS_HasException(ctx) ? JS_EXCEPTION : JS_ThrowTypeError(ctx,"Invalid canvas operation"); };
    try {
        if (argc==1 && JS_IsString(argv[0])) {
            Utf8 token(ctx,argv[0]);
            if (!token.data) return JS_EXCEPTION;
            if (token.n>512) return JS_UNDEFINED;
            auto color=bp::css::parse(std::string(token.data,token.n));
            return color ? JS_NewUint32(ctx,color->argb()) : JS_UNDEFINED;
        }
        Arguments p;
        if (argc<4 || !p.numbers(ctx,argv,0,3)) return invalid();
        const auto op=p.u(0),w=p.u(1),h=p.u(2);
        if (op>=9 && op<=11) {
            if (argc!=24 || !p.numbers(ctx,argv,4,22) || !validTransform(p) ||
                p.values[12]<0 || p.f(15)<0 || p.f(16)<=0 || p.f(16)>1024 ||
                p.u(17)>3 || p.f(18)<0 || p.f(18)>1 || p.u(19)>5 ||
                p.f(20)<=0 || p.f(20)>4096 || p.u(21)>1 ||
                !JS_IsString(argv[22]) || !JS_IsString(argv[23])) return invalid();
            Label label;
            if (!Utf8(ctx,argv[22]).wide(label.family,128) ||
                !Utf8(ctx,argv[23]).wide(label.text,2048)) return invalid();
            auto* data=op==9 ? nullptr : pixels(ctx,argv[3],w,h);
            if (op!=9 && !data) return invalid();
            if (!label.layout(data,w,h,p,op)) return JS_ThrowInternalError(ctx,"Could not lay out canvas text");
            if (op!=9) return JS_UNDEFINED;
            auto values=JS_NewArray(ctx);
            if (JS_IsException(values)) return JS_EXCEPTION;
            for (unsigned i=0;i<7;++i)
                if (JS_DefinePropertyValueUint32(ctx,values,i,JS_NewFloat64(ctx,label.metrics[i]),JS_PROP_C_W_E)<0) {
                    JS_FreeValue(ctx,values);
                    return JS_EXCEPTION;
                }
            return values;
        }
        if (!dimensions(w,h)) return invalid();
        if (op==1 || op==2) {
            if (argc!=14 || !p.numbers(ctx,argv,4,8) || !p.numbers(ctx,argv,9,14) ||
                p.values[12]<0 || p.values[12]>edge ||
                p.n(10)<0 || p.n(11)<0 || p.u(12)>p.u(6) || p.u(13)>p.u(7))
                return invalid();
            auto* rgba=pixels(ctx,argv[8],p.u(6),p.u(7),p.u(9));
            if (!rgba) return invalid();
            auto* data=pixels(ctx,argv[3],w,h);
            if (!data || data==rgba) return invalid();
            transfer(data,w,h,rgba,p.u(6),p.n(4),p.n(5),p.n(10),p.n(11),p.n(12),p.n(13),op==2);
            return JS_UNDEFINED;
        }
        if (argc==4 && (op==3 || op==4)) {
            auto* data=pixels(ctx,argv[3],w,h);
            if (!data) return invalid();
            return op==3 ? encode(ctx,data,w,h) : preview(ctx,data,w,h);
        }
        if (op<5 || op>8 || argc!=(op==8 ? 24 : 18) ||
            !p.numbers(ctx,argv,4,op==8 ? 23 : 18) ||
            !validTransform(p) || p.values[12]<0 || (op==8 && p.values[12]>1) ||
            (op==7 && (p.f(17)<=0 || p.f(17)>4096))) return invalid();
        BYTE* source=op==8 ? pixels(ctx,argv[23],p.u(21),p.u(22)) : nullptr;
        if (op==8 && !source) return invalid();
        auto* data=pixels(ctx,argv[3],w,h);
        if (!data) return invalid();
        if (!render(data,w,h,p,op,source)) return JS_ThrowInternalError(ctx,"Could not render the canvas");
        return JS_UNDEFINED;
    } catch (...) { return JS_ThrowInternalError(ctx,"Native canvas allocation failed"); }
}
} // namespace bp::compat::web::canvas
