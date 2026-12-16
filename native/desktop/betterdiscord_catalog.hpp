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

// Only the exact tested file can inherit a result. The live catalog can
// change independently of this build. Results never control import or start.
enum class Result : unsigned char { unknown, started, draft, registered, library, waiting, failed, cleanup, local, linked, empty, repository };
enum class Panel : unsigned char { untested, controls, libraryControls, textOnly, unavailable };
enum class Trial : unsigned char { untested, noSwitch, saved, reset, unconfirmed };
struct Assessment {
    std::uint64_t id;
    std::string_view path;
    bool theme;
    Result result;
    Panel panel;
    Trial off,on;
    std::wstring_view name{};
};
struct RepositoryStyle {
    std::wstring_view entry;
    std::string_view original,path;
    size_t bytes;
    std::wstring_view sha256;
};
#include "community_catalog.hpp"

// Local files, ZIP entries and store imports all preserve the exact entry
// bytes. A filename, title or plugin ID cannot opt another theme in.
inline linked_css::Repository repositoryFor(const theme_library::Source& theme) {
    linked_css::Repository copies;
    if (!theme.url.empty() || theme.original.empty() || theme.original.size()>theme_source::maxBytes) return copies;
    const auto digest=assetDigest({reinterpret_cast<const BYTE*>(theme.original.data()),theme.original.size()});
    for (const auto& style:repositoryStyles) {
        if (style.entry!=digest) continue;
        auto target=linked_css::link("https://raw.githubusercontent.com"+std::string(style.path));
        if (!target || target->host!="raw.githubusercontent.com" ||
            !copies.emplace(style.original,linked_css::RepositorySheet{
                std::move(*target),style.bytes,std::wstring(style.sha256)}).second)
            throw std::runtime_error("Could not verify the repository CSS list.");
    }
    return copies;
}

inline const Assessment* assess(std::uint64_t id,std::string_view path,bool theme) {
    const auto end=std::end(assessments);
    const auto found=std::lower_bound(std::begin(assessments),end,id,
        [](const Assessment& entry,std::uint64_t key){ return entry.id<key; });
    return found!=end && found->id==id && found->theme==theme && found->path==path ? found : nullptr;
}

inline constexpr const wchar_t* filters[]={
    L"All add-ons", L"Plugins", L"Themes", L"Started in test", L"Library mentioned",
    L"Still waiting", L"Failed test", L"Local theme rules", L"Needs linked CSS", L"No theme rules", L"Untested",
    L"Settings controls", L"Switch saved (off)", L"Switch saved (on)", L"Switch problems", L"Local draft", L"Menu registered"
};
inline bool matchesFilter(Result result,bool theme,std::intptr_t index,Panel panel=Panel::untested,
                          Trial off=Trial::untested,Trial on=Trial::untested) {
    switch (index) {
        case 1: return !theme;
        case 2: return theme;
        case 3: return result==Result::started;
        case 4: return result==Result::library;
        case 5: return result==Result::waiting;
        case 6: return result==Result::failed || result==Result::cleanup;
        case 7: return result==Result::local;
        case 8: return result==Result::linked || result==Result::repository;
        case 9: return result==Result::empty;
        case 10: return result==Result::unknown;
        case 11: return !theme && (panel==Panel::controls || panel==Panel::libraryControls);
        case 12: return !theme && off==Trial::saved;
        case 13: return !theme && on==Trial::saved;
        case 15: return !theme && result==Result::draft;
        case 16: return !theme && result==Result::registered;
        case 14: return !theme && (off==Trial::reset || on==Trial::reset ||
                                  off==Trial::unconfirmed || on==Trial::unconfirmed);
        default: return true;
    }
}
inline const wchar_t* panelLabel(Panel panel) {
    switch (panel) {
        case Panel::controls: return L"Settings available while off";
        case Panel::libraryControls: return L"Settings available while off. Startup may need a library.";
        case Panel::textOnly: return L"Settings showed text only";
        case Panel::unavailable: return L"No verified settings controls";
        default: return L"";
    }
}
// A passed switch means a single real setting survived worker restart.
// Never infer startup or broad preferences support from the interaction.
inline std::wstring editorNote(Panel panel,Trial off,Trial on) {
    const bool liveOnly=off==Trial::untested && on!=Trial::untested;
    std::wstring text=liveOnly ? L"No controls while off" : panelLabel(panel);
    const auto note=[&](const wchar_t* value) {
        if (!text.empty()) text+=L" · ";
        text+=value;
    };
    if (off==Trial::saved && on==Trial::saved) note(L"One switch saved both off and on");
    else {
        if (off==Trial::saved) note(L"One switch saved while off");
        else if (off==Trial::reset) note(L"Switch reset while off");
        else if (off==Trial::unconfirmed) note(L"Switch failed test while off");
        if (on==Trial::saved) note(L"One switch saved while on");
        else if (on==Trial::noSwitch && liveOnly) note(L"Opened while on. No switch tested");
        else if (on==Trial::reset) note(L"Switch reset while on");
        else if (on==Trial::unconfirmed) note(L"Switch failed test while on");
    }
    return text;
}
inline const wchar_t* resultLabel(Result result) {
    switch (result) {
        case Result::started: return L"Started";
        case Result::draft: return L"Local draft";
        case Result::registered: return L"Menu registered";
        case Result::library: return L"Library";
        case Result::waiting: return L"Waiting";
        case Result::failed: return L"Failed";
        case Result::cleanup: return L"Stop failed";
        case Result::local: return L"Partial";
        case Result::linked: return L"Linked CSS";
        case Result::repository: return L"GitHub CSS";
        case Result::empty: return L"No rules";
        default: return L"Untested";
    }
}
inline const wchar_t* resultNote(Result result) {
    switch (result) {
        case Result::started: return L"Started and stopped in isolation. In-app features still need testing.";
        case Result::draft: return L"Choose Open draft. This plugin changed typed text or added a right-click action in testing.";
        case Result::registered: return L"The plugin registered a draft. No action or text change appeared in the test examples.";
        case Result::library: return L"The source mentions a library. Check its features separately.";
        case Result::waiting: return L"Started, then waited for a component or menu. Other actions may work.";
        case Result::failed: return L"This revision failed to load or start in the test.";
        case Result::cleanup: return L"Started in the test, then failed to shut down cleanly.";
        case Result::local: return L"Some local styles translated. The appearance may differ in Phoenix.";
        case Result::linked: return L"Only linked CSS produced styles. Review the links before loading them.";
        case Result::repository: return L"Some links were unavailable. In Themes, choose Load linked CSS to use verified copies from the author.";
        case Result::empty: return L"The test found no usable styles in the available files.";
        default: return L"This revision has no test result yet.";
    }
}

struct Listing {
    std::string id;
    std::wstring name,description,file,version,author;
    std::string url;
    bool theme{};
    Result result{};
    Panel panel{};
    Trial off{},on{};
};
struct Catalog {
    std::vector<Listing> entries;
    size_t skipped{};
    const Listing* find(const Assessment& target) const {
        // A renamed item may still be right, but a recycled label or a
        // different type must never select something else for review.
        const auto id=std::to_string(target.id);
        for (const auto& item:entries)
            if (item.id==id && item.theme==target.theme) return &item;
        return nullptr;
    }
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
                const auto link=source(row);
                if (!link) continue;
                if (const auto* check=assess(static_cast<std::uint64_t>(id),link->path,row.theme)) {
                    row.result=check->result;
                    row.panel=check->panel;
            row.off=check->off;
            row.on=check->on;
                }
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
