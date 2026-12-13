// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bp::bd {
inline bool script(const std::filesystem::path& file) {
    const auto name=file.filename().wstring();
    constexpr std::wstring_view suffix=L".plugin.js";
    return name.size()>suffix.size() &&
        !_wcsicmp(name.c_str()+name.size()-suffix.size(),suffix.data());
}

// The picker and worker must agree on identity. Read just the first JSDoc
// block. A tag inside a description is text, not a second identity.
struct Header {
    std::map<std::string,std::vector<std::string>> fields;
    std::string first(const char* key) const {
        const auto it=fields.find(key);
        return it==fields.end() ? std::string{} : it->second.front();
    }
};
inline Header parse(std::string_view source) {
    Header result;
    source=source.substr(0,8192);
    const auto begin=source.find("/**");
    if (begin==source.npos) return result;
    source.remove_prefix(begin+3);
    const auto end=source.find("*/");
    if (end==source.npos) return result;
    source=source.substr(0,end);
    if (source.find('\0')!=source.npos) return result;
    auto trim=[](std::string_view s) {
        const auto first=s.find_first_not_of(" \t\r");
        if (first==s.npos) return std::string_view{};
        return s.substr(first,s.find_last_not_of(" \t\r")-first+1);
    };
    std::string* current=nullptr;
    while (!source.empty()) {
        const auto nl=source.find('\n');
        auto line=trim(source.substr(0,nl));
        source.remove_prefix(nl==source.npos ? source.size() : nl+1);
        if (line.starts_with('*')) line=trim(line.substr(1));
        if (line.empty()) continue;
        const auto space=line.find_first_of(" \t");
        if (line.starts_with('@') && space!=line.npos && space>1) {
            const std::string key(line.substr(1,space-1));
            current=&result.fields[key].emplace_back(trim(line.substr(space)));
        } else if (current) {
            if (line.starts_with("\\@")) line.remove_prefix(1);
            if (!current->empty()) current->push_back(' ');
            std::string more(line);
            const auto br=more.find("\\n");
            if (br!=more.npos) more.replace(br,2,"\n");
            current->append(more);
        }
    }
    return result;
}
} // namespace bp::bd
