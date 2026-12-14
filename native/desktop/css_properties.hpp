// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "../../vendor/phoenix-themes/src/theme_css.hpp"
#include <optional>

// Only the literal-keyword part of @property is used for named style queries.
// Other grammars stay visible as gaps, without executing the contents as rules.
namespace bp::quick_css::syntax {
struct KeywordProperty {
    std::vector<std::string> choices;
    std::string initial;
    bool inherits{};

    bool accepts(std::string_view value) const {
        return std::find(choices.begin(),choices.end(),value)!=choices.end();
    }
};

inline bool literalKeyword(std::string_view word) {
    if (word.empty() || word.size()>64) return false;
    constexpr std::string_view letters="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    if (word.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789-")!=word.npos) return false;
    const auto first=word.starts_with('-') ? 1u : 0u;
    if (word.size()<=first || letters.find(word[first])==letters.npos) return false;
    const auto lower=phoenix_theme::LowerAscii(std::string(word));
    return lower!="initial" && lower!="inherit" && lower!="unset" && lower!="revert" &&
           lower!="revert-layer" && lower!="default";
}

inline std::optional<KeywordProperty> readProperty(Reader& reader,unsigned line) {
    std::string grammar,inheritance,initial;
    bool invalid=false;
    for (;;) {
        const auto item=reader.next();
        if (!item.end) throw ParseError(line,"Unclosed @property rule.");
        if (item.end=='{') {
            invalid=true;
            reader.skipBlock();
            continue;
        }
        const auto text=strip(item.text);
        if (!text.empty()) {
            const auto colon=text.find(':');
            if (colon==text.npos) invalid=true;
            else {
                const auto key=phoenix_theme::LowerAscii(std::string(strip(text.substr(0,colon))));
                const auto value=strip(text.substr(colon+1));
                if (key=="syntax") grammar=value;
                if (key=="inherits") inheritance=phoenix_theme::LowerAscii(std::string(value));
                if (key=="initial-value") initial=value;
            }
        }
        if (item.end=='}') break;
    }
    if (invalid || (inheritance!="true" && inheritance!="false") || grammar.size()<3 || grammar.size()>512 ||
        (grammar.front()!='"' && grammar.front()!='\'') || grammar.back()!=grammar.front()) return {};
    KeywordProperty result;
    auto rest=std::string_view(grammar).substr(1,grammar.size()-2);
    for (;;) {
        const auto end=rest.find('|');
        const auto word=strip(rest.substr(0,end));
        if (result.choices.size()==16 || !literalKeyword(word)) return {};
        result.choices.emplace_back(word);
        if (end==rest.npos) break;
        rest.remove_prefix(end+1);
    }
    if (!result.accepts(initial)) return {};
    result.initial=std::move(initial);
    result.inherits=inheritance=="true";
    return result;
}
} // namespace bp::quick_css::syntax
