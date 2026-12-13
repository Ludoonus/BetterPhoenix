// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_source.hpp"
#include "../plugins/plugin_archive.hpp"
#include <array>
#include <bcrypt.h>

namespace bp::theme_archive {
inline std::array<BYTE,32> fingerprint(const PluginArchive& archive) {
    std::array<BYTE,32> result{};
    const auto& bytes=archive.bytes();
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),
        result.data(),static_cast<ULONG>(result.size()))<0)
        throw std::runtime_error("Could not verify the theme ZIP.");
    return result;
}

inline theme_source::Sheet read(PluginArchive& archive,size_t index) {
    const auto& entry=archive.entries().at(index);
    if (!entry.theme) throw std::runtime_error("Select a CSS theme.");
    theme_source::detail::Reader reader;
    // Paths here are lexical ZIP keys. Neither the sheet nor any relative
    // reference is allowed to fall back to a file next to the archive.
    reader.root=L".";
    reader.sheet.entry=wide(entry.key);
    reader.archiveCss=[&](const fs::path& file,size_t limit) {
        const auto key=utf8(file.generic_wstring());
        auto css=archive.read(key,limit);
        if (!css) throw std::runtime_error("Missing CSS file in ZIP: "+key);
        return std::move(*css);
    };
    auto sheet=reader.finish();
    if (!sheet.images.names.empty()) {
        // Release the full ZIP after preview. Only reopen it on the image
        // worker after approval, and bind that read to the previewed bytes.
        sheet.images.root=archive.path();
        sheet.images.archiveImage=[path=archive.path(),expected=fingerprint(archive)](const std::string& name) {
            PluginArchive source(path,PluginArchive::Filter::themes);
            if (fingerprint(source)!=expected) throw std::runtime_error("The theme ZIP changed. Reopen it to preview the new version.");
            auto image=source.read(name,maxLinkedImageBytes);
            if (!image) throw std::runtime_error("Missing background in ZIP: "+name);
            return std::move(*image);
        };
    }
    return sheet;
}
} // namespace bp::theme_archive
