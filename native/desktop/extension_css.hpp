// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "css_trace.hpp"
#include "panel_css.hpp"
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
        unsigned arms,controls;
        std::string css;
        Trace::PanelBlock block;
    };
    struct List {
        std::vector<Entry> entries;
        size_t bytes{};
        unsigned count{};
        bool overflow{};

        void keep(size_t offset,size_t group,const std::string& selectors,const std::string& properties,
                  const std::string& media,unsigned depth,unsigned arms,const Trace::Item* source,unsigned controls=0) {
            if (overflow) return;
            const auto length=media.size()+selectors.size()+properties.size()+depth+3;
            if (count+arms>maxPanelSelectors || bytes+length>maxPanelCssBytes) {
                overflow=true;
                entries.clear();
                return;
            }
            count+=arms;
            bytes+=length;
            Entry entry{offset,group,arms,controls,media+selectors+"{"+properties+"}"+std::string(depth,'}')+"\n",{}};
            if (source && arms) entry.block={*source,group,selectors};
            entries.push_back(std::move(entry));
        }
    };
    List extensions_,combined_,personal_,withRoles_,withVariants_;
    size_t importedCount_{},combinedCount_{},roleCount_{},variantCount_{};
    bool layered_{},haveControls_{},haveRoles_{},haveVariants_{};
    struct Root { size_t offset; Trace::PanelBlock block; };
    std::vector<Root> roots_;
public:
    void beginQuickCss() {
        layered_=true;
        importedCount_=extensions_.entries.size();
        combinedCount_=combined_.entries.size();
        roleCount_=withRoles_.entries.size();
        variantCount_=withVariants_.entries.size();
    }
    void root(size_t offset,const std::string& selector,const Trace::Item* source) {
        if (source) roots_.push_back({offset,{*source,0,selector}});
    }
    void add(size_t offset,size_t group,const std::string& selectors,const std::string& properties,
             const std::string& media,unsigned depth,unsigned count,const Trace::Item* source,bool theme) {
        if (layered_) personal_.keep(offset,group,selectors,properties,media,depth,count,source);
        if (extensions_.overflow && combined_.overflow) return;
        if (!count) {
            extensions_.keep(offset,group,selectors,properties,media,depth,0,nullptr);
            combined_.keep(offset,group,selectors,properties,media,depth,0,nullptr);
            if (haveRoles_) withRoles_.keep(offset,group,selectors,properties,media,depth,0,nullptr);
            if (haveVariants_) withVariants_.keep(offset,group,selectors,properties,media,depth,0,nullptr);
            return;
        }
        const bool addon=selectors.find("vc-")!=std::string::npos || selectors.find("bd-")!=std::string::npos ||
                         selectors.find("bp-")!=std::string::npos;
        if (!addon && (!theme || combined_.overflow)) return;
        std::string selected,combined,expanded,styled;
        unsigned arms=0,controls=0,roles=0,variants=0;
        syntax::selectors(selectors,[&](std::string_view part) {
            const bool direct=addon && extensionSelector(part);
            if (direct) {
                if (arms++) selected+=',';
                selected+=part;
            }
            // Keep entire validated selectors. In particular never strip an
            // app-specific ancestor, an attribute or a negated class.
            bool role=false,variant=false;
            if (combined_.overflow || (!direct && !(theme && styleSelector(part,true,&role,&variant)))) return;
            // Keep each tier complete, including every earlier selector in
            // the current comma-separated rule. A large set of platform and
            // button variants can overflow without losing component styles.
            if (variant && !haveVariants_) {
                withVariants_=haveRoles_ ? withRoles_ : combined_;
                styled=haveRoles_ ? expanded : combined;
                haveVariants_=true;
            }
            if (haveVariants_ && !withVariants_.overflow) {
                if (!styled.empty()) styled+=',';
                styled+=part;
            }
            if (variant) { ++variants; return; }
            if (role && !haveRoles_) {
                withRoles_=combined_;
                expanded=combined;
                haveRoles_=true;
            }
            if (haveRoles_ && !withRoles_.overflow) {
                if (!expanded.empty()) expanded+=',';
                expanded+=part;
            }
            if (role) { ++roles; return; }
            if (!combined.empty()) combined+=',';
            combined+=part;
            if (!direct) ++controls;
        });
        if (!styled.empty()) {
            const auto shared=controls+roles+variants;
            withVariants_.keep(offset,group,styled,properties,media,depth,arms+shared,source,shared);
        }
        if (!expanded.empty())
            withRoles_.keep(offset,group,expanded,properties,media,depth,arms+controls+roles,source,controls+roles);
        if (arms) extensions_.keep(offset,group,selected,properties,media,depth,arms,source);
        if (!combined.empty()) {
            combined_.keep(offset,group,combined,properties,media,depth,arms+controls,source,controls);
            haveControls_|=controls!=0;
        }
    }

    struct Counts { unsigned extensions{},personal{},controls{}; };
    Counts restore(std::string& roots,unsigned rootCount,const std::vector<bool>& enabled,Trace* trace) const {
        // Root offsets keep relative order across files, media blocks and
        // container queries. Build the inspection rows in precisely the same
        // order as the matched selector counters returned by the worker.
        const auto attempt=[&](bool includeExtensions,bool includePersonal,bool includeControls=false,
                              bool includeRoles=false,bool includeVariants=false) {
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
                    count+=entry.arms-entry.controls;
                    kept.controls+=entry.controls;
                    bytes+=entry.css.size();
                    if (rootCount+kept.extensions+kept.personal+kept.controls>maxPanelSelectors || bytes>maxPanelCssBytes)
                        return false;
                    copyRoots(entry.offset);
                    sheet+=entry.css;
                    if (trace && entry.arms) marks.push_back(entry.block);
                }
                return true;
            };
            if (includeExtensions) {
                const auto& list=includeVariants ? withVariants_ : includeRoles ? withRoles_ :
                    includeControls ? combined_ : extensions_;
                const auto end=includeVariants ? variantCount_ : includeRoles ? roleCount_ :
                    includeControls ? combinedCount_ : importedCount_;
                if (!merge(list,includePersonal ? end : list.entries.size(),kept.extensions)) return Counts{};
            }
            if (includeControls && !kept.controls) return Counts{};
            if (includePersonal && (!merge(personal_,personal_.entries.size(),kept.personal) || !kept.personal))
                return Counts{};
            if (includeExtensions && !includePersonal && !kept.extensions && !kept.controls) return Counts{};
            copyRoots(roots.size());
            roots=std::move(sheet);
            if (trace) {
                trace->panels=std::move(marks);
                trace->panelTruncated=false;
            }
            return kept;
        };
        if (personal_.count && !personal_.overflow) {
            if (haveVariants_) {
                auto all=attempt(true,true,true,true,true);
                if (all.personal) return all;
            }
            if (haveRoles_) {
                auto expanded=attempt(true,true,true,true);
                if (expanded.personal) return expanded;
            }
            if (haveControls_) {
                auto all=attempt(true,true,true);
                if (all.personal) return all;
            }
            auto both=attempt(true,true);
            if (both.personal) return both;
            auto personal=attempt(false,true);
            if (personal.personal) return personal;
        }
        // A stand-alone Quick CSS overflow retains the existing add-on
        // fallback. If even that does not fit, expose just the root rules.
        if (haveVariants_) {
            auto all=attempt(true,false,true,true,true);
            if (all.controls) return all;
        }
        if (haveRoles_) {
            auto expanded=attempt(true,false,true,true);
            if (expanded.controls) return expanded;
        }
        if (haveControls_) {
            auto shared=attempt(true,false,true);
            if (shared.controls) return shared;
        }
        auto remaining=attempt(true,false);
        if (!remaining.extensions) return attempt(false,false);
        return remaining;
    }
};
} // namespace bp::quick_css::panel
