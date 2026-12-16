// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "../css_color.hpp"

namespace bp::quick_css::surface {
// Project only complete, stable surface subjects. A hash identifies an
// individual CSS module for cascading but never determines its purpose.
enum class Element { rail, sidebar, chat, popover, chatContent, primaryButton, account, count };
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

inline std::optional<Match> match(std::string_view part, std::string_view mode) {
    if (part.empty() || part.size()>256) return {};
    unsigned rank=0;
    bool anchored=false;
    // A local card's descendants, states, pseudo-elements and other
    // contexts do not establish a client-wide color.
    while (!part.empty() && !part.starts_with('[')) {
        const auto end=part.find_first_of(" \t\r\n\f");
        if (end==part.npos) break;
        const auto prefix=part.substr(0,end);
        if (prefix=="#app-mount") {
            if (anchored) return {};
            anchored=true;
            rank+=10000;
        } else if (prefix=="body" && !anchored) rank+=1;
        else if (const auto n=syntax::rootMatch(prefix,mode); n && !anchored) rank+=n;
        else return {};
        part=syntax::strip(part.substr(end));
    }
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
    if (name=="panels") return Match{Element::account,subject,rank+100};
    if (name=="chat") return Match{Element::chat,subject,rank+100};
    if (name=="chatContent") return Match{Element::chatContent,subject,rank+100};
    if (name=="popout" || name=="popover") return Match{Element::popover,subject,rank+100};
    return {};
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
