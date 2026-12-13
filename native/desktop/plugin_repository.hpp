// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "linked_download.hpp"
#include "../plugins/plugin_archive.hpp"
#include <array>
#include <atomic>
#include <bcrypt.h>
#include <memory>

namespace bp::repository {
// This pin names the repository tested by check-portable. The index, labels
// and module graph come from the archive. No executable code runs to list it.
inline constexpr size_t size = 1310728;
inline constexpr std::string_view digest = "f04142a418795d221c2bd267bf6c703a1dcb6c6fd6d7cbf8816de9b392f6ed8f";
inline const linked_css::Link source{"codeload.github.com",
    "/Vendicated/Vencord/zip/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2", linked_css::Resource::repository};

inline bool verified(std::string_view bytes) {
    if (bytes.size() != size) return false;
    std::array<BYTE,32> hash{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                   reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(size),
                   hash.data(),static_cast<ULONG>(hash.size())) < 0)
        throw std::runtime_error("Windows could not check the Vencord download.");
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i=0; i<hash.size(); ++i)
        if (hex[hash[i]>>4] != digest[i*2] || hex[hash[i]&15] != digest[i*2+1]) return false;
    return true;
}

struct Details {
    std::wstring name, description;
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
Catalog browse(const Model& model,const std::atomic<bool>& cancelled,Fetch&& fetch) {
    const auto check=[&] {
        if (cancelled.load()) throw std::runtime_error("Cancelled. No plugin was installed.");
    };
    check();
    Catalog result;
    auto bytes=model.repositoryCache(size);
    result.fromCache=verified(bytes);
    if (!result.fromCache) {
        check();
        bytes=fetch(source,size);
        check();
        if (!verified(bytes))
            throw std::runtime_error("The download does not match the verified Vencord source. No plugin was installed.");
    }
    check();
    result.archive=std::make_unique<PluginArchive>(PluginArchive::Repository{std::move(bytes)});
    for (const auto& entry:result.archive->entries()) {
        check();
        if (!entry.repositoryRoot || entry.betterDiscord || entry.theme)
            throw std::runtime_error("Unexpected entry in the Vencord source.");
        const auto code=result.archive->read(entry.key,1024*1024);
        if (!code) throw std::runtime_error("Could not open a plugin in the Vencord source.");
        result.details.push_back(describe(*code,entry.label));
    }
    check();
    if (!result.fromCache) result.saved=model.cacheRepository(result.archive->bytes());
    return result;
}
} // namespace bp::repository
