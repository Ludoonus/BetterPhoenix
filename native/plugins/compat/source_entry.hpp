// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <string>

namespace bp::vencord {
inline constexpr const wchar_t* indexFiles[]={L"index.tsx",L"index.ts",L"index.jsx",L"index.js"};
inline bool folderEntry(const std::filesystem::path& path) {
    const auto name=path.filename();
    for (auto allowed:indexFiles) if (name==allowed) return true;
    return false;
}
inline bool singleEntry(const std::filesystem::path& path) {
    const auto file=path.filename();
    if (folderEntry(file) || file.native().ends_with(L".d.ts") || file.stem().empty() ||
        file.native().find(L':')!=std::wstring::npos || file.native().empty() || file.native().front()==L'.') return false;
    return file.extension()==L".ts" || file.extension()==L".tsx";
}
inline bool entry(const std::filesystem::path& path) {
    return folderEntry(path) || singleEntry(path);
}
} // namespace bp::vencord
