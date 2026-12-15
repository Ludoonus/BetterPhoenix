// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <stdexcept>
#include <string_view>

namespace bp::repository {
inline constexpr auto cacheFile = L"vencord-source.zip";
// This pin names the repository tested by check-portable. The index, labels
// and module graph come from the archive. No executable code runs to list it.
inline constexpr size_t size = 1310728;
inline constexpr std::string_view digest = "f04142a418795d221c2bd267bf6c703a1dcb6c6fd6d7cbf8816de9b392f6ed8f";

inline bool matches(std::string_view bytes,size_t length,std::string_view expected) {
    if (bytes.size()!=length || length>0xffffffffu || expected.size()!=64) return false;
    std::array<BYTE,32> hash{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                   reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(length),
                   hash.data(),static_cast<ULONG>(hash.size())) < 0)
        throw std::runtime_error("Windows could not check the download.");
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i=0; i<hash.size(); ++i)
        if (hex[hash[i]>>4] != expected[i*2] || hex[hash[i]&15] != expected[i*2+1]) return false;
    return true;
}

inline bool verified(std::string_view bytes) {
    return matches(bytes,size,digest);
}

} // namespace bp::repository
