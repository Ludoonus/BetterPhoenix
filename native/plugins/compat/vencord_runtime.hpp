// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "vencord_bundle.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <cstring>
#include <string_view>
#include <filesystem>
#include <string>
#include <utility>

namespace bp::vencord {

// A worker request can select this operation but cannot supply script text.
class SettingViews {
    std::string code_;
    explicit SettingViews(std::string code) : code_(std::move(code)) {}
public:
    static SettingViews fromCache(const std::filesystem::path& root);
    const std::string& factory() const { return code_; }
};

inline constexpr char hostMarker[] = " * @betterphoenix-host 1\n";

// The first source importer stored the entire runtime after the module graph.
// Recognize only the exact, byte-for-byte host shipped in that preview.
// Unknown custom bundles keep their own code. Never rewrite the user's file.
inline bool legacyHost(std::string& script) {
    constexpr ULONG length = 143181;
    if (script.size() <= length) return false;
    UCHAR hash[32]{};
    const auto start = script.size() - length;
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(script.data()+start),
                   length, hash, sizeof(hash)) < 0) return false;
    constexpr UCHAR expected[]{
        0x99,0xa8,0xb4,0x03,0x88,0x6f,0xbd,0xe2,0x4f,0x52,0x48,0xd8,0xa4,0x93,0x3a,0xa2,
        0x0d,0x76,0xfb,0x68,0xb7,0xa4,0x9f,0x85,0xc1,0xe1,0xeb,0x58,0xde,0xf5,0x45,0xe2
    };
    if (memcmp(hash, expected, sizeof(hash)) != 0) return false;
    script.resize(start);
    return true;
}

inline bool attachHost(std::string& script, std::string* sourceName = nullptr) {
    const auto end = script.find(" */\n");
    if (end > 1024) return true;
    const std::string_view header(script.data(), end);
    if (!header.starts_with("/**\n * @name ") || header.find("\n * @source Vencord\n") == header.npos)
        return true;
    constexpr std::string_view prefix="/**\n * @name ";
    const auto nameEnd=header.find('\n',prefix.size());
    if (sourceName && nameEnd!=header.npos && nameEnd-prefix.size()<=128)
        sourceName->assign(header.substr(prefix.size(),nameEnd-prefix.size()));
    if (header.find(" * @betterphoenix-host ") != header.npos) {
        if (header.find(hostMarker) == header.npos) return false;
    } else if (!legacyHost(script)) return true;
    script += hostCode() + "(true);";
    return true;
}
} // namespace bp::vencord
