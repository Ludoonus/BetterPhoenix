// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <d2d1.h>
#include <dwrite_1.h>
#include <wrl/implements.h>
#include <gdiplus.h>
#include <cmath>
#include <string_view>

#pragma comment(lib,"dwrite.lib")

namespace bp::compat::panel::spacing {
using Microsoft::WRL::ComPtr;

// Only runs with explicit letter spacing use DirectWrite. Keep shaping,
// kerning, bidirectional order and fallback faces together instead of drawing
// UTF-16 code units separately. The existing panel still owns composition.
inline IDWriteFactory* factory() {
    static const auto shared=[] {
        ComPtr<IDWriteFactory> result;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(result.GetAddressOf()));
        return result;
    }();
    return shared.Get();
}
inline ComPtr<IDWriteTextLayout1> layout(std::wstring_view text,Gdiplus::Font& font,
        float width,float height,float spacing,bool wrap) {
    if (!spacing || !std::isfinite(spacing) || width<=0 || height<=0 ||
        text.empty() || text.size()>2048) return {};
    Gdiplus::FontFamily family;
    wchar_t name[LF_FACESIZE]{};
    const auto engine=factory();
    if (!engine || font.GetFamily(&family)!=Gdiplus::Ok || family.GetFamilyName(name)!=Gdiplus::Ok)
        return {};
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(engine->CreateTextFormat(name,nullptr,
        font.GetStyle()&Gdiplus::FontStyleBold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
        font.GetStyle()&Gdiplus::FontStyleItalic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,font.GetSize(),L"",format.GetAddressOf()))) return {};
    ComPtr<IDWriteTextLayout> base;
    ComPtr<IDWriteTextLayout1> run;
    const auto length=static_cast<UINT32>(text.size());
    if (FAILED(engine->CreateTextLayout(text.data(),length,format.Get(),width,height,base.GetAddressOf())) ||
        FAILED(base.As(&run)) ||
        FAILED(run->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP)) ||
        FAILED(run->SetCharacterSpacing(0,spacing,0,{0,length}))) return {};
    if (font.GetStyle()&Gdiplus::FontStyleUnderline) run->SetUnderline(TRUE,{0,length});
    return run;
}

// Transfer shaped glyph outlines to the panel's existing alpha surface.
// This also works for rotated labels and the monochrome text-shadow mask.
class Outlines final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
    Microsoft::WRL::ChainInterfaces<IDWriteTextRenderer,IDWritePixelSnapping>, IDWriteGeometrySink> {
    using Point=Gdiplus::PointF;
    Point origin{},last{};
    unsigned remaining=32768;
    bool failed=false;
    Point point(D2D1_POINT_2F p) const { return {p.x+origin.X,p.y+origin.Y}; }
public:
    Gdiplus::GraphicsPath path{Gdiplus::FillModeWinding};
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*,BOOL* disabled) override { *disabled=TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*,FLOAT* pixelsPerDip) override { *pixelsPerDip=1; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*,DWRITE_MATRIX* matrix) override {
        *matrix={1,0,0,1,0,0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*,FLOAT x,FLOAT y,DWRITE_MEASURING_MODE,
        const DWRITE_GLYPH_RUN* run,const DWRITE_GLYPH_RUN_DESCRIPTION*,IUnknown*) override {
        origin={x,y};
        const auto hr=run->fontFace->GetGlyphRunOutline(run->fontEmSize,run->glyphIndices,run->glyphAdvances,
            run->glyphOffsets,run->glyphCount,run->isSideways,(run->bidiLevel&1)!=0,this);
        return failed ? E_FAIL : hr;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT x,FLOAT y,const DWRITE_UNDERLINE* line,IUnknown*) override {
        return path.AddRectangle(Gdiplus::RectF(x,y+line->offset,line->width,line->thickness))==Gdiplus::Ok ?
            S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,const DWRITE_STRIKETHROUGH*,IUnknown*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context,FLOAT x,FLOAT y,IDWriteInlineObject* object,
        BOOL sideways,BOOL rtl,IUnknown* effect) override {
        return object->Draw(context,this,x,y,sideways,rtl,effect);
    }
    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE mode) override {
        path.SetFillMode(mode==D2D1_FILL_MODE_WINDING ? Gdiplus::FillModeWinding : Gdiplus::FillModeAlternate);
    }
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F p,D2D1_FIGURE_BEGIN) override {
        last=point(p);
        path.StartFigure();
    }
    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* points,UINT count) override {
        if (failed || count>remaining) { failed=true; return; }
        remaining-=count;
        for (UINT i=0;i<count;++i) {
            const auto next=point(points[i]);
            if (path.AddLine(last,next)!=Gdiplus::Ok) failed=true;
            last=next;
        }
    }
    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* curves,UINT count) override {
        if (failed || count>remaining/3) { failed=true; return; }
        remaining-=count*3;
        for (UINT i=0;i<count;++i) {
            const auto& c=curves[i];
            const auto next=point(c.point3);
            if (path.AddBezier(last,point(c.point1),point(c.point2),next)!=Gdiplus::Ok) failed=true;
            last=next;
        }
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END end) override {
        if (end==D2D1_FIGURE_END_CLOSED) path.CloseFigure();
    }
    HRESULT STDMETHODCALLTYPE Close() override { return failed ? E_FAIL : S_OK; }
};

inline bool paint(Gdiplus::Graphics& g,std::wstring_view text,Gdiplus::Font& font,
        const Gdiplus::RectF& box,Gdiplus::Brush& brush,float spacing,bool wrap,unsigned alignment,bool clip) {
    auto run=layout(text,font,box.Width,box.Height,spacing,wrap);
    if (!run) return false;
    run->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    run->SetTextAlignment(alignment==1 ? DWRITE_TEXT_ALIGNMENT_CENTER :
        alignment==2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (!clip) {
        ComPtr<IDWriteInlineObject> ellipsis;
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
        if (SUCCEEDED(factory()->CreateEllipsisTrimmingSign(run.Get(),ellipsis.GetAddressOf())))
            run->SetTrimming(&trimming,ellipsis.Get());
    }
    const auto geometry=Microsoft::WRL::Make<Outlines>();
    if (!geometry || FAILED(run->Draw(nullptr,geometry.Get(),box.X,box.Y)) ||
        FAILED(geometry->Close())) return false;
    const auto state=g.Save();
    const auto ok=g.SetClip(box,Gdiplus::CombineModeIntersect)==Gdiplus::Ok &&
        g.FillPath(&brush,&geometry->path)==Gdiplus::Ok;
    g.Restore(state);
    return ok;
}
} // namespace bp::compat::panel::spacing
