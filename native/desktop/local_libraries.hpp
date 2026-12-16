// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "addon_import.hpp"

namespace bp::local_libraries {
using addon_import::Paths;
enum class Kind { files, preferences, quickCss, enabled };
struct Source {
    Kind kind;
    std::wstring name;
    Paths files;
};
struct Found {
    std::vector<Source> sources;
    bool incomplete{};
};
struct Roots {
    fs::path betterDiscord,vencord;
};

// Ask only for application roots. Never walk the user profile, Discord
// folders, settings trees or caches looking for files with similar names.
inline fs::path environment(const wchar_t* key) {
    const auto required=GetEnvironmentVariableW(key,nullptr,0);
    if (required<2 || required>32768) return {};
    std::wstring value(required,L'\0');
    const auto count=GetEnvironmentVariableW(key,value.data(),required);
    if (!count || count>=required) return {};
    value.resize(count);
    return fs::path(value).make_preferred();
}
inline Roots installed() {
    const auto roaming=environment(L"APPDATA");
    Roots roots{environment(L"BETTERDISCORD_DATA_PATH"),environment(L"VENCORD_USER_DATA_DIR")};
    if (roots.betterDiscord.empty() && !roaming.empty()) roots.betterDiscord=roaming/L"BetterDiscord";
    if (roots.vencord.empty()) {
        const auto discord=environment(L"DISCORD_USER_DATA_DIR");
        if (!discord.empty()) roots.vencord=discord.parent_path()/L"VencordData";
        else if (!roaming.empty()) roots.vencord=roaming/L"Vencord";
    }
    return roots;
}
inline bool available(fs::path path,bool folder) {
    path.make_preferred();
    if (path.empty() || !path.is_absolute() || path==path.root_path()) return false;
    try { addon_import::local(path); } catch (const std::exception&) { return false; }
    const auto flags=GetFileAttributesW(extendedFilePath(path).c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && !(flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|
        FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) &&
        ((flags&FILE_ATTRIBUTE_DIRECTORY)!=0)==folder;
}
inline void validate(const Paths& files) {
    if (files.empty() || files.size()>addon_import::maxRows ||
        std::any_of(files.begin(),files.end(),[](const auto& path) { return !available(path,false); }))
        throw std::runtime_error("A file is no longer available. Scan again to update the list.");
}
inline void add(Found& result,Kind kind,const std::wstring& name,Paths files) {
    if (files.empty()) return;
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b) {
        return _wcsicmp(a.c_str(),b.c_str())<0;
    });
    for (size_t from=0;from<files.size();from+=addon_import::maxRows) {
        const auto end=std::min(files.size(),from+addon_import::maxRows);
        auto title=name;
        if (files.size()>addon_import::maxRows)
            title+=L"  ("+std::to_wstring(from+1)+L"–"+std::to_wstring(end)+L" of "+std::to_wstring(files.size())+L")";
        else if (kind==Kind::files || (kind==Kind::preferences && files.size()>1))
            title+=L"  ("+std::to_wstring(files.size())+L")";
        result.sources.push_back({kind,std::move(title),Paths(files.begin()+from,files.begin()+end)});
    }
}

// Only path metadata is used here. Reading the selected files belongs to
// the same review and preview paths as the manual chooser.
inline Found scan(const Roots& roots) {
    Found result;
    const auto file=[&](Kind kind,const wchar_t* name,const fs::path& path) {
        if (available(path,false)) add(result,kind,name,{path});
    };
    const auto folder=[&](const fs::path& dir,bool plugins,const wchar_t* title,bool plainCss=false) {
        if (!available(dir,true)) return;
        std::error_code error;
        Paths files,prefs;
        size_t count=0;
        for (fs::directory_iterator it(dir,error),end;!error && it!=end;it.increment(error)) {
            if (++count>4096) { result.incomplete=true; break; }
            const auto& path=it->path();
            const auto leaf=path.filename().wstring();
            constexpr std::wstring_view suffix=L".config.json";
            const bool options=plugins && leaf.size()>suffix.size() &&
                !_wcsicmp(leaf.c_str()+leaf.size()-suffix.size(),suffix.data());
            const bool addon=plugins ? bd::script(path) : plainCss ?
                !_wcsicmp(path.extension().c_str(),L".css") : addon_import::namedTheme(path);
            if (!options && !addon) continue;
            if (available(path,false)) (options ? prefs : files).push_back(path);
        }
        if (error) result.incomplete=true;
        add(result,Kind::files,title,std::move(files));
        add(result,Kind::preferences,L"BetterDiscord · Plugin settings",std::move(prefs));
    };
    const auto& bd=roots.betterDiscord;
    if (available(bd,true)) {
        folder(bd/L"plugins",true,L"BetterDiscord · Plugins");
        folder(bd/L"themes",false,L"BetterDiscord · Themes");
        for (auto channel:{L"stable",L"ptb",L"canary",L"development"}) {
            const auto title=std::wstring(L"BetterDiscord · Custom CSS · ")+channel;
            file(Kind::quickCss,title.c_str(),bd/L"data"/channel/L"custom.css");
        }
    }
    const auto& vc=roots.vencord;
    if (available(vc,true)) {
        folder(vc/L"themes",false,L"Vencord · Themes",true);
        file(Kind::enabled,L"Vencord · Enabled plugins from GitHub",vc/L"settings"/L"settings.json");
        file(Kind::preferences,L"Vencord · Plugin settings",vc/L"settings"/L"settings.json");
        file(Kind::quickCss,L"Vencord · Quick CSS",vc/L"settings"/L"quickCss.css");
    }
    return result;
}
} // namespace bp::local_libraries
