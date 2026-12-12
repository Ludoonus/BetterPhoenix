// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "panel_css.hpp"
#include "../../vendor/phoenix-themes/src/theme_css.hpp"
#include <map>
#include <optional>
#include <sstream>

// Global colors and plugin styles have separate targets. Neither loads remote resources.
namespace bp::quick_css {
struct Result {
    Theme theme;
    unsigned mapped = 0, skipped = 0;
    std::string firstGap;
    std::string panelCss;
    unsigned panelSelectors = 0;
    bool panelLimited = false;
};
struct Declaration {
    std::string value;
    unsigned line = 0;
    bool important = false;
    mutable bool consumed = false;
};
using Variables = std::map<std::string, Declaration>;
inline std::string trim(const std::string& value) { return phoenix_theme::TrimAscii(value); }

// Resolve references inside functions as well as standalone var() values.
// Account for total substitutions across siblings to cap repeated expansion.
inline std::string resolve(const std::string& value, const Variables& vars) {
    unsigned substitutions=0;
    const auto expand=[&](auto&& self, const std::string& input, unsigned depth) -> std::string {
        if (depth>24) throw std::runtime_error("Circular or deeply nested CSS variables.");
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
            if (auto it=vars.find(key);it!=vars.end()) {
                it->second.consumed=true;
                out+=self(self,it->second.value,depth+1);
            } else if (comma!=body.npos) out+=self(self,trim(body.substr(comma+1)),depth+1);
            else throw std::runtime_error("Missing CSS variable "+key);
            if (out.size()>2048) throw std::runtime_error("CSS color expansion is too long.");
            pos=close+1;
        }
        return out;
    };
    return expand(expand,value,0);
}

enum class Target { desktop, paletteOnly, linkedPreview };
inline Result compile(const Theme& base, std::string source, Target target=Target::desktop) {
    Result result{base, 0, 0, {}, {}, 0, false};
    if (source.size() > 512 * 1024 || source.find('\0') != std::string::npos)
        throw std::runtime_error("Use a UTF-8 CSS file up to 512 KiB.");
    if (source.rfind("\xef\xbb\xbf", 0) == 0) source.erase(0, 3);
    (void)wide(source); // Reject invalid UTF-8 even in comments and skipped selectors.
    Variables vars;
    auto gap = [&](unsigned line, const std::string& name) {
        ++result.skipped;
        if (result.firstGap.empty()) result.firstGap = "Line " + std::to_string(line) + " skipped " + name.substr(0, 60);
    };
    unsigned line = 1, start = 1;
    auto fail = [&](const std::string& reason) {
        throw std::runtime_error("CSS line " + std::to_string(start) + ". " + reason);
    };
    int depth = 0, parens = 0;
    char quote = 0;
    std::string token;
    bool active = false, skippedImport = false;
    std::string selectors, properties;
    unsigned selectorCount=0;
    std::set<std::string> forwarded;
    auto beginRule = [&] {
        const auto raw=trim(token);
        active=raw==":root" || raw=="html";
        selectors.clear();
        properties.clear();
        selectorCount=0;
        if (target==Target::paletteOnly) {
            if (!active) gap(start,raw);
            else selectors=raw;
            return;
        }
        std::istringstream list(raw);
        std::string part;
        if (raw.empty() || raw.back()==',') fail("Missing selector.");
        while (std::getline(list,part,',')) {
            part=trim(part);
            if (part.empty()) fail("Missing selector.");
            if (!panel::selector(part)) { gap(start,raw); selectors.clear(); return; }
            if (!selectors.empty()) selectors+=',';
            selectors+=part=="html" ? ":root" : part;
            ++selectorCount;
        }
    };
    // Oversized Discord stylesheets often contain hundreds of selectors that
    // have no corresponding plugin node. Keep the entire root cascade or fail.
    // Never send a truncated prefix of the selector list to a worker.
    unsigned roots=0;
    std::string rootCss;
    auto endRule = [&] {
        if (properties.empty()) return;
        const auto rule=selectors+"{"+properties+"}\n";
        if (active) {
            if (++roots>128 || rootCss.size()+rule.size()>maxPanelCssBytes)
                fail("Use up to 128 root rules and 32 KiB of compiled root styles.");
            rootCss+=rule;
        }
        if (result.panelLimited || result.panelSelectors+selectorCount>128 || result.panelCss.size()+rule.size()>maxPanelCssBytes) {
            result.panelLimited=true;
            return;
        }
        result.panelSelectors+=selectorCount;
        result.panelCss+=rule;
    };
    auto declaration = [&] {
        auto text = trim(token);
        if (text.empty()) return;
        const auto colon = text.find(':');
        if (colon == std::string::npos) fail("Expected a property and value.");
        auto key = trim(text.substr(0, colon));
        auto value = trim(text.substr(colon + 1));
        if (key.empty() || value.empty()) fail("Missing property or value.");
        constexpr size_t importantLength = 10;
        const bool important = value.size() >= importantLength &&
            phoenix_theme::LowerAscii(value.substr(value.size() - importantLength)) == "!important";
        if (important) value = trim(value.substr(0, value.size() - importantLength));
        if (value.empty()) fail("Missing value before !important.");
        if (!key.starts_with("--")) key=phoenix_theme::LowerAscii(key);
        const auto normalized=target!=Target::paletteOnly ? panel::value(key,value) : std::string{};
        if (!normalized.empty()) {
            properties+=key+":"+normalized+(important ? "!important;" : ";");
            if (active) forwarded.insert(key);
        } else if (!active || !key.starts_with("--")) {
            gap(start,key);
        }
        if (!active || !key.starts_with("--")) return;
        const auto prior = vars.find(key);
        if (prior == vars.end() || important || !prior->second.important) vars[key] = {value, start, important};
    };
    for (size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];
        if (c == '\n') ++line;
        if (quote) {
            token += c;
            if (c == '\\' && i + 1 < source.size()) token += source[++i];
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == '/' && i + 1 < source.size() && source[i + 1] == '*') {
            const auto end = source.find("*/", i + 2);
            if (end == std::string::npos) fail("Unclosed comment.");
            for (; i < end; ++i) if (source[i] == '\n') ++line;
            ++i;
            if (!token.empty()) token += ' ';
            continue;
        }
        if (token.empty()) {
            if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
            start = line;
        }
        if (c == '"' || c == '\'') quote = c;
        if (c == '(') ++parens;
        if (c == ')' && --parens < 0) fail("Unexpected closing parenthesis.");
        if (quote || parens || (c != '{' && c != '}' && c != ';')) { token += c; continue; }
        if (c == '{') {
            if (depth == 0) beginRule();
            else if (depth==1 && !selectors.empty()) gap(start,trim(token));
            ++depth;
        } else {
            if (depth==1 && !selectors.empty()) {
                declaration();
                if (c=='}') endRule();
            }
            if (depth == 0 && !token.empty()) {
                if (token.front() != '@') fail("Expected a CSS rule.");
                const auto rule=phoenix_theme::LowerAscii(trim(token));
                const auto name=rule.substr(0,rule.find_first_of(" \t\r\n\'\""));
                if (name=="@import") {
                    skippedImport=true;
                    gap(start,"@import (use a local CSS file without conditions)");
                } else if (rule!="@charset \"utf-8\"" && rule!="@charset \'utf-8\'") gap(start,name);
            }
            if (c == '}' && --depth < 0) fail("Unexpected closing brace.");
        }
        token.clear();
    }
    if (quote || depth || parens || !trim(token).empty()) fail("Incomplete CSS rule.");
    if (result.panelLimited) {
        if (!roots) fail("Use up to 128 plugin selectors and 32 KiB of compiled plugin styles.");
        result.panelCss=std::move(rootCss);
        result.panelSelectors=roots;
        gap(1,"plugin selector limit");
    }
    const std::initializer_list<const char*> aliases[] = {
        {"--bg-tertiary","--background-tertiary","--bg-base-tertiary","--guildlist-bg","--bg-rail"},
        {"--bg-secondary","--background-secondary","--bg-base-secondary","--sidebar-bg","--bg-sidebar","--sidebar"},
        {"--bg-primary","--background-primary","--bg-base-primary","--chat-bg","--bg-chat","--background"},
        {"--bg-elevated","--background-floating","--popover-bg","--background-elevated"},
        {"--accent-color","--brand-experiment","--brand-500","--accent-1","--accent","--main-color"},
        {"--ui-border-color","--background-modifier-accent","--border-subtle","--border-color","--divider"},
        {"--text-normal","--text-primary","--header-primary","--foreground"},
        {"--text-muted","--text-secondary","--header-secondary","--muted"}
    };
    for (size_t slot = 0; slot < std::size(aliases); ++slot) {
        for (const auto* key : aliases[slot]) {
            const auto it = vars.find(key);
            if (it == vars.end()) continue;
            // A generic variable can be a channel list or a translucent overlay.
            // Only claim it as a palette alias if it resolves to an opaque color.
            const bool optional=std::string_view(key)=="--main-color";
            start = it->second.line;
            std::string value;
            try { value=resolve(it->second.value,vars); }
            catch (const std::runtime_error& e) {
                if (optional) continue;
                fail(e.what());
            }
            const auto color=bp::css::parse(value);
            if (!color || !color->opaque) {
                if (optional || (color && std::string_view(key)=="--foreground")) continue;
                fail(std::string(key) + " needs an opaque color (hex, RGB, HSL, OKLab or OKLCH).");
            }
            it->second.consumed = true;
            result.theme.colors[slot] = RGB(color->r,color->g,color->b);
            ++result.mapped;
            break;
        }
    }
    for (const auto& [key, variable] : vars)
        if (!variable.consumed && !forwarded.contains(key)) gap(variable.line,key);
    if (!result.mapped && result.panelCss.empty() && skippedImport && target==Target::linkedPreview) return result;
    if (!result.mapped && result.panelCss.empty() && skippedImport)
        throw std::runtime_error("No local styles found. Drop the main CSS file with its imports. Remote and conditional imports are skipped.");
    if (!result.mapped && result.panelCss.empty() && (!vars.empty() || result.skipped))
        throw std::runtime_error("No supported palette or plugin styles found. Use :root { --accent-color: #f4a77f; }");
    return result;
}
} // namespace bp::quick_css
