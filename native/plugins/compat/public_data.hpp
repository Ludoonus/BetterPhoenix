// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "repository_pin.hpp"
#include "../package_files.hpp"
#include <array>
#include <string>
#include <string_view>

namespace bp::data_files {
// A plugin can request the original URL. Only the native manager can
// download the reviewed revision, and only after the user approves it.
struct Item {
    std::string_view address, name, host, path, sha;
    size_t bytes;
};
inline constexpr Item catalog[]{
#include "resource_catalog.inc"
};

inline const Item* find(std::string_view address) {
    for (const auto& item:catalog)
        if (item.address==address) return &item;
    return nullptr;
}

inline std::filesystem::path path(const std::filesystem::path& root,const Item& item) {
    return root/L".local"/L"plugin-data"/(std::string(item.sha)+".json");
}

inline bool verified(const Item& item,std::string_view bytes) {
    return repository::matches(bytes,item.bytes,item.sha);
}

inline std::string load(const std::filesystem::path& root,const Item& item) {
    if (root.empty()) return {};
    try {
        const auto target=path(root,item);
        auto bytes=package::readFile(target,item.bytes);
        if (verified(item,bytes)) return bytes;
    } catch (const std::exception&) {
        // A missing or invalid file is an offline miss. Never serve unchecked bytes.
    }
    return {};
}

} // namespace bp::data_files
