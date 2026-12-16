// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "../plugins/panel_limits.hpp"

namespace bp::quick_css::panel {
// Only a direct class or ID can reserve space for an add-on's rule. A
// mention in an attribute value, :not(), :is() or :has() is insufficient.
// Keep the whole matching selector, including ancestor and state qualifiers.
inline bool extensionSelector(std::string_view selector) {
    unsigned depth=0;
    char quote=0;
    for (size_t i=0;i<selector.size();++i) {
        const char c=selector[i];
        if (c=='\\') { ++i; continue; }
        if (quote) { if (c==quote) quote=0; continue; }
        if (c=='\'' || c=='"') quote=c;
        else if (c=='(' || c=='[') ++depth;
        else if (c==')' || c==']') { if (!depth) return false; --depth; }
        else if (!depth && (c=='#' || c=='.')) {
            const auto token=selector.substr(i+1);
            if (token.starts_with("vc-") || token.starts_with("bd-") || token.starts_with("bp-")) return true;
        }
    }
    return false;
}

// The normal path keeps every supported rule. For an oversized sheet keep
// a complete, separately bounded set of extension selectors and keyframes.
// Root offsets preserve source order, including rules after the normal limit.
// No scan, extra sheet or style matching is needed on the render thread.
class ExtensionRules {
    struct Entry { size_t offset,group; unsigned selectors; std::string css; };
    std::vector<Entry> entries;
    size_t bytes{};
    unsigned count{};
    bool overflow{};
public:
    void add(size_t offset,size_t group,const std::string& selectors,const std::string& properties,
             const std::string& media,unsigned depth,bool animation=false) {
        if (overflow) return;
        std::string selected;
        unsigned arms=0;
        if (animation) selected=selectors;
        else {
            if (selectors.find("vc-")==std::string::npos && selectors.find("bd-")==std::string::npos &&
                selectors.find("bp-")==std::string::npos) return;
            syntax::selectors(selectors,[&](std::string_view part) {
                if (!extensionSelector(part)) return;
                if (arms++) selected+=',';
                selected+=part;
            });
            if (!arms) return;
        }
        const auto length=media.size()+selected.size()+properties.size()+depth+3;
        if (count+arms>maxPanelSelectors || bytes+length>maxPanelCssBytes) {
            overflow=true;
            entries.clear();
            return;
        }
        count+=arms;
        bytes+=length;
        entries.push_back({offset,group,arms,media+selected+"{"+properties+"}"+std::string(depth,'}')+"\n"});
    }

    unsigned restore(std::string& roots,unsigned rootCount,const std::vector<bool>& enabled) const {
        if (overflow || !count) return 0;
        std::string sheet;
        size_t from=0;
        unsigned selectors=0;
        for (const auto& entry:entries) {
            if (entry.group && !enabled[entry.group]) continue;
            selectors+=entry.selectors;
            sheet.append(roots,from,entry.offset-from);
            sheet+=entry.css;
            from=entry.offset;
        }
        if (!selectors || rootCount+selectors>maxPanelSelectors ||
            sheet.size()+roots.size()-from>maxPanelCssBytes) return 0;
        sheet.append(roots,from);
        roots=std::move(sheet);
        return selectors;
    }
};
} // namespace bp::quick_css::panel
