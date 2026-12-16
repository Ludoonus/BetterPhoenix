// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include "css_rules.hpp"
#include "../css_color.hpp"

namespace bp::quick_css::surface {
// Project only complete, stable surface subjects. A hash identifies an
// individual CSS module for cascading but never determines its purpose.
enum class Element { rail, sidebar, chat, popover, chatContent, primaryButton, account, sidebarList, messages, count };
struct Match {
    Element element;
    std::string_view subject;
    unsigned rank;
    bool layoutOnly=false;
};

inline bool hashSuffix(std::string_view suffix) {
    if (suffix.size()<4 || suffix.size()>8 ||
        suffix.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=suffix.npos)
        return false;
    // A suffix consisting only of lowercase letters can also be an ordinary
    // word. Accept that case only for the hexadecimal CSS module format.
    if (suffix.starts_with('_')) suffix.remove_prefix(1);
    return suffix.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=suffix.npos ||
        ((suffix.size()==5 || suffix.size()==6) && suffix.find_first_not_of("abcdef")==suffix.npos);
}
inline std::string_view moduleName(std::string_view part,bool prefix=false) {
    const auto separator=part.find_first_of("_-");
    if (separator==part.npos) return {};
    const auto suffix=part.substr(separator+1);
    if (prefix) {
        if (!suffix.empty() && suffix!="_") return {};
    } else {
        if (!hashSuffix(suffix)) return {};
        // Do not interpret ordinary compound names like .chat-preview as
        // a legacy CSS module. Older module suffixes mix cases and digits.
        if (part[separator]=='-' && suffix.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==suffix.npos)
            return {};
    }
    return part.substr(0,separator);
}

inline std::optional<Match> leaf(std::string_view part) {
    constexpr unsigned rank=0;
    if (part.empty()) return {};
    const auto subject=part;
    if (part=="#channels") return Match{Element::sidebar,subject,rank+10000};
    bool prefix=false;
    if (part.starts_with('[') && part.ends_with(']')) {
        part=syntax::strip(part.substr(1,part.size()-2));
        const auto eq=part.find('=');
        if (eq==part.npos) return {};
        const auto attr=syntax::strip(part.substr(0,eq));
        part=syntax::strip(part.substr(eq+1));
        if (part.size()>=2 && (part.front()=='\'' || part.front()=='"') && part.back()==part.front())
            part=part.substr(1,part.size()-2);
        if (attr=="data-list-id") {
            if (part=="guildsnav") return Match{Element::rail,subject,rank+100};
            if (part=="channels") return Match{Element::sidebar,subject,rank+100};
            if (part=="chat-messages") return Match{Element::chatContent,subject,rank+100};
            return {};
        }
        if (attr!="class^" && attr!="class*" && attr!="class~") return {};
        if (attr=="class*" && part.starts_with(' ')) part.remove_prefix(1);
        prefix=attr!="class~";
    } else if (part.starts_with('.')) part.remove_prefix(1);
    else return {};

    if (subject.starts_with('.')) {
        if (const auto dot=part.find('.'); dot!=part.npos) {
            const auto a=moduleName(part.substr(0,dot)), b=moduleName(part.substr(dot+1));
            if ((a=="lookFilled" && b=="colorBrand") || (a=="colorBrand" && b=="lookFilled"))
                return Match{Element::primaryButton,subject,rank+200};
            return {};
        }
    }
    const auto name=moduleName(part,prefix);
    if (name=="guilds" || name=="guildList") return Match{Element::rail,subject,rank+100};
    if (name=="sidebar" || name=="channelList") return Match{Element::sidebar,subject,rank+100};
    if (name=="sidebarList") return Match{Element::sidebarList,subject,rank+100};
    if (name=="messagesWrapper") return Match{Element::messages,subject,rank+100};
    if (name=="panels") return Match{Element::account,subject,rank+100};
    if (name=="chat") return Match{Element::chat,subject,rank+100};
    if (name=="chatContent") return Match{Element::chatContent,subject,rank+100};
    if (name=="popout" || name=="popover") return Match{Element::popover,subject,rank+100};
    return {};
}

// Split only at a top-level descendant combinator. Quoted attribute values
// and selector lists can contain spaces. An incomplete group never matches.
inline size_t scopeEnd(std::string_view part) {
    unsigned depth=0;
    char quote=0;
    for (size_t i=0;i<part.size();++i) {
        const auto c=part[i];
        if (c=='\\') { ++i; continue; }
        if (quote) { if (c==quote) quote=0; continue; }
        if (c=='\'' || c=='"') quote=c;
        else if (c=='(' || c=='[') ++depth;
        else if (c==')' || c==']') { if (!depth) return 0; --depth; }
        else if (!depth && (c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\f' || c=='>')) return i;
    }
    return depth || quote ? 0 : part.size();
}

// Only whole-client surfaces can paint an imported wallpaper. Keep generated
// boxes separate from their owner and keep nested cards out of consideration.
struct Canvas {
    enum Subject { page, body, mount, app, background, count };
    enum Box { element, before, after };
    static constexpr size_t boxes=3;
    static constexpr size_t slots=count*boxes;
    size_t slot;
    unsigned rank;
};
inline std::optional<Canvas> canvas(std::string_view part,std::string_view mode) {
    if (part.empty() || part.size()>256) return {};
    auto box=Canvas::element;
    for (auto suffix:{std::string_view("::before"),std::string_view("::after"),
                      std::string_view(":before"),std::string_view(":after")}) {
        if (!part.ends_with(suffix)) continue;
        box=suffix.ends_with("before") ? Canvas::before : Canvas::after;
        part.remove_suffix(suffix.size());
        break;
    }
    unsigned rank=box==Canvas::element ? 0 : 1;
    bool parent=false,insideBody=false,mounted=false;
    while (!part.empty()) {
        const auto end=scopeEnd(part);
        if (!end) return {};
        if (end==part.size()) break;
        const auto prefix=part.substr(0,end);
        if (mounted) return {};
        if (prefix=="body" && !insideBody) { insideBody=true; ++rank; }
        else if (prefix=="#app-mount") { mounted=true; rank+=10000; }
        else if (parent || insideBody) return {};
        else if (const auto n=syntax::rootMatch(prefix,mode)) { parent=true; rank+=n; }
        else return {};
        part=syntax::strip(part.substr(end));
    }
    const auto hit=[&](Canvas::Subject subject,unsigned weight) {
        return Canvas{size_t(subject)*Canvas::boxes+box,rank+weight};
    };
    if (box!=Canvas::element) {
        if (!mounted && !insideBody && (part=="body" || part=="body:has(#app-mount)"))
            return hit(Canvas::body,part=="body" ? 1 : 10001);
        if (!mounted && !insideBody && !parent && (part==":root" || part=="html"))
            return hit(Canvas::page,part==":root" ? 100 : 1);
    }
    if (!mounted && part=="#app-mount") return hit(Canvas::mount,10000);
    if (!part.starts_with('.')) return {};
    const auto name=moduleName(part.substr(1));
    if (name=="appMount" && !mounted) return hit(Canvas::mount,100);
    if (name=="app") return hit(Canvas::app,100);
    if (name=="bg") return hit(Canvas::background,100);
    return {};
}

// Only the background of a whole nested surface can contribute to a slot.
// Never promote an arbitrary descendant, selected row or local plugin card.
inline bool nested(Element parent,Element child,bool direct) {
    if (parent==Element::chat) return child==Element::chatContent || (!direct && child==Element::messages);
    if (parent==Element::chatContent) return child==Element::messages;
    return parent==Element::sidebar && child==Element::sidebarList;
}

template<class Visit> inline void matches(std::string_view part,std::string_view mode,Visit visit) {
    if (part.empty() || part.size()>256) return;
    unsigned rank=0;
    bool anchored=false,direct=false;
    Element parent=Element::count;
    while (!part.empty()) {
        const auto end=scopeEnd(part);
        if (!end) return;
        if (end==part.size()) break;
        const auto prefix=part.substr(0,end);
        if (const auto outer=leaf(prefix)) {
            if (parent!=Element::count && !nested(parent,outer->element,direct)) return;
            parent=outer->element;
            rank+=outer->rank;
        } else if (parent!=Element::count || anchored || direct) return;
        else if (prefix=="#app-mount") { anchored=true; rank+=10000; }
        else if (prefix=="body") rank+=1;
        else if (const auto n=syntax::rootMatch(prefix,mode)) rank+=n;
        else return;
        part=syntax::strip(part.substr(end));
        direct=part.starts_with('>');
        if (direct) {
            // Only a known relationship between two native regions is
            // specific enough for a child combinator.
            if (parent==Element::count) return;
            part=syntax::strip(part.substr(1));
        }
    }
    const auto allowed=[&](const Match& hit) {
        return parent==Element::count || nested(parent,hit.element,direct);
    };
    const bool where=part.starts_with(":where(");
    if (!where && !part.starts_with(":is(")) {
        if (auto hit=leaf(part); hit && allowed(*hit)) {
            hit->rank+=rank;
            visit(*hit);
        }
        return;
    }
    if (!part.ends_with(')')) return;
    part.remove_prefix(where ? 7 : 4);
    part.remove_suffix(1);
    // A list contributes the highest specificity of any arm, except
    // :where(), whose argument contributes zero. Unsupported arms can
    // change specificity, so reject a mixed or oversized list as a unit.
    std::array<Match,16> list{};
    size_t count=0;
    unsigned highest=0;
    bool valid=true;
    syntax::selectors(part,[&](std::string_view arm) {
        const auto hit=leaf(arm);
        if (!hit || count==list.size()) { valid=false; return; }
        highest=std::max(highest,hit->rank);
        list[count++]=*hit;
    });
    if (!valid) return;
    for (size_t i=0;i<count;++i) if (allowed(list[i])) {
        list[i].rank=rank+(where ? 0 : highest);
        visit(list[i]);
    }
}

inline bp::css::Color over(bp::css::Color front, bp::css::Color back) {
    if (!front.a) return back;
    if (!back.a || front.a==255) return front;
    const unsigned f=front.a*255, b=back.a*(255-front.a), weight=f+b;
    const auto component=[&](unsigned x,unsigned y) { return (x*f+y*b+weight/2)/weight; };
    return {component(front.r,back.r),component(front.g,back.g),component(front.b,back.b),
        (weight+127)/255, weight==65025};
}
} // namespace bp::quick_css::surface
