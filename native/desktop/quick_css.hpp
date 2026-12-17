// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "../css_palette.hpp"
#include "../css_neutral.hpp"
#include "css_media.hpp"
#include "panel_css.hpp"
#include "navigation_css.hpp"
#include "css_rules.hpp"
#include "extension_css.hpp"
#include "css_keyframes.hpp"
#include "css_properties.hpp"
#include "surface_css.hpp"
#include "css_trace.hpp"
#include "linked_css.hpp"
#include "theme_library.hpp"
#include "background_css.hpp"
#include "../../vendor/phoenix-themes/src/theme_css.hpp"
#include <array>
#include <map>
#include <optional>
#include <sstream>
#include <tuple>

// Global colors and plugin styles have separate targets. Neither loads remote resources.
namespace bp::quick_css {
struct Result {
    Theme theme;
    unsigned mapped = 0, skipped = 0;
    unsigned mappedColors = 0;
    // One-based theme index. A mapped role at index zero is from Quick
    // CSS. Keep the underlying source even while a personal color is active.
    std::array<unsigned,8> colorSheets{};
    unsigned activeCssColors() const {
        unsigned count=0;
        for (size_t i=0;i<colorSheets.size();++i)
            if ((mappedColors & (1u<<i)) && !theme.colorOverrides[i]) ++count;
        return count;
    }
    std::string firstGap;
    std::string panelCss;
    struct Typography {
        std::string primary,display,code;
        bool operator==(const Typography&) const = default;
    } fonts;
    unsigned panelSelectors = 0;
    bool panelLimited = false;
    bool decorationsOmitted = false;
    unsigned extensionSelectors = 0;
    unsigned controlSelectors = 0;
    unsigned quickSelectors = 0;
    unsigned translucent = 0;
    unsigned blended = 0;
    bool sampledAccent = false;
    // Alpha belongs to the compiled sheet. The editable base stays opaque.
    std::array<unsigned,8> alpha{255,255,255,255,255,255,255,255};
    std::optional<linked_css::Link> wallpaper;
    std::string localImage,gradient;
    phoenix_wallpaper::Framing imageFrame;
    std::optional<navigation::EdgeStyles> currentLink,textField;
    bool hasEdges() const { return currentLink || textField; }
    navigation::Styles edges() const {
        return {currentLink.value_or(navigation::EdgeStyles{}),textField.value_or(navigation::EdgeStyles{})};
    }
    wallpaper::Filters filters;
    bp::css::Color nativeColor(size_t slot) const {
        const auto rgb=theme.colors.at(slot);
        const auto a=alpha.at(slot);
        return {GetRValue(rgb),GetGValue(rgb),GetBValue(rgb),a,a==255};
    }
    bool hasImage() const { return wallpaper.has_value() || !localImage.empty() || !gradient.empty(); }
};
struct Declaration {
    std::string value;
    unsigned line = 0;
    bool important = false;
    mutable bool consumed = false;
    unsigned rank = 0;
    bool scoped = false;
    bool shorthand = false;
    unsigned origin = 0;
    unsigned sheet = 0;
    bool layoutOnly = false;
};
using Variables = std::map<std::string, Declaration>;
inline std::string trim(const std::string& value) { return phoenix_theme::TrimAscii(value); }

// Resolve references inside functions as well as standalone var() values.
// Account for total substitutions across siblings to cap repeated expansion.
inline std::string resolve(const std::string& value, const Variables& vars,const Variables* inherited=nullptr,
                           const Variables* rootScope=nullptr) {
    unsigned substitutions=0;
    struct InvalidReference : std::runtime_error { using std::runtime_error::runtime_error; };
    // Track declarations by identity so a body override can refer to an
    // inherited value with the same name in a different scope.
    std::array<const std::string*,25> path{};
    const std::string* cycle=nullptr;
    const auto expand=[&](auto&& self, const std::string& input, unsigned depth,const Variables& scope) -> std::string {
        if (depth>=path.size()) throw std::runtime_error("Deeply nested CSS variables.");
        path[depth]=&input;
        if (input.size()>8192) throw std::runtime_error("CSS color expression is too long.");
        std::string out;
        size_t pos=0;
        for (;;) {
            const auto open=input.find("var(",pos);
            out.append(input,pos,open-pos);
            if (open==input.npos) break;
            if (++substitutions>64) throw std::runtime_error("Too many CSS variable substitutions.");
            size_t close=open+4;
            int level=1;
            for (;close<input.size();++close) {
                if (input[close]=='(') ++level;
                if (input[close]==')' && !--level) break;
            }
            if (close==input.size()) throw std::runtime_error("Incomplete CSS variable.");
            const auto body=input.substr(open+4,close-open-4);
            const auto comma=body.find(',');
            const auto key=trim(body.substr(0,comma));
            if (!panel::variable(key)) throw std::runtime_error("Invalid CSS variable name.");
            // Compute inherited values in the ancestor scope. Descendants cannot
            // change the variables that were used to compute an inherited token.
            const auto& parent=(&scope==&vars && inherited && !scope.contains(key)) ? *inherited : scope;
            const auto& owner=(&parent==inherited && rootScope && !parent.contains(key)) ? *rootScope : parent;
            const auto it=owner.find(key);
            const auto* source=it==owner.end() ? nullptr : &it->second.value;
            bool fallback=!source;
            if (source) {
                it->second.consumed=true;
                for (unsigned i=0;i<=depth;++i) if (path[i]==source) {
                    cycle=source;
                    throw InvalidReference("Circular CSS variable "+key);
                }
                try { out+=self(self,*source,depth+1,owner); }
                catch (const InvalidReference&) {
                    // Only a consumer outside a cycle can supply a replacement.
                    if (cycle && cycle!=source) throw;
                    cycle=nullptr;
                    if (comma==body.npos) throw;
                    fallback=true;
                }
            }
            if (fallback) {
                if (comma==body.npos) throw InvalidReference("Missing CSS variable "+key);
                out+=self(self,trim(body.substr(comma+1)),depth+1,scope);
            }
            if (out.size()>2048) throw std::runtime_error("CSS color expansion is too long.");
            pos=close+1;
        }
        return out;
    };
    return expand(expand,value,0,vars);
}

// Some imported themes group every color under one prefix. Infer a
// family only when the same sheet supplies a primary background and a
// second role. Never combine competing palettes or infer from personal CSS.
struct ImportedPalette {
    std::string prefix;
    unsigned sheet = 0;
};
inline ImportedPalette importedPalette(const Variables& root,const Variables& body,bool imported) {
    ImportedPalette result;
    constexpr std::string_view suffix="-background-primary";
    for (const auto* scope:{&root,&body}) {
        for (const auto& [key,entry]:*scope) {
            if ((!imported && !entry.sheet) || !key.starts_with("--") || !key.ends_with(suffix) ||
                key.size()<=suffix.size()+2 || key.size()>suffix.size()+34 ||
                (scope==&root && body.contains(key))) continue;
            const auto prefix=key.substr(0,key.size()-suffix.size());
            if (prefix.find('-',2)!=prefix.npos || prefix=="--dark" || prefix=="--light" ||
                prefix=="--midnight" || prefix=="--hover" || prefix=="--disabled") continue;
            for (auto other:{"-background-secondary","-background-tertiary","-text-normal","-accent-color"}) {
                const auto role=prefix+other;
                const auto& fields=body.contains(role) ? body : root;
                const auto it=fields.find(role);
                if (it==fields.end() || it->second.sheet!=entry.sheet) continue;
                if (!result.prefix.empty()) return {};
                result={prefix,entry.sheet};
                break;
            }
        }
    }
    return result;
}

enum class Target { desktop, paletteOnly, linkedPreview, pluginPalette, importedTheme };
inline Result compile(const Theme& base, const std::string& source, Target target=Target::desktop, bool profile=false, Trace* trace=nullptr) {
    const bool plugin=target==Target::pluginPalette;
    if (plugin) target=Target::paletteOnly;
    if (trace) *trace=Trace{};
    unsigned activeSheet=0;
    const auto readingTheme=[&] { return activeSheet || target==Target::importedTheme || target==Target::linkedPreview; };
    const auto origin=[&] { return trace ? trace->active : 0u; };
    Result result{};
    result.theme=base;
    Variables vars;
    auto gap = [&](unsigned line, const std::string& name, std::optional<unsigned> rule={}) {
        if (trace) trace->skip(rule.value_or(origin()),line,name);
        ++result.skipped;
        if (result.firstGap.empty()) result.firstGap = "Line " + std::to_string(line) + " skipped " + name.substr(0, 60);
    };
    unsigned start=1;
    auto fail=[&](const std::string& reason,std::optional<unsigned> rule={}) {
        if (trace) {
            trace->errorLine=start;
            if (rule) trace->active=*rule;
        }
        throw std::runtime_error("CSS line "+std::to_string(start)+". "+reason);
    };
    const auto mode=".theme-"+utf8(base.cssMode);
    const bool light=base.cssMode==L"light";
    bool skippedImport=false;
    std::set<std::string> forwarded;
    unsigned roots=0, animations=0;
    std::string rootCss;
    panel::ExtensionRules extensions;
    // Allocate a second bounded candidate only if a theme supplies panel
    // artwork. Retain preexisting controls if that artwork overflows a group.
    // Neither candidate is stored in a profile or used during frame layout.
    std::optional<panel::ExtensionRules> plain;
    struct Basic { std::string css,names; unsigned line; };
    std::map<std::string,Variables> layers;
    using Canvas=surface::Canvas;
    std::array<Variables,Canvas::slots> canvases;
    size_t canvasDeclarations=0,canvasBytes=0;
    bool canvasLimit=false;
    const std::string imageKey="background-image";
    Variables bodyVars;
    std::array<Variables,navigation::stateCount> navigationRules,fieldRules;
    std::array<std::map<std::string,Variables>,static_cast<size_t>(surface::Element::count)> surfaces;
    size_t surfaceDeclarations=0;
    bool surfaceLimit=false;
    // Resolve style queries after the full root cascade. A later :root rule
    // can enable an earlier @container. Keep body declarations in source order.
    struct BodyRule { size_t group; std::string key; Declaration declaration; };
    std::vector<BodyRule> body;
    struct Conditional { size_t group,offset; unsigned count; std::string css; PanelTier tier; };
    std::array<size_t,panelTiers> staged{};
    std::array<bool,panelTiers> omit{};
    std::vector<Conditional> pending;
    std::vector<syntax::Query> queries(1);
    std::map<std::string,syntax::KeywordProperty> registered;
    auto assign=[](Variables& into,const std::string& name,Declaration value) {
        auto [it,created]=into.try_emplace(name,std::move(value));
        if (created) return;
        const auto& old=it->second;
        if (value.important!=old.important ? value.important : value.rank>=old.rank)
            it->second=std::move(value);
    };
    // Runtime media rules apply to plugin-owned views. Keep them out of
    // all static native projections, even when the selector is :root.
    std::string mediaPrefix;
    unsigned mediaDepth=0;
    auto underMedia=[&](std::string_view raw,auto&& visit) {
        if (target==Target::paletteOnly || mediaDepth>=8) return false;
        const auto query=css_media::panelCondition(raw);
        if (query.empty()) return false;
        const auto previous=mediaPrefix.size();
        mediaPrefix+="@media "+query+"{";
        ++mediaDepth;
        visit();
        --mediaDepth;
        mediaPrefix.resize(previous);
        return true;
    };
    auto reservePanel=[&](size_t group,const std::string& selectors,const std::string& properties,unsigned count,
                          const Trace::Item* mark,const Basic* basic) {
        const bool theme=activeSheet || (!profile && readingTheme());
        if (basic && !plain) plain.emplace(extensions);
        extensions.add(rootCss.size(),group,selectors,properties,mediaPrefix,mediaDepth,count,mark,theme);
        if (!plain || (basic && basic->css.empty())) return;
        Trace::Item reduced;
        if (mark && basic) {
            reduced={mark->origin,basic->line,Trace::label(basic->names),0};
            mark=&reduced;
        }
        plain->add(rootCss.size(),group,selectors,basic ? basic->css : properties,mediaPrefix,mediaDepth,count,mark,theme);
    };
    auto emitPanel=[&](const std::string& selectors,const std::string& properties,unsigned count,bool root,
                       const Trace::Item* mark=nullptr,const Basic* basic=nullptr) {
        if (properties.empty()) return;
        const auto rule=mediaPrefix+selectors+"{"+properties+"}"+std::string(mediaDepth,'}')+"\n";
        if (root) {
            if (++roots>128 || rootCss.size()+rule.size()>maxPanelRootBytes)
                fail("Use up to 128 root rules and 64 KiB of compiled root styles.");
            extensions.root(rootCss.size(),selectors,mark);
            if (plain) plain->root(rootCss.size(),selectors,mark);
            rootCss+=rule;
        } else reservePanel(0,selectors,properties,count,mark,basic);
        if (result.panelLimited || result.panelSelectors+count>maxPanelSelectors || result.panelCss.size()+rule.size()>maxPanelCssBytes) {
            result.panelLimited=true;
            return;
        }
        result.panelSelectors+=count;
        result.panelCss+=rule;
    };

    // Expand nested rules only for the plugin stylesheet. A selector list
    // used as the parent contributes the specificity of its strongest arm.
    // Limit expansion independently of the input and output sheet budgets.
    auto nestedSelectors=[](const std::string& parent,unsigned count,std::string_view nested) {
        if (parent.size()>512 || nested.size()>4096) return std::string{};
        const auto scope=count>1 ? ":is("+parent+")" : parent;
        std::string result;
        bool valid=true;
        syntax::selectors(nested,[&](std::string_view part) {
            if (!valid || part.empty() || part.front()=='@') { valid=false; return; }
            const bool anchored=part.front()=='&';
            if (anchored) {
                part.remove_prefix(1);
                if (!part.empty() && part.find_first_of(panel::names)==0) { valid=false; return; }
            }
            const auto size=scope.size()+(anchored ? 0 : 1)+part.size();
            if (size>512 || result.size()+size+1>4096) { valid=false; return; }
            if (!result.empty()) result+=',';
            result+=scope;
            if (!anchored) result+=' ';
            result+=part;
        });
        return valid ? result : std::string{};
    };

    auto styleRule=[&](auto&& self,syntax::Reader& reader,const std::string& raw,size_t group,unsigned nesting)->void {
        const auto opening=start;
        const auto owner=origin();
        unsigned propertyLine{};
        std::string propertyNames;
        syntax::Scope match;
        bool universal=false;
        std::string selectors,properties;
        unsigned count=0;
        navigation::Ranks linkRanks,fieldRanks;
        std::vector<surface::Match> subjects;
        std::map<size_t,unsigned> canvasRanks;
        bool panelEligible=target!=Target::paletteOnly;
        bool generated=false,scrollbar=false;
        // Expanded community selectors often repeat an identical arm. Keep
        // its first occurrence in this list only. Never merge rules across
        // the cascade or split a nested :is(), attribute or quoted value.
        const bool compact=readingTheme() && raw.find(',')!=raw.npos;
        std::set<std::string_view> arms;
        syntax::selectors(raw,[&](std::string_view part) {
            if (part.empty()) fail("Missing selector.");
            if (compact && arms.size()<maxPanelSelectors && !arms.insert(part).second) return;
            if (!nesting && !group && !mediaDepth) match.root=std::max(match.root,syntax::rootMatch(part,mode));
            if (!nesting && !mediaDepth && part=="body") match.body=2;
            if (!nesting && !group && !mediaDepth && part=="*") universal=true;
            if (!plugin && !nesting && !group && !mediaDepth && !surfaceLimit) {
                surface::matches(part,mode,[&](surface::Match candidate) {
                    candidate.layoutOnly=part.find(".visual-refresh")!=part.npos ||
                                         part.find(".platform-win")!=part.npos;
                    if (subjects.size()<32) subjects.push_back(candidate);
                    else { gap(start,"surface selector limit"); surfaceLimit=true; }
                });
            }
            if (!nesting && !group && !mediaDepth && !canvasLimit && (activeSheet || target==Target::importedTheme)) {
                if (const auto hit=surface::canvas(part,mode)) {
                    auto& rank=canvasRanks[hit->slot];
                    rank=std::max(rank,hit->rank);
                }
            }
            if (!panelEligible) return;
            if (!panel::styleSelector(part) || (group && (part=="body" || part=="html" || part==":root"))) {
                panelEligible=false;
                return;
            }
            if (!plugin && !nesting && !mediaDepth) {
                linkRanks.include(part,navigation::Target::page);
                fieldRanks.include(part,navigation::Target::field);
            }
            if (part.ends_with(":before") || part.ends_with(":after")) generated=true;
            if (part.find("::-webkit-scrollbar")!=part.npos) scrollbar=true;
            if (!selectors.empty()) selectors+=',';
            selectors+=part=="html" ? ":root" : part;
            ++count;
        });
        // An image can be painted on a dedicated element. Match its own
        // declarations and generated backdrop by exact selector, independently
        // of whether the plugin renderer understands pseudo-elements.
        const bool pseudo=raw.ends_with("::before") || raw.ends_with("::after");
        const auto subject=std::string_view(raw).substr(0,pseudo ? raw.rfind("::") : raw.size());
        const bool layer=!nesting && !group && !mediaDepth && target!=Target::paletteOnly && raw.size()<=512 &&
            subject.find_first_of(",:")==subject.npos && panel::selector(subject);
        if (!panelEligible && !match.root && !match.body && !universal && !layer && subjects.empty() && canvasRanks.empty()) {
            gap(start,raw);
            reader.skipBlock(readingTheme());
            return;
        }
        const bool imported=activeSheet || (!profile && readingTheme());
        bool detailsOnly=true;
        std::optional<Basic> basic;
        const bool root=!nesting && !mediaDepth && (raw==":root" || raw=="html");
        auto flush=[&] {
            if (properties.empty()) return;
            const auto tier=!imported || root ? regularStyle :
                scrollbar ? scrollbarStyle :
                basic && basic->css.empty() ? artworkStyle :
                generated ? generatedStyle : detailsOnly ? detailStyle : regularStyle;
            detailsOnly=true;
            Trace::Item mark;
            if (trace) {
                mark={owner,propertyLine,Trace::label(propertyNames),0};
                if (!result.panelLimited && !trace->panelTruncated) {
                    trace->panelBytes+=selectors.size()+propertyNames.size();
                    trace->panelTruncated=trace->panelBytes>2*maxPanelCssBytes;
                    if (!trace->panelTruncated) trace->panels.push_back({mark,group,selectors,tier});
                }
                propertyNames.clear();
            }
            if (!group && tier==regularStyle) emitPanel(selectors,properties,count,root,trace ? &mark : nullptr,basic ? &*basic : nullptr);
            else {
                reservePanel(group,selectors,properties,count,trace ? &mark : nullptr,basic ? &*basic : nullptr);
                if (!result.panelLimited && !omit[tier]) {
                    const auto rule=mediaPrefix+selectors+"{"+properties+"}"+std::string(mediaDepth,'}')+"\n";
                    // Bound the extra staging space even for a multi-megabyte
                    // sheet. Conditional groups use the existing query limit.
                    if (tier!=regularStyle && !group && (staged[tier]+=rule.size())>maxPanelCssBytes) {
                        omit[tier]=true;
                    } else {
                        if (pending.size()>=16384) fail("Too many conditional panel rules.");
                        pending.push_back({group,result.panelCss.size(),count,rule,tier});
                    }
                }
            }
            properties.clear();
            basic.reset();
        };
        for (;;) {
            const auto item=reader.next(readingTheme());
            if (!item.end) {
                start=opening;
                fail("Unclosed CSS rule.");
            }
            start=item.line;
            if (item.invalidLine) {
                if (item.end=='{') reader.skipBlock(true);
                gap(item.invalidLine,"malformed declaration or nested selector");
                if (item.end=='}') break;
                continue;
            }
            if (item.end=='{') {
                if (panelEligible && nesting<6 && !group) {
                    const auto nested=phoenix_theme::LowerAscii(trim(item.text));
                    if (nested.starts_with("@media") && nested.size()>6 &&
                        std::string_view(" (\t\r\n\f").find(nested[6])!=std::string_view::npos) {
                        flush();
                        if (!underMedia(std::string_view(nested).substr(6),[&] {
                            self(self,reader,selectors,group,nesting+1);
                        })) {
                            gap(start,nested);
                            reader.skipBlock(readingTheme());
                        }
                        continue;
                    }
                }
                const auto child=panelEligible && nesting<6 ? nestedSelectors(selectors,count,item.text) : std::string{};
                if (child.empty()) {
                    gap(start,trim(item.text));
                    reader.skipBlock(readingTheme());
                    continue;
                }
                flush();
                self(self,reader,child,group,nesting+1);
                continue;
            }
            const auto text=trim(item.text);
            if (!text.empty()) {
                const auto colon=text.find(':');
                if (colon==text.npos) {
                    if (!readingTheme()) fail("Expected a property and value.");
                    gap(start,"malformed declaration");
                    if (item.end=='}') break;
                    continue;
                }
                auto key=trim(text.substr(0,colon));
                auto value=trim(text.substr(colon+1));
                const auto bang=value.rfind('!');
                const bool important=bang!=value.npos && phoenix_theme::LowerAscii(trim(value.substr(bang+1)))=="important";
                if (important) value=trim(value.substr(0,bang));
                // An empty custom property is a valid CSS switch. It suppresses
                // the fallback in var(--switch, ...), unlike an absent property.
                if (key.empty() || (value.empty() && !panel::variable(key))) {
                    if (!readingTheme()) fail("Missing property or value.");
                    gap(start,"malformed declaration");
                    if (item.end=='}') break;
                    continue;
                }
                if (!key.starts_with("--")) key=phoenix_theme::LowerAscii(key);
                const bool custom=panel::variable(key);
                const bool image=target!=Target::paletteOnly && (key=="background-image" || key=="background");
                // Keep separate cascades for layer properties. A filter on a
                // menu or an avatar must never affect the wallpaper.
                const bool filter=target!=Target::paletteOnly && key=="filter";
                const bool layout=target!=Target::paletteOnly && (key=="background-position" || key=="background-size");
                if (layer && !match.root && !match.body &&
                    (key=="display" || (pseudo ? key=="content" || key=="backdrop-filter" :
                        image || layout || filter || key=="--background-image"))) {
                    auto& propertiesForLayer=layers[raw];
                    const Declaration declaration{value,start,important,false,1,true,image && key=="background",origin()};
                    assign(propertiesForLayer,image ? imageKey : key,declaration);
                    if (declaration.shorthand) {
                        assign(propertiesForLayer,"background-position",declaration);
                        assign(propertiesForLayer,"background-size",declaration);
                    }
                }
                if (!canvasLimit && (image || layout || filter || custom || key=="content" || key=="display" ||
                    key=="visibility" || key=="backdrop-filter")) {
                    for (const auto& [slot,rank]:canvasRanks) {
                        if (++canvasDeclarations>512 || value.size()>8192 || (canvasBytes+=value.size())>65536) {
                            gap(start,"wallpaper declaration limit");
                            canvasLimit=true;
                            break;
                        }
                        const Declaration rule{value,start,important,false,rank,true,image && key=="background",origin(),activeSheet};
                        auto& style=canvases[slot];
                        assign(style,image ? imageKey : key,rule);
                        if (rule.shorthand) {
                            assign(style,"background-position",rule);
                            assign(style,"background-size",rule);
                        }
                    }
                }
                const bool surfaceColor=key=="background-color" || key=="background";
                if (!surfaceLimit && (custom || surfaceColor)) {
                    for (const auto& candidate:subjects) {
                        if (++surfaceDeclarations>1024 || value.size()>8192) {
                            gap(start,"surface declaration limit");
                            surfaceLimit=true;
                            break;
                        }
                        auto& bySubject=surfaces[static_cast<size_t>(candidate.element)];
                        auto& local=bySubject[std::string(candidate.subject)];
                        assign(local,custom ? key : "background-color",
                            {value,start,important,false,candidate.rank,true,key=="background",origin(),activeSheet,candidate.layoutOnly});
                    }
                }
                const bool family=key=="font-family" && panelEligible && bp::css::fonts::Families{}.read(value,true);
                const bool global=(universal && (custom || family)) || match.root && (custom || family || image || layout || filter || key=="container-name");
                const bool onBody=(universal && (custom || family)) || match.body && (custom || family || image || layout || filter || key=="container-name");
                const bool shorthand=image && key=="background";
                const auto store=[&](const std::string& name) {
                    if (global) assign(vars,name,{value,start,important,false,std::max(1u,match.root),!root,shorthand,origin(),activeSheet});
                    if (onBody) {
                        if (body.size()>=16384) fail("Too many body variables.");
                        body.push_back({group,name,{value,start,important,false,std::max(1u,match.body),true,shorthand,origin(),activeSheet}});
                    }
                };
                store(image ? imageKey : key);
                if (shorthand) {
                    store("background-position");
                    store("background-size");
                }
                // A native selector can also match a plugin-owned element.
                // Each role keeps independent source order and specificity.
                bool nativeEdge=false;
                if (!group && panelEligible) {
                    const auto add=[&](const std::string& name) {
                        const auto collect=[&](const auto& ranks,auto& rules) {
                            for (unsigned state=0;state<navigation::stateCount;++state) {
                                const auto rank=ranks.values[state];
                                if (!rank) continue;
                                assign(rules[state],name,{value,start,important,false,rank,false,false,origin()});
                                nativeEdge=true;
                            }
                        };
                        collect(linkRanks,navigationRules);
                        collect(fieldRanks,fieldRules);
                    };
                    if (key=="outline") add(key);
                    else if (key.starts_with("border")) {
                        for (const auto* side:navigation::sideKeys)
                            if (key=="border" || key==side) add(side);
                    }
                }
                const auto normalized=panelEligible && (key!="content" || generated) ?
                    panel::value(key,value) : std::string{};
                if (!normalized.empty()) {
                    const bool extra=imported && !root && (key=="background-size" || key=="background-position" ||
                        key=="background-repeat" || panel::inlineRaster(normalized));
                    if (extra && !basic) basic.emplace(Basic{properties,propertyNames,propertyLine});
                    if (basic && !extra) {
                        if (basic->css.empty()) basic->line=start;
                        basic->css+=key+":"+normalized+(important ? "!important;" : ";");
                        if (trace && basic->names.size()<140) {
                            if (!basic->names.empty()) basic->names+=", ";
                            basic->names+=key;
                        }
                    }
                    if (trace) {
                        if (properties.empty()) propertyLine=start;
                        if (propertyNames.size()<140) {
                            if (!propertyNames.empty()) propertyNames+=", ";
                            propertyNames+=key;
                        }
                    }
                    // A new rule containing only per-corner radii must not
                    // displace previously usable layout, colors or controls.
                    if (detailsOnly) detailsOnly=key.starts_with("border-") && key.ends_with("-radius") &&
                        (key!="border-radius" || !panel::LengthReader(normalized).list(1,false));
                    properties+=key+":"+normalized+(important ? "!important;" : ";");
                    if (root) forwarded.insert(key);
                } else if (!nativeEdge && !global && !onBody && (subjects.empty() || (!custom && !surfaceColor))) gap(start,key);
            }
            if (item.end=='}') break;
        }
        flush();
    };
    const auto rules=[&](auto&& self,syntax::Reader& reader,unsigned depth,size_t group)->void {
        const auto opening=start;
        if (depth>16) fail("Too many nested CSS groups.");
        const bool imported=readingTheme();
        for (;;) {
            const auto head=reader.next(imported);
            if (!head.end) {
                if (depth) {
                    start=opening;
                    fail("Unclosed CSS group.");
                }
                return;
            }
            start=head.line;
            const auto raw=trim(head.text);
            if (head.invalidLine) {
                if (head.end!='{') fail("Malformed selector.");
                reader.skipBlock(readingTheme());
                gap(head.invalidLine,"malformed selector");
                continue;
            }
            if (head.end=='}') {
                if (!depth && imported && raw.empty()) {
                    gap(start,"extra closing brace");
                    continue;
                }
                if (!depth || !raw.empty()) fail("Unexpected closing brace.");
                return;
            }
            if (head.end==';' && raw.empty()) continue;
            // An empty arm invalidates the entire selector list. Ignore only
            // the bounded rule in a community sheet. Keep Quick CSS strict.
            if (imported && head.end=='{' && (raw.empty() || raw.front()!='@')) {
                bool missing=raw.empty();
                if (raw.find(',')!=raw.npos) syntax::selectors(raw,[&](std::string_view part) {
                    if (part.empty()) missing=true;
                });
                if (missing) {
                    reader.skipBlock(readingTheme());
                    gap(start,"missing selector");
                    continue;
                }
            }
            if (raw.empty()) fail("Missing selector.");
            if (trace) trace->rule(raw);
            if (raw.front()!='@') {
                if (head.end!='{') fail("Expected a CSS rule.");
                styleRule(styleRule,reader,raw,group,0);
                continue;
            }
            const auto lower=phoenix_theme::LowerAscii(raw);
            const auto name=lower.substr(0,lower.find_first_of(" \t\r\n\'\"("));
            if (head.end==';') {
                if (name=="@import") {
                    skippedImport=true;
                    gap(start,"@import (check the source and media condition)");
                } else if (lower!="@charset \"utf-8\"" && lower!="@charset \'utf-8\'") gap(start,name);
                continue;
            }
            if (name=="@media") {
                const auto scheme=css_media::parse(std::string_view(lower).substr(6));
                if (scheme!=css_media::Scheme::unsupported) {
                    if (scheme==css_media::Scheme::both || light==(scheme==css_media::Scheme::light))
                        self(self,reader,depth+1,group);
                    else reader.skipBlock(readingTheme());
                    continue;
                }
                if (!group && underMedia(std::string_view(lower).substr(6),[&] {
                    self(self,reader,depth+1,group);
                })) continue;
            }
            if (!group && target!=Target::paletteOnly && (name=="@keyframes" || name=="@-webkit-keyframes")) {
                const auto key=trim(raw.substr(name.size()));
                if (animations>=128 || !syntax::frameName(key)) {
                    gap(start,raw);
                    reader.skipBlock(readingTheme());
                } else {
                    ++animations;
                    const auto frames=syntax::readKeyframes(reader);
                    if (!frames.css.empty()) emitPanel("@keyframes "+key,frames.css,0,false);
                    if (frames.skipped || frames.css.empty()) gap(start,raw);
                }
                continue;
            }
            if (!group && !mediaDepth && name=="@property") {
                const auto key=trim(raw.substr(name.size()));
                auto registration=syntax::readProperty(reader,start);
                if (!panel::variable(key) || key.size()>128 || !registration) gap(start,raw);
                else {
                    if (!registered.contains(key) && registered.size()>=256) fail("Too many keyword registrations.");
                    registered.insert_or_assign(key,std::move(*registration));
                }
                continue;
            }
            if (!group && !mediaDepth && name=="@container") {
                const auto q=syntax::query(raw);
                if (panel::variable(q.property)) {
                    if (queries.size()>256) fail("Too many container queries.");
                    queries.push_back(q);
                    self(self,reader,depth+1,queries.size()-1);
                    continue;
                }
            }
            gap(start,raw);
            reader.skipBlock(readingTheme());
        }
    };
    // Each document has its own token stream and line numbers. Share the
    // cascade, variables and global limits, never parser state across files.
    const auto document=[&](const std::string& bytes) {
        if (bytes.size()>theme_source::maxBytes || bytes.find('\0')!=bytes.npos)
            throw std::runtime_error("Use a UTF-8 CSS file up to 3 MiB.");
        (void)wide(bytes);
        std::string_view text=bytes;
        if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
        syntax::Reader reader(text);
        if (trace) trace->rule({}); // A broken first token still belongs to this sheet.
        try { rules(rules,reader,0,0); }
        catch (const syntax::ParseError& error) {
            if (trace) trace->errorLine=error.line;
            throw;
        }
    };
    if (profile) {
        theme_library::validate(base.layers);
        for (size_t i=0;i<base.layers.size();++i) {
            const auto& layer=base.layers[i];
            if (!layer.enabled) continue;
            activeSheet=static_cast<unsigned>(i+1);
            if (trace) trace->sheet=activeSheet;
            try { document(layer.source->css()); }
            catch (const std::runtime_error& error) {
                throw std::runtime_error(utf8(layer.source->fileName)+". "+error.what());
            }
        }
    }
    if (activeSheet && !source.empty()) {
        extensions.beginQuickCss();
        if (plain) plain->beginQuickCss();
    }
    activeSheet=0;
    if (trace) trace->sheet=0;
    document(source);
    if (trace) trace->active=0;
    std::vector<bool> enabled(queries.size());
    enabled[0]=true;
    const auto evaluate=[&](const Variables& scope,const Variables* parent) {
        const auto container=scope.find("container-name");
        if (container==scope.end()) return;
        container->second.consumed=true;
        for (size_t i=1;i<queries.size();++i) {
            const auto& q=queries[i];
            if (container->second.value!=q.container) continue;
            // A body query shadows a container with the same name on html.
            // An inherited value is still computed in its original scope.
            enabled[i]=false;
            if (const auto found=registered.find(q.property);found!=registered.end()) {
                // An omitted or invalid value of a non-inheriting option uses
                // the registered initial keyword even if html specifies one.
                const auto& option=found->second;
                const auto compute=[&](auto&& self,const Variables& local,const Variables* ancestor)->std::string {
                    bool inherit=option.inherits;
                    if (const auto it=local.find(q.property);it!=local.end()) {
                        const auto& decl=it->second;
                        decl.consumed=true;
                        try {
                            const auto value=trim(resolve(decl.value,local,ancestor));
                            if (option.accepts(value)) return value;
                            const auto cssWide=phoenix_theme::LowerAscii(value);
                            if (cssWide=="initial") return option.initial;
                            if (cssWide=="inherit") inherit=true;
                            else if (cssWide!="unset") gap(decl.line,q.property,decl.origin);
                        } catch (const std::runtime_error&) { gap(decl.line,q.property,decl.origin); }
                    }
                    return inherit && ancestor ? self(self,*ancestor,nullptr) : option.initial;
                };
                enabled[i]=compute(compute,scope,parent)==q.expected;
                continue;
            }
            const auto& owner=parent && !scope.contains(q.property) ? *parent : scope;
            const auto it=owner.find(q.property);
            if (it==owner.end()) continue;
            it->second.consumed=true;
            try { enabled[i]=trim(resolve(it->second.value,owner,&owner==parent ? nullptr : parent))==q.expected; }
            catch (const std::runtime_error&) { gap(it->second.line,q.property,it->second.origin); }
        }
    };
    evaluate(vars,nullptr);
    for (auto& item:body)
        if (enabled[item.group]) assign(bodyVars,item.key,std::move(item.declaration));
    evaluate(bodyVars,&vars);
    if (target!=Target::paletteOnly) {
        // Use the same scope as custom-property inheritance in the document.
        // A value declared on :root is computed before body overrides exist.
        const auto stack=[&](const std::string& key)->std::string {
            const bool child=bodyVars.contains(key);
            const auto& scope=child ? bodyVars : vars;
            const auto it=scope.find(key);
            if (it==scope.end()) return {};
            try {
                auto text=trim(resolve(it->second.value,scope,child ? &vars : nullptr));
                if (bp::css::fonts::Families{}.read(text)) {
                    it->second.consumed=true;
                    return text;
                }
            } catch (const std::runtime_error&) {
                // Leave invalid variables to normal style diagnostics.
            }
            return {};
        };
        auto primary=stack("font-family");
        if (primary.empty()) primary=stack("--font-primary");
        result.fonts={std::move(primary),stack("--font-display"),stack("--font-code")};
    }

    // Each declaration can win in up to four states. Keep its diagnostic
    // anchored to its source once, even when multiple states share it.
    std::set<std::tuple<unsigned,unsigned,std::string>> reportedEdges;
    const auto applyEdges=[&](const auto& rules,auto& targetEdges) {
        for (unsigned state=0;state<navigation::stateCount;++state) {
            for (const auto& [name,rule]:rules[state]) {
                start=rule.line;
                std::optional<navigation::Stroke> paint;
                try {
                    paint=navigation::parse(resolve(rule.value,bodyVars,&vars));
                } catch (const std::runtime_error&) { /* Report missing variables with the source line. */ }
                if (!paint) {
                    if (reportedEdges.emplace(rule.origin,rule.line,name).second) gap(rule.line,name,rule.origin);
                    continue;
                }
                if (!targetEdges) targetEdges.emplace();
                auto& link=targetEdges->states[state];
                if (name=="outline") {
                    link.width=paint->width;
                    link.color=paint->color;
                } else {
                    for (size_t i=0;i<navigation::sideKeys.size();++i)
                        if (name==navigation::sideKeys[i]) link.edges[i]=*paint;
                }
            }
        }
    };
    applyEdges(navigationRules,result.currentLink);
    applyEdges(fieldRules,result.textField);
    // Only project a single unambiguous use of the wallpaper variable.
    // Ignore reset declarations, hidden layers and unrelated pseudo-elements.
    const Variables* separate=nullptr;
    std::string selector;
    const auto visible=[&](const Variables& style) {
        if (auto it=style.find("display");it!=style.end()) {
            try { return trim(resolve(it->second.value,bodyVars,&vars))!="none"; }
            catch (const std::runtime_error&) { return false; }
        }
        return true;
    };
    for (const auto& [name,style]:layers) {
        const auto it=style.find(imageKey);
        if (it==style.end() || style.contains("--background-image")) continue;
        const auto& value=it->second.value;
        if (!value.starts_with("var(")) continue;
        const auto end=value.find_first_of(",)",4);
        if (end==value.npos || syntax::strip(std::string_view(value).substr(4,end-4))!="--background-image" ||
            !visible(style)) continue;
        if (separate) { separate=nullptr; break; }
        separate=&style;
        selector=name;
    }
    // Prefer a direct image over a theme variable. A reset on the page does
    // not reset a different layer. Compiling and saving never fetch images.
    if (target!=Target::paletteOnly) {
        // Additional app-level wallpaper names occur in imported CSS.
        // Keep one unambiguous candidate, below the standard properties.
        // The normal link and image-grant checks still apply to its value.
        const char* suggested=nullptr;
        if (profile || target==Target::importedTheme) {
            for (const auto* name:{"--bg-image","--bgImage","--backgroundImage","--background-image-url",
                    "--background-url","--app-bg","--app-background","--background-app",
                    "--main-background","--theme-background-image","--wallpaper","--wallpaper-image"}) {
                const auto& scope=bodyVars.contains(name) ? bodyVars : vars;
                const auto it=scope.find(name);
                if (it==scope.end() || (!it->second.sheet && target!=Target::importedTheme)) continue;
                if (suggested) { suggested=nullptr; break; }
                suggested=name;
            }
        }
        // A transparent page may contain a full-size themed background.
        // Inspect the winning declaration on each known surface. A page
        // reset in personal CSS must still win over an imported wallpaper.
        const Variables* canvas=nullptr;
        bool canvasGradient=false;
        const auto onCanvas=[](const Variables& style,const std::string& key) -> const Declaration* {
            const auto found=style.find(key);
            return found==style.end() ? nullptr : &found->second;
        };
        const auto shown=[&](const Variables& style,bool generated) {
            try {
                const auto property=[&](const std::string& name) {
                    const auto* rule=onCanvas(style,name);
                    return rule ? trim(resolve(rule->value,style,&bodyVars,&vars)) : std::string{};
                };
                if (generated) {
                    const auto content=property("content");
                    if (content!="\"\"" && content!="''") return false;
                }
                const auto visibility=phoenix_theme::LowerAscii(property("visibility"));
                return visibility!="hidden" && visibility!="collapse" && phoenix_theme::LowerAscii(property("display"))!="none";
            } catch (const std::runtime_error&) { return false; }
        };
        std::string_view personal;
        if (profile) for (const auto* key:{"background-image","--background-image","--background"}) {
            const auto* decl=onCanvas(bodyVars.contains(key) ? bodyVars : vars,key);
            if (decl && !decl->sheet) { personal=key; break; }
        }
        if (personal.empty() && !canvasLimit && canvasDeclarations) {
            for (size_t i=0;i<canvases.size();++i) {
                const auto& style=canvases[i];
                const auto* rule=onCanvas(style,imageKey);
                if (!rule) continue;
                const auto part=i%Canvas::boxes;
                if (!shown(style,part!=0) || (part && !shown(canvases[i-part],false))) continue;
                try {
                    const auto text=trim(resolve(rule->value,style,&bodyVars,&vars));
                    canvasGradient=text.size()<=512 && bp::css::gradient(text).has_value();
                    if (!canvasGradient) {
                        if (rule->shorthand) {
                            const auto parsed=background_css::parse(text,true);
                            if (!parsed || parsed->image.empty()) continue;
                        } else if (linked_css::wallpaperToken(text).empty()) continue;
                    }
                } catch (const std::runtime_error&) { continue; }
                if (canvas) { canvas=nullptr; break; }
                canvas=&style;
            }
        }
        // A decorative gradient is a last resort. Keep a theme's explicit
        // image available if it also paints a gradient on the app surface.
        const std::pair<const char*,bool> sources[]={
            {"background-image",false},{canvasGradient ? nullptr : "background-image",true},
            {"--background-image",false},{"--background",false},{suggested,false},
            {canvasGradient ? "background-image" : nullptr,true}
        };
        for (const auto& [key,fromCanvas]:sources) {
            if (!key || (fromCanvas && !canvas) || (!personal.empty() && personal!=key)) continue;
            const bool child=!fromCanvas && bodyVars.contains(key);
            const auto& scope=fromCanvas ? *canvas : (child ? bodyVars : vars);
            const auto it=scope.find(key);
            if (it==scope.end()) continue;
            const auto& decl=it->second;
            try {
                const auto value=fromCanvas ? resolve(decl.value,scope,&bodyVars,&vars) :
                    resolve(decl.value,scope,child ? &vars : nullptr);
                if (value.size()<=512 && bp::css::gradient(value)) {
                    result.gradient=trim(value);
                } else {
                    std::string name;
                    if (decl.shorthand) {
                        if (auto layer=background_css::parse(value,true)) name=std::move(layer->image);
                    } else name=linked_css::wallpaperToken(value);
                    result.wallpaper=linked_css::link(name,nullptr,linked_css::Resource::image);
                    if (!result.wallpaper) result.localImage=theme_source::detail::imagePath(name);
                }
            } catch (const std::runtime_error&) { /* Unsupported CSS image expression. */ }
            if (result.hasImage()) {
                decl.consumed=true;
                const bool layered=separate && std::string_view(key)=="--background-image";
                const auto& styles=layered ? *separate : scope;
                const auto resolved=[&](const Declaration& item) {
                    if (fromCanvas) return resolve(item.value,scope,&bodyVars,&vars);
                    return layered ? resolve(item.value,bodyVars,&vars) :
                        resolve(item.value,scope,child ? &vars : nullptr);
                };
                const Declaration* effect=nullptr;
                if (auto direct=styles.find("filter");direct!=styles.end() && (layered || key==imageKey))
                    effect=&direct->second;
                if (layered) for (auto suffix:{"::before","::after"}) {
                    auto part=layers.find(selector+suffix);
                    if (part==layers.end() || !visible(part->second)) continue;
                    const auto& props=part->second;
                    const auto content=props.find("content"), backdrop=props.find("backdrop-filter");
                    if (content==props.end() || backdrop==props.end() ||
                        (content->second.value!="\"\"" && content->second.value!="''")) continue;
                    if (effect) { gap(effect->line,"multiple wallpaper filters",effect->origin); effect=nullptr; break; }
                    effect=&backdrop->second;
                }
                if (effect) {
                    try {
                        if (auto filters=background_css::filters(resolved(*effect))) {
                            result.filters=std::move(*filters);
                            effect->consumed=true;
                        }
                    } catch (const std::runtime_error&) { /* Unresolved filter expression. */ }
                    if (!effect->consumed && (child || layered)) gap(effect->line,"wallpaper filter",effect->origin);
                }
                // Layout properties do not inherit. Use the scope that supplied
                // the image and the same priority/order rules as every color.
                for (const auto* property:{"background-size","background-position"}) {
                    auto layout=styles.find(property);
                    if (layout==styles.end()) continue;
                    const auto& item=layout->second;
                    if (item.shorthand && !result.gradient.empty()) { item.consumed=true; continue; }
                    try {
                        const auto text=resolved(item);
                        const bool size=std::string_view(property)=="background-size";
                        background_css::Layer layer;
                        if (item.shorthand || !size) {
                            const auto parsed=background_css::parse(text,item.shorthand);
                            if (!parsed) { if (child) gap(item.line,property,item.origin); continue; }
                            layer=*parsed;
                        } else layer.fit=background_css::parseSize(phoenix_theme::LowerAscii(trim(text)));
                        if (size && layer.fit) result.imageFrame.fit=*layer.fit;
                        if (!size && layer.position) {
                            result.imageFrame.x=layer.position->x;
                            result.imageFrame.y=layer.position->y;
                        }
                        item.consumed=item.shorthand || (size ? layer.fit.has_value() : layer.position.has_value());
                    } catch (const std::runtime_error&) { /* Unresolved layout variable. */ }
                    if (!item.consumed && child) gap(item.line,property,item.origin);
                }
            }
            else if (child && std::string_view(key)!="--background") gap(decl.line,key,decl.origin);
            if (result.hasImage() || fromCanvas || (!separate && !canvas)) break;
        }
    }
    // The plugin document has no Discord html element or host containers.
    // Supply the computed custom properties on its root so original styles
    // can inherit them without knowing how the user selected this variant.
    if (target!=Target::paletteOnly) {
        std::string inherited;
        auto project=[&](const Variables& scope,bool child) {
            for (const auto& [key,value]:scope) {
                if (!value.scoped || !panel::variable(key) || (!child && bodyVars.contains(key))) continue;
                std::string computed;
                try { computed=resolve(value.value,scope,child ? &vars : nullptr); }
                catch (const std::runtime_error&) { gap(value.line,key,value.origin); continue; }
                const auto normalized=panel::value(key,computed);
                if (normalized.empty()) { gap(value.line,key,value.origin); continue; }
                const bool important=value.important || (child && vars.contains(key) && vars.at(key).important);
                inherited+=key+":"+normalized+(important ? "!important;" : ";");
                if (inherited.size()>maxPanelRootBytes) {
                    start=value.line;
                    fail("Computed plugin variables exceed 64 KiB.",value.origin);
                }
                forwarded.insert(key);
            }
        };
        project(vars,false);
        project(bodyVars,true);
        emitPanel(":root",inherited,1,true);
    }
    const auto& aliases=bp::css::paletteAliases;
    const auto family=(profile || target==Target::importedTheme) ?
        importedPalette(vars,bodyVars,target==Target::importedTheme) : ImportedPalette{};
    // Named tokens remain the primary source for the portable palette.
    // A selector can fill a missing surface only when all matching CSS
    // modules agree. A plugin panel, highlight or icon is never a sample.
    std::string buttonFill;
    const auto projected=[&](surface::Element element,std::optional<size_t> slot) -> std::optional<bp::css::Color> {
        Trace::Item hit;
        unsigned sheet=0;
        if (surfaceLimit) return {};
        std::optional<bp::css::Color> found;
        const auto& subjects=surfaces[static_cast<size_t>(element)];
        // Resolve the normal cascade within a CSS module first. A layout-
        // specific variant from a different module is not evidence that the
        // base role changed. Only project variants when there is no general
        // definition. At the same level every candidate must still agree.
        const bool general=std::any_of(subjects.begin(),subjects.end(),[](const auto& entry) {
            const auto it=entry.second.find("background-color");
            return it!=entry.second.end() && !it->second.layoutOnly;
        });
        for (const auto& [subject,scope]:subjects) {
            const auto it=scope.find("background-color");
            if (it==scope.end()) continue;
            const auto& rule=it->second;
            if (general && rule.layoutOnly) { gap(rule.line,subject,rule.origin); continue; }
            std::optional<bp::css::Color> color;
            try {
                auto resolved=trim(resolve(rule.value,scope,&bodyVars,&vars));
                if (rule.shorthand && phoenix_theme::LowerAscii(resolved)=="none") resolved="transparent";
                color=bp::css::parse(resolved);
                if (element==surface::Element::primaryButton) {
                    const bool solid=color.has_value();
                    if (!color && rule.shorthand) {
                        if (const auto fill=bp::css::gradient(resolved)) {
                            const bool opaque=std::all_of(fill->stops.begin(),fill->stops.begin()+fill->count,
                                [](const auto& stop) { return stop.color.opaque; });
                            if (opaque) color=fill->sample(.5);
                        }
                    }
                    if (color && !color->opaque) color.reset();
                    if (color) {
                        const auto ink=solid ? color->hex() : resolved;
                        if (!buttonFill.empty() && ink!=buttonFill) { gap(rule.line,subject,rule.origin); return {}; }
                        buttonFill=ink;
                    }
                }
            } catch (const std::runtime_error&) { /* Unsupported or cyclic local value. */ }
            if (!color || (found && found->argb()!=color->argb() && (found->a || color->a))) {
                gap(rule.line,subject,rule.origin);
                return {};
            }
            sheet=rule.sheet;
            if (trace) hit={rule.origin,rule.line,rule.shorthand ? "background" : "background-color",hit.matches+1};
            found=color;
        }
        if (found && slot) result.colorSheets[*slot]=sheet;
        if (trace && found && slot) {
            hit.matches+=trace->colors[*slot].matches;
            trace->colors[*slot]=std::move(hit);
        }
        return found;
    };
    // The account stack has its own background. Resolve the semantic host
    // surface without changing the palette for the entire channel sidebar.
    if (target!=Target::paletteOnly) {
        if (const auto panelColor=projected(surface::Element::account,std::nullopt))
            emitPanel(":root","--bp-account-surface:"+panelColor->hex()+";",1,true);
    }
    const auto apply=[&](size_t slot,const bp::css::Color& color) {
        const bool surface=slot<4;
        const auto previous=base.colors[slot];
        const unsigned alpha=color.a;
        if (surface && alpha<255 && base.wallpaperAsset.empty()) {
            // Without an image the native window still needs a solid
            // backing. Blend against the user's original palette once.
            const auto mix=[alpha](unsigned front, unsigned back) {
                return (front*alpha + back*(255-alpha) + 127)/255;
            };
            result.theme.colors[slot]=RGB(mix(color.r,GetRValue(previous)),
                mix(color.g,GetGValue(previous)),mix(color.b,GetBValue(previous)));
            if (!profile || !base.colorOverrides[slot]) ++result.blended;
        } else {
            result.alpha[slot]=alpha;
            result.theme.colors[slot]=surface && !alpha ? previous : RGB(color.r,color.g,color.b);
        }
        result.mappedColors|=1u<<slot;
        ++result.mapped;
    };
    for (size_t slot=0;slot<std::size(aliases);++slot) {
        const auto mapToken=[&](const std::string& key,bool channels=false,bool importedOnly=false) {
            const bool onBody=bodyVars.contains(key);
            const auto& scope=onBody ? bodyVars : vars;
            const auto it=scope.find(key);
            if (it==scope.end()) return false;
            const auto& declaration=it->second;
            start=declaration.line;
            const bool optional=key=="--main-color";
            // A library theme may refer to tokens supplied by another client
            // or use the same name for a different type of CSS value. Keep
            // checking the other roles and fallbacks. Personal CSS stays strict.
            const bool library=declaration.sheet || target==Target::importedTheme;
            if (importedOnly && !library) return false;
            std::string value;
            try { value=resolve(declaration.value,scope,onBody ? &vars : nullptr); }
            catch (const std::runtime_error& e) {
                if (plugin || declaration.scoped || library) { gap(start,key,declaration.origin); return false; }
                if (optional) return false;
                fail(e.what(),declaration.origin);
            }
            // Some themes store just the three channels for use inside rgb().
            // Exclude arbitrary lists, alpha channels and CSS dimensions.
            const bool triplet=library && !channels && std::count(value.begin(),value.end(),',')==2 &&
                value.find_first_not_of("0123456789.%, \t\r\n")==value.npos;
            const auto color=bp::css::parse(channels ? "hsl("+value+")" : triplet ? "rgb("+value+")" : value);
            if (plugin && (!color || !color->opaque)) return false;
            const bool surface=slot<4;
            const bool supportsAlpha=surface || slot==5;
            if (!color || (!color->opaque && !supportsAlpha)) {
                // Text and accents need an opaque value. Scoped themes can
                // fall through to a lower-priority alias for those roles.
                if (declaration.scoped || library || (key=="--background" && declaration.consumed && result.hasImage())) {
                    if (color) ++result.translucent;
                    gap(start,key,declaration.origin);
                    return false;
                }
                if (optional || (color && key=="--foreground")) return false;
                fail(key+" needs an opaque color (hex, RGB, HSL, OKLab, OKLCH or color-mix).",declaration.origin);
            }
            declaration.consumed=true;
            apply(slot,*color);
            result.colorSheets[slot]=declaration.sheet;
            if (trace) trace->colors[slot]={declaration.origin,declaration.line,key,1};
            return true;
        };
        bool mapped=false;
        for (const auto* key:aliases[slot]) if (mapToken(key)) { mapped=true; break; }
        static_assert(std::size(bp::css::importedPaletteFallbacks)==std::size(aliases));
        if (!mapped) for (const auto* key:bp::css::importedPaletteFallbacks[slot])
            if (mapToken(key,false,true)) { mapped=true; break; }
        // A semantic variable takes precedence over the raw palette ramp.
        // An absent ramp entry leaves this slot available to surface rules.
        if (!mapped) if (const auto n=bp::css::neutral::number(base.cssMode,slot)) {
            const auto key="--neutral-"+std::to_string(n);
            mapped=mapToken(key) || mapToken(key+"-hsl",true);
        }
        if (!mapped && !family.prefix.empty()) {
            // These are suffixes, including the separator after the namespace.
            static constexpr const char* names[]{"-background-tertiary","-background-secondary",
                "-background-primary","-background-floating","-accent-color","-border-subtle",
                "-text-normal","-text-muted"};
            static_assert(std::size(names)==std::size(aliases));
            const auto key=family.prefix+names[slot];
            const auto& scope=bodyVars.contains(key) ? bodyVars : vars;
            const auto it=scope.find(key);
            if (it!=scope.end() && it->second.sheet==family.sheet) mapped=mapToken(key,false,true);
        }
        if (!mapped && slot==4 && (profile || target==Target::importedTheme)) {
            // A theme can supply HSL as a tuple or as separate properties.
            // Never assemble a synthetic color from multiple theme files.
            const auto channels=[&](std::string prefix,bool shortNames) {
                std::array<const Declaration*,3> parts{};
                const char* names[]{"-hue","-saturation","-lightness"};
                std::string values;
                for (unsigned i=0;i<3;++i) {
                    auto key=prefix+names[i];
                    if (shortNames) key.resize(prefix.size()+2);
                    const bool child=bodyVars.contains(key);
                    const auto& scope=child ? bodyVars : vars;
                    const auto it=scope.find(key);
                    if (it==scope.end() || (!it->second.sheet && target!=Target::importedTheme) ||
                        (i && it->second.sheet!=parts.front()->sheet) ||
                        (prefix!="--accent" && it->second.sheet!=family.sheet)) return false;
                    parts[i]=&it->second;
                    try {
                        const auto part=trim(resolve(it->second.value,scope,child ? &vars : nullptr));
                        if (part.empty() || part.size()>48 || part.find_first_of(" ,/\t\r\n()")!=part.npos) return false;
                        if (i) values+=",";
                        values+=part;
                    } catch (const std::runtime_error&) { return false; }
                }
                const auto color=bp::css::parse("hsl("+values+")");
                if (!color || !color->opaque) return false;
                for (const auto* part:parts) part->consumed=true;
                apply(slot,*color);
                const auto& first=*parts.front();
                result.colorSheets[slot]=first.sheet;
                if (trace) trace->colors[slot]={first.origin,first.line,prefix+(shortNames ? "-h" : "-hue"),1};
                return true;
            };
            mapped=mapToken("--accent-hsl",true,true) || channels("--accent",false) || channels("--accent",true) ||
                (!family.prefix.empty() && (channels(family.prefix+"-accent",false) || channels(family.prefix+"-accent",true)));
        }
        if (plugin || slot>4 || mapped) continue;
        auto color=projected(slot==4 ? surface::Element::primaryButton : static_cast<surface::Element>(slot),slot);
        const auto overlay=[&](surface::Element layer) {
            if (const auto inner=projected(layer,slot))
                color=color ? surface::over(*inner,*color) : *inner;
        };
        if (slot==1) overlay(surface::Element::sidebarList);
        if (slot==2) {
            overlay(surface::Element::chatContent);
            overlay(surface::Element::messages);
        }
        if (color) {
            apply(slot,*color);
            if (slot==4 && (!profile || !base.colorOverrides[slot])) {
                result.sampledAccent=!buttonFill.starts_with('#');
                if (target!=Target::paletteOnly && !vars.contains("--control-primary-background-default") &&
                    !bodyVars.contains("--control-primary-background-default")) {
                    // Keep the original image for host controls. Only the
                    // native palette slot needs a single representative color.
                    emitPanel(":root","--control-primary-background-default:"+buttonFill+";",1,true);
                }
            }
        }
    }
    // Insert selected groups at the original offsets, including across theme
    // files. Budget every ordinary rule and the user's full Quick CSS first.
    // Keep entire decoration groups in priority order. No partial selector
    // lists, no changes to specificity and no loss of the user's Quick CSS.
    const auto clippedDecorations=[&] {
        return omit[generatedStyle] || omit[detailStyle] || omit[artworkStyle] || omit[scrollbarStyle];
    };
    if (!result.panelLimited && (!pending.empty() || clippedDecorations())) {
        std::array<size_t,panelTiers> bytes{result.panelCss.size()};
        std::array<unsigned,panelTiers> counts{result.panelSelectors};
        for (const auto& block:pending) if (enabled[block.group]) {
            counts[block.tier]+=block.count;
            bytes[block.tier]+=block.css.size();
        }
        // Keep previously supported content ahead of imported scrollbar
        // decoration. Personal rules always stay in the regular tier.
        for (const auto tier:{generatedStyle,detailStyle,artworkStyle,scrollbarStyle}) {
            // Try lossless compaction before dropping an entire decoration
            // group. Only these deferred blocks own their storage. Regular
            // rules and the offsets used by the inspector remain unchanged.
            if (!omit[tier] && counts[regularStyle]+counts[tier]<=maxPanelSelectors &&
                bytes[regularStyle]+bytes[tier]>maxPanelCssBytes) {
                for (auto& block:pending) {
                    if (block.tier!=tier || !enabled[block.group]) continue;
                    const auto pos=block.css.find_last_not_of("}\n");
                    if (pos!=block.css.npos && block.css[pos]==';') {
                        block.css.erase(pos,1);
                        --bytes[tier];
                    }
                }
            }
            if (omit[tier] || counts[regularStyle]+counts[tier]>maxPanelSelectors ||
                bytes[regularStyle]+bytes[tier]>maxPanelCssBytes) {
                omit[tier]=true;
                continue;
            }
            counts[regularStyle]+=counts[tier];
            bytes[regularStyle]+=bytes[tier];
        }
        const bool clipped=clippedDecorations();
        if (counts[regularStyle]>maxPanelSelectors || bytes[regularStyle]>maxPanelCssBytes ||
            (clipped && counts[regularStyle]==roots)) {
            result.panelLimited=true;
        } else {
            result.decorationsOmitted=clipped;
            if (omit[generatedStyle]) gap(1,"generated content limit");
            if (omit[detailStyle]) gap(1,"theme detail limit");
            if (omit[artworkStyle]) gap(1,"background artwork limit");
            if (omit[scrollbarStyle]) gap(1,"scrollbar style limit");
            std::string merged;
            size_t from=0;
            for (const auto& block:pending) {
                if (!enabled[block.group] || omit[block.tier]) continue;
                merged.append(result.panelCss,from,block.offset-from);
                merged+=block.css;
                from=block.offset;
            }
            if (!merged.empty()) {
                merged.append(result.panelCss,from);
                result.panelCss=std::move(merged);
            }
            result.panelSelectors=counts[regularStyle];
        }
    }
    if (result.panelLimited) {
        std::string backup;
        if (plain) backup=rootCss;
        auto kept=extensions.restore(rootCss,roots,enabled,trace);
        if (plain) {
            Trace trimmed;
            const auto alternative=plain->restore(backup,roots,enabled,trace ? &trimmed : nullptr);
            // Preserve personal CSS and a complete add-on group first.
            // A few new artwork-only selectors must not displace the
            // control group. Prefer the fuller cascade across both groups.
            const auto rank=[](const auto& set) {
                return std::array{set.personal,set.extensions ? 1u : 0u,
                                  set.extensions+set.controls,set.extensions};
            };
            if (rank(alternative)>rank(kept)) {
                rootCss=std::move(backup);
                kept=alternative;
                if (trace) {
                    trace->panels=std::move(trimmed.panels);
                    trace->panelTruncated=trimmed.panelTruncated;
                }
                result.decorationsOmitted=true;
                gap(1,"background artwork limit");
            }
        }
        result.extensionSelectors=kept.extensions;
        result.quickSelectors=kept.personal;
        result.controlSelectors=kept.controls;
        result.panelSelectors=roots+kept.extensions+kept.controls+kept.personal;
        if (!result.panelSelectors) fail("Use up to 1024 plugin selectors and 96 KiB of compiled plugin styles.");
        result.panelCss=std::move(rootCss);
        gap(1,"plugin selector limit");
    }
    if (trace && !result.panelLimited)
        std::erase_if(trace->panels,[&](const auto& entry) {
            return !enabled[entry.group] || omit[entry.tier];
        });
    for (const auto& [key, variable] : vars)
        if (!variable.consumed && !forwarded.contains(key)) gap(variable.line,key,variable.origin);
    if (!result.mapped && !result.hasEdges() && !result.hasImage() && result.panelCss.empty() && skippedImport &&
        (target==Target::linkedPreview || target==Target::importedTheme)) return result;
    if (!result.mapped && !result.hasEdges() && !result.hasImage() && result.panelCss.empty() && skippedImport)
        throw std::runtime_error("No local styles found. Drop the main CSS file with its imports. Remote and conditional imports are skipped.");
    if (!result.mapped && !result.hasEdges() && !result.hasImage() && result.panelCss.empty() && (!vars.empty() || result.skipped))
        throw std::runtime_error("No supported palette or plugin styles found. Use :root { --accent-color: #f4a77f; }");
    return result;
}

inline Result compileProfile(const Theme& theme, Target target=Target::desktop, Trace* trace=nullptr) {
    static const std::string empty;
    auto result=compile(theme,theme.useQuickCss ? theme.quickCss : empty,target,true,trace);
    for (size_t i=0;i<theme.colorOverrides.size();++i) {
        if (const auto color=theme.colorOverrides[i]) {
            result.theme.colors[i]=*color;
            result.alpha[i]=255;
        }
    }
    return result;
}
} // namespace bp::quick_css
