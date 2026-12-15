// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <span>
#include <stdexcept>
#include <string>

namespace bp {
inline std::wstring assetDigest(std::span<const BYTE> bytes) {
    if (bytes.empty() || bytes.size()>MAXDWORD) throw std::runtime_error("Invalid file size.");
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)
        throw std::runtime_error("Windows SHA-256 is unavailable.");
    std::array<BYTE,32> hash{};
    const auto status=BCryptHash(algorithm,nullptr,0,const_cast<PUCHAR>(bytes.data()),
        static_cast<ULONG>(bytes.size()),hash.data(),static_cast<ULONG>(hash.size()));
    BCryptCloseAlgorithmProvider(algorithm,0);
    if (status<0) throw std::runtime_error("Windows could not verify the file.");
    constexpr wchar_t hex[]=L"0123456789abcdef";
    std::wstring result;
    result.reserve(64);
    for (auto n:hash) { result+=hex[n>>4]; result+=hex[n&15]; }
    return result;
}
} // namespace bp
