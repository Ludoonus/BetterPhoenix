// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/panel_limits.hpp"
#include "../css_gradient.hpp"
#include "../css_filters.hpp"
#include "../css_font.hpp"
#include "panel_lengths.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>
#include <string_view>

namespace bp::quick_css::panel {
// Only emit selectors the panel matcher understands. Never turn a rejected
// part of a compound selector into a broader match.
struct SelectorReader {
    std::string_view text;
    unsigned parts{};
    // A selector that depends on an app-specific class or ID cannot
    // participate in the generic control fallback of a large theme.
    bool classBound{};
    bool nativeRole{},variant{};
    bool collecting{};

    // The native matcher maps CSS module classes to the corresponding
    // host role. An unavailable class anywhere in the selector still
    // excludes it from the fallback, including inside :not() or :has().
    bool control(std::string_view token,bool prefix) {
        const auto delimiter=token.find('_');
        if (delimiter==std::string_view::npos) return false;
        const auto suffix=token.substr(delimiter+1);
        if (prefix ? (!suffix.empty() && suffix!="_") : suffix.size()!=6) return false;
        static constexpr std::string_view roles[]={
            "bar","barFill","button","channel","checkbox","closeButton","connection","controlItem",
            "description","dialog","divider","field","fieldset","footer","grabber","header","heading",
            "hint","inner","input","item","loading","menu","modal","notice","panels","ping",
            "rtcConnectionStatus","selected","separator","slider","stack","subtitle","switch","tab",
            "tabs","title","voiceStatus"
        };
        const auto name=token.substr(0,delimiter);
        if (std::binary_search(std::begin(roles),std::end(roles),name)) return true;
        static constexpr std::string_view variants[]={
            "colorBrand","colorGreen","colorPrimary","colorRed","colorTransparent","colorWhite",
            "colorYellow","content","disabled","label","lookBlank","lookFilled",
            "lookLink","lookOutlined","option","scrollbarGutterStable","scrollerBase","searchBar","sizeIcon","sizeLarge",
            "sizeMedium","sizeSmall","sizeTiny","spinner","tabBar","thin"
        };
        if (!std::binary_search(std::begin(variants),std::end(variants),name)) return false;
        variant=true;
        return true;
    }

    bool eat(char c) {
        if (text.empty() || text.front()!=c) return false;
        text.remove_prefix(1);
        return true;
    }
    bool space() {
        const auto n=text.find_first_not_of(" \t\r\n\f");
        text.remove_prefix(std::min(n,text.size()));
        return n!=0;
    }
    std::string_view word() {
        const auto token=text.substr(0,text.find_first_not_of(names));
        text.remove_prefix(token.size());
        return token;
    }
    bool attribute() {
        space();
        const auto key=word();
        if (key.empty()) return false;
        const bool sensitive=key=="class" || key=="id";
        space();
        if (eat(']')) {
            if (sensitive) classBound=true;
            return true;
        }
        const bool prefix=key=="class" && (text.starts_with("^=") || text.starts_with("*="));
        if (text.find_first_of("*^$~|")==0) text.remove_prefix(1);
        if (!eat('=')) return false;
        space();
        std::string_view value;
        if (!text.empty() && (text.front()=='\'' || text.front()=='"')) {
            const char quote=text.front();
            text.remove_prefix(1);
            const auto end=text.find(quote);
            if (end==text.npos || text.substr(0,end).find_first_of("\\\r\n\f")!=text.npos) return false;
            value=text.substr(0,end);
            text.remove_prefix(end+1);
        } else {
            value=word();
            if (value.empty()) return false;
        }
        if (sensitive) {
            if (collecting && prefix && control(value,true)) nativeRole=true;
            else classBound=true;
        }
        if (space() && (eat('i') || eat('I') || eat('s') || eat('S'))) space();
        return eat(']');
    }
    // Keep in sync with the worker's An+B grammar. Reject the entire
    // branch on invalid input, including unsupported "of <selector>" lists.
    bool nth() {
        if (!eat('(')) return false;
        space();
        const auto digits=[&] {
            const auto start=text.size();
            while (!text.empty() && text.front()>='0' && text.front()<='9') text.remove_prefix(1);
            return start-text.size();
        };
        if (text.find_first_of("oOeE")==0) {
            const auto token=phoenix_theme::LowerAscii(std::string(word()));
            if (token!="odd" && token!="even") return false;
        } else {
            if (!eat('+')) eat('-');
            const auto count=digits();
            if (count>6) return false;
            if (eat('n') || eat('N')) {
                space();
                if (eat('+') || eat('-')) {
                    space();
                    const auto offset=digits();
                    if (!offset || offset>6) return false;
                }
            } else if (!count) return false;
        }
        space();
        return eat(')');
    }
    bool chain(unsigned depth, bool insideHas=false) {
        if (depth>6) return false;
        for (;;) {
            bool first=true;
            while (!text.empty() && text.find_first_of(" \t\r\n\f>+~,)")!=0) {
                if (++parts>32) return false;
                if (eat('[')) {
                    if (!attribute()) return false;
                } else if (eat(':')) {
                    const auto name=word();
                    const bool relative=name=="has";
                    if (relative || name=="is" || name=="where" || name=="not") {
                        if ((relative && insideHas) || !eat('(')) return false;
                        do {
                            space();
                            if (relative && (eat('>') || eat('+') || eat('~'))) space();
                            if (!chain(depth+1,insideHas || relative)) return false;
                        } while (eat(','));
                        if (!eat(')')) return false;
                    } else if (name=="nth-child" || name=="nth-last-child" ||
                               name=="nth-of-type" || name=="nth-last-of-type") {
                        if (!nth()) return false;
                    } else if (name!="first-of-type" && name!="last-of-type" && name!="only-of-type" &&
                               name!="root" && name!="empty" && name!="hover" && name!="active" && name!="disabled" && name!="enabled" && name!="checked" && name!="focus" &&
                               name!="focus-visible" && name!="focus-within" && name!="first-child" &&
                               name!="last-child" && name!="only-child") return false;
                } else if (text.front()=='.' || text.front()=='#') {
                    const bool id=text.front()=='#';
                    text.remove_prefix(1);
                    const auto token=word();
                    if (token.empty()) return false;
                    // The worker already exposes this styling root and publishes
                    // the platform and current theme classes on the document.
                    // Keep their complete selectors in the optional role group.
                    if (collecting && (id ? token=="app-mount" :
                        token=="visual-refresh" || token=="platform-win" || token=="theme-amoled"))
                        nativeRole=variant=true;
                    else if (id) classBound=true;
                    else if (token!="theme-dark" && token!="theme-light" && token!="theme-darker" &&
                             token!="theme-midnight") {
                        if (collecting && control(token,false)) nativeRole=true;
                        else classBound=true;
                    }
                } else if (!first || (!eat('*') && word().empty())) return false;
                first=false;
            }
            if (first) return false;
            space();
            if (text.empty() || text.front()==',' || text.front()==')') return true;
            if (eat('>') || eat('+') || eat('~')) space();
        }
    }
};
inline bool selector(std::string_view s,bool genericOnly=false,bool* nativeRole=nullptr,bool* variant=nullptr) {
    SelectorReader reader{s};
    reader.collecting=nativeRole!=nullptr;
    if (s.size()>512 || !reader.chain(0) || !reader.text.empty() || (genericOnly && reader.classBound)) return false;
    if (nativeRole) *nativeRole=reader.nativeRole;
    if (variant) *variant=reader.variant;
    return true;
}

// Pseudo-elements are terminal stylesheet targets. Never broaden DOM
// queries or navigation selectors to include the generated boxes.
inline bool styleSelector(std::string_view s,bool genericOnly=false,bool* nativeRole=nullptr,bool* variant=nullptr) {
    if (variant) *variant=false;
    if (nativeRole) *nativeRole=false;
    if (s.size()>512) return false;
    const auto origin=[&](std::string_view subject) {
        if (subject.empty()) return true;
        if (std::string_view(" \t\r\n\f>+~").find(subject.back())!=subject.npos)
            return selector(std::string(subject)+"*",genericOnly,nativeRole,variant);
        return selector(subject,genericOnly,nativeRole,variant);
    };
    for (std::string_view suffix : {"::placeholder","::-webkit-input-placeholder","::-moz-placeholder",
                                    "::before","::after",":before",":after"}) {
        if (s.ends_with(suffix)) return origin(s.substr(0,s.size()-suffix.size()));
    }
    if (const auto at=s.rfind("::-webkit-scrollbar"); at!=s.npos) {
        auto part=s.substr(at+std::string_view("::-webkit-scrollbar").size());
        if (part.ends_with(":vertical")) part.remove_suffix(9);
        else if (part.ends_with(":horizontal")) part.remove_suffix(11);
        if (part.empty() || part=="-thumb" || part=="-track" || part=="-track-piece" || part=="-corner")
            return origin(s.substr(0,at));
    }
    return selector(s,genericOnly,nativeRole,variant);
}

inline bool length(std::string_view v) {
    double n{};
    const auto end=v.data()+v.size();
    const auto parsed=std::from_chars(v.data(),end,n);
    if (parsed.ec!=std::errc{} || !std::isfinite(n) || std::abs(n)>4096) return false;
    const std::string_view unit(parsed.ptr,end);
    return unit=="px" || unit=="em" || unit=="rem" || unit=="%" || (unit.empty() && !n);
}

// Only a complete inline raster can be forwarded from imported CSS.
// Blob identifiers are private to an individual worker. External wallpaper
// references continue through the existing approval and import path.
inline bool inlineRaster(std::string_view raw) {
    if (raw.size()>16384 || !raw.starts_with("url(") || !raw.ends_with(')')) return false;
    auto url=bp::css::trimToken(raw.substr(4,raw.size()-5));
    if (url.size()>=2 && (url.front()=='"' || url.front()=='\'') && url.back()==url.front())
        url=url.substr(1,url.size()-2);
    if (!url.starts_with("data:image/")) return false;
    url.remove_prefix(11);
    const auto pos=url.find(";base64,");
    if (pos==url.npos) return false;
    const auto kind=url.substr(0,pos);
    if (kind!="png" && kind!="jpeg" && kind!="gif" && kind!="webp" && kind!="bmp") return false;
    url.remove_prefix(pos+8);
    if (url.empty() || url.size()%4) return false;
    for (int i=0;i<2 && url.ends_with('=');++i) url.remove_suffix(1);
    return url.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/")==url.npos;
}

inline bool backgroundSize(const std::string& text) {
    if (text=="cover" || text=="contain") return true;
    std::istringstream in(text);
    std::string token;
    unsigned count=0;
    while (in>>token) {
        if (++count>2 || (token!="auto" && (token.starts_with('-') || !length(token)))) return false;
    }
    return count>0;
}

inline bool backgroundRepeat(const std::string& text) {
    if (text=="repeat-x" || text=="repeat-y") return true;
    std::istringstream in(text);
    std::string token;
    unsigned count=0;
    while (in>>token) if (++count>2 || (token!="repeat" && token!="no-repeat")) return false;
    return count>0;
}

// A single keyword or length, an axis pair, or two edge-offset pairs.
// Three values belong to background-position, not object-position.
inline bool objectPosition(const std::string& text,bool background=false) {
    std::istringstream input(text);
    std::string a,b,c,d,extra;
    const auto x=[](const std::string& t){ return t=="left" || t=="right"; };
    const auto y=[](const std::string& t){ return t=="top" || t=="bottom"; };
    if (!(input>>a)) return false;
    if (!(input>>b)) return x(a) || y(a) || a=="center" || length(a);
    if (!(input>>c))
        return ((x(a) || a=="center" || length(a)) && (y(b) || b=="center" || length(b))) ||
            ((y(a) || a=="center") && (x(b) || b=="center"));
    if (!(input>>d)) {
        if (!background) return false;
        const auto edge=[&](const std::string& first,const std::string& other) {
            return (x(first) && (y(other) || other=="center")) ||
                (y(first) && (x(other) || other=="center"));
        };
        return (length(b) && edge(a,c)) || (length(c) && edge(b,a));
    }
    return !(input>>extra) && length(b) && length(d) &&
        ((x(a) && y(c)) || (y(a) && x(c)));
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

inline std::string value(const std::string& key,const std::string& text,unsigned depth=0);
// Keep safe unexpanded channel formulas for the per-element cascade. Check
// the grammar with typed placeholders, then parse the actual values again
// in the renderer once custom properties have been resolved.
inline bool formula(std::string_view text, unsigned depth) {
    if (depth>12 || text.size()>512) return false;
    std::string check;
    size_t from=0;
    for (unsigned count=0;;++count) {
        const auto open=text.find("var(",from);
        if (open==text.npos) { check+=text.substr(from); break; }
        if (count>=16) return false;
        check+=text.substr(from,open-from);
        const auto nameEnd=text.find_first_of(",)",open+4);
        if (nameEnd==text.npos || !variable(bp::css::trimToken(text.substr(open+4,nameEnd-open-4)))) return false;
        const auto before=bp::css::trimToken(check);
        const bool source=before.size()>=4 && phoenix_theme::LowerAscii(std::string(before.substr(before.size()-4)))=="from";
        size_t close=nameEnd;
        if (text[close]==',') {
            unsigned level=0;
            for (++close;close<text.size();++close) {
                if (text[close]=='(') ++level;
                else if (text[close]==')') {
                    if (!level) break;
                    --level;
                }
            }
            if (close==text.size()) return false;
            const auto fallback=bp::css::trimToken(text.substr(nameEnd+1,close-nameEnd-1));
            if (source ? value("color",std::string(fallback),depth+1).empty() : !channels(fallback,depth+1))
                return false;
        }
        check+=source ? "#123456" : "1";
        from=close+1;
    }
    return bp::css::parse(check).has_value();
}

inline std::string color(const std::string& v,unsigned depth=0) {
    if (const auto parsed=bp::css::parse(v)) return parsed->hex();
    if (!v.ends_with(')') || v.find("var(")==v.npos) return {};
    // Preserve the original spelling of custom properties for element-local
    // substitution. Reject the entire mix if either stop isn't a color.
    if (const auto mix=bp::css::readMix(v)) {
        if (value("color",std::string(mix->first),depth+1).empty() ||
            value("color",std::string(mix->second),depth+1).empty()) return {};
        return v;
    }
    const auto open=v.find('(');
    const auto fn=phoenix_theme::LowerAscii(v.substr(0,open));
    if (fn!="rgb" && fn!="rgba" && fn!="hsl" && fn!="hsla" && fn!="oklab" && fn!="oklch") return {};
    const auto args=bp::css::trimToken(std::string_view(v).substr(open+1,v.size()-open-2));
    const auto keywords=phoenix_theme::LowerAscii(std::string(args));
    if (keywords.starts_with("from") || keywords.find("calc(")!=keywords.npos) return formula(v,depth) ? v : "";
    return channels(args) ? v : "";
}

inline bool decimal(std::string_view text, double maximum) {
    if (text.empty() || text.find_first_not_of("0123456789.")!=text.npos || text.back()=='.') return false;
    double value{};
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,value);
    return parsed.ec==std::errc{} && parsed.ptr==end && value<=maximum;
}

// Syntax accepted by panel_flex.inc. The numeric limits also apply to
// longhands, before any stylesheet enters a worker.
inline bool flexValue(const std::string& text) {
    if (text=="initial" || text=="auto" || text=="none") return true;
    std::istringstream input(text);
    std::string part;
    if (!(input>>part)) return false;
    for (int n=0;n<2 && decimal(part,1000);++n)
        if (!(input>>part)) return true;
    return (part=="auto" || (!part.starts_with('-') && length(part))) && !(input>>part);
}

// The renderer accepts a single level of repeat() with at most 32
// expanded tracks. Named lines and arbitrary functions stay unsupported.
inline bool panelGrid(std::string_view list,bool repeat=true,unsigned* size=nullptr) {
    const auto trim=[](std::string_view v) {
        constexpr auto blank=" \n\r\t\f";
        const auto start=v.find_first_not_of(blank);
        return start==v.npos ? std::string_view{} : v.substr(start,v.find_last_not_of(blank)-start+1);
    };
    const auto unit=[](std::string_view v) {
        return v=="0" || (!v.empty() && v.front()>='0' && v.front()<='9' &&
            v.find_first_not_of("0123456789.%pxrem")==v.npos && length(v) &&
            (v.ends_with("px") || v.ends_with('%') || v.ends_with("em")));
    };
    const auto fraction=[](std::string_view v) {
        if (!v.ends_with("fr") || v.starts_with('.')) return false;
        v.remove_suffix(2);
        double value{};
        return decimal(v,1000) && std::from_chars(v.data(),v.data()+v.size(),value).ec==std::errc{} && value>=.001;
    };
    unsigned count=0;
    for (list=trim(list);!list.empty();list=trim(list)) {
        unsigned level=0;
        size_t stop=0;
        for (;stop<list.size();++stop) {
            const char c=list[stop];
            if (c=='(' && ++level>2) return false;
            if (c==')') { if (!level) return false; --level; }
            if (!level && std::string_view(" \n\r\t\f").find(c)!=list.npos) break;
        }
        if (level || !stop) return false;
        const auto part=list.substr(0,stop);
        list.remove_prefix(stop);
        if (part.starts_with("repeat(") && part.ends_with(')') && repeat) {
            const auto body=part.substr(7,part.size()-8);
            const auto comma=body.find(',');
            if (comma==body.npos) return false;
            const auto n=trim(body.substr(0,comma)), group=trim(body.substr(comma+1));
            unsigned nested=0;
            if (!panelGrid(group,false,&nested)) return false;
            if (n=="auto-fit" || n=="auto-fill") {
                if (count || !trim(list).empty() || nested!=1 || !group.starts_with("minmax(")) return false;
                const auto min=trim(group.substr(7,group.find(',')-7));
                return min.find_first_of("123456789")!=min.npos;
            }
            if (n.empty()) return false;
            unsigned times{};
            const auto last=n.data()+n.size();
            const auto result=std::from_chars(n.data(),last,times);
            if (result.ec!=std::errc{} || result.ptr!=last || !times || times>32) return false;
            count+=times*nested;
        } else {
            if (part.starts_with("minmax(") && part.ends_with(')')) {
                const auto body=part.substr(7,part.size()-8);
                const auto comma=body.find(',');
                if (comma==body.npos || !unit(trim(body.substr(0,comma))) ||
                    !fraction(trim(body.substr(comma+1)))) return false;
            } else if (!unit(part) && !fraction(part) && part!="min-content" &&
                part!="max-content" && part!="auto") return false;
            ++count;
        }
        if (count>32) return false;
    }
    if (size) *size=count;
    return count>0;
}

inline bool ratio(std::string_view text, double maximum) {
    return text.ends_with('%') ? decimal(text.substr(0,text.size()-1),maximum*100) : decimal(text,maximum);
}

// Mirror the bounded numeric subset in panel_motion.inc. Reject the whole
// declaration if a list entry would be silently widened to another property.
// Translate within a plugin surface. The renderer resolves percentages
// against the element's own box after it finishes flex or grid layout.
inline bool translation(std::string_view text) {
    if (text=="none") return true;
    const auto open=text.find('(');
    if (open==text.npos || !text.ends_with(')')) return false;
    const auto name=phoenix_theme::LowerAscii(std::string(text.substr(0,open)));
    if (name!="translate" && name!="translatex" && name!="translatey") return false;
    const auto args=text.substr(open+1,text.size()-open-2);
    const auto comma=args.find(',');
    const auto coordinate=[](std::string_view input) {
        std::string_view token=bp::css::trimToken(input);
        if (token.starts_with('+')) {
            token.remove_prefix(1);
            if (token.starts_with('-')) return false;
        }
        // The JS length parser accepts plain decimals only.
        const auto unit=token.find_first_not_of("-.0123456789");
        return !token.empty() && length(token) &&
            (unit==token.npos || token.substr(unit)=="px" || token.substr(unit)=="rem" ||
             token.substr(unit)=="em" || token.substr(unit)=="%");
    };
    if (!coordinate(args.substr(0,comma))) return false;
    return comma==args.npos || (name=="translate" && coordinate(args.substr(comma+1)));
}

inline bool transition(const std::string& key, std::string_view text) {
    if (text=="none") return key=="transition" || key=="transition-property";
    for (unsigned i=0; i<16; ++i) {
        const auto comma=text.find(',');
        std::istringstream list{std::string(text.substr(0,comma))};
        bool property=false, easing=false;
        unsigned times=0;
        std::string word;
        while (list>>word) {
            if (word=="height" || word=="opacity" || word=="filter" || word=="all" || word=="transform" ||
                word=="background" || word=="background-color" || word=="color" || word=="fill" || word=="stroke") {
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

// Panel custom properties resolve in the original element's scope. Validate
// variables now, then parse the computed image again in the native renderer.
inline bool imageValue(const std::string& text,unsigned depth) {
    if (text=="none") return true;
    if (text.find("var(")==text.npos) return bp::css::gradient(text).has_value();
    return bp::css::readGradient(text,[&](std::string_view token) -> std::optional<bp::css::Color> {
        if (value("color",std::string(token),depth+1).empty()) return {};
        return bp::css::Color{};
    },[](std::string_view token,bool radial) {
        if (!token.starts_with("var(") || !token.ends_with(')')) return false;
        const auto arguments=token.substr(4,token.size()-5);
        const auto comma=arguments.find(',');
        if (comma==arguments.npos || !variable(bp::css::trimToken(arguments.substr(0,comma)))) return false;
        const auto fallback=bp::css::trimToken(arguments.substr(comma+1));
        bp::css::Gradient direction;
        if (radial) return bp::css::radialShape(fallback,direction.radial.emplace());
        return bp::css::gradientDirection(fallback,direction);
    }).has_value();
}

// Split at top-level whitespace. A color function or a var() fallback
// may itself contain spaces and commas. No CSS tokens are evaluated here.
inline bool borderValue(std::string_view key,std::string_view input,unsigned depth) {
    if (input.empty() || input.size()>512 || depth>12) return false;
    std::string_view property=key;
    bool side=false;
    const bool axis=property.starts_with("border-inline") || property.starts_with("border-block");
    if (axis) {
        property.remove_prefix(property.starts_with("border-inline") ? 13 : 12);
        if (property.starts_with("-start") || property.starts_with("-end")) {
            property.remove_prefix(property.starts_with("-start") ? 6 : 4);
            side=true;
        }
    }
    if (axis && !property.empty() && !property.starts_with('-')) return false;
    for (const auto edge:{"border-top","border-right","border-bottom","border-left"}) {
        const auto prefix=std::string_view(edge);
        if (!property.starts_with(prefix)) continue;
        property.remove_prefix(prefix.size());
        side=true;
        break;
    }
    const bool outline=property.starts_with("outline");
    if (outline) {
        property.remove_prefix(7);
        side=true; // One outline, never four independent sides.
    } else if (!side && !axis) {
        if (!property.starts_with("border")) return false;
        property.remove_prefix(6);
    }
    const bool group=property.empty();
    if (!group && property!="-width" && property!="-style" && property!="-color") return false;
    unsigned count=0,seen=0;
    while (!input.empty()) {
        if (++count>(group ? 3u : side ? 1u : axis ? 2u : 4u)) return false;
        const auto before=input;
        auto token=bp::css::originToken(input);
        if (token.empty()) {
            token=before;
            input={};
        }
        if (token.starts_with("var(") && token.ends_with(')')) {
            const auto body=token.substr(4,token.size()-5);
            const auto comma=body.find(',');
            if (!variable(bp::css::trimToken(body.substr(0,comma)))) return false;
            if (comma!=body.npos && !borderValue(key,bp::css::trimToken(body.substr(comma+1)),depth+1))
                return false;
            continue;
        }
        unsigned kind{};
        const auto word=phoenix_theme::LowerAscii(std::string(token));
        if (word=="none" || (!outline && word=="hidden") || word=="solid") kind=1;
        else if (word=="thin" || word=="medium" || word=="thick" ||
            (!word.starts_with('-') && !word.ends_with('%') && length(word))) kind=2;
        else if (word=="currentcolor" || !color(std::string(token),depth+1).empty()) kind=4;
        else return false;
        if (group) {
            if (seen & kind) return false;
            seen|=kind;
        } else if ((property=="-style" && kind!=1) || (property=="-width" && kind!=2) ||
                   (property=="-color" && kind!=4)) return false;
    }
    return count!=0;
}


// A shadow list can also come from a custom property. Keep var() calls
// until the worker knows the element, its inherited ink and font size.
// Check nested fallbacks here and check the resolved list again at paint.
inline bool shadowValue(std::string_view input,unsigned depth,bool fragment=false,bool text=false) {
    if (input.empty() || input.size()>512 || depth>12) return false;
    if (phoenix_theme::LowerAscii(std::string(input))=="none") return true;
    std::array<std::string_view,4> layers{};
    const auto count=bp::css::splitArguments(input,layers);
    if (!count) return false;
    for (size_t i=0;i<count;++i) {
        auto layer=layers[i];
        if (layer.empty()) return false;
        unsigned lengths=0,tokens=0;
        bool inset=false,ink=false,ended=false,dynamic=false;
        while (!layer.empty()) {
            if (++tokens>6) return false;
            auto part=bp::css::originToken(layer);
            if (part.empty()) { part=layer; layer={}; }
            if (part.starts_with("var(") && part.ends_with(')')) {
                const auto arg=part.substr(4,part.size()-5);
                const auto comma=arg.find(',');
                if (!variable(bp::css::trimToken(arg.substr(0,comma)))) return false;
                if (comma!=arg.npos && !shadowValue(bp::css::trimToken(arg.substr(comma+1)),depth+1,true,text))
                    return false;
                dynamic=true;
                continue;
            }
            const auto lower=phoenix_theme::LowerAscii(std::string(part));
            if (lower=="inset") {
                if (text || inset) return false;
                inset=true;
            } else if (lower=="currentcolor" || !color(std::string(part),depth+1).empty()) {
                if (ink) return false;
                ink=true;
            } else {
                if (ended || ++lengths>(text ? 3u : 4u)) return false;
                std::string_view number=lower;
                if (number.starts_with('+')) number.remove_prefix(1);
                if (number.empty() || number.starts_with('+') || (lower[0]=='+' && number[0]=='-')) return false;
                double n{};
                const auto end=number.data()+number.size();
                const auto parsed=std::from_chars(number.data(),end,n,std::chars_format::fixed);
                if (parsed.ec!=std::errc{} || !std::isfinite(n) || std::abs(n)>4096 ||
                    parsed.ptr==number.data() || parsed.ptr[-1]=='.') return false;
                const std::string_view unit(parsed.ptr,end);
                if (unit!="px" && unit!="em" && unit!="rem" && unit!="vw" && unit!="vh" &&
                    unit!="vmin" && unit!="vmax" && (!unit.empty() || n!=0)) return false;
                if (lengths==3 && !dynamic && !fragment && (n<0 || (unit=="px" && n>(text ? 32 : 128)))) return false;
                continue;
            }
            ended=lengths!=0;
        }
        if (!fragment && !dynamic && lengths<2) return false;
    }
    return true;
}

// Only plain CSS strings and labels on the originating plugin element.
// The worker decodes escapes as text. No URL, counter or HTML evaluation.
inline bool generatedContent(std::string_view text) {
    if (text=="none" || text=="normal") return true;
    unsigned parts=0;
    const auto space=[&] {
        const size_t first=text.find_first_not_of(" \t\r\n\f");
        text=first==text.npos ? std::string_view{} : text.substr(first);
    };
    space();
    while (!text.empty()) {
        if (++parts>16) return false;
        if (text.starts_with("attr(")) {
            const auto end=text.find(')');
            if (end==text.npos || end>85) return false;
            const auto key=phoenix_theme::TrimAscii(std::string(text.substr(5,end-5)));
            if (key!="title" && key!="aria-label" && !(key.starts_with("data-") && key.size()>5 &&
                key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==key.npos))
                return false;
            text.remove_prefix(end+1);
        } else {
            const char quote=text.front();
            if (quote!='\'' && quote!='"') return false;
            size_t end=1;
            for (;end<text.size() && text[end]!=quote;++end) {
                if (text[end]=='\r' || text[end]=='\n' || text[end]=='\f') return false;
                if (text[end]=='\\' && ++end==text.size()) return false;
            }
            if (end==text.size()) return false;
            text.remove_prefix(end+1);
        }
        space();
    }
    return parts!=0;
}

// Only a top-level slash separates the horizontal and vertical radii.
// Division inside calc() stays part of its original length expression.
inline bool artworkFilter(const std::string& text) {
    if (text.find("var(")==text.npos) return background_css::imageFilters(text).has_value();
    // Validate placeholders before export and the actual list after resolving
    // custom properties at the element. No external resources are accepted.
    std::string sample;
    std::string_view s=text;
    unsigned count=0,depth=0;
    while (!s.empty()) {
        if (s.starts_with("var(")) {
            if (++count>16) return false;
            s.remove_prefix(4);
            const auto end=s.find_first_of(",)");
            if (end==s.npos || !variable(bp::css::trimToken(s.substr(0,end)))) return false;
            s.remove_prefix(end);
            if (s.front()==',') {
                const auto begin=s;
                unsigned nested=0;
                while (!s.empty()) {
                    if (s.front()=='(') ++nested;
                    if (s.front()==')') {
                        if (!nested) break;
                        --nested;
                    }
                    s.remove_prefix(1);
                }
                if (s.empty()) return false;
                auto fallback=bp::css::trimToken(begin.substr(1,begin.size()-s.size()-1));
                if (fallback.empty() || fallback.find("var(")!=fallback.npos) return false;
                sample+=fallback;
            } else sample+=depth ? "0" : "brightness(1)";
            s.remove_prefix(1);
            continue;
        }
        if (s.front()=='(') ++depth;
        if (s.front()==')') { if (!depth) return false; --depth; }
        sample+=s.front();
        s.remove_prefix(1);
    }
    return !depth && background_css::imageFilters(sample).has_value();
}

inline bool cornerLengths(std::string_view text) {
    unsigned depth=0;
    for (size_t i=0;i<text.size();++i) {
        if (text[i]=='(') ++depth;
        else if (text[i]==')') {
            if (!depth) return false;
            --depth;
        } else if (!depth && text[i]=='/') {
            const auto x=phoenix_theme::TrimAscii(std::string(text.substr(0,i)));
            const auto y=phoenix_theme::TrimAscii(std::string(text.substr(i+1)));
            return LengthReader(x).list(4,false) && LengthReader(y).list(4,false);
        }
    }
    return !depth && LengthReader(text).list(4,false);
}

// One background layer. Keep slashes inside functions intact, including
// data URLs, and preserve the original declaration for per-element var().
inline bool backgroundLayer(std::string_view s,unsigned depth) {
    if (s.empty() || s.size()>16384 || depth>12) return false;
    enum class Group { other,position,size,repeat };
    Group last=Group::other;
    bool slash=false,image=false,tint=false;
    std::string position,size,repeat;
    unsigned count=0;
    while (!s.empty()) {
        if (++count>12) return false;
        if (s.front()=='/') {
            if (slash || last!=Group::position) return false;
            slash=true;
            last=Group::size;
            s.remove_prefix(1);
            bp::css::space(s);
            continue;
        }
        unsigned nesting=0;
        size_t n=0;
        for (;n<s.size();++n) {
            if (!nesting && std::string_view(" \t\r\n\f/").find(s[n])!=s.npos) break;
            if (s[n]=='(' && ++nesting>24) return false;
            if (s[n]==')') {
                if (!nesting) return false;
                --nesting;
            }
        }
        if (nesting || !n) return false;
        const std::string word(s.substr(0,n));
        s.remove_prefix(n);
        bp::css::space(s);
        const bool raster=inlineRaster(word);
        if (!raster && word.size()>512) return false;
        const bool var=word.starts_with("var(");
        if (var && value("--background-part",word,depth+1).empty()) return false;
        if (raster || imageValue(word,depth)) {
            if (image) return false;
            image=true;
        } else if (backgroundRepeat(word)) {
            if (!repeat.empty() && last!=Group::repeat) return false;
            if (!repeat.empty()) repeat+=' ';
            repeat+=word;
            last=Group::repeat;
            continue;
        } else if (slash && last==Group::size && (var || backgroundSize(word))) {
            if (!size.empty()) size+=' ';
            size+=var ? "auto" : word;
            last=Group::size;
            continue;
        } else if (!slash && objectPosition(word)) {
            if (!position.empty() && last!=Group::position) return false;
            if (!position.empty()) position+=' ';
            position+=word;
            last=Group::position;
            continue;
        } else if (!var) {
            if (tint || (phoenix_theme::LowerAscii(word)!="currentcolor" && color(word,depth).empty())) return false;
            tint=true;
        } else if (!slash && s.starts_with('/') && position.empty()) {
            position="center";
            last=Group::position;
            continue;
        }
        last=Group::other;
    }
    return count>1 && (position.empty() || objectPosition(position,true)) &&
        (!slash || backgroundSize(size)) && (repeat.empty() || backgroundRepeat(repeat));
}

inline std::string value(const std::string& key,const std::string& text,unsigned depth) {
    if (text.empty() && variable(key)) return " ";
    if (text.empty() || depth>12) return {};
    // Keep inherited variables under the ordinary declaration budget.
    // A direct image has a larger allowance and needs no var() expansion.
    if ((key=="background-image" || key=="background" || (text.size()<=512 && variable(key))) &&
        inlineRaster(text)) return text;
    if (key=="background" && text.find_first_of(" /\t\r\n\f")!=text.npos && backgroundLayer(text,depth))
        return text;
    if (text.size()>512) return {};
    if ((key=="background-color" || key=="background") && phoenix_theme::LowerAscii(text)=="currentcolor")
        return "currentcolor";
    // Only solid local paint is accepted. SVG references would require a
    // separate resource scope and must never reach the panel as URLs.
    const bool vectorInk=key=="fill" || key=="stroke";
    const bool vectorMetric=key=="stroke-width" || key=="fill-opacity" || key=="stroke-opacity";
    if (vectorInk) {
        const auto word=phoenix_theme::LowerAscii(text);
        if (word=="none" || word=="currentcolor") return word;
    }
    if (key=="stroke-linecap") return text=="butt" || text=="round" || text=="square" ? text : "";
    if (key=="stroke-linejoin") return text=="miter" || text=="round" || text=="bevel" ? text : "";
    if (key=="fill-rule") return text=="nonzero" || text=="evenodd" ? text : "";
    if (key=="display") return text=="block" || text=="inline-block" || text=="inline" ||
        text=="flex" || text=="inline-flex" || text=="grid" || text=="inline-grid" || text=="none" ? text : "";
    // Horizontal writing mode. Keep logical keys in the stylesheet so
    // each panel element can resolve them using its own inherited direction.
    if (key=="direction") return text=="ltr" || text=="rtl" || text=="inherit" ? text : "";
    if (key=="inset" || key=="inset-inline" || key=="inset-block")
        return LengthReader(text).list(key=="inset" ? 4 : 2,true,false,true) ? text : "";
    if (key=="inset-inline-start" || key=="inset-inline-end" ||
        key=="inset-block-start" || key=="inset-block-end")
        return LengthReader(text).list(1,true,false,true) ? text : "";
    if (key=="inline-size" || key=="block-size" || key=="min-inline-size" ||
        key=="min-block-size" || key=="max-inline-size" || key=="max-block-size")
        return (text=="auto" && (key=="inline-size" || key=="block-size")) ||
            LengthReader(text).list(1,false) ? text : "";
    if (key=="flex-direction") return text=="row" || text=="column" ||
        text=="row-reverse" || text=="column-reverse" ? text : "";
    if (key=="flex-wrap") return text=="wrap" || text=="nowrap" ? text : "";
    if (key=="flex") return flexValue(text) ? text : "";
    if (key=="flex-grow" || key=="flex-shrink") return decimal(text,1000) ? text : "";
    if (key=="grid-template-columns") return panelGrid(text) ? text : "";
    if (key=="align-self" || key=="align-items" || key=="align-content" || key=="justify-content") {
        if (text=="center" || text=="start" || text=="flex-start" || text=="end" || text=="flex-end") return text;
        if (key=="align-self" && text=="auto") return text;
        if (key!="justify-content" && text=="stretch") return text;
        return (key=="justify-content" || key=="align-content") &&
            (text=="space-between" || text=="space-evenly" || text=="space-around") ? text : "";
    }
    if (key=="flex-basis" || key=="min-width" || key=="max-width" || key=="min-height" ||
        key=="max-height" || key=="row-gap" || key=="column-gap")
        return (key=="flex-basis" && text=="auto") || LengthReader(text).list(1,false) ? text : "";
    if (key=="gap" || key=="margin-inline" || key=="margin-block" ||
        key=="padding-inline" || key=="padding-block")
        return LengthReader(text).list(2,key.starts_with("margin"),false,key.starts_with("margin")) ? text : "";
    if ((key=="background-size" || key=="background-position" || key=="background-repeat") &&
        text.starts_with("var(") && text.ends_with(')')) {
        const auto body=std::string_view(text).substr(4,text.size()-5);
        const auto comma=body.find(',');
        return variable(bp::css::trimToken(body.substr(0,comma))) && (comma==body.npos ||
            !value(key,std::string(bp::css::trimToken(body.substr(comma+1))),depth+1).empty()) ? text : "";
    }
    if (key=="object-position" || key=="background-position")
        return objectPosition(text,key=="background-position") ? text : "";
    if (key=="background-repeat") return backgroundRepeat(text) ? text : "";
    if (key=="background-size") return backgroundSize(text) ? text : "";
    if (key=="object-fit") return text=="fill" || text=="cover" || text=="contain" ||
        text=="none" || text=="scale-down" ? text : "";
    if (key=="text-align") return text=="center" || text=="right" || text=="left" ||
        text=="start" || text=="end" ? text : "";
    if (key=="text-transform") return text=="uppercase" || text=="lowercase" ||
        text=="capitalize" || text=="none" ? text : "";
    if (key=="text-wrap" || key=="text-wrap-mode") return text=="wrap" || text=="nowrap" ? text : "";
    if (key=="white-space")
        return text=="normal" || text=="nowrap" || text=="pre" || text=="pre-wrap" ||
            text=="pre-line" || text=="break-spaces" ? text : "";
    if (key=="font-family") return bp::css::fonts::Families{}.read(text,true) ? text : "";
    if (key=="font-style") return text=="normal" || text=="italic" || text=="oblique" ? text : "";
    if (key=="box-shadow" || key=="text-shadow")
        return shadowValue(text,depth,false,key=="text-shadow") ? text : "";
    if (key=="border-radius") return cornerLengths(text) ? text : "";
    if (key=="border-top-left-radius" || key=="border-top-right-radius" ||
        key=="border-bottom-left-radius" || key=="border-bottom-right-radius" ||
        key=="border-start-start-radius" || key=="border-start-end-radius" ||
        key=="border-end-start-radius" || key=="border-end-end-radius")
        return LengthReader(text).list(2,false) ? text : "";
    if (key=="text-overflow") return text=="ellipsis" || text=="clip" ? text : "";
    if (key=="letter-spacing" && (text=="normal" || text=="inherit" || text=="unset")) return text;
    if (key=="outline-offset" || key=="letter-spacing")
        return text.find('%')==text.npos && LengthReader(text).list() ? text : "";
    if (key.starts_with("border") || key.starts_with("outline"))
        return borderValue(key,text,depth) ? text : "";
    if (key=="top" || key=="right" || key=="bottom" || key=="left")
        return (text=="auto" || LengthReader(text).list()) ? text : "";
    if (key=="position") return text=="relative" || text=="absolute" || text=="static" ? text : "";
    if (key=="overflow" || key=="overflow-x" || key=="overflow-y" ||
        key=="overscroll-behavior" || key=="overscroll-behavior-y") {
        const bool chain=key.starts_with("overscroll");
        const auto allowed=[chain](const std::string& token) {
            if (token=="auto") return true;
            return chain ? token=="contain" || token=="none" :
                token=="visible" || token=="hidden" || token=="clip" || token=="scroll" || token=="overlay";
        };
        std::istringstream words(phoenix_theme::LowerAscii(text));
        std::string first,second,extra;
        if (!(words>>first) || !allowed(first)) return {};
        if (!(words>>second)) return first;
        if ((key!="overflow" && key!="overscroll-behavior") || !allowed(second) || (words>>extra)) return {};
        return first+" "+second;
    }
    if (key=="scrollbar-width") return text=="thin" || text=="auto" || text=="none" ? text : "";
    if (key=="background-clip")
        return text=="border-box" || text=="padding-box" || text=="content-box" ? text : "";
    if (key=="scrollbar-color") {
        if (text=="auto") return text;
        std::string_view rest=text;
        const auto thumb=bp::css::originToken(rest);
        if (thumb.empty() || rest.empty()) return {};
        const auto a=value("color",std::string(thumb),depth+1);
        const auto b=value("color",std::string(rest),depth+1);
        return a.empty() || b.empty() ? std::string{} : a+" "+b;
    }
    if (key=="visibility") return text=="hidden" || text=="visible" ? text : "";
    if (key=="pointer-events") return text=="none" || text=="auto" ? text : "";
    if (key=="box-sizing") return text=="border-box" || text=="content-box" ? text : "";
    if (key=="cursor") return text=="auto" || text=="default" || text=="pointer" ? text : "";
    if (key=="order" || key=="z-index") {
        if (key=="z-index" && text=="auto") return text;
        int n{};
        const auto end=text.data()+text.size();
        const auto begin=text.data()+(text.size()>1 && text[0]=='+' && text[1]>='0' && text[1]<='9');
        const auto result=std::from_chars(begin,end,n);
        return result.ec==std::errc{} && result.ptr==end && n>=-32768 && n<=32767 ? text : "";
    }
    if (key=="line-height") return text=="normal" || decimal(text,16) ||
        LengthReader(text).list(1,false) ? text : "";
    if (key=="opacity") return ratio(text,1) ? text : "";
    if (key=="text-decoration") return text=="none" || text=="underline" ? text : "";
    if (key=="filter") return artworkFilter(text) ? text : "";
    if (key=="animation" || key=="animation-name" || key=="animation-duration" ||
            key=="animation-delay" || key=="animation-direction" || key=="animation-fill-mode" ||
            key=="animation-iteration-count" || key=="animation-play-state" || key=="animation-timing-function") {
        // The worker resolves inherited custom properties and consumes at most
        // eight animations. Do not forward functions that can load resources.
        if (std::count(text.begin(),text.end(),',')>=8 ||
            text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_., \t\n\r()")!=text.npos)
            return {};
        for (size_t i=0;(i=text.find('(',i))!=text.npos;++i)
            if (i<3 || text.compare(i-3,3,"var")!=0) return {};
        return text;
    }
    if (key=="transform") return translation(text) ? text : "";
    if (key=="transition" || key.starts_with("transition-")) return transition(key,text) ? text : "";
    const bool custom=variable(key);
    const bool content=key=="content";
    if (content && generatedContent(text)) return text;
    const bool ink=vectorInk || key=="color" || key=="background" || key=="background-color";
    const bool spacing=key=="margin" || key=="padding";
    const bool edge=(key.starts_with("padding-") || key.starts_with("margin-")) &&
        (key.ends_with("-left") || key.ends_with("-right") || key.ends_with("-top") || key.ends_with("-bottom")) &&
        key.find('-',key.find('-')+1)==key.npos;
    const bool logical=key=="margin-block-start" || key=="margin-block-end" ||
        key=="margin-inline-start" || key=="margin-inline-end" ||
        key=="padding-block-start" || key=="padding-block-end" ||
        key=="padding-inline-start" || key=="padding-inline-end";
    const bool size=spacing || edge || logical || key=="width" || key=="height" || key=="font-size";
    const bool image=key=="background-image";
    if (!custom && !content && !ink && !vectorMetric && !image && !size && key!="font-weight") return {};
    if (size) return LengthReader(text).list(spacing ? 4 : 1,key.starts_with("margin"),false,key.starts_with("margin")) ? text : "";
    if (custom && (channels(text) || backgroundSize(text) || backgroundRepeat(text) ||
                   objectPosition(text,true))) return text;
    if (custom && text.find('(')!=text.npos && !text.starts_with("var(") && artworkFilter(text)) return text;
    if (custom && (key.find("font")!=key.npos || text.find_first_of(",\"'")!=text.npos) &&
        bp::css::fonts::Families{}.read(text,true)) return text;
    if (text.starts_with("var(") && text.ends_with(')')) {
        const auto body=text.substr(4,text.size()-5);
        const auto comma=body.find(',');
        const auto name=phoenix_theme::TrimAscii(body.substr(0,comma));
        if (!variable(name)) return {};
        if (comma==body.npos) return "var("+name+")";
        const auto fallback=value(key,phoenix_theme::TrimAscii(body.substr(comma+1)),depth+1);
        return fallback.empty() ? std::string{} : "var("+name+","+fallback+")";
    }
    if (content) return {};
    if (vectorMetric) {
        auto token=std::string_view(text);
        if (key!="stroke-width") return ratio(token,1) ? text : "";
        if (token.ends_with("px")) token.remove_suffix(2);
        return decimal(token,128) ? text : "";
    }
    if ((custom || image || key=="background") && imageValue(text,depth)) return text;
    if (image) return {};
    bp::css::Gradient direction;
    if (custom && (bp::css::gradientDirection(text,direction) ||
                   bp::css::radialShape(text,direction.radial.emplace()))) return text;
    if (custom || ink) {
        const auto normalized=color(text,depth);
        if (!normalized.empty() || ink) return normalized;
        if (borderValue("border",text,depth) || shadowValue(text,depth)) return text;
    }
    if (key=="font-weight")
        return text=="bold" || text=="normal" ||
            (text.size()==3 && text[0]>='1' && text[0]<='9' && text.substr(1)=="00") ? text : "";
    return custom && (LengthReader(text).list(1,true,true) || cornerLengths(text)) ? text : "";
}
} // namespace bp::quick_css::panel
