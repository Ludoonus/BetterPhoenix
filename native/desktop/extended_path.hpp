// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <string>

namespace bp {
// Temporary names can exceed MAX_PATH even when the destination fits.
// Apply extended syntax only after containment and canonicalization.
inline std::filesystem::path extendedFilePath(const std::filesystem::path& canonical) {
    const auto& path = canonical.native();
    if (!canonical.is_absolute() || path.starts_with(LR"(\\?\)")) return canonical;
    if (path.starts_with(LR"(\\)")) return LR"(\\?\UNC\)" + path.substr(2);
    return LR"(\\?\)" + path;
}
} // namespace bp
