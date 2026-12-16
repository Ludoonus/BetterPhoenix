// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../css_color.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>

namespace bp::quick_css::panel {
inline constexpr std::string_view names = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
inline bool variable(std::string_view s) {
    return s.starts_with("--") && s.size()>2 && s.find_first_not_of(names)==s.npos;
}

// Check grammar and known dimensions at import. Variables, percentage
// bases, font sizes and the viewport stay live until panel layout.
class LengthReader {
    enum Kind { bad, number, length, pending };
    struct Term {
        Kind kind{};
        double scalar{};
    };
    std::string_view text;
    unsigned remaining=64;

    bool eat(char c) {
        if (!text.starts_with(c)) return false;
        text.remove_prefix(1);
        return true;
    }
    bool take(std::string_view token) {
        if (!text.starts_with(token)) return false;
        text.remove_prefix(token.size());
        return true;
    }
    static Kind compatible(Kind a,Kind b) {
        if (a==bad || b==bad) return bad;
        if (a==pending || b==pending) return pending;
        return a==b ? a : bad;
    }
    Term atom(unsigned depth) {
        if (depth>8 || !remaining) return {};
        --remaining;
        bp::css::space(text);
        if (take("var(")) {
            bp::css::space(text);
            const auto name=text.substr(0,text.find_first_not_of(names));
            if (!variable(name)) return {};
            text.remove_prefix(name.size());
            bp::css::space(text);
            if (eat(',')) {
                if (!atom(depth+1).kind) return {};
                bp::css::space(text);
            }
            return {eat(')') ? pending : bad};
        }
        const bool minimum=take("min("), maximum=!minimum && take("max(");
        const bool clamp=!minimum && !maximum && take("clamp(");
        if (minimum || maximum || clamp || take("calc(") || (depth && eat('('))) {
            auto result=sum(depth+1);
            bp::css::space(text);
            const double lower=result.scalar;
            unsigned count=1;
            while (eat(',')) {
                if (!(minimum || maximum || clamp) || ++count>8) return {};
                const auto next=sum(depth+1);
                result.kind=compatible(result.kind,next.kind);
                if (result.kind==number) {
                    if (minimum) result.scalar=std::min(result.scalar,next.scalar);
                    else if (maximum) result.scalar=std::max(result.scalar,next.scalar);
                    else result.scalar=count==2 ? next.scalar : std::max(lower,std::min(result.scalar,next.scalar));
                }
                bp::css::space(text);
            }
            if (!eat(')') || (clamp && count!=3)) return {};
            return result;
        }
        if (text.empty() || (eat('+') && (text.empty() || text.starts_with('-')))) return {};
        double n{};
        const auto end=text.data()+text.size();
        const auto parsed=std::from_chars(text.data(),end,n);
        if (parsed.ec!=std::errc{} || !std::isfinite(n) || std::abs(n)>4096) return {};
        text.remove_prefix(parsed.ptr-text.data());
        if (take("px") || take("em") || take("rem") || take("vw") || take("vh") ||
            take("vmax") || take("vmin") || eat('%')) return {length};
        return {number,n};
    }
    Term product(unsigned depth) {
        auto value=atom(depth);
        while (value.kind) {
            const auto rest=text;
            bp::css::space(text);
            const bool divide=eat('/');
            if (!divide && !eat('*')) { text=rest; break; }
            const auto next=atom(depth);
            if (!next.kind || (divide && next.kind==number && next.scalar==0) ||
                (next.kind==length && (divide || value.kind==length))) return {};
            if (value.kind==pending || next.kind==pending) value.kind=pending;
            else if (next.kind==length) value.kind=length;
            else if (value.kind==number) {
                value.scalar=divide ? value.scalar/next.scalar : value.scalar*next.scalar;
                if (!std::isfinite(value.scalar)) return {};
            }
        }
        return value;
    }
    Term sum(unsigned depth) {
        auto value=product(depth);
        while (value.kind && bp::css::space(text)) {
            const bool minus=eat('-');
            if (!minus && !eat('+')) break;
            if (!bp::css::space(text)) return {};
            const auto next=product(depth);
            value.kind=compatible(value.kind,next.kind);
            if (value.kind==number) {
                value.scalar+=minus ? -next.scalar : next.scalar;
                if (!std::isfinite(value.scalar)) return {};
            }
        }
        return value;
    }
public:
    explicit LengthReader(std::string_view v):text(v) {}
    bool list(unsigned limit=1,bool negative=true,bool scalar=false,bool allowAuto=false) {
        if (text.empty() || text.size()>512) return false;
        for (unsigned count=1;count<=limit;++count) {
            if (!allowAuto || !take("auto")) {
                if (!negative && text.starts_with('-')) return false;
                const bool expression=text.starts_with("calc(") || text.starts_with("min(") ||
                    text.starts_with("max(") || text.starts_with("clamp(");
                const auto term=atom(0);
                if (!term.kind || (!scalar && term.kind==number && (expression || term.scalar!=0))) return false;
            }
            if (text.empty()) return true;
            if (!bp::css::space(text) || text.empty()) return false;
        }
        return false;
    }
};
} // namespace bp::quick_css::panel
