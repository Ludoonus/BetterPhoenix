// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string>
#include <string_view>

namespace bp::css_media {
enum class Scheme { unsupported, both, dark, light };

// Parse the same small grammar for @media and @import. Unknown queries
// stay unsupported so they never trigger downloads or apply unconditionally.
inline Scheme parse(std::string_view input) {
    if (input.size()>512) return Scheme::unsupported;
    std::string normalized;
    for (char c : input) {
        if (c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\f') {
            if (!normalized.empty() && normalized.back()!=' ') normalized+=' ';
        } else normalized+=c>='A' && c<='Z' ? static_cast<char>(c-'A'+'a') : c;
    }
    if (normalized.ends_with(' ')) normalized.pop_back();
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

inline std::string_view open(Scheme scheme) {
    if (scheme==Scheme::dark) return "@media (prefers-color-scheme: dark) {\n";
    if (scheme==Scheme::light) return "@media (prefers-color-scheme: light) {\n";
    return {};
}
inline std::string_view close(Scheme scheme) { return open(scheme).empty() ? "" : "\n}\n"; }
}
