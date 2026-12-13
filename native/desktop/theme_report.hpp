// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "quick_css.hpp"

namespace bp::theme_report {
enum class Destination { none, appearance, css, theme };
// Native EDIT counts soft wraps as lines. Use UTF-16 offsets in the source
// and the same line break semantics as the CSS reader.
inline std::pair<size_t,size_t> selection(std::wstring_view source,unsigned line) {
    size_t first=0;
    for (unsigned i=1;i<line;++i) {
        const auto next=source.find_first_of(L"\r\n\f",first);
        if (next==source.npos) return {source.size(),source.size()};
        first=next+1;
        if (source[next]==L'\r' && first<source.size() && source[first]==L'\n') ++first;
    }
    const auto end=source.find_first_of(L"\r\n\f",first);
    return {first,end==source.npos ? source.size() : end};
}

struct Row {
    std::wstring name,value,source,detail;
    std::optional<COLORREF> swatch;
    Destination destination=Destination::none;
    unsigned sheet{},line{};
    std::wstring accessible() const {
        return name+L"   "+value+L"   "+source;
    }
    const wchar_t* action() const {
        switch (destination) {
        case Destination::appearance: return L"Appearance";
        case Destination::css: return L"Go to line";
        case Destination::theme: return L"Show theme";
        default: return L"";
        }
    }
};
struct Report {
    std::wstring summary;
    std::vector<Row> rows;
    unsigned initial{};
};

inline void describe(Row& row,const Theme& theme,const quick_css::Trace& trace,const quick_css::Trace::Item& item) {
    if (!item.origin || item.origin>=trace.origins.size()) {
        row.source=L"Combined CSS";
        return;
    }
    const auto& rule=trace.origins[item.origin];
    row.sheet=rule.sheet;
    row.line=item.line;
    if (rule.sheet && rule.sheet<=theme.layers.size()) {
        const auto& source=*theme.layers[rule.sheet-1].source;
        row.source=source.fileName;
        if (source.snapshot || source.flattened) row.source+=L" (combined CSS)";
        row.destination=Destination::theme;
    } else {
        row.source=L"Quick CSS";
        row.destination=Destination::css;
    }
    row.source+=L"   ·   line "+std::to_wstring(item.line);
    row.detail=row.source+L"\r\n"+wide(rule.selector);
    if (!item.property.empty() && item.property!=rule.selector)
        row.detail+=L"   ·   "+wide(item.property);
    if (item.matches>1) row.detail+=L"   ·   "+std::to_wstring(item.matches)+L" matching rules";
}
inline const wchar_t* guidance(const std::string& token) {
    if (token.starts_with("@import")) return L"Review linked CSS to load external styles, or import a local folder with its dependencies.";
    if (token.starts_with('@')) return L"This at-rule could not be applied. Check the theme mode and media condition.";
    if (token.find("limit")!=token.npos) return L"Try disabling unused theme layers to make room for more rules.";
    if (token.starts_with("--")) return L"This variable did not map to a native role. Check its value or reference it from a supported color.";
    if (token.starts_with("background") || token.starts_with("wallpaper"))
        return L"Check the image source and use one supported background layer.";
    return L"This rule could not be applied here. For a native color, use the variable suggested on its row above.";
}

inline constexpr std::array<const wchar_t*, 8> colorNames = {
    L"Server rail", L"Sidebar", L"Chat", L"Cards", L"Accent", L"Borders", L"Text", L"Muted text"
};

inline Report inspect(const Theme& theme) {
    constexpr const wchar_t* keys[]={L"--bg-tertiary",L"--bg-secondary",L"--bg-primary",L"--bg-elevated",
        L"--accent-color",L"--ui-border-color",L"--text-normal",L"--text-muted"};
    Report out;
    quick_css::Trace trace;
    try {
        if (linked_css::stylesheet(theme.quickCss)!=theme.quickCss)
            throw std::runtime_error("Review the style link in Quick CSS first.");
        const auto result=quick_css::compileProfile(theme,quick_css::Target::linkedPreview,&trace);
        out.summary=std::to_wstring(result.mapped)+L" of 8 colors from CSS   ·   "+
            std::to_wstring(result.panelSelectors)+L" plugin selectors   ·   "+std::to_wstring(result.skipped)+L" skipped";
        bool first=true;
        for (unsigned i=0;i<colorNames.size();++i) {
            const auto& hit=trace.colors[i];
            Row row;
            row.name=colorNames[i];
            row.swatch=result.theme.colors[i];
            row.value=wide(result.nativeColor(i).hex());
            if (hit.matches) {
                describe(row,theme,trace,hit);
                if (first) { out.initial=i; first=false; }
                if (i==4 && result.sampledAccent) {
                    row.value+=L"  ·  midpoint";
                    row.detail+=L"\r\nPhoenix uses the middle of the gradient as a solid accent.";
                }
            } else {
                row.destination=Destination::appearance;
                row.source=L"Appearance";
                row.detail=L"No CSS override for this color. The Appearance value is active.";
            }
            row.detail+=L"\r\nQuick CSS example    :root { "+std::wstring(keys[i])+L": "+wide(result.nativeColor(i).hex())+L"; }";
            out.rows.push_back(std::move(row));
        }
        if (result.hasImage() || !theme.wallpaperAsset.empty()) {
            Row row;
            row.name=L"Background";
            row.value=!theme.wallpaperAsset.empty() ? L"Saved image" : L"Image requested";
            row.source=!result.gradient.empty() ? L"CSS gradient" : result.wallpaper ? wide(result.wallpaper->host) : result.localImage.empty() ? L"Appearance" : L"Local file";
            row.detail=!result.gradient.empty() ? L"Choose Use background to preview this gradient. Save to use it in Phoenix." :
                L"Check Background to see the selected file and crop. This report does not download or change the image.";
            out.rows.push_back(std::move(row));
        }
        if (result.panelSelectors) {
            Row row;
            row.name=L"Plugin styles";
            row.value=std::to_wstring(result.panelSelectors)+L" selectors";
            row.source=result.panelLimited ? L"Shared colors only" : L"Available to plugins";
            row.detail=L"These selectors reach plugin panels. A selector only changes matching elements in an open panel.";
            out.rows.push_back(std::move(row));
        }
        if (result.skipped>trace.issues.size()) out.summary+=L" (first "+std::to_wstring(trace.issues.size())+L" shown)";
    } catch (const std::exception& error) {
        out.summary=L"Could not compile this theme. The saved files are unchanged.";
        Row row;
        row.name=L"CSS error";
        row.value=L"Check source";
        if (trace.errorLine) describe(row,theme,trace,{trace.active,trace.errorLine,{},0});
        row.detail=wide(error.what());
        out.rows.push_back(std::move(row));
    }
    for (const auto& gap:trace.issues) {
        Row row;
        row.name=L"Skipped";
        row.value=wide(gap.property);
        describe(row,theme,trace,gap);
        row.detail+=L"\r\n";
        row.detail+=guidance(gap.property);
        out.rows.push_back(std::move(row));
    }
    return out;
}
} // namespace bp::theme_report
