// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "../../../vendor/quickjs-ng/quickjs.h"
#include "vencord_runtime.hpp"
#include "source_entry.hpp"
#include "repository_pin.hpp"
#include "../plugin_archive.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <windows.h>

namespace bp::vencord {
namespace fs = std::filesystem;

struct Output {
    std::string name;
    std::string script;
    bool media{}, control{};
};

inline bool generated(const fs::path& file) {
    return file.filename().wstring().ends_with(L".vencord.js");
}

// git archive records the source revision in the ZIP end record's comment.
// Treat it as display metadata only. Never consult a local checkout.
inline std::string_view archiveRevision(std::string_view data) {
    constexpr size_t header = 22;
    for (const size_t length : {40u, 64u}) {
        if (data.size() < header + length) continue;
        const auto end = data.substr(data.size() - header - length);
        if (!end.starts_with("PK\x05\x06") || end[20] != static_cast<char>(length) || end[21] != 0) continue;
        const auto hex = end.substr(header);
        if (hex.find_first_not_of("0123456789abcdef") == std::string_view::npos) return hex;
    }
    return {};
}

struct Source {
    fs::path root;
    // A standalone userplugin grants the compiler one file. Do not search
    // neighboring files in Downloads or a different plugin's source tree.
    fs::path single;
    PluginArchive* archive = nullptr; // relative imports inside the selected ZIP
    std::string prefix;
    std::optional<std::string> repositoryRoot;
    PluginArchive* modules = nullptr; // only explicit @ aliases and framework modules
    void useModules(PluginArchive* shared) {
        // A complete project owns its dependencies. Never mix two revisions.
        if (repositoryRoot) modules=archive;
        else if (shared && !shared->entries().empty()) {
            repositoryRoot=shared->entries().front().repositoryRoot;
            if (repositoryRoot) modules=shared;
        }
    }
    static constexpr size_t sourceLimit = 4u * 1024 * 1024;
    size_t remaining = sourceLimit;
    unsigned requests{}, loaded{};
    ULONGLONG began = GetTickCount64();

    // Large dependency trees can contain over a hundred actual modules.
    // Do not charge a small import for the larger ceiling. Missing aliases
    // and one unusually large source cannot extend the time on their own.
    static constexpr ULONGLONG budget(size_t bytes, unsigned files) {
        if (files < 32 || bytes <= 256 * 1024) return 1800;
        return 1800 + (std::min)(size_t(1800), (bytes - 256 * 1024) / 128);
    }
    bool expired() const {
        return GetTickCount64()-began >= budget(sourceLimit-remaining,loaded);
    }

    // This function exists only in the disposable compiler realm. The
    // importer still reads every original, applies its size and path limits,
    // resolves each dependency and checks capabilities on every import.
    static JSValue translation(JSContext* ctx, JSValueConst, int argc, JSValueConst* args) {
        auto& input = *static_cast<Source*>(JS_GetContextOpaque(ctx));
        auto* zip = input.modules;
        if (!zip || zip->isFolder() || !input.repositoryRoot ||
            (argc != 1 && argc != 3) || !JS_IsString(args[0])) return JS_UNDEFINED;
        try {
            const auto string = [ctx](JSValueConst value) {
                size_t size{};
                const auto* text = JS_ToCStringLen(ctx,&size,value);
                if (!text) throw std::bad_alloc();
                const auto release = [ctx](const char* p){ JS_FreeCString(ctx,p); };
                const std::unique_ptr<const char,decltype(release)> owned(text,release);
                return std::string(text,size);
            };
            const auto file = string(args[0]);
            if (!file.starts_with("@") || file.size()>768) return JS_UNDEFINED;
            const auto key = *input.repositoryRoot + '\0' + file;
            auto& saved = zip->translations_;
            if (argc == 3) {
                if (saved.size() >= 256 || zip->translationBytes_ >= PluginArchive::translationLimit ||
                    !JS_IsString(args[1]) || !JS_IsString(args[2])) return JS_UNDEFINED;
                PluginArchive::Translation value{string(args[1]),string(args[2])};
                const auto bytes = key.size()+value.esm.size()+value.common.size();
                if (bytes <= PluginArchive::translationLimit - zip->translationBytes_ &&
                    saved.emplace(key,std::move(value)).second) zip->translationBytes_ += bytes;
                return JS_UNDEFINED;
            }
            const auto hit = saved.find(key);
            if (hit == saved.end()) return JS_UNDEFINED;
            const auto& value = hit->second;
            auto pair = JS_NewArray(ctx);
            if (JS_IsException(pair)) return JS_EXCEPTION;
            const auto set = [&](uint32_t i, const std::string& data) {
                auto text = JS_NewStringLen(ctx,data.data(),data.size());
                return !JS_IsException(text) && JS_SetPropertyUint32(ctx,pair,i,text)>=0;
            };
            if (set(0,value.esm) && set(1,value.common)) return pair;
            JS_FreeValue(ctx,pair);
            return JS_EXCEPTION;
        } catch (...) { return JS_ThrowOutOfMemory(ctx); }
    }


    static JSValue read(JSContext* ctx, JSValueConst, int argc, JSValueConst* args) {
        auto& source = *static_cast<Source*>(JS_GetContextOpaque(ctx));
        if (argc != 1 || !JS_IsString(args[0]) || ++source.requests > 1024)
            return JS_ThrowRangeError(ctx, "Too many module lookups.");
        size_t bytes{};
        const char* raw = JS_ToCStringLen(ctx, &bytes, args[0]);
        if (!raw) return JS_EXCEPTION;
        std::string name(raw, bytes);
        JS_FreeCString(ctx, raw);
        // Only the compiler can request the archive's own root manifest.
        // It emits the repository name alone, never the manifest or a local file.
        if (name == "~git-remote") {
            if (!source.modules || !source.repositoryRoot) return JS_UNDEFINED;
            try {
                auto manifest = source.modules->read(*source.repositoryRoot + "package.json",
                    (std::min)(source.remaining, size_t(64 * 1024)));
                if (!manifest) return JS_UNDEFINED;
                source.remaining -= manifest->size();
                return JS_NewStringLen(ctx, manifest->data(), manifest->size());
            } catch (const std::runtime_error& error) {
                return JS_ThrowTypeError(ctx, "%s", error.what());
            }
        }
        // Repository aliases never fall through to the plugin folder or disk.
        std::string prefix = source.prefix;
        auto* files=source.archive;
        if (name.starts_with("@")) {
            if (!source.modules || !source.repositoryRoot) return JS_UNDEFINED;
            files=source.modules;
            struct Root { std::string_view alias, folder; };
            constexpr Root roots[] = {
                {"@api/", "src/api/"}, {"@plugins/", "src/plugins/"}, {"@webpack/", "src/webpack/"},
                {"@debug/", "src/debug/"}, {"@components/", "src/components/"}, {"@utils/", "src/utils/"},
                {"@shared/", "src/shared/"}, {"@vencord/discord-types/enums/", "packages/discord-types/enums/"}
            };
            for (auto [alias, folder] : roots) {
                if (!name.starts_with(alias)) continue;
                prefix = *source.repositoryRoot;
                prefix.append(folder);
                name.erase(0, alias.size());
                break;
            }
        }
        if (name.empty() || name.size() > 512 || name.front() == '/' ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-") != std::string::npos)
            return JS_ThrowTypeError(ctx, "Invalid module path.");
        try {
            fs::path path = source.root;
            fs::path relative(name);
            if (!files && !source.single.empty()) {
                if (relative!=fs::path(L"index"+source.single.extension().wstring()))
                    return JS_ThrowTypeError(ctx, "For local imports, put the plugin and its files in a folder with index.ts or index.tsx.");
                relative=source.single;
            }
            const auto ext = relative.extension();
            if (ext != L".ts" && ext != L".tsx" && ext != L".js" && ext != L".jsx" && ext != L".css" && ext != L".txt")
                return JS_ThrowTypeError(ctx, "Unsupported module type.");
            if (files) {
                auto text = files->read(prefix + name, (std::min)(source.remaining, size_t(1024*1024)));
                if (!text) return JS_UNDEFINED;
                source.remaining -= text->size();
                ++source.loaded;
                return JS_NewStringLen(ctx, text->data(), text->size());
            }
            for (const auto& part : relative) {
                if (part.empty() || part.native().back() == L'.')
                    return JS_ThrowTypeError(ctx, "Import must stay inside the selected folder.");
                path /= part;
                const auto attrs = GetFileAttributesW(path.c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES) return JS_UNDEFINED;
                if (attrs & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|
                             FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))
                    return JS_ThrowTypeError(ctx, "Use local source files. Links and online-only files cannot be imported.");
            }
            if (!fs::is_regular_file(path)) return JS_UNDEFINED;
            if (fs::canonical(path) != path || fs::hard_link_count(path) != 1)
                return JS_ThrowTypeError(ctx, "Choose regular source files inside the plugin folder.");
            const auto length = fs::file_size(path);
            if (length > source.remaining || length > 1024*1024)
                return JS_ThrowRangeError(ctx, "Source exceeds 1 MiB per module or 4 MiB total.");
            std::string text(static_cast<size_t>(length), '\0');
            if (!std::ifstream(path, std::ios::binary).read(text.data(), static_cast<std::streamsize>(length)))
                return JS_ThrowTypeError(ctx, "Could not read module %s", name.c_str());
            source.remaining -= text.size();
            ++source.loaded;
            return JS_NewStringLen(ctx, text.data(), text.size());
        } catch (const std::runtime_error& error) {
            if (files) return JS_ThrowTypeError(ctx, "%s", error.what());
            return JS_ThrowTypeError(ctx, "Could not open module %s", name.c_str());
        } catch (...) {
            return JS_ThrowTypeError(ctx, "Could not open module %s", name.c_str());
        }
    }
};

struct Value {
    JSContext* ctx;
    JSValue v;
    Value(JSContext* context, JSValue value) : ctx(context), v(value) {}
    Value(const Value&) = delete;
    ~Value() { JS_FreeValue(ctx, v); }
    Value get(const char* key) const { return {ctx, JS_GetPropertyStr(ctx, v, key)}; }
    std::string string() const {
        size_t n{};
        const char* s = JS_ToCStringLen(ctx, &n, v);
        if (!s) throw std::runtime_error("Could not read compiler output.");
        const std::string result(s,n);
        JS_FreeCString(ctx,s);
        return result;
    }
    void check() const {
        if (!JS_IsException(v)) return;
        Value error(ctx, JS_GetException(ctx));
        throw std::runtime_error("Vencord import failed. " + error.string().substr(0, 320));
    }
};

// Use a disposable compiler context. Only static imports are followed.
// Compile-only validation below cannot invoke the plugin's entry point.
inline Output compileSource(Source& source, const std::string& filename, const std::string& folder) {
    std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> runtime(JS_NewRuntime(), JS_FreeRuntime);
    if (!runtime) throw std::runtime_error("Could not start the local compiler.");
    JS_SetMemoryLimit(runtime.get(), 96u * 1024 * 1024);
    JS_SetMaxStackSize(runtime.get(), 512u * 1024);
    JS_SetInterruptHandler(runtime.get(), [](JSContext*, void* data) -> int {
        return static_cast<Source*>(data)->expired();
    }, &source);
    std::unique_ptr<JSContext, decltype(&JS_FreeContext)> realm(JS_NewContext(runtime.get()), JS_FreeContext);
    auto* ctx = realm.get();
    if (!ctx) throw std::runtime_error("Could not create the local compiler context.");
    JS_SetContextOpaque(ctx, &source);
    Value global(ctx, JS_GetGlobalObject(ctx));
    JS_SetPropertyStr(ctx, global.v, "sharedTranslation", JS_NewCFunction(ctx, Source::translation, "sharedTranslation", 3));
    JS_SetPropertyStr(ctx, global.v, "readSource", JS_NewCFunction(ctx, Source::read, "readSource", 1));
    const auto compiler = compilerCode();
    Value ready(ctx, JS_Eval(ctx, compiler.c_str(), compiler.size(), "<importer>", JS_EVAL_TYPE_GLOBAL));
    ready.check();
    auto fn = global.get("compilePlugin");
    Value file(ctx, JS_NewString(ctx, filename.c_str()));
    Value selected(ctx, JS_NewStringLen(ctx, folder.data(), folder.size()));
    // A local plugin can opt into the same framework via the verified
    // catalog cache. The framework revision never comes from a local file.
    const bool repository = source.modules && source.repositoryRoot.has_value();
    const auto hash = repository ? archiveRevision(source.modules->bytes()) : std::string_view{};
    Value revision(ctx, hash.empty() ? JS_UNDEFINED : JS_NewStringLen(ctx, hash.data(), hash.size()));
    JSValueConst args[] = {file.v, selected.v, JS_NewBool(ctx, repository), revision.v};
    Value output(ctx, JS_Call(ctx, fn.v, JS_UNDEFINED, 4, args));
    output.check();
    Output package;
    if (filename.empty()) {
        if (!repository) throw std::runtime_error("A setting view requires a repository.");
        package.script = output.get("body").string();
        if (package.script.empty() || package.script.size()>1024*1024)
            throw std::runtime_error("Invalid Vencord setting controls.");
        return package;
    }
    package.name = output.get("name").string();
    package.media = JS_ToBool(ctx, output.get("media").v) == 1;
    package.control = JS_ToBool(ctx, output.get("control").v) == 1;
    package.script = "/**\n * @name " + package.name + "\n * @source Vencord\n";
    const auto dependencies = output.get("dependencies").string();
    if (!dependencies.empty()) package.script += " * @dependencies " + dependencies + "\n";
    const auto sprite = output.get("sprite").string();
    if (!sprite.empty()) package.script += " * @sprite " + sprite + "\n";
    if (package.media) package.script += package.control ? " * @media playback\n" : " * @media read\n";
    package.script += hostMarker;
    package.script += " */\n" + output.get("body").string();
    if (package.script.size() > 8*1024*1024) throw std::runtime_error("Compiled plugin exceeds 8 MiB.");
    auto checkSource = package.script;
    if (!attachHost(checkSource)) throw std::runtime_error("Unsupported plugin host version.");
    Value check(ctx, JS_Eval(ctx, checkSource.c_str(), checkSource.size(), "<source>",
        JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY));
    check.check();
    return package;
}

// Only the exact pinned archive used by Discover may supply framework
// modules to other local sources. Read and verify it once per selection.
inline std::shared_ptr<PluginArchive> verifiedModules(const fs::path& root) {
    const auto file=root/L".local"/repository::cacheFile;
    if (!file.is_absolute() || file.native().starts_with(L"\\\\") ||
        GetDriveTypeW(file.root_path().c_str())==DRIVE_REMOTE || !fs::is_regular_file(file) ||
        fs::canonical(file)!=file || fs::hard_link_count(file)!=1 ||
        (GetFileAttributesW(file.c_str())&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|
            FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) ||
        fs::file_size(file)!=repository::size) throw std::runtime_error("Missing source cache.");
    std::string bytes(repository::size,'\0');
    std::ifstream input(file,std::ios::binary);
    if (!input.read(bytes.data(),static_cast<std::streamsize>(bytes.size())) ||
        input.peek()!=std::ifstream::traits_type::eof() || !repository::verified(bytes))
        throw std::runtime_error("Source verification failed.");
    auto zip=std::make_shared<PluginArchive>(PluginArchive::Repository{std::move(bytes)});
    if (zip->entries().empty() || !zip->entries().front().repositoryRoot)
        throw std::runtime_error("Missing source root.");
    return zip;
}

inline SettingViews SettingViews::fromCache(const fs::path& root) {
    const auto zip=verifiedModules(root);
    Source source;
    source.useModules(zip.get());
    return SettingViews(compileSource(source,{},{}).script);
}

inline Output compile(fs::path selected,PluginArchive* shared=nullptr) {
    selected = fs::absolute(selected).lexically_normal();
    if (GetFileAttributesW(selected.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
        throw std::runtime_error("Choose an existing, unlinked plugin folder or entry file.");
    if (fs::is_directory(selected)) {
        for (const auto name : indexFiles)
            if (fs::is_regular_file(selected / name)) { selected /= name; break; }
    }
    if (!entry(selected) || !fs::is_regular_file(selected))
        throw std::runtime_error("Choose a Vencord .ts or .tsx plugin, or a folder with an index file.");
    Source source;
    source.useModules(shared);
    source.root = fs::canonical(selected.parent_path());
    if (source.root != selected.parent_path())
        throw std::runtime_error("Choose an unlinked plugin folder.");
    if (singleEntry(selected)) {
        source.single=selected.filename();
        const auto stem=selected.stem().u8string();
        return compileSource(source,"index"+selected.extension().string(),std::string(stem.begin(),stem.end()));
    }
    const auto folder = source.root.filename().u8string();
    return compileSource(source,selected.filename().string(),std::string(folder.begin(),folder.end()));
}

inline Output compile(PluginArchive& archive, const PluginArchive::Entry& item,PluginArchive* shared=nullptr) {
    const auto split = item.key.rfind('/') + 1;
    Source source;
    source.archive = &archive;
    source.prefix = item.key.substr(0,split);
    source.repositoryRoot = item.repositoryRoot;
    source.useModules(shared);
    return compileSource(source,item.key.substr(split),item.repositoryRoot ? item.label : std::string{});
}

inline void publish(const fs::path& path, const std::string& data) {
    const auto partial = path.parent_path() / (L"import-" + std::to_wstring(GetCurrentProcessId()) +
        L"-" + std::to_wstring(GetTickCount64()) + L".tmp");
    const HANDLE file = CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Could not stage this plugin.");
    DWORD written{};
    const bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size();
    CloseHandle(file);
    if (!ok || !MoveFileW(partial.c_str(), path.c_str())) {
        DeleteFileW(partial.c_str());
        throw std::runtime_error("Could not save the plugin. Check for a file with the same name.");
    }
}
} // namespace bp::vencord
