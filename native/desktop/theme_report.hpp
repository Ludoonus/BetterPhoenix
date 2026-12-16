// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "quick_css.hpp"
#include "../plugins/panel_inspection.hpp"
#include <iterator>

namespace bp::theme_report {
enum class Destination { none, appearance, css, theme, mode };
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
    bool match{};
    std::wstring accessible() const {
        return name+L"   "+value+L"   "+source;
    }
    const wchar_t* action() const {
        switch (destination) {
        case Destination::appearance: return L"Appearance";
        case Destination::css: return L"Go to line";
        case Destination::theme: return L"Show theme";
        case Destination::mode: return L"Use mode";
        default: return L"";
        }
    }
};
struct Report {
    std::wstring summary;
    std::vector<Row> rows;
    unsigned initial{};
    unsigned selectorCount{};
    uint64_t sheet{};
    size_t panelRow{};
    bool truncated{};
    std::vector<Row> selectors;
    bool comparing{};
    std::array<std::optional<std::array<COLORREF,8>>,4> palettes;
    std::array<std::array<std::wstring,8>,4> codes;

    void finish(const panel_inspection::Query& query) {
        if (selectors.empty()) return;
        const bool received=query.panels && query.size==selectorCount && query.sheet==sheet &&
            query.matches.size()==selectorCount && selectors.size()<=selectorCount;
        const bool incomplete=query.unavailable || !query.waiting.empty() || (query.panels && !received);
        const auto panels=received ? query.panels : 0u;
        auto& summaryRow=rows.at(panelRow);
        const auto checked=std::to_wstring(panels)+(panels==1 ? L" open panel" : L" open panels");
        summaryRow.source=panels ? checked : incomplete ? L"Check again" : L"No open panel";
        unsigned matched{};
        for (size_t n=0;n<selectors.size();++n) {
            auto& row=selectors[n];
            const auto hits=received ? query.matches[n] : 0u;
            row.match=hits>0;
            if (hits) ++matched;
            row.value=hits ? std::to_wstring(hits)+(hits==1 ? L" match" : L" matches") :
                !received ? (incomplete ? L"Unavailable" : L"No open panel") : L"No match";
            row.detail+=L"\r\n";
            if (!received) row.detail+=L"Open a plugin panel and check again.";
            else if (hits) row.detail+=L"Matched "+std::to_wstring(hits)+(hits==1 ? L" element in " : L" elements in ")+checked+
                L". A more specific rule can still override this style.";
            else row.detail+=L"Check the selector and the current state of the open panel.";
            if (incomplete && received) row.detail+=L" Some workers did not respond.";
        }
        summaryRow.detail=received ? std::to_wstring(matched)+(matched==1 ? L" selector matched in " : L" selectors matched in ")+checked+L"." :
            L"Open a plugin panel, then reopen this report to check its selectors.";
        if (incomplete) summaryRow.detail+=L" Some results were unavailable. Try again after the preview updates.";
        if (truncated) summaryRow.detail+=L" Only part of the stylesheet fit in this report.";
        constexpr size_t limit=48;
        if (selectors.size()>limit) summaryRow.detail+=L"\r\nShowing up to 48 selectors, with matches first.";
        // Within each group retain file order, including repeated selectors.
        std::vector<Row> displayed;
        displayed.reserve(std::min(limit,selectors.size()));
        for (bool positive:{true,false}) for (size_t n=0;n<selectors.size() && displayed.size()<limit;++n)
            if (positive==bool(received && query.matches[n])) displayed.push_back(std::move(selectors[n]));
        rows.insert(rows.begin()+panelRow+1,std::make_move_iterator(displayed.begin()),std::make_move_iterator(displayed.end()));
        selectors.clear();
    }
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


// Compile only on request. Keep the user's original CSS, order, enabled
// switches and overrides intact. No linked stylesheet or image is fetched.
inline constexpr std::array<const wchar_t*,4> modes={L"dark",L"light",L"darker",L"midnight"};
inline Report compareModes(Theme theme) {
    constexpr const wchar_t* labels[]{L"Dark",L"Light",L"Darker",L"Midnight"};
    static_assert(std::size(labels)==modes.size());
    Report out;
    out.comparing=true;
    out.summary=L"Enabled themes and Quick CSS. Choose a mode to preview before saving.";
    const auto selected=theme.cssMode;
    const bool pendingLink=theme.useQuickCss && linked_css::stylesheet(theme.quickCss)!=theme.quickCss;
    for (unsigned i=0;i<modes.size();++i) {
        theme.cssMode=modes[i];
        const bool current=theme.cssMode==selected;
        if (current) out.initial=i;
        Row row;
        row.name=labels[i];
        if (current) row.name+=L"  ·  Current";
        try {
            if (pendingLink) throw std::runtime_error("Review the style link in Quick CSS first.");
            const auto css=quick_css::compileProfile(theme);
            out.palettes[i]=css.theme.colors;
            row.destination=Destination::mode;
            row.value=std::to_wstring(css.activeCssColors())+L" of 8 from CSS";
            row.source=std::to_wstring(css.panelSelectors)+L" plugin selectors";
            row.detail=row.name+L"   ·   "+row.value+L"   ·   "+row.source;
            if (css.panelLimited) row.detail+=L" (limited)";
            if (css.hasImage()) row.detail+=L"   ·   Background available";
            for (unsigned n=0;n<colorNames.size();++n) {
                row.detail+=n%2 ? L"      " : L"\r\n";
                row.detail+=colorNames[n];
                out.codes[i][n]=wide(css.nativeColor(n).hex());
                row.detail+=L"  "+out.codes[i][n];
                if (theme.colorOverrides[n]) row.detail+=L" (custom)";
                else if (!(css.mappedColors & (1u<<n))) row.detail+=L" (palette)";
            }
        } catch (const std::runtime_error& error) {
            row.value=L"Unavailable";
            row.source=L"Check CSS";
            row.detail=wide(error.what());
        }
        out.rows.push_back(std::move(row));
    }
    return out;
}

inline Report inspect(const Theme& theme) {
    constexpr const wchar_t* keys[]={L"--bg-tertiary",L"--bg-secondary",L"--bg-primary",L"--bg-elevated",
        L"--accent-color",L"--ui-border-color",L"--text-normal",L"--text-muted"};
    Report out;
    quick_css::Trace trace;
    try {
        if (theme.useQuickCss && linked_css::stylesheet(theme.quickCss)!=theme.quickCss)
            throw std::runtime_error("Review the style link in Quick CSS first.");
        const auto result=quick_css::compileProfile(theme,quick_css::Target::linkedPreview,&trace);
        out.summary=std::to_wstring(result.activeCssColors())+L" of 8 colors from CSS   ·   "+
            std::to_wstring(result.panelSelectors)+L" plugin selectors   ·   "+std::to_wstring(result.skipped)+L" skipped";
        if (result.decorationsOmitted) out.summary+=L"   ·   Theme decorations omitted";
        if (result.panelLimited) {
            if (result.quickSelectors) out.summary+=L"   ·   Large theme, Quick CSS retained";
            else if (result.controlSelectors) out.summary+=L"   ·   Large theme, control styles retained";
            else if (result.extensionSelectors) out.summary+=L"   ·   Only shared and add-on styles fit";
            else out.summary+=L"   ·   Only shared styles fit";
        }
        bool first=true;
        for (unsigned i=0;i<colorNames.size();++i) {
            const auto& hit=trace.colors[i];
            Row row;
            row.name=colorNames[i];
            row.swatch=result.theme.colors[i];
            row.value=wide(result.nativeColor(i).hex());
            if (theme.colorOverrides[i]) {
                row.destination=Destination::appearance;
                row.source=L"Custom";
                row.detail=L"You chose this color in Appearance. Choose Restore colors there to use ";
                if (hit.matches) {
                    Row underlying;
                    describe(underlying,theme,trace,hit);
                    row.detail+=underlying.source+L" again.";
                } else row.detail+=L"the starting palette again.";
            } else if (hit.matches) {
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
            row.source=result.quickSelectors ? L"Quick CSS retained" :
                result.controlSelectors ? L"Shared control styles" :
                result.extensionSelectors ? L"Add-on rules and shared colors" :
                result.panelLimited ? L"Shared colors only" : L"Available to plugins";
            row.detail=result.decorationsOmitted ?
                L"Imported rules with ::before or ::after did not fit. Regular styles and Quick CSS keep their priority." :
                result.quickSelectors ?
                L"The imported theme exceeds the panel limit. All supported Quick CSS selectors fit." :
                result.controlSelectors ?
                L"This large theme kept shared colors and control selectors. Rules that depend on Discord classes or IDs were skipped." :
                result.extensionSelectors ?
                L"This large theme exceeded the panel limit. Only shared styles and rules for add-on classes or IDs fit." :
                L"These selectors reach plugin panels. A selector only changes matching elements in an open panel.";
            out.panelRow=out.rows.size();
            out.truncated=trace.panelTruncated;
            out.selectorCount=result.panelSelectors;
            out.sheet=panel_inspection::revision(result.panelCss);
            for (const auto& group:trace.panels) {
                // The compiler normalizes HTML aliases and expands nested
                // selector groups. Split at CSS list boundaries, not commas
                // inside an attribute or :is(). Preserve the source line.
                auto item=group.item;
                item.matches=0;
                quick_css::syntax::selectors(group.selectors,[&](std::string_view selector) {
                    Row rule;
                    describe(rule,theme,trace,item);
                    rule.name=wide(quick_css::Trace::label(selector));
                    rule.detail=rule.source+L"\r\n"+rule.name+L"   ·   "+wide(item.property);
                    out.selectors.push_back(std::move(rule));
                });
            }
            if (!out.selectors.empty()) {
                row.source=L"Checking open panels…";
                row.detail=L"Checking which selectors match elements in open plugin panels.";
            }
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
