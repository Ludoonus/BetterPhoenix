// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "updates.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <map>
#include <stdexcept>
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_ZLIB_APIS
#include "../../vendor/miniz/miniz.h"

namespace bp::updates {
inline constexpr char portableName[] = "BetterPhoenix-windows-x64.zip";

// The HTTP response owns the compressed bytes. Never extract a ZIP path
// directly to disk. Only the eight fixed install names reach atomicWrite.
class UpdateArchive {
    struct Reader {
        mz_zip_archive zip{};
        ~Reader() { if (zip.m_pState) mz_zip_reader_end(&zip); }
    } reader_;
    std::map<std::string, mz_uint> entries_;
public:
    UpdateArchive(const UpdateArchive&) = delete;
    UpdateArchive& operator=(const UpdateArchive&) = delete;
    UpdateArchive(std::vector<std::uint8_t>& body, const std::string& expected,
                  const std::array<const char*, 8>& distribution) {
        if (body.empty() || body.size() > 256ull * 1024 * 1024)
            throw std::runtime_error("Invalid update ZIP size.");
        BCRYPT_ALG_HANDLE algorithm{};
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
            throw std::runtime_error("Windows SHA-256 is unavailable.");
        std::array<BYTE, 32> hash{};
        const auto result = BCryptHash(algorithm, nullptr, 0, body.data(), static_cast<ULONG>(body.size()),
                                       hash.data(), static_cast<ULONG>(hash.size()));
        BCryptCloseAlgorithmProvider(algorithm, 0);
        std::string digest;
        constexpr char hex[] = "0123456789abcdef";
        for (auto b : hash) { digest += hex[b >> 4]; digest += hex[b & 15]; }
        if (result < 0 || digest != expected) throw std::runtime_error("Update ZIP SHA-256 mismatch.");

        auto* zip = &reader_.zip;
        if (!mz_zip_reader_init_mem(zip, body.data(), body.size(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY) ||
            mz_zip_reader_get_num_files(zip) != distribution.size() + 3)
            throw std::runtime_error("Unexpected portable ZIP layout.");
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(zip); ++i) {
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(zip, i, &stat) || !stat.m_is_supported || stat.m_is_directory ||
                stat.m_is_encrypted || stat.m_uncomp_size == 0 ||
                mz_zip_reader_get_filename(zip, i, nullptr, 0) != std::char_traits<char>::length(stat.m_filename) + 1 ||
                !entries_.emplace(stat.m_filename, i).second)
                throw std::runtime_error("Unsupported or duplicate update ZIP entry.");
        }
        for (const auto name : distribution) if (!entries_.contains(name))
            throw std::runtime_error("Missing application file in update ZIP.");
        for (const auto name : {manifestAssetName, "portable.flag", "README-PORTABLE.txt"}) {
            if (!entries_.contains(name) || size(name) > 1024 * 1024)
                throw std::runtime_error("Invalid update ZIP metadata.");
        }
    }
    std::uint64_t size(const std::string& name) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&reader_.zip, entries_.at(name), &stat))
            throw std::runtime_error("Cannot read the update ZIP directory.");
        return stat.m_uncomp_size;
    }
    HttpResponse read(const std::string& name, std::uint64_t bytes) {
        if (size(name) != bytes || !bytes || bytes > 128ull * 1024 * 1024)
            throw std::runtime_error("Update ZIP entry size differs from its manifest.");
        HttpResponse response{200, std::vector<std::uint8_t>(static_cast<size_t>(bytes))};
        if (!mz_zip_reader_extract_to_mem(&reader_.zip, entries_.at(name), response.body.data(), response.body.size(), 0))
            throw std::runtime_error("Damaged ZIP update payload.");
        return response;
    }
};
} // namespace bp::updates
