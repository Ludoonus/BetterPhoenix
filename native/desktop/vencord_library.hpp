// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "plugin_preferences.hpp"
#include "plugin_repository.hpp"
#include <set>

namespace bp::vencord_library {
using Names=std::set<std::wstring>;

// A local setting can select a name in the pinned catalog. It can never
// specify a download, path, module, source string or installation identity.
inline Names enabled(const fs::path& path) {
    using namespace winrt::Windows::Data::Json;
    size_t remaining=plugin_preferences::maxInput;
    Names names;
    try {
        const auto data=plugin_preferences::readBackup(path,remaining);
        const auto settings=data.GetNamedObject(L"settings",data);
        const auto plugins=settings.GetNamedObject(L"plugins",nullptr);
        if (!plugins) throw std::runtime_error("Choose Vencord settings.json or a settings backup.");
        if (plugins.Size()>4096) throw std::runtime_error("Too many plugins in this settings file.");
        for (const auto& pair:plugins) {
            const auto key=pair.Key();
            if (key.empty() || key.size()>128 || pair.Value().ValueType()!=JsonValueType::Object) continue;
            const auto plugin=pair.Value().GetObject();
            if (!plugin.HasKey(L"enabled")) continue;
            const auto flag=plugin.GetNamedValue(L"enabled");
            if (flag.ValueType()==JsonValueType::Boolean && flag.GetBoolean()) names.emplace(key);
        }
    } catch (const winrt::hresult_error&) {
        throw std::runtime_error("Could not read Vencord settings. Choose settings.json or a backup.");
    }
    if (names.empty()) throw std::runtime_error("No enabled Vencord plugins found. Try Browse Vencord.");
    return names;
}

inline addon_import::Review review(const Names& names,repository::Catalog catalog,const std::vector<PluginInfo>& installed) {
    using addon_import::Item;
    if (!catalog.archive || catalog.archive->entries().size()!=catalog.details.size())
        throw std::runtime_error("Could not match the Vencord source.");
    const std::shared_ptr<PluginArchive> archive=std::move(catalog.archive);
    addon_import::Review rows;
    std::set<std::wstring> matched;
    for (size_t i=0;i<catalog.details.size();++i) {
        const auto& entry=catalog.details[i];
        if (!names.contains(entry.name)) continue;
        if (!matched.insert(entry.name).second)
            throw std::runtime_error("More than one plugin has the same name in the source.");
        const auto& result=entry.assessment;
        auto& row=rows.emplace_back();
        row.name=entry.name;
        row.file=wide(archive->entries()[i].label);
        row.vencord=Item::Vencord{archive,i,result.label(),result.summary(),entry.description,result.passed()};
        if (std::any_of(installed.begin(),installed.end(),[&](const auto& p){return !_wcsicmp(p.id.c_str(),row.name.c_str());}))
            row.issue=L"Already installed";
    }
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b) {
        if (a.ready()!=b.ready()) return a.ready();
        if (a.vencord->passed!=b.vencord->passed) return a.vencord->passed;
        return _wcsicmp(a.name.c_str(),b.name.c_str())<0;
    });
    if (rows.empty()) throw std::runtime_error("None of the enabled names matched the original Vencord catalog.");
    if (matched.size()!=names.size()) {
        const auto n=names.size()-matched.size();
        auto& row=rows.emplace_back();
        row.name=std::to_wstring(n)+(n==1 ? L" other plugin" : L" other plugins");
        row.file=L"Local or unavailable plugins";
        row.vencord.emplace();
        row.issue=L"Not in catalog";
    }
    return rows;
}
} // namespace bp::vencord_library
