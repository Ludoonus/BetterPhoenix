// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstring>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <array>
#include <memory>
#include <cmath>
#include <gdiplus.h>
#include "js_compat.hpp"
#include "../../css_gradient.hpp"
#include "../../css_filters.hpp"
#include "../../local_font.hpp"
#include "panel_tooltip.hpp"
#include "panel_shadow.hpp"
#include "panel_text_shadow.hpp"
#include "panel_text_spacing.hpp"
#include "panel_radial.hpp"
#include "svg_arc.hpp"
#include "../music.hpp"
#include "../../../vendor/quickjs-ng/quickjs.h"

namespace bp::compat::panel {
inline constexpr char layout[] =
#include "panel_layout.inc"
;

struct GraphicsRuntime {
    ULONG_PTR token{};
    GraphicsRuntime() {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) token = 0;
    }
    ~GraphicsRuntime() { if (token) Gdiplus::GdiplusShutdown(token); }
};

inline bool graphicsReady() {
    static GraphicsRuntime runtime;
    return runtime.token!=0;
}

// Keep all QuickJS references scoped to a frame, including failed draws.
struct Value {
    JSContext* c;
    JSValue v;
    Value(JSContext* ctx, JSValue value) : c(ctx), v(value) {}
    Value(const Value&) = delete;
    ~Value() { JS_FreeValue(c, v); }
    Value at(uint32_t i) const { return {c, JS_GetPropertyUint32(c, v, i)}; }
    Value get(const char* name) const { return {c, JS_GetPropertyStr(c, v, name)}; }
    uint32_t u32() const {
        uint32_t n = 0;
        if (JS_IsNumber(v)) JS_ToUint32(c, &n, v);
        return n;
    }
    float number(uint32_t index) const {
        auto a = at(index);
        double n{};
        if (!JS_IsNumber(a.v) || JS_ToFloat64(c, &n, a.v) || !std::isfinite(n)) return 0;
        return static_cast<float>(std::clamp(n, -16384., 16384.));
    }
    std::string text() const {
        if (!JS_IsString(v)) return {};
        size_t n{};
        const char* s = JS_ToCStringLen(c, &n, v);
        if (!s) return {};
        std::string result(s, std::min<size_t>(n, 8192));
        JS_FreeCString(c, s);
        return result;
    }
};

// Bind once to the layout closure. Only resolved functional colors cross
// the boundary. No browser, global JS API or per-frame function allocation.
inline JSValue parseColor(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc!=1 || !JS_IsString(argv[0])) return JS_UNDEFINED;
    size_t size{};
    const auto* text=JS_ToCStringLen(ctx,&size,argv[0]);
    if (!text) return JS_EXCEPTION;
    std::optional<bp::css::Color> parsed;
    try {
        if (size<=512) parsed=bp::css::parse(std::string(text,size));
    } catch (...) {
        JS_FreeCString(ctx,text);
        return JS_ThrowOutOfMemory(ctx);
    }
    JS_FreeCString(ctx,text);
    return parsed ? JS_NewUint32(ctx,parsed->argb()) : JS_UNDEFINED;
}

// GDI+ looks up the family when constructing a font. Reuse the same
// objects for measurement and drawing. Rotating storage bounds arbitrary
// user-defined font sizes and keeps GDI+ objects on the rendering thread.
inline Gdiplus::Font* panelFont(bool mono,bool bold,float size,int style,const std::string& face) {
    using namespace Gdiplus;
    struct Entry {
        unsigned family{};
        float size{};
        int style{};
        std::string face;
        std::unique_ptr<Font> font;
    };
    static thread_local std::array<Entry,16> entries;
    static thread_local size_t next=0;
    if (mono && bold) style|=FontStyleBold;
    const unsigned family=mono ? 2 : bold ? 1 : 0;
    for (auto& e:entries) if (e.family==family && e.size==size && e.style==style && e.face==face && e.font)
        return e.font.get();
    constexpr const wchar_t* names[]={L"Segoe UI",L"Segoe UI Semibold",L"Consolas"};
    auto& e=entries[next++%entries.size()];
    e={family,size,style,face,{}};
    wchar_t named[LF_FACESIZE]{};
    if (!mono && !face.empty() && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,face.c_str(),-1,named,LF_FACESIZE)) {
        const int weight=bold ? FontStyleBold : FontStyleRegular;
        e.font=std::make_unique<Font>(named,size,style | weight,UnitPixel);
        if (e.font->GetLastStatus()!=Ok) e.font.reset();
    }
    if (!e.font) e.font=std::make_unique<Font>(names[family],size,style,UnitPixel);
    return e.font.get();
}

void accountTextTime(JSContext* ctx,std::chrono::steady_clock::duration elapsed);

// Resolve a CSS list once per layout cache entry. No font enumeration,
// @font-face, file access or callback is exposed to the plugin document.
inline JSValue fontFamily(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc!=1 || !JS_IsString(argv[0])) return JS_UNDEFINED;
    size_t size{};
    const char* text=JS_ToCStringLen(ctx,&size,argv[0]);
    if (!text) return JS_EXCEPTION;
    bp::css::fonts::Families list;
    std::string selected;
    if (list.read(std::string_view(text,size))) {
        const auto start=std::chrono::steady_clock::now();
        selected=bp::css::fonts::installed(list);
        accountTextTime(ctx,std::chrono::steady_clock::now()-start);
    }
    JS_FreeCString(ctx,text);
    return JS_NewStringLen(ctx,selected.data(),selected.size());
}

// Measurements use the same font and text rendering mode as the panel.
// No screen DC or client-sized allocation is needed for word wrapping.
inline JSValue wrappedHeight(JSContext* ctx, JSValueConst, int argc, JSValueConst* args) {
    using namespace Gdiplus;
    double width{}, size{};
    if ((argc<5 || argc>11) || !JS_IsString(args[0]) || JS_ToFloat64(ctx,&width,args[1]) ||
        JS_ToFloat64(ctx,&size,args[2]) || !(width>=1 && width<=2048 && size>=1 && size<=128))
        return JS_UNDEFINED;
    size_t bytes{};
    const auto utf8=JS_ToCStringLen(ctx,&bytes,args[0]);
    if (!utf8) return JS_EXCEPTION;
    wchar_t text[2048];
    const int count=bytes<=8192 ? MultiByteToWideChar(CP_UTF8,0,utf8,static_cast<int>(bytes),text,2048) : 0;
    JS_FreeCString(ctx,utf8);
    if (!count) return JS_UNDEFINED;
    const bool mono=JS_ToBool(ctx,args[3])>0, bold=JS_ToBool(ctx,args[4])>0;
    const bool intrinsic=argc>=6 && JS_ToBool(ctx,args[5])>0;
    const bool scrollable=argc>=7 && JS_ToBool(ctx,args[6])>0;
    const bool advance=argc>=8 && mono && JS_ToBool(ctx,args[7])>0;
    const auto face=argc>=9 ? Value(ctx,JS_DupValue(ctx,args[8])).text() : std::string{};
    const bool italic=argc>=10 && JS_ToBool(ctx,args[9])>0;
    const auto start=std::chrono::steady_clock::now();
    // MeasureString reads the context without drawing. Reuse one tiny
    // surface per rendering thread, with the same hinting as the panel.
    // Keep the two formats separate so wrapping never leaks across calls.
    struct Measurements {
        Bitmap pixel{1,1,PixelFormat32bppPARGB};
        Graphics graphics{&pixel};
        StringFormat natural{StringFormat::GenericTypographic()};
        StringFormat wrapped{StringFormat::GenericTypographic()};
        Measurements() {
            graphics.SetPageUnit(UnitPixel);
            graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            natural.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
            wrapped.SetFormatFlags(StringFormatFlagsLineLimit);
        }
    };
    static thread_local Measurements measurements;
    auto& graphics=measurements.graphics;
    auto& format=intrinsic ? measurements.natural : measurements.wrapped;
    auto* font=panelFont(mono,bold,static_cast<float>(size),italic ? FontStyleItalic : FontStyleRegular,face);
    const RectF box(0,0,static_cast<float>(width),scrollable ? 8192.f : std::min(1024.f,12*font->GetHeight(&graphics)+1));
    double tracking{};
    if (argc>10 && !JS_ToFloat64(ctx,&tracking,args[10]) && tracking && std::isfinite(tracking)) {
        const auto run=spacing::layout(std::wstring_view(text,count),*font,box.Width,box.Height,
            static_cast<float>(std::clamp(tracking,-64.,64.)),!intrinsic);
        DWRITE_TEXT_METRICS metrics{};
        if (run && SUCCEEDED(run->GetMetrics(&metrics))) {
            accountTextTime(ctx,std::chrono::steady_clock::now()-start);
            if (intrinsic) return JS_NewFloat64(ctx,std::ceil(metrics.widthIncludingTrailingWhitespace)+(advance ? 0 : 2));
            if (metrics.lineCount<2) return JS_UNDEFINED;
            return JS_NewFloat64(ctx,std::ceil(std::min(box.Height,metrics.height)+1));
        }
    }
    RectF measured{};
    int lines{};
    const auto status=graphics.MeasureString(text,count,font,box,&format,&measured,nullptr,&lines);
    accountTextTime(ctx,std::chrono::steady_clock::now()-start);
    if (status!=Ok) return JS_UNDEFINED;
    if (intrinsic) return JS_NewFloat64(ctx,std::ceil(measured.Width)+(advance ? 0 : 2));
    if (lines<2) return JS_UNDEFINED;
    return JS_NewFloat64(ctx,std::ceil(measured.Height+1));
}

// Parse a resolved declaration once, then cache the compact numeric list in
// this layout. The third field is the identity used for animation from none.
inline JSValue parseImageFilters(JSContext* ctx,JSValueConst,int argc,JSValueConst* args) {
    if (argc!=1 || !JS_IsString(args[0])) return JS_UNDEFINED;
    Value input(ctx,JS_DupValue(ctx,args[0]));
    const auto list=background_css::imageFilters(input.text());
    if (!list) return JS_UNDEFINED;
    using wallpaper::Effect;
    JSValue values=JS_NewArray(ctx);
    if (JS_IsException(values)) return values;
    unsigned index=0;
    for (const auto& [kind,n]:*list) {
        const bool unit=kind==Effect::brightness || kind==Effect::contrast ||
                        kind==Effect::opacity || kind==Effect::saturate;
        if (JS_SetPropertyUint32(ctx,values,index++,JS_NewInt32(ctx,static_cast<int>(kind)))<0 ||
            JS_SetPropertyUint32(ctx,values,index++,JS_NewFloat64(ctx,n))<0 ||
            JS_SetPropertyUint32(ctx,values,index++,JS_NewInt32(ctx,unit ? 1 : 0))<0) {
            JS_FreeValue(ctx,values);
            return JS_EXCEPTION;
        }
    }
    return values;
}

JSValue pictureLoader(JSContext* ctx);
inline JSValue createLayout(JSContext* ctx,const char* name,JSValueConst tree=JS_UNDEFINED) {
    Value factory(ctx,JS_Eval(ctx,layout,sizeof(layout)-1,name,JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    Value convert(ctx,JS_NewCFunction(ctx,parseColor,"parseColor",1));
    if (JS_IsException(convert.v)) return JS_EXCEPTION;
    Value measure(ctx,JS_NewCFunction(ctx,wrappedHeight,"wrappedHeight",5));
    if (JS_IsException(measure.v)) return JS_EXCEPTION;
    Value family(ctx,JS_NewCFunction(ctx,fontFamily,"fontFamily",1));
    if (JS_IsException(family.v)) return JS_EXCEPTION;
    Value image(ctx,pictureLoader(ctx));
    if (JS_IsException(image.v)) return JS_EXCEPTION;
    Value filter(ctx,JS_NewCFunction(ctx,parseImageFilters,"parseImageFilters",1));
    if (JS_IsException(filter.v)) return JS_EXCEPTION;
    Value shadow(ctx,JS_IsObject(tree) ? JS_GetPropertyStr(ctx,tree,"shadowFor") : JS_UNDEFINED);
    if (JS_IsException(shadow.v)) return JS_EXCEPTION;
    JSValue args[]{convert.v,measure.v,family.v,image.v,filter.v,shadow.v};
    return JS_Call(ctx,factory.v,JS_UNDEFINED,6,args);
}

// SVG path data. Unsupported commands discard the path instead of drawing
// the remainder with an incorrect current point.
inline bool geometry(std::string_view d, Gdiplus::GraphicsPath& path) {
    using Gdiplus::PointF;
    PointF p{}, start{}, last{};
    char command{}, previous{};
    auto trim = [&] {
        while (!d.empty() && (d.front() == ',' || d.front() <= ' ')) d.remove_prefix(1);
    };
    auto read = [&](float& v) {
        trim();
        if (d.empty()) return false;
        const auto r = std::from_chars(d.data(), d.data() + d.size(), v);
        if (r.ec != std::errc{} || !std::isfinite(v) || std::abs(v) > 32768) return false;
        d.remove_prefix(static_cast<size_t>(r.ptr - d.data()));
        return true;
    };
    const auto flag=[&](bool& value) {
        trim();
        if (d.empty() || (d.front()!='0' && d.front()!='1')) return false;
        value=d.front()=='1';
        d.remove_prefix(1);
        return true;
    };
    trim();
    for (int i = 0; !d.empty() && i < 1024; ++i) {
        if ((d.front() >= 'a' && d.front() <= 'z') || (d.front() >= 'A' && d.front() <= 'Z')) {
            command = d.front();
            d.remove_prefix(1);
        }
        if (!command) return false;
        const bool relative = command >= 'a';
        const char op = static_cast<char>(relative ? command - 'a' + 'A' : command);
        auto point = [&](PointF& out) {
            if (!read(out.X) || !read(out.Y)) return false;
            if (relative) out = out + p;
            return true;
        };
        PointF q = p, a{}, b{};
        if (op == 'Z') {
            path.CloseFigure(); p = start; command = 0;
        } else if (op == 'M') {
            if (!point(q)) return false;
            path.StartFigure(); p = start = q;
            command = relative ? 'l' : 'L';
        } else if (op=='A') {
            float rx{},ry{},rotation{};
            bool large{},sweep{};
            if (!read(rx) || !read(ry) || !read(rotation) || !flag(large) || !flag(sweep) ||
                !point(q) || !arc(path,p,q,rx,ry,rotation,large,sweep)) return false;
            p=q;
        } else if (op=='Q' || op=='T') {
            if (op=='Q') { if (!point(a)) return false; }
            else a=(previous=='Q'||previous=='T') ? p+(p-last) : p;
            if (!point(q)) return false;
            const auto control=[&](PointF end) {
                return PointF((end.X+2*a.X)/3,(end.Y+2*a.Y)/3);
            };
            if (path.AddBezier(p,control(p),control(q),q)!=Gdiplus::Ok) return false;
            last=a;
            p=q;
        } else if (op == 'C' || op == 'S') {
            if (op == 'C') { if (!point(a)) return false; }
            else a = (previous == 'C' || previous == 'S') ? p + (p - last) : p;
            if (!point(b) || !point(q)) return false;
            path.AddBezier(p, a, b, q); last = b; p = q;
        } else {
            if (op == 'H') {
                if (!read(q.X)) return false;
                if (relative) q.X += p.X;
            } else if (op == 'V') {
                if (!read(q.Y)) return false;
                if (relative) q.Y += p.Y;
            } else if (op != 'L' || !point(q)) return false;
            path.AddLine(p, q); p = q;
        }
        previous = op;
        trim();
    }
    return d.empty() && path.GetPointCount() > 0;
}

inline shadow::Radii radii(const Value& op,uint32_t index,float scale=1.f) {
    const auto value=op.at(index);
    if (JS_IsArray(value.v)) {
        shadow::Radii result;
        for (uint32_t i=0;i<4;++i) result.corner[i]={value.number(i*2)*scale,value.number(i*2+1)*scale};
        return result;
    }
    double n{};
    if (!JS_IsNumber(value.v) || JS_ToFloat64(value.c,&n,value.v) || !std::isfinite(n)) return {};
    return static_cast<float>(std::clamp(n,0.,16384.))*scale;
}

inline void rounded(Gdiplus::GraphicsPath& shape,Gdiplus::RectF r,shadow::Radii corners) {
    corners.fit(r.Width,r.Height);
    if (!corners.rounded()) { shape.AddRectangle(r); return; }
    for (int i=0;i<4;++i) {
        const auto& c=corners.corner[i];
        const bool right=i==1 || i==2;
        const auto x=right ? r.GetRight() : r.X,y=i>=2 ? r.GetBottom() : r.Y;
        if (c.x<=0 || c.y<=0) shape.AddLine(x,y,x,y);
        else shape.AddArc(x-(right ? 2*c.x : 0),y-(i>=2 ? 2*c.y : 0),2*c.x,2*c.y,180.f+i*90.f,90.f);
    }
    shape.CloseFigure();
}

// Draw one ring, including the inner edge of asymmetric rounded corners.
// A transparent side still consumes space. Never erase its background.
inline void fillBorder(Gdiplus::Graphics& g,const Gdiplus::RectF& r,const Value& op) {
    using namespace Gdiplus;
    auto radius=radii(op,5);
    radius.fit(r.Width,r.Height);
    const float t=std::clamp(op.number(6),0.f,r.Height);
    const float right=std::clamp(op.number(7),0.f,r.Width);
    const float b=std::clamp(op.number(8),0.f,r.Height-t);
    const float left=std::clamp(op.number(9),0.f,r.Width-right);
    const RectF inner{r.X+left,r.Y+t,r.Width-left-right,r.Height-t-b};
    const float widths[]{t,right,b,left};
    const PointF outer[]{{r.X,r.Y},{r.GetRight(),r.Y},{r.GetRight(),r.GetBottom()},{r.X,r.GetBottom()}};
    const PointF inset[]{{inner.X,inner.Y},{inner.GetRight(),inner.Y},
                         {inner.GetRight(),inner.GetBottom()},{inner.X,inner.GetBottom()}};
    GraphicsPath ring(FillModeAlternate);
    rounded(ring,r,radius);
    if (inner.Width>0 && inner.Height>0) {
        ring.StartFigure();
        rounded(ring,inner,radius.inset(t,right,b,left));
    }
    uint32_t ink[4]{};
    bool uniform=true;
    int first=-1;
    for (int i=0;i<4;++i) if (widths[i]>0) {
        ink[i]=op.at(10+i).u32();
        if (first<0) first=i;
        else if (ink[i]!=ink[first]) uniform=false;
    }
    if (first<0) return;
    const auto before=g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    if (uniform) {
        SolidBrush fill{Color(ink[first])};
        g.FillPath(&fill,&ring);
    } else for (int i=0;i<4;++i) {
        if (!(ink[i]>>24)) continue;
        const int next=(i+1)%4;
        const PointF corners[]{outer[i],outer[next],inset[next],inset[i]};
        GraphicsPath side;
        side.AddPolygon(corners,4);
        const auto saved=g.Save();
        SolidBrush fill{Color(ink[i])};
        if (g.SetClip(&side,CombineModeIntersect)==Ok) g.FillPath(&fill,&ring);
        g.Restore(saved);
    }
    g.SetPixelOffsetMode(before);
}

RadialCache* radialCache(JSContext* ctx);

inline void fillRadial(Gdiplus::Graphics& g,const Gdiplus::RectF& rect,const shadow::Radii& radius,RadialCache::Image& tile) {
    using namespace Gdiplus;
    const auto w=static_cast<INT>(tile.width),h=static_cast<INT>(tile.height);
    Bitmap image(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(tile.pixels.data()));
    if (image.GetLastStatus()!=Ok) return;
    ImageAttributes attr;
    attr.SetWrapMode(WrapModeTileFlipXY);
    TextureBrush texture(&image,RectF(0,0,static_cast<float>(w),static_cast<float>(h)),&attr);
    Matrix mapping(rect.Width/w,0,0,rect.Height/h,rect.X,rect.Y);
    if (texture.GetLastStatus()!=Ok || texture.SetTransform(&mapping)!=Ok) return;
    GraphicsPath shape;
    rounded(shape,rect,radius);
    const auto before=g.GetPixelOffsetMode();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.FillPath(&texture,&shape);
    g.SetPixelOffsetMode(before);
}

// GDI+ interpolates straight colors. Split alpha-varying segments using
// premultiplied CSS samples and preserve both sides of a hard color stop.
inline void fillGradient(Gdiplus::Graphics& g,const Gdiplus::RectF& rect,const shadow::Radii& radius,const bp::css::Gradient& gradient) {
    using namespace Gdiplus;
    const auto [dx,dy]=gradient.vector(rect.Width,rect.Height);
    const PointF center(rect.X+rect.Width*.5f,rect.Y+rect.Height*.5f);
    const PointF delta(static_cast<float>(dx*.5),static_cast<float>(dy*.5));
    constexpr size_t capacity=1+(bp::css::Gradient::limit+1)*8;
    Color colors[capacity];
    REAL positions[capacity];
    int count=0;
    const auto add=[&](double at,const bp::css::Color& c) {
        positions[count]=static_cast<REAL>(at);
        colors[count++]=Color(c.argb());
    };
    auto previous=gradient.sample(0);
    double start=0;
    add(start,previous);
    for (unsigned i=0;i<=gradient.count;++i) {
        const auto stop=i<gradient.count ? gradient.stops[i] : bp::css::Gradient::Stop{gradient.sample(1),1};
        if (stop.at<=0) continue;
        const double end=std::min(stop.at,1.);
        const auto next=stop.at<=1 ? stop.color : gradient.sample(1);
        if (previous.a!=next.a && start<end) {
            for (int j=1;j<8;++j) {
                const auto t=std::lerp(start,end,j/8.);
                add(t,gradient.sample(t));
            }
        }
        add(end,next);
        if (end==1) break;
        previous=next;
        start=end;
    }
    LinearGradientBrush brush(center-delta,center+delta,colors[0],colors[count-1]);
    if (brush.GetLastStatus()!=Ok || brush.SetWrapMode(WrapModeTileFlipXY)!=Ok ||
        brush.SetInterpolationColors(colors,positions,count)!=Ok) return;
    GraphicsPath shape;
    rounded(shape,rect,radius);
    g.FillPath(&brush,&shape);
}

// GDI+ multiplies row vectors. Append each CSS operation on the right and
// apply the composed matrix during the existing image draw, including
// rounded texture fills. There is no intermediate screen-sized bitmap.
inline void filterImage(Gdiplus::ImageAttributes& attr,const Value& op) {
    using wallpaper::Effect;
    const auto list=op.at(7);
    if (!JS_IsArray(list.v)) {
        const float light=std::clamp(op.number(7),0.f,8.f);
        if (light==1.f) return;
        Gdiplus::ColorMatrix matrix{};
        for (int i=0;i<5;++i) matrix.m[i][i]=i<3 ? light : 1.f;
        attr.SetColorMatrix(&matrix);
        return;
    }
    const auto size=list.get("length").u32();
    if (!size || size%3 || size>3*wallpaper::maxFilters) return;
    Gdiplus::ColorMatrix matrix{};
    for (int i=0;i<5;++i) matrix.m[i][i]=1;
    for (unsigned i=0;i<size;i+=3) {
        const auto kind=static_cast<Effect>(list.at(i).u32());
        const float n=list.number(i+1);
        if (kind==Effect::opacity) {
            matrix.m[3][3]*=std::clamp(n,0.f,1.f);
        } else if (kind==Effect::brightness || kind==Effect::contrast || kind==Effect::invert) {
            const auto amount=std::clamp(n,0.f,kind==Effect::invert ? 1.f : 8.f);
            const float gain=kind==Effect::invert ? 1-2*amount : amount;
            const float bias=kind==Effect::invert ? amount : kind==Effect::contrast ? .5f*(1-amount) : 0;
            for (auto& row:matrix.m) for (int j=0;j<3;++j) row[j]*=gain;
            for (int j=0;j<3;++j) matrix.m[4][j]+=bias;
        } else if (kind==Effect::hue || kind==Effect::saturate || kind==Effect::grayscale || kind==Effect::sepia) {
            const auto mix=wallpaper::detail::colorMatrix(kind,kind==Effect::hue ? n :
                std::clamp(n,0.f,kind==Effect::saturate ? 8.f : 1.f));
            for (auto& row:matrix.m) {
                const auto r=row[0],g=row[1],b=row[2];
                for (int j=0;j<3;++j)
                    row[j]=static_cast<float>(r*mix[j][0]+g*mix[j][1]+b*mix[j][2]);
            }
        } else return;
    }
    attr.SetColorMatrix(&matrix);
}

// A texture fill has constant command count even when a very small tile
// covers the viewport. Clip unrepeated axes independently, preserving the
// same antialiased border path as every other panel background.
inline void backgroundBrush(Gdiplus::Graphics& g,const Gdiplus::RectF& box,const shadow::Radii& radius,
                            Gdiplus::Bitmap& bitmap,const Value& tile,const Value* filters=nullptr) {
    using namespace Gdiplus;
    const float w=tile.number(2),h=tile.number(3);
    if (!(w>0 && h>0)) return;
    const auto repeat=tile.at(4).u32();
    if (repeat>3 || bitmap.GetLastStatus()!=Ok || !bitmap.GetWidth() || !bitmap.GetHeight()) return;
    const float iw=static_cast<float>(bitmap.GetWidth()),ih=static_cast<float>(bitmap.GetHeight());
    const float x=box.X+tile.number(0),y=box.Y+tile.number(1);
    RectF clip(repeat&1 ? box.X : x,repeat&2 ? box.Y : y,
               repeat&1 ? box.Width : w,repeat&2 ? box.Height : h);
    if (!clip.Intersect(box)) return;
    ImageAttributes attributes;
    // Mirror the edge sample on each clipped axis to avoid color bleeding.
    attributes.SetWrapMode(repeat==3 ? WrapModeTile : repeat==1 ? WrapModeTileFlipY :
                           repeat==2 ? WrapModeTileFlipX : WrapModeTileFlipXY);
    if (filters) filterImage(attributes,*filters);
    TextureBrush texture(&bitmap,RectF(0,0,iw,ih),&attributes);
    Matrix mapping(w/iw,0,0,h/ih,x,y);
    if (texture.GetLastStatus()!=Ok || texture.SetTransform(&mapping)!=Ok) return;
    const auto saved=g.Save();
    if (repeat==3 || g.SetClip(clip,CombineModeIntersect)==Ok) {
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        GraphicsPath shape;
        rounded(shape,box,radius);
        g.FillPath(&texture,&shape);
    }
    g.Restore(saved);
}

inline void imageBox(Gdiplus::Graphics& g,const Gdiplus::RectF& box,const Value& op,
                     Gdiplus::Bitmap& image,float naturalWidth,float naturalHeight) {
    using namespace Gdiplus;
    if (!(naturalWidth>0 && naturalHeight>0)) return;
    const auto state=g.Save();
    const auto radius=radii(op,6);
    // Use intrinsic CSS pixels for sizing, even if the cache uses a smaller
    // bitmap. Crop the source rectangle to avoid a very large destination.
    float width=box.Width,height=box.Height;
    const auto fit=op.at(8).u32();
    if (fit>=1 && fit<=4) {
        const auto x=box.Width/naturalWidth,y=box.Height/naturalHeight;
        const auto contain=std::min(x,y);
        const auto ratio=fit==1 ? contain : fit==2 ? std::max(x,y) :
            fit==3 ? 1.f : std::min(1.f,contain);
        width=ratio*naturalWidth;
        height=ratio*naturalHeight;
    }
    if (width>0 && height>0) {
        // Align the object in its content box. A negative remainder crops
        // the source. Positive space is intentionally left transparent.
        auto position=op.at(10);
        const bool aligned=JS_IsArray(position.v);
        const float x=box.X+(box.Width-width)*(aligned ? position.number(0) : .5f)+(aligned ? position.number(1) : 0);
        const float y=box.Y+(box.Height-height)*(aligned ? position.number(2) : .5f)+(aligned ? position.number(3) : 0);
        RectF to(x,y,width,height);
        if (!to.Intersect(box)) { g.Restore(state); return; }
        const float iw=static_cast<float>(image.GetWidth()),ih=static_cast<float>(image.GetHeight());
        const float sw=iw*(to.Width/width),sh=ih*(to.Height/height);
        ImageAttributes attr;
        attr.SetWrapMode(WrapModeTileFlipXY);
        filterImage(attr,op);
        if (radius.rounded()) {
            // Region clips have hard, one-bit edges. Sample the image as a
            // texture inside the same antialiased CSS path used by fills.
            // Clip only the rectangular letterbox so the brush cannot tile.
            TextureBrush texture(&image,RectF(0,0,iw,ih),&attr);
            Matrix mapping(width/iw,0,0,height/ih,x,y);
            GraphicsPath shape;
            rounded(shape,box,radius);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            const bool filled=x<=box.X && y<=box.Y && x+width>=box.GetRight() && y+height>=box.GetBottom();
            if (texture.GetLastStatus()==Ok && texture.SetTransform(&mapping)==Ok &&
                (filled || g.SetClip(to,CombineModeIntersect)==Ok) && g.FillPath(&texture,&shape)==Ok) {
                g.Restore(state);
                return;
            }
            if (g.SetClip(&shape,CombineModeIntersect)!=Ok) { g.Restore(state); return; }
        }
        g.DrawImage(&image,to,iw*((to.X-x)/width),ih*((to.Y-y)/height),sw,sh,UnitPixel,&attr);
    }
    g.Restore(state);
}

inline void localPicture(Gdiplus::Graphics& g,const Gdiplus::RectF& box,const Value& op) {
    auto data=op.at(9);
    if (!JS_IsArray(data.v)) return;
    const auto width=data.at(2).u32(),height=data.at(3).u32();
    if (!width || !height || width>512 || height>512) return;
    auto pixels=data.at(4);
    if (!JS_IsArrayBuffer(pixels.v)) return;
    size_t length{};
    auto* bytes=JS_GetArrayBuffer(pixels.c,&length,pixels.v);
    if (!bytes || length!=4u*width*height) return;
    Gdiplus::Bitmap image(static_cast<INT>(width),static_cast<INT>(height),
        static_cast<INT>(4u*width),PixelFormat32bppPARGB,bytes);
    if (image.GetLastStatus()!=Gdiplus::Ok) return;
    const auto tile=op.at(11);
    if (JS_IsArray(tile.v)) backgroundBrush(g,box,radii(op,6),image,tile,&op);
    else imageBox(g,box,op,image,data.number(0),data.number(1));
}

inline void draw(Gdiplus::Graphics& g, const Value& op, const music::Cover* cover, uint32_t kind,bool drawMask=false,
                 float scaleFactor=1.f,RadialCache::Frame* radialBudget=nullptr) {
    using namespace Gdiplus;
    const RectF rect(drawMask ? 1.f : op.number(1),drawMask ? 1.f : op.number(2),op.number(3),op.number(4));
    if (!(rect.Width > 0 && rect.Height > 0)) return;
    if (kind==7) { fillBorder(g,rect,op); return; }
    if (kind==6) {
        const auto key=op.at(7).text();
        const auto fill=bp::css::gradient(key);
        if (!fill) return;
        const auto radius=radii(op,6);
        const auto placement=op.at(8);
        const bool tiled=JS_IsArray(placement.v);
        if (!fill->radial && !tiled) fillGradient(g,rect,radius,*fill);
        else if (radialBudget) {
            const auto w=tiled ? placement.number(2) : rect.Width;
            const auto h=tiled ? placement.number(3) : rect.Height;
            auto* cache=radialCache(op.c);
            const auto tile=cache ? cache->image(key,*fill,w,h,scaleFactor,*radialBudget) : nullptr;
            if (!tile) return;
            if (!tiled) fillRadial(g,rect,radius,*tile);
            else {
                Bitmap image(static_cast<INT>(tile->width),static_cast<INT>(tile->height),
                    static_cast<INT>(tile->width*4),PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(tile->pixels.data()));
                backgroundBrush(g,rect,radius,image,placement);
            }
        }
        return;
    }
    SolidBrush brush(Color(drawMask ? 0xffffffffu : op.at(5).u32()));
    if (kind == 0) {
        GraphicsPath path;
        // GDI+ defaults to pixel centers on the integer grid. CSS box
        // coordinates are edges. Offset by half a device pixel so adjacent
        // fills meet without a translucent seam, including at high DPI.
        const auto previous=g.GetPixelOffsetMode();
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        rounded(path,rect,radii(op,6));
        g.FillPath(&brush, &path);
        g.SetPixelOffsetMode(previous);
    } else if (kind == 1) {
        const auto utf8 = op.at(6).text();
        if (utf8.empty()) return;
        const int count = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        std::wstring text(count, L' ');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), text.data(), count);
        const bool bold = op.number(8) >= 600;
        auto* font=panelFont(op.number(9)!=0,bold,std::clamp(op.number(7),1.f,128.f),
                             (op.at(11).u32() ? FontStyleUnderline : FontStyleRegular) |
                             (op.at(14).u32() ? FontStyleItalic : FontStyleRegular),op.at(13).text());
        StringFormat format(StringFormat::GenericTypographic());
        format.SetFormatFlags(op.at(12).u32() ? StringFormatFlagsLineLimit : StringFormatFlagsNoWrap);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetAlignment(static_cast<StringAlignment>(std::min(2u, op.at(10).u32())));
        const bool clip=op.at(18).u32()!=0;
        format.SetTrimming(clip ? StringTrimmingNone : StringTrimmingEllipsisCharacter);
        const auto tracking=std::clamp(op.number(17),-64.f,64.f);
        const auto paintRun=[&] {
            if (tracking && spacing::paint(g,text,*font,rect,brush,tracking,
                op.at(12).u32()!=0,op.at(10).u32(),clip)) return;
            g.DrawString(text.data(),count,font,rect,&format,&brush);
        };
        const auto degrees=drawMask ? 0.f : op.number(15);
        if (!degrees) {
            paintRun();
        } else {
            const auto state=g.Save();
            const auto x=rect.X+rect.Width/2, y=rect.Y+rect.Height/2;
            if (g.TranslateTransform(x,y)==Ok && g.RotateTransform(degrees)==Ok && g.TranslateTransform(-x,-y)==Ok)
                paintRun();
            g.Restore(state);
        }
    } else if (kind == 2) {
        const float w = op.number(9), h = op.number(10);
        if (w < 1 || h < 1) return;
        GraphicsPath path(op.at(12).u32() ? FillModeAlternate : FillModeWinding);
        const auto source=op.at(6);
        if (JS_IsArray(source.v)) {
            const auto shape=source.at(0).u32();
            const RectF box(source.number(1),source.number(2),source.number(3),source.number(4));
            if (shape==2) {
                if (path.AddLine(box.X,box.Y,box.Width,box.Height)!=Ok) return;
            } else if (box.Width>0 && box.Height>0) {
                if (shape==1) {
                    if (path.AddEllipse(box)!=Ok) return;
                } else if (shape==3) rounded(path,box,source.number(5));
                else return;
            } else return;
        } else if (!geometry(source.text(),path)) return;
        const float scale = std::min(rect.Width / w, rect.Height / h);
        Matrix matrix(scale, 0, 0, scale, rect.X + (rect.Width - w * scale)/2 - op.number(7)*scale,
            rect.Y + (rect.Height - h * scale)/2 - op.number(8)*scale);
        if (path.Transform(&matrix)!=Ok) return;
        const auto state = g.Save();
        g.SetClip(rect, CombineModeIntersect);
        const auto mask=op.at(11);
        if (JS_IsArray(mask.v)) {
            const auto layers=mask.get("length").u32();
            Region visible;
            visible.MakeEmpty();
            bool valid=layers>0 && layers<=12;
            for (uint32_t i=0;valid && i<layers;++i) {
                const auto layer=mask.at(i);
                GraphicsPath shape(FillModeWinding);
                valid=geometry(layer.at(0).text(),shape);
                const float stroke=layer.number(2);
                if (valid && stroke>0) {
                    Pen pen(Color(255,255,255),stroke);
                    valid=shape.Widen(&pen)==Ok;
                }
                if (valid && shape.Transform(&matrix)==Ok)
                    valid=(layer.at(1).u32()?visible.Union(&shape):visible.Exclude(&shape))==Ok;
                else valid=false;
            }
            if (valid) g.SetClip(&visible, CombineModeIntersect);
        }
        if (op.at(5).u32()>>24) g.FillPath(&brush,&path);
        // Transform geometry and stroke to the same logical viewport. The
        // outer Graphics transform already accounts for display scaling.
        const float stroke=op.number(13);
        if (stroke>0 && stroke<=128) {
            Pen pen(Color(op.at(14).u32()),std::min(4096.f,stroke*scale));
            const auto cap=op.at(15).u32(), join=op.at(16).u32();
            const auto end=cap==1 ? LineCapRound : cap==2 ? LineCapSquare : LineCapFlat;
            pen.SetLineCap(end,end,DashCapFlat);
            pen.SetLineJoin(join==1 ? LineJoinRound : join==2 ? LineJoinBevel : LineJoinMiter);
            pen.SetMiterLimit(4.f);
            g.DrawPath(&pen,&path);
        }
        g.Restore(state);
    } else if (kind == 3 && cover) {
        constexpr int size=music::Cover::size;
        Bitmap image(size,size,size*4,PixelFormat32bppRGB,
            reinterpret_cast<BYTE*>(const_cast<uint32_t*>(cover->pixels.data())));
        imageBox(g,rect,op,image,static_cast<float>(size),static_cast<float>(size));
    } else if (kind==8) {
        localPicture(g,rect,op);
    }
}

// Node identity survives a relayout. A replacement control cannot inherit a drag.
struct HitArea : RECT {
    uint32_t rangeId, control;
    std::wstring label, value;
    std::string role;
    bool focused, hand;
    uint32_t dragId=0;
    bool preview=false;
    uint32_t pointerId=0;
};

// Native captures can outlive a layout pass. An array index is valid only
// until the next paint. Never transfer a release to a newly mounted node.
struct PointerPress {
    uint32_t target{},reported{};
    bool secondary{},preview{};
    bool held() const { return target!=0; }
    bool pending() const { return reported!=(secondary ? 0u : target); }
    uint32_t consume() { return reported=secondary ? 0u : target; }
    void clear() { target=0; }
    void start(const std::vector<HitArea>& areas,int index,bool right=false) {
        const auto* hit=index<0 ? nullptr : &areas[static_cast<size_t>(index)];
        target=hit ? hit->pointerId : 0;
        secondary=right;
        preview=hit && hit->preview;
    }
    bool over(const std::vector<HitArea>& areas,int index) const {
        return held() && index>=0 && areas[static_cast<size_t>(index)].pointerId==target;
    }
    bool retired(const std::vector<HitArea>& areas) const {
        return held() && std::none_of(areas.begin(),areas.end(),[&](const auto& hit){
            return hit.pointerId==target && !IsRectEmpty(&hit);
        });
    }
};


inline std::wstring controlText(const Value& field) {
    const auto text=field.text();
    if (text.empty()) return {};
    const int length=MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0);
    std::wstring out(length,L'\0');
    if (length) MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),length);
    return out;
}

inline Hint readHint(const Value& spec,float scale,int width,int height) {
    if (!JS_IsArray(spec.v) || spec.get("length").u32()<9) return {};
    RECT area{static_cast<LONG>(std::floor(spec.number(0)*scale)),
              static_cast<LONG>(std::floor(spec.number(1)*scale)),
              static_cast<LONG>(std::ceil((spec.number(0)+spec.number(2))*scale)),
              static_cast<LONG>(std::ceil((spec.number(1)+spec.number(3))*scale))};
    const RECT viewport{0,0,width,height};
    if (!IntersectRect(&area,&area,&viewport)) return {};
    return {area,controlText(spec.at(4)),spec.at(5).text(),spec.at(6).text(),
            spec.at(7).u32()!=0,spec.at(8).u32()!=0,spec.at(9).u32(),spec.at(10).u32(),spec.get("length").u32()>=11};
}

inline bool reducedMotion() {
    BOOL enabled = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && !enabled;
}

bool prepareOverrides(JSContext* ctx, JSValue renderer, JSValue css);

#include "panel_glyph_masks.hpp"

struct FrameTiming {
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    bool reduced=reducedMotion();
    std::unique_ptr<GlyphMasks>* glyphs{};
    bool clockOnly=false;
    GlyphMasks::Frame* pending=nullptr;
};

inline bool paint(JSContext* ctx, JSValue renderer, int available, const music::Cover* cover,
                  std::vector<uint8_t>& out, int& width, int& height, std::vector<HitArea>& regions, JSValue userCss, bool popup = false, bool* animating = nullptr, Hint* hint = nullptr, POINT* placement = nullptr, JSValue detached = JS_UNDEFINED, float scale = 1.f, int maxHeight = 2048, FrameTiming timing = {}) {
    // An empty or rejected frame can retire a previously animated tree.
    // Never keep a stale animation request alive on an early return.
    if (animating) *animating=false;
    if (!graphicsReady() || !(scale >= 1 && scale <= 5) || available < 1 || available > 2048) return false;
    if (JS_IsString(userCss) && !prepareOverrides(ctx,renderer,userCss)) return false;
    Value paintFn(ctx, JS_GetPropertyStr(ctx, renderer, "paint"));
    JSValue args[]{JS_NewFloat64(ctx, available / static_cast<double>(scale)), JS_NewBool(ctx, popup), userCss,
        JS_NewFloat64(ctx, timing.ms), JS_NewBool(ctx, timing.reduced), detached,
        JS_NewFloat64(ctx, std::clamp(maxHeight, 1, 2048) / static_cast<double>(scale)),JS_NewBool(ctx,timing.clockOnly)};
    Value frame(ctx, JS_Call(ctx, paintFn.v, renderer, 8, args));
    if (JS_IsException(frame.v)) return false;
    // Layout and plugin events stay in CSS pixels. Rasterize vectors and text
    // at native resolution, keeping the exact measured width even at 125%.
    // A fixed click-through decoration can span a 4K client. Menus,
    // controls and dialogs retain their smaller interactive bounds.
    const bool passive=!popup && JS_IsUndefined(detached) && placement && scale==1 &&
        frame.at(8).u32() && !frame.at(2).get("length").u32();
    const int limit=passive ? 4096 : 2048;
    const float physicalHeight = frame.number(0) * scale;
    if (!(physicalHeight >= 1 && physicalHeight <= limit)) return false;
    const int h = static_cast<int>(std::ceil(physicalHeight));
    if (placement) {
        *placement={-1,-1};
        const auto pos=frame.at(5);
        if (JS_IsArray(pos.v)) {
            const double w=std::ceil(pos.number(0)*scale), x=pos.number(1)*scale, y=pos.number(2)*scale;
            if (!(w>=1 && w<=limit) || !std::isfinite(x) || !std::isfinite(y)) return false;
            available=static_cast<int>(w);
            *placement={static_cast<LONG>(std::clamp(x,0.0,65535.0)),static_cast<LONG>(std::clamp(y,0.0,65535.0))};
        }
    }
    if (size_t(available)*h>4096u*2160u) return false;
    if (hint) *hint=readHint(frame.at(4),scale,available,h);
    const auto ops = frame.at(1);
    const auto count = ops.get("length").u32();
    if (!count || count > 4096) return false;
    width = available;
    height = h;
    if (timing.glyphs && passive && frame.at(7).u32()) {
        auto& masks=*timing.glyphs;
        if (!masks) masks=std::make_unique<GlyphMasks>();
        GlyphMasks::Frame scratch;
        auto& pending=timing.pending ? *timing.pending : scratch;
        if (masks->prepare(ops,count,pending)) {
            if (!timing.pending) {
                out.assign(static_cast<size_t>(width)*h*4,0);
                scratch.draw(out.data(),width,h);
            }
            if (animating) *animating=frame.at(3).u32()!=0;
            regions.clear();
            return true;
        }
        pending.reset();
    }
    out.assign(static_cast<size_t>(width) * h * 4, 0);
    Gdiplus::Bitmap canvas(width, height, width*4, PixelFormat32bppPARGB, out.data());
    Gdiplus::Graphics g(&canvas);
    if (g.GetLastStatus() != Gdiplus::Ok) return false;
    g.SetPageUnit(Gdiplus::UnitPixel);
    if (scale != 1 && g.ScaleTransform(scale, scale) != Gdiplus::Ok) return false;
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    // Opacity applies once to the composited subtree. Interpolating from
    // its saved backdrop preserves overlaps and premultiplied edge alpha.
    struct Group { unsigned alpha; size_t offset, row; std::vector<uint8_t> backdrop; };
    const size_t stride=static_cast<size_t>(width)*4;
    std::vector<Group> groups;
    struct SavedClip { Gdiplus::GraphicsState state; shadow::Clip bounds; };
    std::vector<SavedClip> clips;
    shadow::Clip visible{0,0,width,h};
    shadow::Frame shadows;
    shadow::TextFrame textShadows;
    RadialCache::Frame radialBudget;
    radialBudget.layers=frame.at(9).u32();
    size_t budget = 16 * 1024 * 1024;
    for (uint32_t i = 0; i < count; i++) {
        const auto op = ops.at(i);
        const auto kind = op.at(0).u32();
        if (kind == 9) {
            // The layout emits the intersection in panel coordinates.
            // Save only GDI+ state, never an additional pixel buffer.
            if (clips.size()>=48) return false;
            const Gdiplus::RectF r(op.number(1),op.number(2),op.number(3),op.number(4));
            if (!(r.Width>0 && r.Height>0)) return false;
            clips.push_back({g.Save(),visible});
            // Keep the same nested clipping stack for raw premultiplied pixels.
            const auto edge=[scale](float v){return static_cast<int>(std::ceil(v*scale-.5f));};
            visible={std::max(visible.left,edge(r.X)),std::max(visible.top,edge(r.Y)),
                     std::min(visible.right,edge(r.GetRight())),std::min(visible.bottom,edge(r.GetBottom()))};
            if (g.GetLastStatus()!=Gdiplus::Ok || g.SetClip(r,Gdiplus::CombineModeIntersect)!=Gdiplus::Ok)
                return false;
        } else if (kind == 10) {
            if (clips.empty() || g.Restore(clips.back().state)!=Gdiplus::Ok) return false;
            visible=clips.back().bounds;
            clips.pop_back();
        } else if (kind==11) {
            const auto px=[&](uint32_t n){return op.number(n)*scale;};
            g.Flush(Gdiplus::FlushIntentionSync);
            shadows.layer(out.data(),width,visible,{px(1),px(2),px(3),px(4),radii(op,6,scale)},op.at(5).u32(),
                          px(7),px(8),px(9),px(10),op.at(11).u32()!=0);
        } else if (kind == 4) {
            // Include a physical pixel on each side for antialiasing. Copy
            // only the pixels that this subtree can touch in the viewport.
            const int left=std::clamp(static_cast<int>(std::floor(op.number(2)*scale))-1,0,width);
            const int top=std::clamp(static_cast<int>(std::floor(op.number(3)*scale))-1,0,h);
            const int right=std::clamp(static_cast<int>(std::ceil(op.number(4)*scale))+1,0,width);
            const int bottom=std::clamp(static_cast<int>(std::ceil(op.number(5)*scale))+1,0,h);
            const auto end=op.at(6).u32();
            if (end<=i || end>=count) return false;
            if (right<=left || bottom<=top || op.number(4)<=op.number(2) || op.number(5)<=op.number(3)) {
                i=end;
                continue;
            }
            const size_t row=static_cast<size_t>(right-left)*4;
            const size_t bytes=row*(bottom-top);
            if (bytes>budget || groups.size()>=16) return false;
            budget-=bytes;
            g.Flush(Gdiplus::FlushIntentionSync);
            Group group{std::min(op.at(1).u32(),255u),
                static_cast<size_t>(top*width+left)*4,row,{}};
            group.backdrop.resize(bytes);
            for (size_t dst=0,src=group.offset;dst<bytes;dst+=row,src+=stride)
                std::memcpy(group.backdrop.data()+dst,out.data()+src,row);
            groups.push_back(std::move(group));
        } else if (kind == 5) {
            if (groups.empty()) return false;
            g.Flush(Gdiplus::FlushIntentionSync);
            const auto& group=groups.back();
            for (size_t dst=group.offset,src=0;src<group.backdrop.size();dst+=stride,src+=group.row) {
                for (size_t j=0;j<group.row;++j)
                    out[dst+j]=static_cast<uint8_t>((group.backdrop[src+j]*(255-group.alpha) +
                        out[dst+j]*group.alpha+127)/255);
            }
            groups.pop_back();
        } else if (kind==12) {
            const auto layers=op.at(16);
            const auto size=layers.get("length").u32();
            if (size && size<=4 && textShadows.pixels) {
                const shadow::Box box{op.number(1),op.number(2),op.number(3),op.number(4)};
                g.Flush(Gdiplus::FlushIntentionSync);
                for (uint32_t n=0;n<size;++n) {
                    const auto layer=layers.at(n);
                    textShadows.layer(out.data(),width,visible,box,op.number(15),scale,
                        layer.at(0).u32(),layer.number(1),layer.number(2),layer.number(3),
                        [&](Gdiplus::Graphics& mask){ draw(mask,op,nullptr,1,true); });
                }
            }
            draw(g,op,cover,1);
        } else draw(g, op, cover, kind, false, scale, &radialBudget);
    }
    if (!groups.empty() || !clips.empty()) return false;
    if (animating) *animating = frame.at(3).u32() != 0;
    const auto bounds = frame.at(2);
    const auto areas = bounds.get("length").u32();
    const bool scrollable=frame.at(6).u32()!=0;
    if (areas > 2048) return false;
    regions.clear();
    for (uint32_t index = 0; index < areas; ++index) {
        const auto region = bounds.at(index);
        RECT rect{static_cast<LONG>(std::floor(region.number(0)*scale)), static_cast<LONG>(std::floor(region.number(1)*scale)),
                  static_cast<LONG>(std::ceil(region.number(2)*scale)), static_cast<LONG>(std::ceil(region.number(3)*scale))};
        const RECT viewport{0, 0, width, height};
        // Keep dialog controls in document order for accessibility even
        // outside the viewport. Empty bounds never receive a pointer hit.
        const auto control=region.at(5).u32();
        const auto original=rect;
        if (!IntersectRect(&rect,&original,&viewport)) {
            if (!scrollable || !control || IsRectEmpty(&original) ||
                original.right<=0 || original.left>=width) continue;
            SetRectEmpty(&rect);
        }
        regions.push_back({rect,region.at(4).u32(),control,
            controlText(region.at(6)),controlText(region.at(8)),region.at(7).text(),region.at(9).u32()!=0,region.at(10).u32()!=0,region.at(11).u32(),region.at(12).u32()!=0,region.at(13).u32()});
    }
    if (!regions.empty()) {
        g.Flush(Gdiplus::FlushIntentionSync);
        // Windows hit-tests alpha-zero pixels as holes. Give only interactive
        // regions coverage, including the gaps between an icon's strokes.
        auto alpha = out.data() + 3;
        size_t remaining = static_cast<size_t>(width) * height * 8;
        for (const auto& r : regions) {
            const size_t area = static_cast<size_t>(r.right - r.left) * (r.bottom - r.top);
            if (area > remaining) return false;
            remaining -= area;
            for (LONG y = r.top; y < r.bottom; ++y) {
                for (LONG x = r.left; x < r.right; ++x) {
                    auto& a = alpha[4 * (y * width + x)];
                    if (a == 0) a = 1;
                }
            }
        }
    }
    return true;
}
} // namespace bp::compat::panel
