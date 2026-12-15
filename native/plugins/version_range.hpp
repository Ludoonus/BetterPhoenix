// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <optional>
#include <string_view>

// Bounded SemVer 2.0 comparisons for local packages, without npm or a
// JavaScript runtime. Keep digits as views so a large component cannot wrap.
// https://semver.org/spec/v2.0.0.html
// https://docs.npmjs.com/cli/v6/using-npm/semver/#ranges
namespace bp::package::versions {
using Text = std::wstring_view;

inline bool digits(Text s) {
    return !s.empty() && s.find_first_not_of(L"0123456789")==s.npos;
}

inline int numericOrder(Text a,Text b) {
    if (a.size()!=b.size()) return a.size()<b.size() ? -1 : 1;
    return a.compare(b);
}

inline Text first(Text& s,wchar_t delimiter) {
    const auto end=s.find(delimiter);
    const auto item=s.substr(0,end);
    s.remove_prefix(end==s.npos ? s.size() : end+1);
    return item;
}

inline bool identifiers(Text s,bool pre) {
    if (s.empty() || s.back()==L'.') return false;
    while (!s.empty()) {
        const auto name=first(s,L'.');
        if (name.empty() || name.find_first_not_of(
                L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-")!=name.npos)
            return false;
        if (pre && name.size()>1 && name.front()==L'0' && digits(name)) return false;
    }
    return true;
}

struct Version {
    std::array<Text,3> core{};
    Text pre;
    static std::optional<Version> parse(Text s) {
        if (s.empty() || s.size()>192) return {};
        if (s.starts_with(L"v")) s.remove_prefix(1);
        Version v;
        if (const auto extra=s.find(L'+'); extra!=s.npos) {
            if (!identifiers(s.substr(extra+1),false)) return {};
            s=s.substr(0,extra);
        }
        if (const auto dash=s.find(L'-'); dash!=s.npos) {
            v.pre=s.substr(dash+1);
            if (!identifiers(v.pre,true)) return {};
            s=s.substr(0,dash);
        }
        v.core[0]=first(s,L'.');
        v.core[1]=first(s,L'.');
        v.core[2]=s;
        for (auto n:v.core)
            if (!digits(n) || (n.size()>1 && n.front()==L'0')) return {};
        return v;
    }

    int compare(const Version& other) const {
        for (size_t i=0;i<core.size();++i)
            if (const int order=numericOrder(core[i],other.core[i])) return order;
        if (pre.empty()!=other.pre.empty()) return pre.empty() ? 1 : -1;
        auto a=pre,b=other.pre;
        while (!a.empty() && !b.empty()) {
            const auto left=first(a,L'.'),right=first(b,L'.');
            const bool number=digits(left);
            if (number!=digits(right)) return number ? -1 : 1;
            if (const int order=number ? numericOrder(left,right) : left.compare(right)) return order;
        }
        return a.empty() ? (b.empty() ? 0 : -1) : 1;
    }
};

struct Clause {
    Text op;
    Version value;
    bool matches(const Version& found) const {
        const int cmp=found.compare(value);
        if (op==L">=") return cmp>=0;
        if (op==L"<=") return cmp<=0;
        if (op==L">") return cmp>0;
        if (op==L"<") return cmp<0;
        if (op!=L"~" && op!=L"^") return cmp==0;
        if (cmp<0 || value.core[0]!=found.core[0]) return false;
        if (op==L"^" && value.core[0]!=L"0") return true;
        if (value.core[1]!=found.core[1]) return false;
        return op==L"~" || value.core[1]!=L"0" || value.core[2]==found.core[2];
    }
};

// A range is an intersection of at most four full-version comparisons.
// The views live only for the duration of manifest validation or activation.
struct Range {
    std::array<Clause,4> parts{};
    size_t count=0;
    static std::optional<Range> parse(Text text) {
        if (text.empty() || text.size()>256) return {};
        Range out;
        const auto skip=[&] { while (text.starts_with(L' ')) text.remove_prefix(1); };
        skip();
        while (!text.empty()) {
            if (out.count==out.parts.size()) return {};
            Text op;
            if (text.starts_with(L">=") || text.starts_with(L"<=")) op=text.substr(0,2);
            else if (text.find_first_of(L"=<>~^")==0) op=text.substr(0,1);
            text.remove_prefix(op.size());
            skip();
            const auto version=Version::parse(first(text,L' '));
            if (!version) return {};
            out.parts[out.count++]={op,*version};
            skip();
        }
        if (!out.count) return {};
        return out;
    }
    bool accepts(Text installed) const {
        const auto found=Version::parse(installed);
        if (!found) return false;
        bool allowed=found->pre.empty();
        for (size_t i=0;i<count;++i) {
            const auto& part=parts[i];
            if (!part.matches(*found)) return false;
            if (!part.value.pre.empty() && part.value.core==found->core) allowed=true;
        }
        return allowed;
    }
};

inline bool accepts(Text rule,Text installed) {
    const auto range=Range::parse(rule);
    return range && range->accepts(installed);
}
} // namespace bp::package::versions
