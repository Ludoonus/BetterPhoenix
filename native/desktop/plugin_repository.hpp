// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "linked_download.hpp"
#include "../plugins/plugin_archive.hpp"
#include "plugin_assessment.hpp"
#include <atomic>
#include <memory>

namespace bp::repository {
inline const linked_css::Link source{"codeload.github.com",
    "/Vendicated/Vencord/zip/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2", linked_css::Resource::repository};

struct Details {
    std::wstring name, description;
    Assessment assessment{};
};

// Read direct string literals from the upstream definition only. Computed
// metadata is optional and must never cause evaluation during discovery.
inline std::string_view field(std::string_view definition, std::string_view key) {
    const auto at=definition.find("\n    " + std::string(key) + ":");
    if (at == definition.npos) return {};
    definition.remove_prefix(at+6+key.size());
    const auto first=definition.find_first_not_of(" \t\r\n");
    if (first==definition.npos || (definition[first]!='"' && definition[first]!='\'')) return {};
    const auto end=definition.find(definition[first],first+1);
    if (end==definition.npos || end-first>513) return {};
    const auto value=definition.substr(first+1,end-first-1);
    const auto next=definition.find_first_not_of(" \t\r\n",end+1);
    if (next==definition.npos || (definition[next]!=',' && definition[next]!='}')) return {};
    if (value.find_first_of("\\\n\r\t")!=value.npos || value.find('\0')!=value.npos) return {};
    return value;
}

inline Details describe(std::string_view code, std::string_view fallback) {
    constexpr std::string_view declaration="export default definePlugin({";
    const auto at=code.find(declaration);
    if (at==code.npos) return {wide(std::string(fallback)),{}};
    const auto definition=code.substr(at+declaration.size(),4096);
    const auto name=field(definition,"name");
    return {wide(std::string(name.empty()?fallback:name)),wide(std::string(field(definition,"description")))};
}

struct Catalog {
    std::unique_ptr<PluginArchive> archive;
    std::vector<Details> details;
    bool fromCache=false;
    bool saved=false;
};

template<class Fetch>
std::string verifiedSource(const Model& model,const std::atomic<bool>& cancelled,Fetch&& fetch,bool& cached) {
    const auto check=[&] {
        if (cancelled.load()) throw std::runtime_error("Cancelled. No plugin was installed.");
    };
    check();
    auto bytes=model.repositoryCache(size);
    cached=verified(bytes);
    if (!cached) {
        check();
        bytes=fetch(source,size);
        check();
        if (!verified(bytes))
            throw std::runtime_error("The download does not match the verified Vencord source. No plugin was installed.");
    }
    check();
    return bytes;
}

template<class Fetch>
Catalog browse(const Model& model,const std::atomic<bool>& cancelled,Fetch&& fetch) {
    const auto check=[&] {
        if (cancelled.load()) throw std::runtime_error("Cancelled. No plugin was installed.");
    };
    Catalog result;
    auto bytes=verifiedSource(model,cancelled,fetch,result.fromCache);
    result.archive=std::make_unique<PluginArchive>(PluginArchive::Repository{std::move(bytes)});
    for (const auto& entry:result.archive->entries()) {
        check();
        if (!entry.repositoryRoot || entry.betterDiscord || entry.theme)
            throw std::runtime_error("Unexpected entry in the Vencord source.");
        const auto code=result.archive->read(entry.key,1024*1024);
        if (!code) throw std::runtime_error("Could not open a plugin in the Vencord source.");
        auto info=describe(*code,entry.label);
        info.assessment=assessmentFor(entry.label);
        result.details.push_back(std::move(info));
    }
    check();
    if (!result.fromCache) result.saved=model.cacheRepository(result.archive->bytes());
    return result;
}
} // namespace bp::repository
