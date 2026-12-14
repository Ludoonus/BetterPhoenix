// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <string_view>

namespace bp::css::fonts {
// Both Quick CSS and plugin-authored inline styles use this grammar. Only
// local family names, generic families and bounded var() lists are allowed.
struct Families {
    struct Name { std::string_view text; bool quoted; };
    std::array<Name,12> names{};
    size_t count{};

    bool read(std::string_view text,bool variables=false) {
        count=0;
        size_t remaining=names.size();
        return text.size()<=512 && sequence(text,variables,0,remaining) && text.empty();
    }
private:
    static constexpr std::string_view spaces=" \t\r\n\f";
    static void skip(std::string_view& text) {
        text.remove_prefix(std::min(text.size(),text.find_first_not_of(spaces)));
    }
    static bool identifier(unsigned char c) {
        return c>=0x80 || (c>='A' && c<='Z') || (c>='a' && c<='z') ||
            (c>='0' && c<='9') || c=='_' || c=='-';
    }
    bool sequence(std::string_view& text,bool variables,unsigned depth,size_t& remaining) {
        if (depth>8) return false;
        for (;;) {
            skip(text);
            if (text.empty() || !remaining) return false;
            --remaining;
            if (variables && text.starts_with("var(")) {
                text.remove_prefix(4);
                skip(text);
                if (!text.starts_with("--")) return false;
                size_t n=2;
                while (n<text.size() && identifier(static_cast<unsigned char>(text[n]))) ++n;
                if (n==2) return false;
                text.remove_prefix(n);
                skip(text);
                if (text.starts_with(',')) {
                    text.remove_prefix(1);
                    if (!sequence(text,variables,depth+1,remaining)) return false;
                }
                if (!text.starts_with(')')) return false;
                text.remove_prefix(1);
            } else if (text.front()=='\'' || text.front()=='"') {
                const char quote=text.front();
                text.remove_prefix(1);
                const auto end=text.find(quote);
                if (end==text.npos || end>128) return false;
                const auto name=text.substr(0,end);
                for (unsigned char c:name) if (!identifier(c) && c!=' ' && c!='.' && c!='&' && c!=',') return false;
                names[count++]={name,true};
                text.remove_prefix(end+1);
            } else {
                size_t n=0, end=0;
                bool first=true;
                while (n<text.size() && text[n]!=',' && text[n]!=')') {
                    const auto c=static_cast<unsigned char>(text[n++]);
                    if (spaces.find(char(c))!=text.npos) { first=true; continue; }
                    if (!identifier(c) || (first && c>='0' && c<='9')) return false;
                    first=false;
                    end=n;
                }
                if (!end || end>128) return false;
                names[count++]={text.substr(0,end),false};
                text.remove_prefix(n);
            }
            skip(text);
            if (text.empty() || text.starts_with(')')) return true;
            if (!text.starts_with(',')) return false;
            text.remove_prefix(1);
        }
    }
};
} // namespace bp::css::fonts
