// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_library.hpp"
#include "../plugins/host.hpp"
#include "../plugins/bd_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <optional>
#include <shellapi.h>

namespace bp::addon_import {
inline constexpr size_t maxRows=128, maxBytes=32u*1024*1024;
using Paths=std::vector<fs::path>;
using Source=std::shared_ptr<const theme_library::Source>;

inline Paths droppedFiles(HDROP drop) {
    const UINT count=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0);
    if (!count || count>maxRows) return {};
    Paths paths;
    for (UINT i=0;i<count;++i) {
        const UINT length=DragQueryFileW(drop,i,nullptr,0);
        if (!length || length>=32768) return {};
        std::wstring filename(length+1,L'\0');
        if (DragQueryFileW(drop,i,filename.data(),length+1)!=length) return {};
        filename.resize(length);
        paths.emplace_back(filename);
    }
    return paths;
}

// Explorer returns either an absolute filename or a directory followed by
// NUL-separated filenames. Only consider complete strings within the buffer.
inline Paths chosenFiles(std::wstring_view files) {
    Paths result;
    const auto firstEnd=files.find(L'\0');
    if (firstEnd==0 || firstEnd==files.npos) return {};
    const fs::path first(files.substr(0,firstEnd));
    files.remove_prefix(firstEnd+1);
    if (files.empty() || !files.front()) return {first};
    while (!files.empty() && files.front()) {
        const auto end=files.find(L'\0');
        if (end==files.npos) return {};
        result.push_back(first/fs::path(files.substr(0,end)));
        files.remove_prefix(end+1);
    }
    return result;
}

// A reviewed settings import carries only the values destined for this
// installed plugin. Never keep the rest of an account-wide backup.
struct Preferences {
    std::wstring plugin;
    fs::path entry;
    std::map<std::string,std::string> data;
    // Vencord stores a plugin's settings in one record. A reviewed merge
    // applies only if that record still has exactly these bytes.
    std::optional<std::string> priorVencord;
    size_t count=0;
};
using Settings=std::shared_ptr<const Preferences>;

struct Item {
    fs::path file;
    std::wstring name,author,version,issue;
    PluginHost::ScriptSnapshot script;
    Source theme;
    Settings settings;

    struct Vencord {
        std::shared_ptr<PluginArchive> source;
        size_t index{};
        std::wstring label,summary,description;
        bool passed{};
    };
    std::optional<Vencord> vencord;
    bool settingsSource=false;
    bool chooseProfile=false;
    bool ready() const { return issue.empty() && (script.bytes || theme || settings || (vencord && vencord->source)); }
    std::wstring subtitle() const {
        if (vencord && !vencord->description.empty()) return vencord->description;
        return file.filename().wstring();
    }
    std::wstring details() const {
        if (!ready()) return issue+L"   ·   "+file.filename().wstring();
        if (vencord) return vencord->summary;
        auto result=name;
        if (!version.empty()) result+=L"   ·   "+version;
        if (!author.empty()) result+=L"   ·   "+author;
        if (theme && !theme->imports.pending.empty()) result+=L"   ·   Linked styles need approval";
        return result;
    }
    const wchar_t* type() const {
        if (settingsSource) return L"Settings";
        if (vencord) return L"Vencord";
        return bd::script(file) ? L"Plugin" : !_wcsicmp(file.extension().c_str(),L".css") ? L"Theme" : L"File";
    }
};
using Review=std::vector<Item>;

inline void local(const fs::path& path) {
    if (!path.is_absolute() || path.native().starts_with(L"\\\\") ||
        GetDriveTypeW(path.root_path().c_str())==DRIVE_REMOTE)
        throw std::runtime_error("Choose a folder or files on this PC.");
    auto file=path.root_path();
    for (const auto& segment:path.relative_path()) {
        if (segment==L".." || segment.native().find(L':')!=std::wstring::npos)
            throw std::runtime_error("Choose the original local file.");
        file/=segment;
        const auto flags=GetFileAttributesW(extendedFilePath(file).c_str());
        if (flags==INVALID_FILE_ATTRIBUTES) throw std::runtime_error("Cannot find or open this item.");
        if (flags&FILE_ATTRIBUTE_REPARSE_POINT) throw std::runtime_error("Choose the original file or folder instead of a link.");
    }
}
inline bool namedTheme(const fs::path& file) {
    const auto name=file.filename().wstring();
    return name.size()>10 && !_wcsicmp(name.c_str()+name.size()-10,L".theme.css");
}

// Limit folder discovery to the chosen folder and the standard two add-on
// directories. Never descend into data, profile, cache or settings folders.
inline Paths collect(const Paths& inputs,bool allowThemeFolder=false) {
    Paths files;
    size_t visited=0;
    const auto add=[&](const fs::path& file) {
        if (files.size()>=maxRows) throw std::runtime_error("Select up to 128 add-ons at a time.");
        files.push_back(file);
    };
    const auto list=[&](const fs::path& folder) {
        Paths matches;
        for (const auto& entry:fs::directory_iterator(folder)) {
            if (++visited>4096) throw std::runtime_error("This folder is large. Select individual add-ons instead.");
            if (bd::script(entry.path()) || namedTheme(entry.path())) matches.push_back(entry.path());
            if (matches.size()>maxRows) throw std::runtime_error("Select up to 128 add-ons at a time.");
        }
        std::sort(matches.begin(),matches.end(),[](const auto& a,const auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
        for (const auto& file:matches) add(file);
    };
    if (inputs.size()>maxRows) throw std::runtime_error("Select up to 128 add-ons at a time.");
    for (const auto& input:inputs) {
        std::error_code error;
        try { local(input); }
        catch (const std::exception&) { add(input); continue; }
        if (!fs::is_directory(input,error)) { add(input); continue; }
        list(input);
        for (const auto* sub:{L"plugins",L"themes"}) {
            const auto child=input/sub;
            const auto flags=GetFileAttributesW(extendedFilePath(child).c_str());
            if (flags!=INVALID_FILE_ATTRIBUTES && (flags&FILE_ATTRIBUTE_DIRECTORY) &&
                !(flags&FILE_ATTRIBUTE_REPARSE_POINT)) list(child);
        }
    }
    if (allowThemeFolder && files.size()<=1 && (files.empty() || namedTheme(files.front()))) return {};
    if (files.empty())
        throw std::runtime_error("No .plugin.js or .theme.css files found. Drop a plain CSS file directly.");
    return files;
}

inline bool same(const std::wstring& a,const std::wstring& b) {
    return !_wcsicmp(a.c_str(),b.c_str());
}
inline bool same(const Source& a,const Source& b) {
    return a->url.empty() && b->url.empty() && same(a->fileName,b->fileName) &&
           a->original==b->original && a->local()==b->local();
}
inline void reviewScript(Item& row, const fs::path& workspace, PluginHost::ScriptSnapshot script,
                         const std::vector<PluginInfo>& installed, const Review& rows) {
    const auto plugin=PluginHost::inspectScript(script);
    if (!plugin.available) { row.issue=plugin.status; return; }
    row.name=plugin.name;
    row.author=plugin.author;
    row.version=plugin.version;
    if (std::any_of(installed.begin(),installed.end(),[&](const auto& p){return same(p.id,plugin.id);}))
        row.issue=L"Already installed";
    else if (fs::exists(workspace/L"plugins"/script.filename)) row.issue=L"Filename in use";
    else if (std::any_of(rows.begin(),rows.end(),[&](const auto& p){
        return p.script.bytes && (same(p.name,plugin.id) || same(p.script.filename.native(),script.filename.native()));
    })) row.issue=L"Duplicate in selection";
    else row.script=std::move(script);
}

inline void reviewTheme(Item& row, Source source, const std::vector<ThemeLayer>& layers,
                        const Review& rows, size_t& remaining) {
    theme_library::validate({{source,false}});
    row.name=source->title();
    row.author=source->field("@author");
    row.version=source->field("@version");
    const auto size=source->original.size()+(source->flattened ? source->flattened->size() : 0);
    if (size>remaining) throw std::runtime_error("Import up to 32 MiB at a time.");
    if (std::any_of(layers.begin(),layers.end(),[&](const auto& t){return same(t.source,source);}))
        row.issue=L"Already in Themes";
    else if (std::any_of(rows.begin(),rows.end(),[&](const auto& p){return p.theme && same(p.theme,source);}))
        row.issue=L"Duplicate in selection";
    else {
        remaining-=size;
        row.theme=std::move(source);
    }
}

inline Review inspect(const fs::path& workspace,const Paths& files,const std::vector<ThemeLayer>& layers) {
    PluginHost inventory(workspace);
    const auto installed=inventory.scan();
    Review rows;
    size_t remaining=maxBytes;
    for (const auto& path:files) {
        auto& row=rows.emplace_back();
        row.file=path;
        row.name=path.filename().wstring();
        try {
            local(path);
            if (!fs::is_regular_file(path)) throw std::runtime_error("Choose a regular file.");
            if (bd::script(path)) {
                const auto size=fs::file_size(path);
                if (size>8u*1024*1024) throw std::runtime_error("Plugins can be up to 8 MiB each.");
                if (size>remaining) throw std::runtime_error("Import up to 32 MiB at a time.");
                std::string bytes(static_cast<size_t>(size),'\0');
                std::ifstream input(path,std::ios::binary);
                if (!input.read(bytes.data(),static_cast<std::streamsize>(size)) || input.peek()!=EOF)
                    throw std::runtime_error("Could not read the full plugin. Try again.");
                PluginHost::ScriptSnapshot script{path.filename(),std::make_shared<const std::string>(std::move(bytes))};
                reviewScript(row,workspace,std::move(script),installed,rows);
                if (row.ready()) remaining-=static_cast<size_t>(size);
            } else if (!_wcsicmp(path.extension().c_str(),L".css")) {
                reviewTheme(row,theme_library::imported(theme_source::read(path)),layers,rows,remaining);
            } else row.issue=L"Open this file separately";
        } catch (const std::exception& error) { row.issue=wide(error.what()); }
    }
    return rows;
}

struct Selection {
    std::vector<PluginHost::ScriptSnapshot> scripts;
    std::vector<Source> themes;
    std::vector<size_t> scriptRows;
    std::vector<Settings> settings;
    std::shared_ptr<PluginArchive> archive;
    std::vector<PluginHost::ArchiveChoice> entries;
    size_t size() const { return scripts.size()+themes.size()+settings.size()+entries.size(); }
    std::vector<ThemeLayer> append(std::vector<ThemeLayer> layers) const {
        for (const auto& source:themes) layers.push_back({source,false});
        theme_library::validate(layers);
        return layers;
    }
};
} // namespace bp::addon_import
