// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace bp::quick_css {
// Built only when opening the inspector. A declaration carries an index,
// never a view into the parser's temporary selector strings.
struct Trace {
    static constexpr size_t issueLimit=48;
    struct Origin {
        unsigned sheet{};
        std::string selector;
    };
    struct Item {
        unsigned origin{},line{};
        std::string property;
        unsigned matches{};
    };
    std::array<Item,8> colors{};
    std::vector<Origin> origins{{}};
    std::vector<Item> issues;
    unsigned sheet=0,active=0;
    unsigned errorLine=0;

    static std::string label(std::string_view value) {
        // Truncate at a UTF-8 boundary. Keep labels on one line in the
        // native list and in the text returned to assistive technology.
        size_t end=value.size()>140 ? 140 : value.size();
        while (end && end<value.size() && (static_cast<unsigned char>(value[end])&0xc0)==0x80) --end;
        std::string text(value.substr(0,end));
        for (auto& c:text) if (static_cast<unsigned char>(c)<32) c=' ';
        if (end<value.size()) text+="...";
        return text;
    }
    void rule(std::string_view selector) {
        if (origins.size()>=16384) { active=0; return; }
        active=static_cast<unsigned>(origins.size());
        origins.push_back({sheet,label(selector)});
    }
    void skip(unsigned id,unsigned line,std::string_view property) {
        if (issues.size()<issueLimit) issues.push_back({id,line,label(property),0});
    }
};
} // namespace bp::quick_css
