// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "css_trace.hpp"
#include "../plugins/panel_limits.hpp"

namespace bp::quick_css::panel {
// Only direct add-on classes or IDs reserve space. A literal title, a
// substring in the middle of an unrelated class, or a mention inside :not(),
// :is() or :has() is insufficient. The original selector is kept intact.
inline bool extensionName(std::string_view token) {
    return token.starts_with("vc-") || token.starts_with("bd-") || token.starts_with("bp-");
}

inline bool extensionAttribute(std::string_view part) {
    const auto space=[&] {
        const auto next=part.find_first_not_of(" \t\r\n\f");
        part=next==part.npos ? std::string_view{} : part.substr(next);
    };
    space();
    const bool classes=part.starts_with("class");
    if (!classes && !part.starts_with("id")) return false;
    part.remove_prefix(classes ? 5 : 2);
    space();
    const bool contains=classes && part.starts_with("*=");
    if (part.starts_with("=")) part.remove_prefix(1);
    else if (part.starts_with("^=") || part.starts_with("|=") || contains ||
            (classes && part.starts_with("~="))) part.remove_prefix(2);
    else return false;
    space();
    if (part.starts_with('"') || part.starts_with('\'')) part.remove_prefix(1);
    if (contains) {
        // A space before the prefix establishes a class token boundary.
        if (part.find_first_of(" \t\r\n\f")!=0) return false;
        space();
    }
    return extensionName(part);
}
inline bool extensionSelector(std::string_view selector) {
    unsigned depth=0;
    char quote=0;
    for (size_t i=0;i<selector.size();++i) {
        const char c=selector[i];
        if (c=='\\') { ++i; continue; }
        if (quote) { if (c==quote) quote=0; continue; }
        if (c=='\'' || c=='"') quote=c;
        else if (!depth && c=='[' && extensionAttribute(selector.substr(i+1))) return true;
        else if (c=='(' || c=='[') ++depth;
        else if (c==')' || c==']') { if (!depth) return false; --depth; }
        else if (!depth && (c=='#' || c=='.')) {
            const auto token=selector.substr(i+1);
            if (extensionName(token)) return true;
        }
    }
    return false;
}

// A large imported theme must not consume the space reserved for personal
// rules. Collect the original add-on selectors and a separate, complete copy
// of the user's supported rules. Neither list can exceed the worker budget.
// An overflow discards that whole list, never a prefix of its cascade.
class ExtensionRules {
    struct Entry {
        size_t offset,group;
        unsigned arms;
        std::string css;
        Trace::PanelBlock block;
    };
    struct List {
        std::vector<Entry> entries;
        size_t bytes{};
        unsigned count{};
        bool overflow{};

        void keep(size_t offset,size_t group,const std::string& selectors,const std::string& properties,
                  const std::string& media,unsigned depth,unsigned arms,const Trace::Item* source) {
            if (overflow) return;
            const auto length=media.size()+selectors.size()+properties.size()+depth+3;
            if (count+arms>maxPanelSelectors || bytes+length>maxPanelCssBytes) {
                overflow=true;
                entries.clear();
                return;
            }
            count+=arms;
            bytes+=length;
            Entry entry{offset,group,arms,media+selectors+"{"+properties+"}"+std::string(depth,'}')+"\n",{}};
            if (source && arms) entry.block={*source,group,selectors};
            entries.push_back(std::move(entry));
        }
    };
    List extensions_,personal_;
    size_t importedCount_{};
    bool layered_{};
    struct Root { size_t offset; Trace::PanelBlock block; };
    std::vector<Root> roots_;
public:
    void beginQuickCss() {
        layered_=true;
        importedCount_=extensions_.entries.size();
    }
    void root(size_t offset,const std::string& selector,const Trace::Item* source) {
        if (source) roots_.push_back({offset,{*source,0,selector}});
    }
    void add(size_t offset,size_t group,const std::string& selectors,const std::string& properties,
             const std::string& media,unsigned depth,unsigned count,const Trace::Item* source) {
        if (layered_) personal_.keep(offset,group,selectors,properties,media,depth,count,source);
        if (extensions_.overflow) return;
        if (!count) {
            extensions_.keep(offset,group,selectors,properties,media,depth,0,nullptr);
            return;
        }
        if (selectors.find("vc-")==std::string::npos && selectors.find("bd-")==std::string::npos &&
            selectors.find("bp-")==std::string::npos) return;
        std::string selected;
        unsigned arms=0;
        syntax::selectors(selectors,[&](std::string_view part) {
            if (!extensionSelector(part)) return;
            if (arms++) selected+=',';
            selected+=part;
        });
        if (arms) extensions_.keep(offset,group,selected,properties,media,depth,arms,source);
    }

    struct Counts { unsigned extensions{},personal{}; };
    Counts restore(std::string& roots,unsigned rootCount,const std::vector<bool>& enabled,Trace* trace) const {
        // Root offsets keep relative order across files, media blocks and
        // container queries. Build the inspection rows in precisely the same
        // order as the matched selector counters returned by the worker.
        const auto attempt=[&](bool includeExtensions,bool includePersonal) {
            std::string sheet;
            std::vector<Trace::PanelBlock> marks;
            size_t from=0,rootIndex=0,bytes=roots.size();
            Counts kept;
            const auto copyRoots=[&](size_t until) {
                sheet.append(roots,from,until-from);
                from=until;
                while (rootIndex<roots_.size() && roots_[rootIndex].offset<until)
                    marks.push_back(roots_[rootIndex++].block);
            };
            const auto merge=[&](const List& list,size_t end,unsigned& count) {
                if (list.overflow) return false;
                for (size_t i=0;i<end;++i) {
                    const auto& entry=list.entries[i];
                    if (entry.group && !enabled[entry.group]) continue;
                    count+=entry.arms;
                    bytes+=entry.css.size();
                    if (rootCount+kept.extensions+kept.personal>maxPanelSelectors || bytes>maxPanelCssBytes)
                        return false;
                    copyRoots(entry.offset);
                    sheet+=entry.css;
                    if (trace && entry.arms) marks.push_back(entry.block);
                }
                return true;
            };
            if (includeExtensions && !merge(extensions_,includePersonal ? importedCount_ : extensions_.entries.size(),
                                           kept.extensions)) return Counts{};
            if (includePersonal && (!merge(personal_,personal_.entries.size(),kept.personal) || !kept.personal))
                return Counts{};
            if (includeExtensions && !includePersonal && !kept.extensions) return Counts{};
            copyRoots(roots.size());
            roots=std::move(sheet);
            if (trace) {
                trace->panels=std::move(marks);
                trace->panelTruncated=false;
            }
            return kept;
        };
        if (personal_.count && !personal_.overflow) {
            auto both=attempt(true,true);
            if (both.personal) return both;
            auto personal=attempt(false,true);
            if (personal.personal) return personal;
        }
        // A stand-alone Quick CSS overflow retains the existing add-on
        // fallback. If even that does not fit, expose just the root rules.
        auto remaining=attempt(true,false);
        if (!remaining.extensions) return attempt(false,false);
        return remaining;
    }
};
} // namespace bp::quick_css::panel
