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
namespace vencord { struct Source; }
// ZIP inputs own their bytes. Explicitly selected repository folders resolve
// modules under that folder only. Neither mode falls back to the other.
class PluginArchive {
    struct Reader {
        mz_zip_archive zip{};
        ~Reader() { if (zip.m_pState) mz_zip_reader_end(&zip); }
    };
    std::filesystem::path path_;
    std::string bytes_;
    Reader reader_;
    std::map<std::string, mz_uint> files_;
    // One immutable ZIP can supply many entries. Reuse only pure compiler
    // output for shared modules. Never keep a JS value or a plugin instance.
    struct Translation { std::string esm, common; };
    static constexpr size_t translationLimit = 2 * 1024 * 1024;
    size_t translationBytes_{};
    std::map<std::string, Translation> translations_;
    friend struct vencord::Source;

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
    bool folder_ = false;

    // Never enumerate a checkout recursively. The chooser inspects entry files
    // only. The compiler requests referenced modules under known source roots.
    static bool ordinary(const std::filesystem::path& path, bool directory) {
        const auto attr = GetFileAttributesW(path.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
            static_cast<bool>(attr & FILE_ATTRIBUTE_DIRECTORY) == directory;
    }
    void indexFolder() {
        namespace fs = std::filesystem;
        path_ = fs::absolute(path_).lexically_normal();
        const auto src = path_ / L"src", plugins = src / L"plugins";
        if (!ordinary(path_,true) || fs::canonical(path_) != path_ ||
            !ordinary(src,true) || !ordinary(plugins,true))
            throw std::runtime_error("Choose the Vencord folder containing src/plugins, without linked folders.");
        size_t visited = 0;
        for (const auto& folder : fs::directory_iterator(plugins)) {
            if (++visited > 4096) throw std::runtime_error("Too many folders in src/plugins.");
            if (!ordinary(folder.path(),true)) continue;
            const auto utf8 = folder.path().filename().u8string();
            const std::string name(utf8.begin(),utf8.end());
            if (name.empty() || name.front()=='.' || name.back()=='.' || name=="node_modules" ||
                name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != name.npos) continue;
            for (const auto file : {"index.tsx","index.ts","index.jsx","index.js"}) {
                if (!ordinary(folder.path()/file,false)) continue;
                entries_.push_back({"src/plugins/"+name+"/"+file,name,false,std::string{}});
                if (entries_.size()>512) throw std::runtime_error("Choose a repository with at most 512 plugins.");
                break;
            }
        }
        if (entries_.empty()) throw std::runtime_error("No Vencord plugin entry points found under src/plugins.");
        std::sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b){return a.key < b.key;});
    }
    std::optional<std::string> readFolder(const std::string& key, size_t limit) const {
        namespace fs = std::filesystem;
        if (!(key.starts_with("src/") || key.starts_with("packages/discord-types/enums/") || key=="package.json"))
            throw std::runtime_error("Module outside repository source folders.");
        if (!ordinary(path_,true)) throw std::runtime_error("Reopen the original Vencord folder.");
        auto path = path_;
        const fs::path relative(key);
        for (const auto& part : relative.parent_path()) {
            path /= part;
            if (!ordinary(path,true)) return {};
        }
        path /= relative.filename();
        if (!ordinary(path,false)) return {};
        if (!fs::is_regular_file(path) || fs::canonical(path)!=path || fs::hard_link_count(path)!=1)
            throw std::runtime_error("Choose regular unlinked files inside the repository.");
        const auto length = fs::file_size(path);
        if (length > limit) throw std::runtime_error("Repository file exceeds the import size limit.");
        std::string text(static_cast<size_t>(length),'\0');
        if (!std::ifstream(path,std::ios::binary).read(text.data(),static_cast<std::streamsize>(length)))
            throw std::runtime_error("Could not read a repository source file.");
        return text;
    }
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
    // Repository bytes are owned for the whole chooser lifetime. No unpacking
    // or reopening of a cache file occurs when the user chooses a plugin.
    struct Repository { std::string bytes; };
    explicit PluginArchive(Repository source) : bytes_(std::move(source.bytes)) {
        if (bytes_.empty() || bytes_.size()>32*1024*1024 ||
            !mz_zip_reader_init_mem(&reader_.zip,bytes_.data(),bytes_.size(),MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY))
            throw std::runtime_error("Cannot open the source archive.");
        index(Filter::plugins);
    }
    explicit PluginArchive(const std::filesystem::path& path, Filter filter=Filter::plugins) : path_(path) {
        if (path.native().starts_with(L"\\\\") || GetDriveTypeW(path.root_path().c_str())==DRIVE_REMOTE)
            throw std::runtime_error("Choose a ZIP on a local drive.");
        if (filter!=Filter::themes && std::filesystem::is_directory(path)) {
            folder_ = true;
            indexFolder();
            return;
        }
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
    bool isFolder() const { return folder_; }
    const std::vector<Entry>& entries() const { return entries_; }
    const std::filesystem::path& path() const { return path_; }
    const std::string& bytes() const { return bytes_; }
    size_t translationBytes() const { return translationBytes_; }

    std::optional<std::string> read(const std::string& key, size_t limit) {
        if (!safe(key)) throw std::runtime_error("Invalid module path in ZIP.");
        if (folder_) return readFolder(key,limit);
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
