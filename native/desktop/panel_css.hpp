// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/panel_limits.hpp"
#include "../css_color.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>
#include <string_view>

namespace bp::quick_css::panel {
inline constexpr std::string_view names = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
inline bool variable(std::string_view s) {
    return s.starts_with("--") && s.size()>2 && s.find_first_not_of(names)==s.npos;
}

// Only emit selectors the panel matcher understands. Never turn a rejected
// part of a compound selector into a broader match.
inline bool selector(std::string_view s) {
    if (s.empty() || s.size()>512) return false;
    bool needPart=true, afterSpace=false;
    unsigned parts=0;
    while (!s.empty()) {
        const auto c=s.front();
        if (c==' ' || c=='\t' || c=='\r' || c=='\n') {
            afterSpace=true;
        } else if (c=='>') {
            if (needPart) return false;
            needPart=true;
        } else {
            if (++parts>32) return false;
            const bool first=needPart || afterSpace;
            afterSpace=needPart=false;
            if (c=='*') {
                if (!first) return false;
            } else if (c=='[') {
                const auto close=s.find(']');
                if (close==s.npos) return false;
                auto test=s.substr(1,close-1);
                const auto op=test.find_first_not_of(names);
                if (!op || op==test.npos) return false;
                test.remove_prefix(op);
                if (test.starts_with("*=")) test.remove_prefix(2);
                else if (test.starts_with('=')) test.remove_prefix(1);
                else return false;
                if (test.size()>=2 && (test.front()=='"' || test.front()=='\'') && test.back()==test.front())
                    test=test.substr(1,test.size()-2);
                if (test.empty() || test.find_first_not_of(names)!=test.npos) return false;
                s.remove_prefix(close);
            } else {
                const bool prefix=c=='#' || c=='.' || c==':';
                if (!prefix && !first) return false;
                if (prefix) s.remove_prefix(1);
                const auto word=s.substr(0,s.find_first_not_of(names));
                if (word.empty()) return false;
                if (c==':' && word!="root" && word!="hover" && word!="focus" &&
                    word!="focus-visible" && word!="focus-within") return false;
                s.remove_prefix(word.size());
                continue;
            }
        }
        s.remove_prefix(1);
    }
    return !needPart;
}

inline bool length(std::string_view v) {
    double n{};
    const auto end=v.data()+v.size();
    const auto parsed=std::from_chars(v.data(),end,n);
    if (parsed.ec!=std::errc{} || !std::isfinite(n) || std::abs(n)>4096) return false;
    const std::string_view unit(parsed.ptr,end);
    return unit=="px" || unit=="em" || unit=="rem" || unit=="%" || (unit.empty() && !n);
}

// Validate only numeric channel tokens and var() references here. Channel
// count, units and alpha are checked again after per-element substitution.
inline bool channels(std::string_view s, unsigned depth=0) {
    if (depth>12) return false;
    bp::css::space(s);
    for (unsigned count=0;count<4;++count) {
        if (s.starts_with("var(")) {
            s.remove_prefix(4);
            const auto stop=s.find_first_of(",)");
            if (stop==s.npos || !variable(phoenix_theme::TrimAscii(std::string(s.substr(0,stop))))) return false;
            s.remove_prefix(stop);
            if (s.front()==',') {
                s.remove_prefix(1);
                unsigned level=0;
                size_t i=0;
                for (;i<s.size();++i) {
                    if (s[i]=='(') ++level;
                    if (s[i]==')') {
                        if (!level) break;
                        --level;
                    }
                }
                if (i==s.size() || !channels(s.substr(0,i),depth+1)) return false;
                s.remove_prefix(i);
            }
            s.remove_prefix(1);
        } else {
            bp::css::Channel number;
            if (!bp::css::channel(s,number)) return false;
        }
        const bool separated=bp::css::space(s);
        if (s.empty()) return true;
        if (s.front()==',' || s.front()=='/') {
            s.remove_prefix(1);
            bp::css::space(s);
        } else if (!separated) return false;
    }
    return false;
}

inline std::string color(const std::string& v) {
    if (const auto parsed=bp::css::parse(v)) return parsed->hex();
    if (!v.ends_with(')') || v.find("var(")==v.npos) return {};
    const auto open=v.find('(');
    const auto fn=phoenix_theme::LowerAscii(v.substr(0,open));
    if (fn!="rgb" && fn!="rgba" && fn!="hsl" && fn!="hsla" && fn!="oklab" && fn!="oklch") return {};
    return channels(std::string_view(v).substr(open+1,v.size()-open-2)) ? v : "";
}

inline bool decimal(std::string_view text, double maximum) {
    if (text.empty() || text.find_first_not_of("0123456789.")!=text.npos || text.back()=='.') return false;
    double value{};
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,value);
    return parsed.ec==std::errc{} && parsed.ptr==end && value<=maximum;
}

inline bool ratio(std::string_view text, double maximum) {
    return text.ends_with('%') ? decimal(text.substr(0,text.size()-1),maximum*100) : decimal(text,maximum);
}

// Mirror the bounded numeric subset in panel_motion.inc. Reject the whole
// declaration if a list entry would be silently widened to another property.
inline bool transition(const std::string& key, std::string_view text) {
    if (text=="none") return key=="transition" || key=="transition-property";
    for (unsigned i=0; i<16; ++i) {
        const auto comma=text.find(',');
        std::istringstream list{std::string(text.substr(0,comma))};
        bool property=false, easing=false;
        unsigned times=0;
        std::string word;
        while (list>>word) {
            if (word=="height" || word=="opacity" || word=="filter" || word=="all") {
                if (property || (key!="transition" && key!="transition-property")) return false;
                property=true;
            } else if (word=="linear" || word=="ease" || word=="ease-in" || word=="ease-out" || word=="ease-in-out") {
                if (easing || (key!="transition" && key!="transition-timing-function")) return false;
                easing=true;
            } else {
                if (key!="transition" && key!="transition-duration" && key!="transition-delay") return false;
                std::string_view time(word);
                if (time.starts_with('-') && (key=="transition-delay" || times==1)) time.remove_prefix(1);
                const bool ms=time.ends_with("ms");
                if (!time.ends_with('s') || !decimal(time.substr(0,time.size()-(ms?2:1)),ms?10000:10)) return false;
                if (++times>(key=="transition"?2u:1u)) return false;
            }
        }
        if (!property && !easing && !times) return false;
        if (comma==text.npos) return true;
        text.remove_prefix(comma+1);
    }
    return false;
}

inline std::string value(const std::string& key,const std::string& text,unsigned depth=0) {
    if (text.empty() || text.size()>512 || depth>12) return {};
    if (key=="opacity") return ratio(text,1) ? text : "";
    if (key=="text-decoration") return text=="none" || text=="underline" ? text : "";
    if (key=="filter") {
        if (text=="none") return text;
        return text.starts_with("brightness(") && text.ends_with(')') &&
            ratio(std::string_view(text).substr(11,text.size()-12),8) ? text : "";
    }
    if (key=="transition" || key.starts_with("transition-")) return transition(key,text) ? text : "";
    const bool custom=variable(key);
    const bool ink=key=="color" || key=="background" || key=="background-color";
    const bool spacing=key=="margin" || key=="padding";
    const bool edge=(key.starts_with("padding-") || key.starts_with("margin-")) &&
        (key.ends_with("-left") || key.ends_with("-right") || key.ends_with("-top") || key.ends_with("-bottom")) &&
        key.find('-',key.find('-')+1)==key.npos;
    const bool size=spacing || edge || key=="width" || key=="height" || key=="font-size" ||
        key=="gap" || key=="border-radius";
    if (!custom && !ink && !size && key!="font-weight") return {};
    if (custom && channels(text)) return text;
    if (text.starts_with("var(") && text.ends_with(')')) {
        const auto body=text.substr(4,text.size()-5);
        const auto comma=body.find(',');
        const auto name=phoenix_theme::TrimAscii(body.substr(0,comma));
        if (!variable(name)) return {};
        if (comma==body.npos) return "var("+name+")";
        const auto fallback=value(key,phoenix_theme::TrimAscii(body.substr(comma+1)),depth+1);
        return fallback.empty() ? std::string{} : "var("+name+","+fallback+")";
    }
    if (custom || ink) {
        const auto normalized=color(text);
        if (!normalized.empty() || ink) return normalized;
    }
    if (key=="font-weight")
        return text.size()==3 && text[0]>='1' && text[0]<='9' && text.substr(1)=="00" ? text : "";
    if (spacing) {
        std::istringstream list(text);
        std::string item;
        unsigned count=0;
        while (list>>item) if (++count>4 || !length(item)) return {};
        return count ? text : "";
    }
    return length(text) ? text : "";
}
} // namespace bp::quick_css::panel
