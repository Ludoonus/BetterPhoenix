// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "css_rules.hpp"
#include "panel_css.hpp"

namespace bp::quick_css::syntax {
inline bool frameName(std::string_view value) {
    return !value.empty() && value.size()<=128 && !(value.front()>='0' && value.front()<='9') &&
        value.find_first_not_of(panel::names)==value.npos;
}
inline bool offset(std::string_view token) {
    if (token=="from" || token=="to") return true;
    if (token.size()<2 || !token.ends_with('%')) return false;
    token.remove_suffix(1);
    if (token.find_first_not_of("0123456789.")!=token.npos) return false;
    double value{};
    const auto end=token.data()+token.size();
    const auto result=std::from_chars(token.data(),end,value,std::chars_format::fixed);
    return result.ec==std::errc{} && result.ptr==end && value>=0 && value<=100;
}

// Keep at-rules separate from selectors. Consume every declaration, including
// unsupported frames, so no rule can escape into the surrounding stylesheet.
struct Keyframes {
    std::string css;
    bool skipped=false;
};
inline Keyframes readKeyframes(Reader& reader) {
    Keyframes result;
    unsigned count=0;
    for (;;) {
        const auto head=reader.next();
        if (!head.end) throw ParseError(head.line,"Unclosed keyframes.");
        const auto label=phoenix_theme::LowerAscii(std::string(strip(head.text)));
        if (head.end=='}') {
            if (!label.empty()) result.skipped=true;
            return result;
        }
        if (head.end!='{') { result.skipped=true; continue; }
        bool valid=!label.empty() && label.size()<=512;
        unsigned stops=0;
        selectors(label,[&](std::string_view token) {
            if (!offset(token) || ++stops>32) valid=false;
        });
        if (!valid || !stops || stops+count>128) {
            result.skipped=true;
            reader.skipBlock();
            continue;
        }
        count+=stops;
        std::string properties;
        for (;;) {
            const auto item=reader.next();
            if (!item.end) throw ParseError(item.line,"Unclosed keyframe stop.");
            if (item.end=='{') {
                result.skipped=true;
                reader.skipBlock();
                continue;
            }
            auto text=strip(item.text);
            if (!text.empty()) {
                const auto colon=text.find(':');
                auto key=phoenix_theme::LowerAscii(std::string(strip(text.substr(0,colon))));
                if (key=="-webkit-transform") key="transform";
                if (key=="background") key="background-color";
                std::string value;
                if (colon!=text.npos && (key=="color" || key=="background-color" ||
                        key=="opacity" || key=="filter" || key=="transform"))
                    value=panel::value(key,std::string(strip(text.substr(colon+1))));
                if (value.empty()) result.skipped=true;
                else properties+=key+":"+value+";";
            }
            if (item.end=='}') break;
        }
        if (!properties.empty()) result.css+=label+"{"+properties+"}";
    }
}
} // namespace bp::quick_css::syntax
