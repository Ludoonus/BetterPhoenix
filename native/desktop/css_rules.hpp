// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// CSS Syntax 3 component values for the native compiler's supported subset.
// A delimiter is structural only outside strings, escapes and simple blocks.
// Unknown group rules are consumed whole. Never lift their children to :root.
namespace bp::quick_css::syntax {
inline std::string_view strip(std::string_view s) {
    const auto a=s.find_first_not_of(" \r\n\t\f");
    return a==s.npos ? std::string_view{} : s.substr(a,s.find_last_not_of(" \r\n\t\f")-a+1);
}
struct Statement {
    std::string text;
    unsigned line{};
    char end{};
    unsigned invalidLine{};
};

struct ParseError final : std::runtime_error {
    unsigned line;
    ParseError(unsigned position,const char* reason)
        :std::runtime_error("CSS line "+std::to_string(position)+". "+reason),line(position) {}
};

class Reader {
    std::string_view source;
    size_t pos=0;
    unsigned line=1;
    [[noreturn]] void error(const char* reason) const {
        throw ParseError(line,reason);
    }
    char take() {
        const char c=source[pos++];
        if (c=='\n' || c=='\f' || (c=='\r' && (pos==source.size() || source[pos]!='\n'))) ++line;
        return c;
    }
public:
    explicit Reader(std::string_view css):source(css) {}
    Statement next(bool imported=false) {
        Statement item;
        std::string stack;
        char quote=0;
        while (pos<source.size()) {
            const auto tokenLine=line;
            const char c=take();
            if (item.text.empty()) {
                if (c==' ' || c=='\n' || c=='\t' || c=='\r' || c=='\f') continue;
                item.line=line;
            }
            if (c=='\\') {
                if (pos==source.size()) error("Unfinished escape.");
                item.text+=c;
                item.text+=take();
                if (item.text.back()=='\r' && pos<source.size() && source[pos]=='\n') item.text+=take();
                continue;
            }
            if (quote) {
                if (c==quote) quote=0;
                else if (imported && (c=='\n' || c=='\r' || c=='\f') &&
                         stack=="]" && !item.text.empty() && item.text.front()!='@') {
                    // A raw newline terminates a bad CSS string. Discard the
                    // entire selector list at the next block boundary, never
                    // treating a later selector as part of the broken string.
                    if (!item.invalidLine) item.invalidLine=tokenLine;
                    quote=0;
                    stack.clear();
                }
            } else if (c=='/' && pos<source.size() && source[pos]=='*') {
                const auto end=source.find("*/",pos+1);
                if (end==source.npos) error("Unclosed comment.");
                while (pos<end+2) take();
                if (!item.text.empty()) item.text+=' ';
                continue;
            } else if (c=='"' || c=='\'') quote=c;
            else if (stack.empty() && (c=='{' || c=='}' || c==';')) {
                item.end=c;
                return item;
            } else if (c=='(' || c=='[' || c=='{') {
                if (stack.size()>=64) error("Too many nested CSS components.");
                stack+=c=='(' ? ')' : c=='[' ? ']' : '}';
            } else if (c==')' || c==']' || c=='}') {
                // A surplus closer at depth zero does not change the next
                // statement boundary. Discard the entire affected statement
                // in an imported sheet. Never guess a missing close token.
                if (imported && stack.empty() && c!='}') {
                    if (!item.invalidLine) item.invalidLine=tokenLine;
                } else {
                    if (stack.empty() || stack.back()!=c) error("Mismatched CSS delimiter.");
                    stack.pop_back();
                }
            }
            item.text+=c;
        }
        if (quote || !stack.empty() || !item.text.empty()) error("Incomplete CSS rule.");
        return item;
    }
    void skipBlock(bool imported=false) {
        unsigned depth=1;
        while (depth) {
            const auto part=next(imported);
            if (!part.end) error("Unclosed CSS block.");
            if (part.end=='{') {
                if (++depth>64) error("Too many nested CSS blocks.");
            } else if (part.end=='}') --depth;
        }
    }
};

// Split only outer commas, including when a sibling selector is unsupported.
template<class Visit> inline void selectors(std::string_view list,Visit visit) {
    unsigned depth=0;
    char quote=0;
    size_t begin=0;
    for (size_t i=0;i<list.size();++i) {
        const char c=list[i];
        if (c=='\\') { ++i; continue; }
        if (quote) { if (c==quote) quote=0; continue; }
        if (c=='\'' || c=='"') quote=c;
        else if (c=='(' || c=='[') ++depth;
        else if (c==')' || c==']') { if (!depth) return; --depth; }
        else if (!depth && c==',') {
            visit(strip(list.substr(begin,i-begin)));
            begin=i+1;
        }
    }
    visit(strip(list.substr(begin)));
}

// Project two elements only: html with the selected Discord theme classes, and
// its body child. Keep specificity separate from inheritance. A matched arm
// of :is() uses the highest specificity of the supported argument list.
struct Scope { unsigned root{}, body{}; };
inline bool modeClass(std::string_view s) {
    return s==".theme-dark" || s==".theme-light" || s==".theme-darker" || s==".theme-midnight" || s==".theme-amoled";
}
// Darker and Midnight are variants of the dark color scheme. The
// corresponding classes coexist on the plugin document root.
inline bool modeMatches(std::string_view name,std::string_view mode) {
    return name==mode || (name==".theme-dark" && (mode==".theme-darker" || mode==".theme-midnight")) ||
        (name==".theme-amoled" && mode==".theme-midnight");
}
inline bool excludesMode(std::string_view list,std::string_view mode) {
    bool accepted=true;
    selectors(list,[&](std::string_view arg) {
        if (arg==".custom-user-profile-theme" || arg==".custom-profile-theme" || arg==".custom-theme-background") return;
        if (!modeClass(arg) || modeMatches(arg,mode)) accepted=false;
    });
    return accepted;
}
// Theme authors gate the same document variables on the Windows layout,
// theme mode, or absence of a profile-only theme. Only these known global
// conditions can affect the native palette. Leave descendant rules, unknown
// classes and dynamic states to the normal selector engine.
inline unsigned documentScope(std::string_view s,std::string_view mode) {
    unsigned weight=1;
    if (s.starts_with("html")) { s.remove_prefix(4); ++weight; }
    while (!s.empty()) {
        if (weight>1602) return 0;
        if (s.starts_with(":root")) {
            s.remove_prefix(5);
        } else if (s.starts_with(":not(")) {
            const auto end=s.find(')');
            if (end==s.npos) return 0;
            const auto arg=strip(s.substr(5,end-5));
            if (!excludesMode(arg,mode)) return 0;
            s.remove_prefix(end+1);
        } else if (s.starts_with("[class")) {
            const auto end=s.find(']');
            if (end==s.npos) return 0;
            const auto test=strip(s.substr(6,end-6));
            const bool contains=test.starts_with("*=");
            if (!contains && !test.starts_with("~=")) return 0;
            auto value=strip(test.substr(2));
            if (value.size()>=2 && (value.front()=='\'' || value.front()=='"') && value.front()==value.back())
                value=value.substr(1,value.size()-2);
            // Only a complete theme class or its shared prefix is a known
            // root condition. Unrelated class fragments stay component-local.
            const bool active=value==mode.substr(1) ||
                (value=="theme-dark" && modeMatches(".theme-dark",mode)) ||
                (value=="theme-amoled" && modeMatches(".theme-amoled",mode));
            if (!(contains && value=="theme-") && !active) return 0;
            s.remove_prefix(end+1);
        } else if (s.front()=='.') {
            const auto end=s.find_first_of(".:[ \r\n\t\f",1);
            const auto name=s.substr(0,end);
            const bool layout=name==".visual-refresh" || name==".platform-win";
            if (!layout && !modeMatches(name,mode)) return 0;
            s.remove_prefix(name.size());
            // Some sheets put the appearance scope one level below the
            // refresh marker. Do not generalize this to arbitrary ancestors.
            if (layout && !s.empty() && s.find_first_of(" \r\n\t\f")==0) {
                s=strip(s);
                if (!s.starts_with(".theme-")) return 0;
            }
        } else return 0;
        weight+=100;
    }
    return weight==1 ? 0 : weight;
}
inline unsigned rootMatch(std::string_view s,std::string_view mode) {
    if (s.size()>1 && s.front()=='*' && (s[1]=='.' || s[1]==':' || s[1]=='[')) s.remove_prefix(1);
    if (const auto weight=documentScope(s,mode)) return weight;
    const bool where=s.starts_with(":where(");
    if ((!where && !s.starts_with(":is(")) || !s.ends_with(')')) return 0;
    s.remove_prefix(where?7:4);
    s.remove_suffix(1);
    unsigned highest=1;
    bool matched=false, valid=true;
    selectors(s,[&](std::string_view arm) {
        if (arm=="html") { matched=true; highest=std::max(highest,2u); }
        else if (arm==":root" || modeClass(arm)) {
            if (arm==":root" || modeMatches(arm,mode)) matched=true;
            highest=std::max(highest,101u);
        } else {
            // An ancestor branch contributes specificity, but cannot itself
            // match the document element.
            const auto sep=arm.find_first_of(" \r\n\t\f");
            if (sep==arm.npos || !modeClass(arm.substr(0,sep)) || !modeClass(strip(arm.substr(sep)))) valid=false;
            else highest=201;
        }
    });
    return valid && matched ? (where ? 1 : highest) : 0;
}

struct Query {
    std::string container, property, expected;
};
inline Query query(std::string_view rule) {
    if (!rule.starts_with("@container") || rule.size()>512) return {};
    rule=strip(rule.substr(10));
    const auto at=rule.find_first_of(" \n\r\t\f");
    if (at==rule.npos) return {};
    const std::string name(rule.substr(0,at));
    auto body=strip(rule.substr(at));
    if (!body.starts_with("style(") || !body.ends_with(')')) return {};
    body.remove_prefix(6); body.remove_suffix(1);
    const auto colon=body.find(':');
    if (colon==body.npos) return {};
    const auto property=strip(body.substr(0,colon)), value=strip(body.substr(colon+1));
    if (!property.starts_with("--") || value.empty() || value.find_first_of("()")!=value.npos) return {};
    return {name,std::string(property),std::string(value)};
}
} // namespace bp::quick_css::syntax
