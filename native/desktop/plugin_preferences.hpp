// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "addon_import.hpp"
#include "../plugins/plugin_store.hpp"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace bp::plugin_preferences {
using namespace winrt::Windows::Data::Json;
using namespace addon_import;
inline constexpr size_t maxInput=4u*1024*1024;
inline constexpr auto vencordKey="Lvencord.settings.v1";

inline JsonObject readBackup(const fs::path& file,size_t& remaining) {
    local(file);
    if (_wcsicmp(file.extension().c_str(),L".json") || !fs::is_regular_file(extendedFilePath(file)))
        throw std::runtime_error("Choose a JSON file.");
    const auto path=extendedFilePath(file);
    const auto size=fs::file_size(path);
    if (size>remaining) throw std::runtime_error("Choose up to 4 MB of settings at a time.");
    remaining-=static_cast<size_t>(size);
    std::ifstream stream(path,std::ios::binary);
    std::string bytes(static_cast<size_t>(size),'\0');
    if (!stream || !stream.read(bytes.data(),static_cast<std::streamsize>(bytes.size())) ||
        stream.peek()!=std::char_traits<char>::eof())
        throw std::runtime_error("Cannot read settings.");
    if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0,3);
    if (bytes.find('\0')!=bytes.npos) throw std::runtime_error("Invalid JSON.");
    return JsonObject::Parse(winrt::hstring(wide(bytes)));
}


// A Vencord backup is a text source. A relative import in that text does
// not grant access to any CSS files or images beside the chosen backup.
inline theme_source::Sheet quickCss(const fs::path& file) {
    size_t remaining=maxInput;
    theme_source::Sheet sheet;
    try {
        auto document=readBackup(file,remaining);
        if (document.HasKey(L"quickCss"))
            sheet.css=utf8(std::wstring(document.GetNamedString(L"quickCss")));
    } catch (const winrt::hresult_error&) {
        throw std::runtime_error("Choose a Vencord backup with Quick CSS.");
    }
    if (sheet.css.starts_with("\xef\xbb\xbf")) sheet.css.erase(0,3);
    if (sheet.css.find_first_not_of(" \t\r\n")==sheet.css.npos || sheet.css.find('\0')!=sheet.css.npos)
        throw std::runtime_error("This backup has no usable Quick CSS.");
    if (sheet.css.size()>theme_source::maxEditorBytes)
        throw std::runtime_error("Quick CSS holds up to 512 KiB.");
    sheet.files=sheet.imports.files=1;
    theme_source::detail::imports(sheet.css,[&](size_t start,size_t end,const auto&,auto) {
        sheet.imports.pending.push_back({start,end,1});
        ++sheet.skipped;
    });
    if (sheet.skipped) sheet.imports.prefix=sheet.css.substr(0,sheet.imports.pending.back().end);
    return sheet;
}

// Drop whole fields with a sensitive subkey. Keep the original structure of
// every accepted option. Backup metadata and switch state are never settings.
inline bool allowedKey(std::wstring_view key) {
    if (key.empty() || key.size()>addon::maxKey || key==L"__proto__" ||
        key==L"prototype" || key==L"constructor") return false;
    std::wstring flat;
    for (auto c:key) {
        if (c<32) return false;
        if (c!=L'-' && c!=L'_' && c!=L' ')
            flat+=c>=L'A' && c<=L'Z' ? static_cast<wchar_t>(c+32) : c;
    }
    for (auto part:{L"token",L"password",L"passwd",L"secret",L"apikey",L"privatekey",L"authorization",
                   L"credential",L"cookie",L"session",L"webhook",L"permission"})
        if (flat.find(part)!=flat.npos) return false;
    return true;
}
inline bool ordinary(const IJsonValue& value,size_t& remaining,unsigned depth=0) {
    if (depth>24 || !remaining) return false;
    --remaining;
    if (value.ValueType()==JsonValueType::Object) {
        for (const auto& pair:value.GetObject())
            if (!allowedKey(pair.Key()) || !ordinary(pair.Value(),remaining,depth+1)) return false;
    } else if (value.ValueType()==JsonValueType::Array) {
        for (const auto& child:value.GetArray()) if (!ordinary(child,remaining,depth+1)) return false;
    }
    return true;
}

// Match JSON.stringify([name, key]) in BdApi.Data. Control characters are
// excluded above. In particular, a slash must not acquire a backslash.
inline std::string quotedName(const std::wstring& key) {
    std::string out="\"";
    for (auto c:utf8(key)) {
        if (static_cast<unsigned char>(c)<32) throw std::runtime_error("Invalid settings name.");
        if (c=='"' || c=='\\') out+='\\';
        out+=c;
    }
    return out+'"';
}
inline bool source(const PluginInfo& plugin,bool vc) {
    return plugin.singleFile && plugin.runtime==L"js" &&
        (vc ? plugin.entryFile.filename().wstring().ends_with(L".vencord.js") : bd::script(plugin.entryFile));
}

// BDFDB stores a flat set of sections in older files and wraps them in
// "all" or account keys in newer ones. Detect that outer shape only for
// a library plugin. Ordinary BdApi.Data may legitimately have a key "all".
inline bool profiles(const JsonObject& options) {
    if (!options.Size()) return false;
    for (const auto& pair:options) {
        const auto name=pair.Key();
        const std::wstring_view key=name;
        if (key!=L"all" && (key.empty() || key.size()>20 ||
            key.find_first_not_of(L"0123456789")!=key.npos)) return false;
    }
    return true;
}

// Match BetterDiscord's filename slug exactly, including consecutive spaces.
// An installed ZIP prefix is part of the worker's filename too.
inline std::wstring slug(const PluginInfo& plugin) {
    auto stem=plugin.entryFile.filename().wstring();
    stem.resize(stem.size()-std::wstring_view(L".plugin.js").size());
    std::replace(stem.begin(),stem.end(),L' ',L'-');
    return stem;
}

inline void addOptions(Item& row,const PluginInfo& plugin,const JsonObject& options,bool vc,
                       const addon::Values& saved,const std::wstring& dataName) {
    auto values=std::make_shared<Preferences>();
    values->plugin=plugin.id;
    values->entry=plugin.entryFile;
    size_t bytes=0,budget=16384;
    JsonObject existing;
    for (const auto& [key,value]:saved) {
        if (!vc || key!=vencordKey) { bytes+=key.size()+value.size(); continue; }
        // Do not reserialize existing numbers, whitespace or escaped strings.
        // Parse only to validate the container and identify occupied keys.
        bool valid=false;
        try {
            valid=value.find('\0')==value.npos && JsonObject::TryParse(winrt::hstring(wide(value)),existing)
                && value.find_last_not_of(" \r\n\t")==value.rfind('}') && value.rfind('}')!=value.npos;
        } catch (const winrt::hresult_error&) {} catch (const std::exception&) {}
        if (!valid) { row.issue=L"Cannot merge existing settings"; return; }
        values->priorVencord=value;
    }
    JsonObject filtered;
    for (const auto& pair:options) {
        const auto key=pair.Key();
        if (key==L"enabled" || (vc && existing.HasKey(key)) ||
            !allowedKey(key) || !ordinary(pair.Value(),budget)) continue;
        if (vc) filtered.Insert(key,pair.Value());
        else {
            // Match the namespace used by DataUtils in the disabled editor.
            // One imported section is one atomic record, including any
            // options the current plugin version does not yet recognize.
            const auto section=(plugin.librarySettings ? L"BDFDB/" : L"")+std::wstring(key);
            auto id="D["+quotedName(dataName)+","+quotedName(section)+"]";
            if (saved.contains(id)) continue;
            auto json=utf8(std::wstring(pair.Value().Stringify()));
            if (id.size()>addon::maxKey || json.size()>addon::maxValue) continue;
            bytes+=id.size()+json.size();
            values->data.emplace(std::move(id),std::move(json));
        }
        ++values->count;
    }
    if (!values->count) { row.issue=L"No new settings"; return; }
    if (vc) {
        auto json=utf8(std::wstring(filtered.Stringify()));
        if (values->priorVencord) {
            const auto& prior=*values->priorVencord;
            const auto at=prior.rfind('}');
            json=prior.substr(0,at)+(existing.Size() ? "," : "")+
                json.substr(1,json.size()-2)+prior.substr(at);
        }
        if (json.size()>addon::maxValue) { row.issue=L"Settings too large"; return; }
        bytes+=std::string_view(vencordKey).size()+json.size();
        values->data.emplace(vencordKey,std::move(json));
    }
    if (bytes>addon::maxBytes || saved.size()+values->data.size()-values->priorVencord.has_value()>addon::maxEntries) {
        row.issue=L"Storage full"; return;
    }
    row.settings=std::move(values);
}
inline Review inspect(const fs::path& workspace,const Paths& files,const std::vector<PluginInfo>& plugins) {
    if (files.empty() || files.size()>maxRows) throw std::runtime_error("Choose 1 to 128 settings files.");
    addon::Store store(workspace);
    size_t remaining=maxInput;
    Review rows;
    std::set<std::wstring> seen;
    auto append=[&](const fs::path& path,const std::wstring& name)->Item& {
        if (rows.size()>=512) throw std::runtime_error("Review up to 512 plugins at a time.");
        auto& item=rows.emplace_back();
        item.settingsSource=true;
        item.file=path;
        item.name=name;
        return item;
    };
    const auto review=[&](const fs::path& file,const PluginInfo& plugin,const JsonObject& options,bool vc,
                          const std::wstring& dataName) {
        if (!plugin.canConfigure()) { append(file,plugin.id).issue=L"Disable plugin first"; return; }
        if (seen.contains(plugin.id)) { append(file,plugin.id).issue=L"Already listed"; return; }
        const auto saved=store.load(L"js:"+plugin.id);
        bool ready=false;
        if (!vc && plugin.librarySettings && profiles(options)) {
            // Never infer the current Discord account or merge two profiles.
            // Keep at most one user's sections per selected plugin.
            size_t index=0;
            for (const auto& pair:options) {
                const std::wstring key(pair.Key());
                ++index;
                const auto scope=key==L"all" ? std::wstring(L"Shared") :
                    L"Profile "+std::to_wstring(index)+L"  ·  …"+key.substr(key.size()>4 ? key.size()-4 : 0);
                auto& row=append(file,plugin.id+L"  ·  "+scope);
                row.chooseProfile=options.Size()>1;
                if (pair.Value().ValueType()!=JsonValueType::Object) { row.issue=L"Invalid settings"; continue; }
                addOptions(row,plugin,pair.Value().GetObject(),false,saved,dataName);
                ready|=row.ready();
            }
        } else {
            auto& row=append(file,plugin.id);
            addOptions(row,plugin,options,vc,saved,dataName);
            ready=row.ready();
        }
        if (ready) seen.insert(plugin.id);
    };
    for (const auto& file:files) {
        JsonObject document{nullptr};
        try { document=readBackup(file,remaining); }
        catch (const winrt::hresult_error&) { append(file,L"Settings").issue=L"Invalid JSON"; continue; }
        catch (const std::exception&) { append(file,L"Settings").issue=L"Cannot read file"; continue; }
        constexpr std::wstring_view suffix=L".config.json";
        auto name=file.filename().wstring();
        if (name.size()>suffix.size() && !_wcsicmp(name.c_str()+name.size()-suffix.size(),suffix.data())) {
            name.resize(name.size()-suffix.size());
            const PluginInfo* match=nullptr;
            bool ambiguous=false;
            for (const auto& candidate:plugins) {
                if (!source(candidate,false) || (candidate.id!=name &&
                    (candidate.librarySettings || slug(candidate)!=name))) continue;
                if (match) { ambiguous=true; break; }
                match=&candidate;
            }
            if (ambiguous) append(file,name).issue=L"Multiple plugins match";
            else if (!match) append(file,name).issue=L"Install plugin first";
            else review(file,*match,document,false,name);
            continue;
        }
        const auto settings=document.GetNamedObject(L"settings",document);
        const auto options=settings.GetNamedObject(L"plugins",nullptr);
        if (!options) { append(file,L"Settings").issue=L"Unknown format"; continue; }
        const auto first=rows.size();
        for (const auto& plugin:plugins) {
            if (!source(plugin,true)) continue;
            const auto values=options.GetNamedObject(plugin.id,nullptr);
            if (values) review(file,plugin,values,true,plugin.id);
        }
        if (rows.size()==first) append(file,L"Vencord").issue=L"No installed matches";
    }
    return rows;
}

inline void apply(const fs::path& workspace,const std::vector<Settings>& selected,
                  const std::vector<PluginInfo>& plugins) {
    addon::Store::Batch changes,expected;
    for (const auto& row:selected) {
        if (!row || !std::any_of(plugins.begin(),plugins.end(),[&](const auto& plugin) {
            return plugin.canConfigure() && plugin.id==row->plugin && plugin.entryFile==row->entry;
        }) || !changes.emplace(L"js:"+row->plugin,row->data).second)
            throw std::runtime_error("Your plugins changed. Review the files again.");
        if (row->priorVencord)
            expected[L"js:"+row->plugin].emplace(vencordKey,*row->priorVencord);
    }
    addon::Store(workspace).writeReviewed(changes,expected);
}
} // namespace bp::plugin_preferences
