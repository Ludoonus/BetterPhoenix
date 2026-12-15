// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string>
#include <string_view>

namespace bp::css_media {
enum class Scheme { unsupported, both, dark, light };

// Parse the same small grammar for @media and @import. Unknown queries
// stay unsupported so they never trigger downloads or apply unconditionally.
inline std::string normalize(std::string_view input) {
    if (input.size()>512) return {};
    std::string normalized;
    for (char c : input) {
        if (c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\f') {
            if (!normalized.empty() && normalized.back()!=' ') normalized+=' ';
        } else normalized+=c>='A' && c<='Z' ? static_cast<char>(c-'A'+'a') : c;
    }
    if (normalized.ends_with(' ')) normalized.pop_back();
    return normalized;
}

inline Scheme parse(std::string_view input) {
    const auto normalized=normalize(input);
    std::string_view text(normalized);
    if (text.starts_with("only ")) {
        text.remove_prefix(5);
        if (!text.starts_with("screen") && !text.starts_with("all")) return Scheme::unsupported;
    }
    if (text=="screen" || text=="all") return Scheme::both;
    for (std::string_view prefix : {"screen and ", "all and "})
        if (text.starts_with(prefix)) { text.remove_prefix(prefix.size()); break; }
    const auto take=[&](std::string_view token) {
        if (!text.starts_with(token)) return false;
        text.remove_prefix(token.size());
        if (text.starts_with(' ')) text.remove_prefix(1);
        return true;
    };
    if (!take("(") || !take("prefers-color-scheme") || !take(":")) return Scheme::unsupported;
    if (text=="dark)" || text=="dark )") return Scheme::dark;
    if (text=="light)" || text=="light )") return Scheme::light;
    return Scheme::unsupported;
}

// Conditions forwarded to a plugin panel remain conditional. They never
// authorize an import, select a wallpaper, or change the desktop palette.
inline bool panelFeature(std::string_view token) {
    if (token.size()<3 || token.front()!='(' || token.back()!=')') return false;
    token.remove_prefix(1);
    token.remove_suffix(1);
    const auto trim=[](std::string_view s) {
        if (s.starts_with(' ')) s.remove_prefix(1);
        if (s.ends_with(' ')) s.remove_suffix(1);
        return s;
    };
    token=trim(token);
    const auto split=token.find_first_of(":<>=");
    if (split==token.npos) return token=="prefers-reduced-motion";
    auto key=trim(token.substr(0,split));
    auto value=token.substr(split);
    const bool colon=value.starts_with(':');
    value.remove_prefix(value.starts_with("<=") || value.starts_with(">=") ? 2 : 1);
    value=trim(value);
    if (colon && key=="prefers-reduced-motion") return value=="reduce" || value=="no-preference";
    if (colon && key=="prefers-color-scheme") return value=="dark" || value=="light";
    if (colon && key=="orientation") return value=="landscape" || value=="portrait";
    if (colon && (key.starts_with("min-") || key.starts_with("max-"))) key.remove_prefix(4);
    if (key!="width" && key!="height") return false;
    if (value=="0") return true;
    if (value.ends_with("rem")) value.remove_suffix(3);
    else if (value.ends_with("em") || value.ends_with("px")) value.remove_suffix(2);
    else return false;
    return !value.empty() && value.size()<=16 && !value.ends_with('.') &&
        value.find_first_not_of(".0123456789")==value.npos && value.find('.')==value.rfind('.');
}

inline std::string panelCondition(std::string_view input) {
    const auto normalized=normalize(input);
    std::string_view branches=normalized;
    while (!branches.empty()) {
        const auto comma=branches.find(',');
        auto text=branches.substr(0,comma);
        if (text.starts_with(' ')) text.remove_prefix(1);
        if (text.ends_with(' ')) text.remove_suffix(1);
        if (text.starts_with("not ")) text.remove_prefix(4);
        else if (text.starts_with("only ")) {
            text.remove_prefix(5);
            if (!text.starts_with("screen ") && !text.starts_with("all ")) return {};
        }
        for (std::string_view prefix:{"screen and ","all and "})
            if (text.starts_with(prefix)) { text.remove_prefix(prefix.size()); break; }
        for (;;) {
            const auto next=text.find(" and ");
            if (!panelFeature(text.substr(0,next))) return {};
            if (next==text.npos) break;
            text.remove_prefix(next+5);
        }
        if (comma==branches.npos) break;
        branches.remove_prefix(comma+1);
        if (branches.empty()) return {};
    }
    return normalized;
}

inline std::string_view open(Scheme scheme) {
    if (scheme==Scheme::dark) return "@media (prefers-color-scheme: dark) {\n";
    if (scheme==Scheme::light) return "@media (prefers-color-scheme: light) {\n";
    return {};
}
inline std::string_view close(Scheme scheme) { return open(scheme).empty() ? "" : "\n}\n"; }
}
