// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_ZLIB_APIS
#include "../../vendor/miniz/miniz.h"

namespace bp {
// The archive owns its input buffer for the lifetime of the picker. Reading
// the selected graph uses exact ZIP keys, never paths in the working tree.
class PluginArchive {
    struct Reader {
        mz_zip_archive zip{};
        ~Reader() { if (zip.m_pState) mz_zip_reader_end(&zip); }
    };
    std::filesystem::path path_;
    std::vector<char> bytes_;
    Reader reader_;
    std::map<std::string, mz_uint> files_;

    static bool safe(const std::string& key) {
        if (key.empty() || key.size() > 768 || key.find_first_of("\\:") != key.npos) return false;
        for (unsigned char c : key) if (c < 32 || c == 127) return false;
        size_t pos = 0;
        for (;;) {
            const auto end = key.find('/', pos);
            const auto part = key.substr(pos, end - pos);
            if (part.empty() || part.back() == '.' || part.back() == ' ') return false;
            if (end == key.npos) return true;
            pos = end + 1;
        }
    }
    static bool entryPoint(const std::string& file) {
        return file=="index.tsx" || file=="index.ts" || file=="index.jsx" || file=="index.js";
    }
public:
    enum class Filter { plugins, themes, addons };
    struct Entry {
        std::string key, label;
        bool betterDiscord;
        std::optional<std::string> repositoryRoot; // Empty prefix is valid for ZIPs rooted at src/.
        bool theme = false;
        const wchar_t* type() const { return theme ? L"Theme" : betterDiscord ? L"BetterDiscord" : L"Vencord"; }
    };
private:
    std::vector<Entry> entries_;
    void index(Filter filter) {
        auto* zip = &reader_.zip;
        const auto count = mz_zip_reader_get_num_files(zip);
        if (count>16384) throw std::runtime_error("Choose a ZIP with fewer than 16,385 files.");
        for (mz_uint i=0; i<count; ++i) {
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(zip,i,&stat)) throw std::runtime_error("Cannot read ZIP file list.");
            if (stat.m_is_directory) continue;
            const auto length = mz_zip_reader_get_filename(zip,i,nullptr,0);
            if (!length || length>769) throw std::runtime_error("A ZIP entry has an invalid or very long path.");
            std::string key(length,'\0');
            if (mz_zip_reader_get_filename(zip,i,key.data(),length)!=length)
                throw std::runtime_error("Cannot read a ZIP entry name.");
            key.pop_back();
            if (!safe(key)) throw std::runtime_error("ZIP entries must use relative paths without parent directories.");
            if (!files_.emplace(key,i).second) throw std::runtime_error("The ZIP contains duplicate paths.");
        }
        std::map<std::string,Entry> folders;
        std::vector<Entry> repository, themes, plain;
        for (const auto& [key,index] : files_) {
            const auto split = key.rfind('/')+1;
            const auto name = key.substr(split);
            const auto folder = key.substr(0,split);
            if (key.starts_with("__MACOSX/") || ("/"+key).find("/node_modules/") != key.npos) continue;
            if (filter!=Filter::plugins) {
                auto lower=name;
                for (auto& c:lower) if (c>='A' && c<='Z') c=static_cast<char>(c+'a'-'A');
                if (lower.ends_with(".css")) {
                    const bool named=lower.ends_with(".theme.css");
                    if (key.find_first_of("*?\"<>|")!=key.npos) continue;
                    auto label=folder.empty() ? name : name+"  ("+folder.substr(0,folder.size()-1)+")";
                    (named ? themes : plain).push_back({key,std::move(label),false,{},true});
                }
                if (filter==Filter::themes) continue;
            }
            if (name.ends_with(".plugin.js") && name.size()>10 && name.size()<=180 &&
                name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_. -")==name.npos) {
                entries_.push_back({key,name.substr(0,name.size()-10),true});
                continue;
            }
            if (!entryPoint(name) || files_.contains(folder+"plugin.json") || files_.contains(folder+"manifest.json")) continue;
            const auto root = folder.empty() ? std::string{} : folder.substr(0,folder.size()-1);
            const auto base = root.substr(root.rfind('/')+1);
            const auto parent = root.substr(0,root.rfind('/')+1);
            if (parent=="src/plugins/" || parent.ends_with("/src/plugins/"))
                repository.push_back({key,base,false,parent.substr(0,parent.size()-sizeof("src/plugins/")+1)});
            else if (parent.empty() || parent.find('/')==parent.size()-1)
                folders.try_emplace(root,Entry{key,root.empty()?name:root,false});
        }
        if (!repository.empty()) entries_ = std::move(repository);
        else for (auto& [root,item] : folders) entries_.push_back(std::move(item));
        // A plugin's supporting stylesheets aren't standalone themes.
        if (themes.empty() && entries_.empty()) themes=std::move(plain);
        entries_.insert(entries_.end(),themes.begin(),themes.end());
        if (entries_.empty()) throw std::runtime_error(filter==Filter::themes ?
            "No CSS themes found in this ZIP." : "No supported plugins or themes found in this ZIP.");
        if (entries_.size()>512) throw std::runtime_error("Choose a ZIP with at most 512 addons.");
        std::sort(entries_.begin(), entries_.end(), [](const Entry& a,const Entry& b){return a.key < b.key;});
    }
public:
    explicit PluginArchive(const std::filesystem::path& path, Filter filter=Filter::plugins) : path_(path) {
        if (path.native().starts_with(L"\\\\") || GetDriveTypeW(path.root_path().c_str())==DRIVE_REMOTE)
            throw std::runtime_error("Choose a ZIP on a local drive.");
        const auto size = std::filesystem::file_size(path);
        if (!size || size>32*1024*1024 || !std::filesystem::is_regular_file(path) ||
            (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Choose a local ZIP file up to 32 MiB.");
        bytes_.resize(static_cast<size_t>(size));
        if (!std::ifstream(path,std::ios::binary).read(bytes_.data(),static_cast<std::streamsize>(size)) ||
            !mz_zip_reader_init_mem(&reader_.zip,bytes_.data(),bytes_.size(),MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY))
            throw std::runtime_error("Cannot open this ZIP. Download a fresh copy.");
        index(filter);
    }
    PluginArchive(const PluginArchive&) = delete;
    PluginArchive& operator=(const PluginArchive&) = delete;
    const std::vector<Entry>& entries() const { return entries_; }
    const std::filesystem::path& path() const { return path_; }
    std::string_view bytes() const { return {bytes_.data(),bytes_.size()}; }

    std::optional<std::string> read(const std::string& key, size_t limit) {
        if (!safe(key)) throw std::runtime_error("Invalid module path in ZIP.");
        const auto found = files_.find(key);
        if (found==files_.end()) return {};
        mz_zip_archive_file_stat stat{};
        auto* zip=&reader_.zip;
        if (!mz_zip_reader_file_stat(zip,found->second,&stat) || !stat.m_is_supported ||
            stat.m_is_encrypted || ((stat.m_external_attr >> 16) & 0170000) == 0120000)
            throw std::runtime_error("Use regular, unencrypted files in the ZIP.");
        if (stat.m_uncomp_size>limit) throw std::runtime_error("File in ZIP exceeds the import size limit.");
        std::string text(static_cast<size_t>(stat.m_uncomp_size),'\0');
        if (!mz_zip_reader_extract_to_mem(zip,found->second,text.data(),text.size(),0))
            throw std::runtime_error("Could not verify the selected ZIP entry. Download a fresh copy.");
        return text;
    }
};
} // namespace bp
