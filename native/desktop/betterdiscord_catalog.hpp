// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "addon_import.hpp"
#include "linked_css.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <set>
#include <cstdint>
#include <cmath>
#include <string_view>

namespace bp::store {
inline constexpr size_t maxListBytes=2*1024*1024;
inline constexpr size_t maxListings=2048;
inline constexpr size_t maxScriptBytes=8*1024*1024;
inline const linked_css::Link endpoint{"api.betterdiscord.app","/v3/store/addons",linked_css::Resource::jsonData};

struct Listing {
    std::string id;
    std::wstring name,description,file,version,author;
    std::string url;
    bool theme{};
};
struct Catalog {
    std::vector<Listing> entries;
    size_t skipped{};
};

// Identity and origin come from the immutable source URL. Labels are
// display-only. The catalog never chooses a local directory or command.
inline bool letter(char c) {
    return (c>='a' && c<='z') || (c>='A' && c<='Z');
}
inline bool digit(char c) { return c>='0' && c<='9'; }
inline bool segment(std::string_view name, bool spaces=false) {
    return !name.empty() && name.size()<=128 && name!="." && name!=".." &&
        name.back()!='.' && name.front()!=' ' && name.back()!=' ' &&
        std::all_of(name.begin(),name.end(),[=](char c) {
            return letter(c) || digit(c) || c=='-' || c=='.' || c=='_' ||
                (spaces && (c==' ' || c=='(' || c==')' || c=='+'));
        });
}

inline bool fileName(std::string_view name,bool theme) {
    if (!segment(name,true) || name.front()=='.' || !name.ends_with(theme?".theme.css":".plugin.js"))
        return false;
    std::string base(name.substr(0,name.find('.')));
    while (!base.empty() && base.back()==' ') base.pop_back();
    for (auto& c:base) if (c>='a' && c<='z') c=static_cast<char>(c-'a'+'A');
    if (base=="CON" || base=="PRN" || base=="AUX" || base=="NUL") return false;
    return !(base.size()==4 && (base.starts_with("COM") || base.starts_with("LPT")) && digit(base.back()));
}

inline std::optional<linked_css::Link> source(const Listing& row) {
    constexpr std::string_view origin="https://raw.githubusercontent.com/";
    std::string_view rest=row.url;
    if (!rest.starts_with(origin) || rest.size()>1024) return {};
    rest.remove_prefix(origin.size());
    std::string path;
    size_t index=0;
    for (;;) {
        const auto split=rest.find('/');
        const auto part=rest.substr(0,split);
        if (index>32 || !segment(part,index>2)) return {};
        if (index==2 && (part.size()!=40 || !std::all_of(part.begin(),part.end(),[](char c) {
            return digit(c) || (c>='a' && c<='f');
        }))) return {};
        path+='/';
        for (const char c:part) {
            if (c==' ') path+="%20";
            else path+=c;
        }
        if (split==rest.npos) {
            if (index<3 || !fileName(part,row.theme) || wide(std::string(part))!=row.file) return {};
            break;
        }
        ++index;
        rest.remove_prefix(split+1);
    }
    return linked_css::Link{"raw.githubusercontent.com",std::move(path),
        row.theme ? linked_css::Resource::css : linked_css::Resource::plugin};
}

inline std::wstring label(std::wstring_view input,size_t limit) {
    std::wstring result;
    if (input.size()>limit) return result;
    result.reserve(input.size());
    for (auto c:input) {
        if (c<=32 || c==127 || (c>=0x2028 && c<=0x202e) || (c>=0x2066 && c<=0x2069)) {
            if (!result.empty() && result.back()!=' ') result.push_back(L' ');
        } else result.push_back(c);
    }
    if (!result.empty() && result.back()==' ') result.pop_back();
    return result;
}

inline Catalog parse(const std::string& bytes) {
    using namespace winrt::Windows::Data::Json;
    if (bytes.empty() || bytes.size()>maxListBytes || bytes.find('\0')!=std::string::npos)
        throw std::runtime_error("Invalid BetterDiscord catalog size.");
    Catalog catalog;
    std::set<std::string> ids,links;
    try {
        const auto data=JsonArray::Parse(winrt::hstring(wide(bytes)));
        if (data.Size()>maxListings) throw std::runtime_error("BetterDiscord returned too many listings.");
        catalog.entries.reserve(data.Size());
        for (const auto& value:data) {
            try {
                const auto item=value.GetObject();
                const auto type=item.GetNamedString(L"type");
                if (type!=L"plugin" && type!=L"theme") continue;
                Listing row;
                row.theme=type==L"theme";
                const double id=item.GetNamedNumber(L"id");
                if (!(id>=1 && id<=9007199254740991.) || std::floor(id)!=id) continue;
                row.id=std::to_string(static_cast<std::uint64_t>(id));
                row.file=item.GetNamedString(L"file_name");
                row.url=winrt::to_string(item.GetNamedString(L"latest_source_url"));
                if (!source(row)) continue;
                row.name=label(item.GetNamedString(L"name"),100);
                if (row.name.empty() || ids.contains(row.id) || links.contains(row.url)) continue;
                row.description=label(item.GetNamedString(L"description",L""),512);
                row.version=label(item.GetNamedString(L"version",L""),64);
                if (const auto author=item.GetNamedObject(L"author",nullptr))
                    row.author=label(author.GetNamedString(L"github_name",L""),80);
                ids.insert(row.id);
                links.insert(row.url);
                catalog.entries.emplace_back(std::move(row));
            } catch (const winrt::hresult_error&) { /* Skip a malformed listing, keep the usable ones. */ }
        }
        catalog.skipped=data.Size()-catalog.entries.size();
    } catch (const winrt::hresult_error&) {
        throw std::runtime_error("Could not read the BetterDiscord catalog. Try again later.");
    }
    if (catalog.entries.empty()) throw std::runtime_error("BetterDiscord returned no usable listings.");
    std::sort(catalog.entries.begin(),catalog.entries.end(),[](const Listing& a,const Listing& b) {
        const auto compared=CompareStringOrdinal(a.name.c_str(),-1,b.name.c_str(),-1,TRUE);
        return compared==CSTR_EQUAL ? a.id<b.id : compared==CSTR_LESS_THAN;
    });
    return catalog;
}


// Only the explicitly selected file reaches the review screen. A stylesheet
// can reference remote CSS, but resolving a second file requires a separate
// action in Themes. Reading a store entry must never open a local sidecar.
inline addon_import::Review review(const fs::path& workspace,const Listing& entry,
                                   const std::vector<ThemeLayer>& layers,const linked_css::Fetch& fetch) {
    const auto link=source(entry);
    if (!link) throw std::runtime_error("Select a listing with an exact GitHub revision.");
    const auto limit=entry.theme ? theme_source::maxBytes : maxScriptBytes;
    auto bytes=fetch(*link,limit);
    if (bytes.empty() || bytes.size()>limit || bytes.find('\0')!=bytes.npos)
        throw std::runtime_error("The downloaded add-on is empty, invalid or too large.");
    addon_import::Review rows;
    auto& row=rows.emplace_back();
    row.file=entry.file;
    row.name=entry.file;
    if (entry.theme) {
        theme_source::detail::Reader reader;
        reader.root=L".";
        reader.sheet.entry=entry.file;
        reader.archiveCss=[&](const fs::path& file,size_t available) {
            if (file!=reader.sheet.entry || bytes.size()>available)
                throw std::runtime_error("This theme needs other local files. Import the complete theme folder.");
            return std::move(bytes);
        };
        auto sourceFile=theme_library::imported(reader.finish());
        auto remaining=addon_import::maxBytes;
        addon_import::reviewTheme(row,std::move(sourceFile),layers,rows,remaining);
    } else {
        PluginHost inventory(workspace);
        PluginHost::ScriptSnapshot script{row.file,std::make_shared<const std::string>(std::move(bytes))};
        addon_import::reviewScript(row,workspace,std::move(script),inventory.scan(),rows);
    }
    return rows;
}
} // namespace bp::store
