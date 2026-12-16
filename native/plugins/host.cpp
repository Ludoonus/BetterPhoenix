// SPDX-License-Identifier: Apache-2.0
#include "host.hpp"
#include "music.hpp"
#include "plugin_store.hpp"
#include "folder_package.hpp"
#include "bd_metadata.hpp"
#include "worker.hpp"
#include "builtin_catalog.hpp"
#include <memory>
#include "compat/js_compat.hpp"
#include "compat/source_import.hpp"
#include <fstream>
#include <list>
#include <set>
#include <algorithm>
#include <cctype>
#include <iterator>

#pragma comment(lib, "user32.lib")

namespace bp {

namespace {

std::wstring narrowToWide(const std::string& text) {
    if (text.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring out(n > 0 ? n - 1 : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), n);
    return out;
}

std::string wideToNarrow(const std::wstring& text) {
    if (text.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

// Isolated so callers keep C++ objects without SEH conflicts (C2712).
bool callEntry(BPHPluginEntryFn entry, const BPHHost* host, const BPHManifest* manifest) {
    __try { return entry(host, manifest); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void callExit(BPHPluginExitFn exit) {
    __try { if (exit) exit(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

struct HostCtx { PluginInfo* info; PluginHost* host; };

void copyWide(wchar_t* dst, size_t dstChars, const wchar_t* src) {
    size_t i = 0;
    for (; i + 1 < dstChars && src[i]; ++i) dst[i] = src[i];
    dst[i] = L'\0';
}

bool isScript(const fs::path& file) {
    return vencord::generated(file) || bd::script(file);
}

PluginInfo scriptInfo(const fs::path& file, const std::string* packaged = nullptr) {
    PluginInfo info;
    info.runtime = L"js";
    info.capabilities = BPH_CAP_OVERLAY | BPH_CAP_SETTINGS;
    info.directory = file.parent_path();
    info.entryFile = file;
    info.singleFile = true;
    info.name = file.stem().stem().wstring();
    std::error_code ec;
    if ((packaged ? packaged->size() : fs::file_size(file, ec)) > 8 * 1024 * 1024 || ec) {
        info.status = L"Script is unreadable or larger than 8 MiB";
        return info;
    }
    std::string header;
    if (packaged) header = packaged->substr(0,8192);
    else {
        std::ifstream input(file, std::ios::binary);
        header.resize(8192);
        input.read(header.data(), static_cast<std::streamsize>(header.size()));
        header.resize(static_cast<size_t>(input.gcount()));
    }
    const auto start = header.find("/**");
    const auto end = header.find("*/", start);
    if (start == std::string::npos || end == std::string::npos) {
        info.status = L"Expected a BetterDiscord metadata header";
        return info;
    }
    const auto field = [&](std::string tag) {
        const auto at = header.find(tag, start);
        if (at >= end) return std::wstring();
        const auto first = header.find_first_not_of(" \t", at + tag.size());
        if (first >= end) return std::wstring();
        auto part = header.substr(first, std::min(end, header.find_first_of("\r\n", first)) - first);
        part.erase(part.find_last_not_of(" \t") + 1);
        return narrowToWide(part);
    };
    if (!vencord::generated(file)) {
        const auto tags=bd::parse(header);
        info.id=narrowToWide(tags.first("name"));
        info.version=narrowToWide(tags.first("version"));
        info.author=narrowToWide(tags.first("author"));
        info.description=narrowToWide(tags.first("description"));
        // Reuse the bounded metadata read. A settings import must never
        // need to execute a plugin, its dependency or its installer.
        const auto prefix=std::string_view(header).substr(end+2);
        info.librarySettings=prefix.find("BDFDB_Global.started")!=prefix.npos ||
            prefix.find("BDFDB_Global.loaded")!=prefix.npos ||
            prefix.find("BDFDB_Global.PluginUtils.buildPlugin")!=prefix.npos;
    } else {
        info.id = field("@name ");
        info.version = field("@version ");
        info.author = field("@author ");
        const auto names = field("@dependencies ");
        for (size_t first = 0; first < names.size();) {
            const auto comma = names.find(L',', first);
            const auto name = names.substr(first, comma - first);
            if (name.empty() || name.size() > 80 || info.dependencies.size() >= 32 ||
                name.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.- ()") != name.npos) {
                info.status = L"Invalid dependency list. Import the original source again.";
                return info;
            }
            info.dependencies.push_back(name);
            if (comma == names.npos) break;
            first = comma + 1;
        }
    }
    if (vencord::generated(file)) {
        const auto media = field("@media ");
        if (media == L"playback" || media == L"read") info.capabilities |= BPH_CAP_MEDIA_READ;
        if (media == L"playback") info.capabilities |= BPH_CAP_MEDIA_CONTROL;
    }
    if (info.id.empty() || info.id.size() > 128) {
        info.status = L"Missing or invalid @name";
        return info;
    }
    const auto sprite = vencord::generated(file) ? field("@sprite ") : vencord::cachedSprite(header);
    if (!sprite.empty() && vencord::registeredSprite(sprite)) {
        const auto cache = info.directory.parent_path() / L".local" / L"bundled";
        info.spriteFile = cache / sprite;
        if (!fs::is_regular_file(info.spriteFile)) info.spriteFile = info.directory / sprite;
    }
    info.name = info.id;
    info.available = true;
    return info;
}

bool compatible(const PluginInfo& owner,const PluginInfo& required) {
    const auto rule=owner.versionRules.find(required.id);
    return rule==owner.versionRules.end() || package::versions::accepts(rule->second,required.version);
}

std::wstring switchOwner(const PluginInfo& p, const fs::path& workspace) {
    // The activation belongs to this installation, independent from saved settings.
    const auto file = p.entryFile.lexically_relative(workspace).generic_wstring();
    return L"enabled:" + std::to_wstring(p.capabilities) + L":" + std::to_wstring(p.id.size()) +
        L":" + p.id + L":" + p.runtime + L":" + file;
}

} // namespace

struct PluginHost::Impl {
    fs::path workspace;
    const MediaMode mediaMode;
    std::list<PluginInfo> plugins;
    struct PendingSwitch {
        PluginInfo* root;
        bool enabled;
        std::vector<PluginInfo*> changed,started,order;
    };
    std::optional<PendingSwitch> pending;
    fs::path workerApp;
    std::string panelCss;
    uint64_t inspection{};
    PanelAppearance appearance;
    std::map<std::wstring, std::unique_ptr<addon::Worker>> workers;

    std::set<std::string> enabledKeys;
    PluginRegistrySnapshot snapshot, lastPublished;
    compat::PluginCatalog catalog;
    compat::ThemeCatalog themes;
    compat::PluginRequests requests;
    compat::PageRequests pages;
    compat::DraftRequests drafts;
    compat::PublicControls shared;
    std::function<void(unsigned)> pendingModules;
    std::function<void(bool,bool)> commandWindow;
    std::function<bool()> settingsShortcut;
    bool workerRegistry = false;

    void refreshCatalog() {
        std::vector<compat::PluginRecord> entries;
        for (const auto& p : plugins) {
            if (!p.available) continue;
            entries.push_back({wideToNarrow(p.id), wideToNarrow(p.name),
                p.singleFile ? wideToNarrow(p.entryFile.filename().wstring()) : std::string{},
                wideToNarrow(p.version), wideToNarrow(p.author), wideToNarrow(p.description)});
        }
        if (entries == catalog.entries) return;
        catalog.entries.swap(entries);
        ++catalog.revision;
        if (!workerRegistry) snapshot.revision = catalog.revision;
    }

    // Snapshot configuration, independent of the order in which workers
    // start. Only single-file addons have an unambiguous file alias.
    void refreshRegistry(bool publish = true, bool force = false) {
        if (workerRegistry) return;
        std::set<std::string> keys;
        std::set<std::wstring> ids;
        for (const auto& p : plugins) ids.insert(p.id);
        for (const auto& p : plugins) {
            if (!p.available || !p.enabled) continue;
            keys.insert(wideToNarrow(p.id));
            if (p.singleFile) {
                const auto file = p.entryFile.filename().wstring();
                if (!ids.contains(file)) keys.insert(wideToNarrow(file));
            }
        }
        if (enabledKeys != keys) {
            enabledKeys.swap(keys);
            snapshot.keys.clear();
            for (const auto& key : enabledKeys) {
                snapshot.keys.append(key);
                snapshot.keys.push_back('\0');
            }
        }
        snapshot.menu.clear();
        for (const auto& [id,worker]:workers) {
            const auto& record=worker->controls();
            if (record.empty()) continue;
            const auto key=wideToNarrow(id);
            if (!enabledKeys.contains(key) || snapshot.menu.size()+key.size()+record.size()+2>compat::maxMenuBytes)
                continue;
            snapshot.menu.append(key).push_back('\0');
            snapshot.menu.append(record).push_back('\0');
        }
        if (publish && (force || snapshot != lastPublished)) {
            for (auto& [id, worker] : workers) worker->setRegistry(snapshot);
            lastPublished = snapshot;
        }
    }

    Impl(fs::path ws, MediaMode mode) : workspace(std::move(ws)), mediaMode(mode) {}
    fs::path root() const { return workspace / L"plugins"; }
    PluginInfo* byId(const std::wstring& id) {
        for (auto& p : plugins) if (p.id == id) return &p;
        return nullptr;
    }
};

PluginHost::PluginHost(fs::path workspace, HWND, MediaMode mode)
    : impl_(new Impl(std::move(workspace), mode)) {}

void PluginHost::setPanelCss(const std::string& css, const PanelAppearance& appearance) {
    if (css.size()>maxPanelCssBytes || css.find('\0')!=std::string::npos)
        throw std::runtime_error("Invalid compiled plugin stylesheet.");
    if (!appearance.valid()) throw std::runtime_error("Invalid plugin appearance.");
    const auto sheetChanged=impl_->panelCss!=css;
    if (!sheetChanged && impl_->appearance==appearance) return;
    impl_->panelCss=css;
    impl_->appearance=appearance;
    for (auto& [id,worker] : impl_->workers) worker->setPanelCss(css,appearance);
    for (const auto& p : impl_->plugins) if (p.jsRuntime) {
        const auto runtime=static_cast<compat::JsCompatRuntime*>(p.jsRuntime);
        runtime->setPanelAppearance(appearance);
        if (sheetChanged) runtime->setPanelCss(css);
    }
}

bool PluginHost::takeStyleSource(const std::wstring& id,std::string& source,RelativeRounding& rounding) {
    const auto* p=impl_->byId(id);
    return p && p->running && p->jsRuntime &&
        static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->takeStyleSource(source,&rounding);
}

StylePalette PluginHost::pluginPalette(PanelAppearance::Mode mode,unsigned reserved,RelativeRounding* rounding) const {
    if (rounding) *rounding=RelativeRounding::inherit;
    StylePalette result;
    result.mode=mode;
    // Worker map order is stable across restarts. Removing a plugin
    // immediately exposes the next lower layer, including the empty set.
    for (const auto& [id,worker]:impl_->workers)
        result.merge(worker->colors(mode,rounding),reserved);
    return result;
}

void PluginHost::setThemeLibrary(const std::vector<compat::PluginRecord>& entries, uint32_t enabled, bool useQuickCss) {
    auto& snapshot = impl_->snapshot.themes;
    snapshot = compat::ThemeSnapshot::build(entries, snapshot.revision + 1, enabled, useQuickCss);
    impl_->themes.adopt(snapshot);
    impl_->refreshRegistry();
}

void PluginHost::confirmThemes(uint32_t enabled, bool useQuickCss) {
    impl_->snapshot.themes.useQuickCss = useQuickCss;
    impl_->snapshot.themes.enabled = enabled;
    impl_->themes.adopt(impl_->snapshot.themes);
    // Also reconcile optimistic reads after rejected or cancelling requests.
    impl_->refreshRegistry(true, true);
}

bool PluginHost::hasThemeChanges() const { return !impl_->themes.pending.empty(); }

compat::ThemeChanges PluginHost::takeThemeChanges() {
    auto result = impl_->themes.take();
    for (auto& [id, worker] : impl_->workers) result.append(worker->takeThemeChanges());
    return result;
}

void PluginHost::adoptWorkerRegistry(const PluginRegistrySnapshot& snapshot) {
    // Worker startup already scanned the same workspace. Ordinary switches
    // only update enabled keys and never trigger another filesystem scan.
    if (impl_->workerRegistry && impl_->snapshot.revision != snapshot.revision) scan();
    const bool notify=impl_->workerRegistry && impl_->snapshot!=snapshot;
    impl_->workerRegistry = true;
    impl_->snapshot.keys = snapshot.keys;
    impl_->snapshot.themes = snapshot.themes;
    impl_->snapshot.menu = snapshot.menu;
    impl_->snapshot.revision = snapshot.revision;
    impl_->themes.adopt(snapshot.themes);
    impl_->catalog.revision=snapshot.revision;
    const auto& keys = snapshot.keys;
    impl_->enabledKeys.clear();
    for (size_t start = 0; start < keys.size();) {
        const auto end = keys.find('\0', start);
        if (end == std::string::npos) break;
        impl_->enabledKeys.emplace(keys, start, end - start);
        start = end + 1;
    }
    if (notify) for (const auto& p:impl_->plugins) if (p.jsRuntime)
        static_cast<compat::JsCompatRuntime*>(p.jsRuntime)->controlsChanged();
}

void PluginHost::isolateScripts(const fs::path& executable) { impl_->workerApp = executable; }

PluginHost::~PluginHost() { stopAll(); delete impl_; }

std::vector<PluginInfo> PluginHost::currentPlugins() const {
    return {impl_->plugins.begin(),impl_->plugins.end()};
}

std::vector<PluginInfo> PluginHost::scan() {
    if (switching()) return currentPlugins();
    std::list<PluginInfo> discovered;
    std::error_code ec;
    std::vector<fs::directory_entry> entries;
    for (const auto& entry : fs::directory_iterator(impl_->root(), ec)) entries.push_back(entry);
    // Discover only packages shipped by this build. User packages retain
    // precedence by ID and older unlisted bundles stay inactive.
    const auto builtin = impl_->workspace / L".local" / L"bundled";
    for (const auto* folder : bundled::folders) {
        const auto path = builtin / folder;
        if (fs::is_regular_file(path / L"plugin.json", ec)) entries.emplace_back(path);
    }
    for (const auto& entry : entries) {
        const auto attrs = GetFileAttributesW(entry.path().c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!entry.is_directory(ec)) {
            if (isScript(entry.path()) && entry.is_regular_file(ec)) discovered.push_back(scriptInfo(entry.path()));
            continue;
        }
        PluginInfo info;
        try {
            info=package::describe(entry.path());
            if (entry.path().parent_path()==builtin && std::any_of(discovered.begin(),discovered.end(),[&](const auto& p) {
                return _wcsicmp(p.id.c_str(),info.id.c_str())==0;
            })) continue;
            info.folderPackage=entry.path().parent_path()!=builtin && info.runtime==L"js";
        } catch (const std::exception& error) {
            info.directory=entry.path();
            info.name=entry.path().filename().wstring();
            info.status=narrowToWide(error.what());
        }
        discovered.push_back(std::move(info));
    }
    // Keep the original node alive. Both the DLL and HostCtx hold addresses
    // inside it, and JS packages must retain their single runtime across scans.
    std::unique_ptr<addon::Store> store;
    if (!discovered.empty()) {
        try { store = std::make_unique<addon::Store>(impl_->workspace); } catch (...) {}
    }
    for (auto& candidate : discovered) {
        if (candidate.id.empty()) continue;
        const auto duplicates = std::count_if(discovered.begin(), discovered.end(), [&](const auto& p) {
            return _wcsicmp(p.id.c_str(), candidate.id.c_str()) == 0;
        });
        if (duplicates > 1) {
            candidate.status = L"Duplicate plugin ID";
            candidate.available = false;
            candidate.enabled = false;
        } else if (candidate.available) {
            try {
                if (!store) throw std::runtime_error("Plugin storage unavailable");
                const auto settings = store->load(switchOwner(candidate, impl_->workspace));
                candidate.enabled = settings.contains("enabled") && settings.at("enabled") == "1";
                // Only the manager-owned built-in can inherit the old switch.
                if (settings.empty() && candidate.directory.parent_path() == builtin) {
                    std::ifstream previous(candidate.directory / L"state.json");
                    std::string text;
                    std::getline(previous, text);
                    candidate.enabled = text == "{\"enabled\":true}";
                }
                candidate.status = candidate.enabled ? L"Ready to start" : L"Disabled";
            } catch (...) {
                candidate.available = false;
                candidate.status = L"Check permissions on the portable data folder";
            }
        }
    }
    for (auto& old : impl_->plugins) {
        if (!old.running) continue;
        auto match = std::find_if(discovered.begin(), discovered.end(), [&](const auto& p) {
            return p.available && p.id == old.id && p.entryFile == old.entryFile &&
                p.runtime == old.runtime && p.version == old.version && p.dependencies == old.dependencies &&
                p.versionRules == old.versionRules &&
                p.spriteFile == old.spriteFile && p.capabilities == old.capabilities;
        });
        if (match == discovered.end()) stop(old.id);
    }
    std::list<PluginInfo> next;
    while (!discovered.empty()) {
        const auto& item = discovered.front();
        auto old = std::find_if(impl_->plugins.begin(), impl_->plugins.end(), [&](const auto& p) {
            return p.running && p.id == item.id;
        });
        if (old != impl_->plugins.end()) {
            old->name = item.name;
            old->author = item.author;
            old->description = item.description;
            next.splice(next.end(), impl_->plugins, old);
            discovered.pop_front();
        } else {
            next.splice(next.end(), discovered, discovered.begin());
        }
    }
    impl_->plugins.swap(next);
    impl_->refreshCatalog();
    // A package can disappear or change while its consumers are running.
    // Never leave a live consumer pointing at a retired prerequisite.
    if (!impl_->workerRegistry) {
        for (auto& p : impl_->plugins) {
            if (!p.available || p.dependencies.empty()) continue;
            if (!p.running) {
                const auto issue = plan(p.id, true).error;
                if (!issue.empty()) p.status = issue;
                continue;
            }
            for (const auto& key : p.dependencies) {
                const auto* required = impl_->byId(key);
                if (required && required->running && required->enabled && compatible(p,*required)) continue;
                const auto inactive = plan(p.id, false);
                if (!setEnabled(p.id, false, inactive.also))
                    for (const auto& consumer : inactive.order) stop(consumer);
                p.status = L"Stopped because " + key + L" is unavailable.";
                break;
            }
        }
    }
    impl_->refreshRegistry();
    return currentPlugins();
}

VisualState PluginHost::visuals(HWND client) const {
    if (!client) return VisualState::none;
    auto result=VisualState::none;
    for (const auto& [id,worker]:impl_->workers)
        result=combineVisuals(result,worker->visuals(client));
    for (const auto& plugin:impl_->plugins) {
        const auto* js=static_cast<const compat::JsCompatRuntime*>(plugin.jsRuntime);
        if (js) result=combineVisuals(result,js->visuals(client));
    }
    return result;
}

HWND PluginHost::keyboardPanel(const std::wstring& id) {
    const auto it = impl_->workers.find(id);
    if (it != impl_->workers.end()) return it->second->keyboardPanel();
    const auto* p = impl_->byId(id);
    return p && p->jsRuntime ? static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->keyboardPanel() : nullptr;
}

MusicSources PluginHost::musicSources(const std::wstring& id) {
    const auto* p = impl_->byId(id);
    if (!p || !p->running || !(p->capabilities & BPH_CAP_MEDIA_READ)) return {};
    if (auto it = impl_->workers.find(id); it != impl_->workers.end()) return it->second->musicSources();
    if (!p->jsRuntime) return {};
    auto* player = static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->mediaPlayer();
    if (!player) return {};
    const auto state = player->state();
    return {state.sources, state.selected, !state.source.empty()};
}

bool PluginHost::selectMusicSource(const std::wstring& id, const std::wstring& source) {
    const auto* p = impl_->byId(id);
    if (!p || !p->running || !(p->capabilities & BPH_CAP_MEDIA_READ) ||
        source.size() > 255 || source.find(L'\0') != std::wstring::npos) return false;
    if (auto it = impl_->workers.find(id); it != impl_->workers.end()) return it->second->selectMusicSource(source);
    if (!p->jsRuntime) return false;
    auto* player = static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->mediaPlayer();
    if (!player) return false;
    const auto state = player->state();
    if (state.selected == source) return true;
    if (!source.empty() && std::find(state.sources.begin(), state.sources.end(), source) == state.sources.end())
        return false;
    try {
        // Keep the user's choice separate from plugin-writable settings.
        // The same installation and capability set own the enable switch.
        addon::Store store(impl_->workspace);
        const auto owner = switchOwner(*p, impl_->workspace);
        const auto before = store.load(owner);
        auto next = before;
        if (source.empty()) next.erase("player");
        else next["player"] = wideToNarrow(source);
        if (!store.save(owner, before, next)) return false;
        player->select(source);
        return true;
    } catch (...) { return false; }
}

void PluginHost::setPublicControls(compat::PublicControls bridge) {
    bridge.read=[this](const std::string& id) {
        return compat::PublicControls::lookup(impl_->snapshot.menu,id);
    };
    impl_->shared=std::move(bridge);
}

void PluginHost::syncPublicControls(HWND client) {
    if (impl_->workerRegistry) return;
    bool changed=false;
    for (const auto& [id,worker]:impl_->workers)
        if (worker->receiveControls()) changed=true;
    if (changed) impl_->refreshRegistry();
    for (const auto& [id,worker]:impl_->workers) {
        const auto edit=worker->takeControlEdit(client);
        if (!edit || !impl_->enabledKeys.contains(wideToNarrow(id)) || !impl_->enabledKeys.contains(edit->plugin))
            continue;
        const auto target=impl_->workers.find(narrowToWide(edit->plugin));
        if (target==impl_->workers.end() || target->first==id || wideToNarrow(target->first)!=edit->plugin) continue;
        target->second->sendControlEdit(client,*edit);
    }
}

void PluginHost::setDraftRequests(compat::DraftRequests requests) {
    impl_->drafts=std::move(requests);
}
std::optional<compat::DraftRequest> PluginHost::takeDraftRequest(const std::wstring& id,HWND client) {
    const auto it=impl_->workers.find(id);
    if (it==impl_->workers.end()) return {};
    return it->second->takeDraftRequest(client);
}

void PluginHost::setPageRequests(compat::PageRequests requests) {
    impl_->pages=std::move(requests);
}

std::optional<compat::PageRequest> PluginHost::takePageRequest(HWND client) {
    for (const auto& [owner,worker]:impl_->workers) {
        auto request=worker->takePageRequest(client);
        if (!request || request->revision!=impl_->snapshot.revision) continue;
        const auto* source=impl_->byId(owner);
        if (!source || !source->running) continue;
        if (request->page==compat::SettingsPage::Plugin) {
            const auto* target=impl_->byId(narrowToWide(request->plugin));
            if (!target || !target->running || wideToNarrow(target->id)!=request->plugin) continue;
        }
        return request;
    }
    return {};
}

void PluginHost::setPluginRequests(compat::PluginRequests requests) {
    impl_->requests=std::move(requests);
}

bool PluginHost::hasRequest(const std::wstring& owner) const {
    const auto it=impl_->workers.find(owner);
    return it!=impl_->workers.end() && it->second->hasRequest();
}

std::optional<compat::PluginRequest> PluginHost::takeRequest(const std::wstring& owner) {
    const auto it=impl_->workers.find(owner);
    if (it==impl_->workers.end()) return {};
    const auto request=it->second->takeRequest();
    return request && requestCurrent(owner,*request) ? request : std::nullopt;
}

bool PluginHost::requestCurrent(const std::wstring& owner,const compat::PluginRequest& request) const {
    if (!impl_->workers.contains(owner) || request.revision!=impl_->snapshot.revision) return false;
    const auto* target=impl_->byId(narrowToWide(request.id));
    return target && target->available && wideToNarrow(target->id)==request.id &&
           target->enabled!=(request.action==compat::PluginAction::Enable);
}

bool PluginHost::pendingShortcut() const {
    for (const auto& [id,worker]:impl_->workers) if (worker->pendingShortcut()) return true;
    return false;
}

std::wstring PluginHost::shortcutSource(const std::wstring& id) const {
    if (const auto found=impl_->workers.find(id); found!=impl_->workers.end())
        return found->second->shortcutSource();
    const auto p=impl_->byId(id);
    return p && p->jsRuntime ? static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->shortcutSource() : std::wstring{};
}

bool PluginHost::shortcut(const std::wstring& id, WORD word,LONG ticket) {
    if (const auto found=impl_->workers.find(id); found!=impl_->workers.end())
        return found->second->shortcut(word,ticket);
    const auto p=impl_->byId(id);
    return p && p->jsRuntime && static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->shortcut(word);
}

LONG PluginHost::takeSettingsTicket(const std::wstring& id) {
    const auto worker=impl_->workers.find(id);
    return worker==impl_->workers.end() ? 0 : worker->second->takeSettingsTicket();
}

void PluginHost::setSettingsShortcut(std::function<bool()> request) {
    impl_->settingsShortcut=std::move(request);
}

void PluginHost::setPendingModules(std::function<void(unsigned)> notify) {
    impl_->pendingModules=std::move(notify);
}

unsigned PluginHost::pendingModules(const std::wstring& id) const {
    const auto it=impl_->workers.find(id);
    return it==impl_->workers.end()?0u:it->second->pendingModules();
}

void PluginHost::setCommandWindow(std::function<void(bool,bool)> notify) {
    impl_->commandWindow=std::move(notify);
}

std::uint64_t PluginHost::workerInstance(const std::wstring& id) const {
    const auto worker=impl_->workers.find(id);
    return worker==impl_->workers.end() ? 0 : worker->second->instance();
}

LONG PluginHost::commandRevision(const std::wstring& id) const {
    const auto it=impl_->workers.find(id);
    return it==impl_->workers.end()?0:it->second->commandRevision();
}

panel_inspection::Snapshot PluginHost::inspectStyles(const std::wstring& id) {
    const auto* p=impl_->byId(id);
    if (!p || !p->jsRuntime) return {};
    return static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->inspectStyles();
}

panel_inspection::Query PluginHost::requestStyles(unsigned count,uint64_t sheet) {
    panel_inspection::Query query;
    if (!count || count>maxPanelSelectors) return query;
    if (sheet!=panel_inspection::revision(impl_->panelCss)) {
        ++query.unavailable;
        return query;
    }
    if (!++impl_->inspection) ++impl_->inspection;
    query.ticket=impl_->inspection;
    query.sheet=sheet;
    query.size=count;
    query.matches.resize(count);
    query.expires=GetTickCount64()+1000;
    for (const auto& [id,worker]:impl_->workers) {
        if (worker->requestStyles(query.ticket)) query.waiting.push_back(id);
        else ++query.unavailable;
    }
    return query;
}

bool PluginHost::pollStyles(panel_inspection::Query& query) {
    const bool expired=GetTickCount64()>=query.expires;
    std::erase_if(query.waiting,[&](const auto& id) {
        const auto it=impl_->workers.find(id);
        panel_inspection::Snapshot result{};
        if (it!=impl_->workers.end()) {
            if (it->second->takeStyles(query.ticket,result)) {
                if (!query.include(result)) ++query.unavailable;
                return true;
            }
            if (!expired) return false;
        }
        ++query.unavailable;
        return true;
    });
    return query.waiting.empty();
}

bool PluginHost::requestCommands(const std::wstring& id,const std::string& request) {
    const auto it=impl_->workers.find(id);
    return it!=impl_->workers.end() && it->second->requestView(request,addon::Channel::Commands);
}

std::string PluginHost::commandView(const std::wstring& id,const std::string& request) {
    const auto* p=impl_->byId(id);
    if (!p || !p->jsRuntime) return {};
    return static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->commandView(request);
}

bool PluginHost::wantsNavigation() const {
    for (const auto& [id,worker]:impl_->workers) if (worker->wantsNavigation()) return true;
    for (const auto& plugin:impl_->plugins) if (plugin.jsRuntime &&
        static_cast<compat::JsCompatRuntime*>(plugin.jsRuntime)->wantsNavigation()) return true;
    return false;
}
void PluginHost::navigationChanged(HWND client) {
    if (!client || client!=clientWindow()) return;
    for (auto& [id,worker]:impl_->workers) worker->navigationChanged(client);
    for (auto& plugin:impl_->plugins) if (plugin.jsRuntime)
        static_cast<compat::JsCompatRuntime*>(plugin.jsRuntime)->navigationChanged(client);
}

bool PluginHost::hasSettings(const std::wstring& id) {
    const auto it = impl_->workers.find(id);
    if (it != impl_->workers.end()) return it->second->hasSettings();
    const auto* p = impl_->byId(id);
    return p && p->jsRuntime && static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->hasSettings();
}

std::string PluginHost::editSettings(const std::wstring& id, const std::string& request) {
    const auto* p = impl_->byId(id);
    if (!p || !p->jsRuntime) return {};
    auto* runtime=static_cast<compat::JsCompatRuntime*>(p->jsRuntime);
    if (request=="cached-dialog") {
        try {
            const auto controls=vencord::SettingViews::fromCache(impl_->workspace);
            return runtime->editSettings("dialog",&controls);
        } catch (const std::exception&) {
            return R"({"rows":[],"restart":false,"error":"Could not load the verified Vencord controls. Try Browse Vencord again."})";
        }
    }
    return runtime->editSettings(request);
}

std::string PluginHost::pluginLog(const std::wstring& id) const {
    const auto* p = impl_->byId(id);
    if (!p || !p->jsRuntime) return {};
    std::string snapshot;
    for (const auto& line : static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->pluginLog()) {
        snapshot += line;
        snapshot += "\r\n";
    }
    return snapshot;
}

bool PluginHost::requestLog(const std::wstring& id) {
    const auto it = impl_->workers.find(id);
    return it != impl_->workers.end() && it->second->requestView({},addon::Channel::ReadLog);
}

bool PluginHost::requestSettings(const std::wstring& id, const std::string& request) {
    const auto it = impl_->workers.find(id);
    return it != impl_->workers.end() && it->second->requestView(request,addon::Channel::Edit);
}

bool PluginHost::pollView(const std::wstring& id, std::string& response) {
    const auto it = impl_->workers.find(id);
    return it != impl_->workers.end() && it->second->pollView(response);
}

const PluginRegistrySnapshot& PluginHost::registrySnapshot() const { return impl_->snapshot; }
const std::string& PluginHost::panelCss() const { return impl_->panelCss; }
const PanelAppearance& PluginHost::panelAppearance() const { return impl_->appearance; }

bool PluginHost::settingsDialogOpen(const std::wstring& id) const {
    const auto* p=impl_->byId(id);
    return p && p->jsRuntime && static_cast<compat::JsCompatRuntime*>(p->jsRuntime)->settingsDialogOpen();
}

bool PluginHost::start(const std::wstring& id) { return loadModule(id,false); }
bool PluginHost::startSettings(const std::wstring& id) { return loadModule(id,true); }

bool PluginHost::loadModule(const std::wstring& id, bool settingsOnly) {
    auto* p = impl_->byId(id);
    if (!p || !p->available) return false;
    p->requestedData=0;
    if (settingsOnly && (!impl_->workerApp.empty() || !p->canConfigure())) return false;
    if (p->running) return true;
    // An isolated worker scans the installed copies again before evaluation.
    if (!settingsOnly && !p->versionRules.empty()) {
        const auto problem=plan(id,true).error;
        if (!problem.empty()) { p->status=problem; return false; }
    }
    if (p->runtime == L"js") {
        if (!fs::exists(p->entryFile) || (!p->spriteFile.empty() && !fs::exists(p->spriteFile))) { p->status = L"Plugin source or sprite is missing"; return false; }
        if (!impl_->workerApp.empty()) {
            auto worker = std::make_unique<addon::Worker>();
            if (!worker->launch(impl_->workerApp, impl_->workspace, *p, clientWindow(), impl_->panelCss, impl_->snapshot, false, impl_->appearance)) return false;
            impl_->workers[id] = std::move(worker);
            p->running = true;
            p->status = L"Running in a separate process";
            return true;
        }
        auto* runtime = new bp::compat::JsCompatRuntime(clientWindow(), settingsOnly ? fs::path{} : p->spriteFile, p->entryFile);
        if (p->folderPackage && p->spriteFile.empty() && !vencord::generated(p->entryFile))
            runtime->setPackageRoot(p->directory);
        runtime->setPanelAppearance(impl_->appearance);
        runtime->setPluginCatalog(impl_->catalog);
        runtime->setThemeCatalog(impl_->themes);
        if (settingsOnly) runtime->enableSettingsOnly();
        else {
            runtime->setPageRequests(impl_->pages);
            runtime->setDraftRequests(impl_->drafts);
            runtime->setPluginRequests(impl_->requests);
            runtime->setPendingModules(impl_->pendingModules);
            runtime->setCommandWindow(impl_->commandWindow);
            if (p->singleFile && vencord::generated(p->entryFile)) {
                runtime->setSettingsShortcut(impl_->settingsShortcut);
                runtime->setPublicControls(impl_->shared);
            }
        }
        runtime->setPluginLookup([this](const std::string& key) { return impl_->enabledKeys.contains(key); });
        runtime->setClientWindowResolver([this] { return clientWindow(); });
        runtime->setMotionPreference(motionPreference_);
        if (!settingsOnly) {
            runtime->enableSpeechOutput();
            runtime->enableAudioOutput();
        }
        // Use one passive, in-memory layer per visual JS package. Discord's
        // partial redraws cannot reliably retire a stale text row or sprite.
        if (p->spriteFile.empty() && (p->capabilities & BPH_CAP_OVERLAY)) runtime->enableNativePanel();
        if (!runtime->loadStorage(impl_->workspace, p->id) || !runtime->start()) {
            p->requestedData=runtime->requestedData();
            p->status = runtime->error(); delete runtime; return false;
        }
        if (!impl_->panelCss.empty()) runtime->setPanelCss(impl_->panelCss);
        if (p->singleFile && !runtime->hasLifecycle()) {
            p->status = L"Missing module.exports start() and stop()";
            delete runtime;
            return false;
        }
        if (settingsOnly && !runtime->hasSettings()) {
            p->status=L"This plugin doesn't expose a settings editor before it starts.";
            delete runtime;
            return false;
        }
        if (!settingsOnly && (p->capabilities & BPH_CAP_MEDIA_READ)) {
            try {
                std::shared_ptr<music::Player> media;
                if (impl_->mediaMode == MediaMode::system) {
                    const auto saved = addon::Store(impl_->workspace).load(switchOwner(*p, impl_->workspace));
                    const auto source = saved.contains("player") ? narrowToWide(saved.at("player")) : std::wstring{};
                    media = std::make_shared<music::Player>(nullptr, source);
                }
                runtime->connectMedia(std::move(media), (p->capabilities & BPH_CAP_MEDIA_CONTROL) != 0);
            } catch (...) {
                delete runtime;
                p->status = L"Could not start the Windows media service";
                return false;
            }
        }
        p->jsRuntime = runtime;
        p->running = true;
        // BetterDiscord contract: module.exports.start() after evaluation.
        if (!settingsOnly && runtime->hasLifecycle() && !runtime->invokeLifecycle("start")) {
            p->requestedData=runtime->requestedData();
            p->status = runtime->lastError();
            runtime->stop();
            delete runtime;
            p->jsRuntime = nullptr;
            p->running = false;
            return false;
        }
        if (!runtime->flushStorage(true)) {
            stop(id); p->status = L"Could not save plugin settings."; return false;
        }
        runtime->queueInitialFrame();
        p->status = settingsOnly ? L"Settings open" : L"Running";
        return true;
    }
    if (!p->status.empty() && p->status.find(L"missing") != std::wstring::npos) return false;
    if (!fs::exists(p->entryFile)) { p->status = L"Entry DLL is missing"; return false; }
    p->module = LoadLibraryExW(p->entryFile.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!p->module) { p->status = L"Entry DLL failed to load (error " + std::to_wstring(GetLastError()) + L")"; return false; }
    p->entry = reinterpret_cast<BPHPluginEntryFn>(GetProcAddress(p->module, BPH_PLUGIN_ENTRY));
    p->exit = reinterpret_cast<BPHPluginExitFn>(GetProcAddress(p->module, BPH_PLUGIN_EXIT));
    if (!p->entry || !p->exit) {
        p->status = L"Entry or exit export missing";
        FreeLibrary(p->module);
        p->module = nullptr;
        return false;
    }
    // The bridge lives inside PluginInfo so plugins may keep the pointer
    // for their whole run; it is only touched again after stop.
    BPHHost& host = p->host;
    host.abi = BPH_PLUGIN_ABI;
    auto* cx = new HostCtx{p, this};
    p->hostCtx = cx;
    host.context = cx;
    host.GetClientWindow = [](void* c) -> HWND {
        auto* k = static_cast<HostCtx*>(c);
        return k->host->clientWindow();
    };
    host.GetSettingW = [](void* c, const wchar_t* key, wchar_t* out, uint32_t outChars) -> bool {
        auto* k = static_cast<HostCtx*>(c);
        std::wstring value;
        if (!k->host->getSetting(k->info->id, key, value)) return false;
        copyWide(out, outChars, value.c_str());
        return true;
    };
    host.SetSettingW = [](void* c, const wchar_t* key, const wchar_t* value) -> bool {
        auto* k = static_cast<HostCtx*>(c);
        return k->host->setSetting(k->info->id, key, value);
    };
    host.LogW = [](void* c, const wchar_t* message) {
        auto* k = static_cast<HostCtx*>(c);
        std::wofstream log(k->info->directory / L"plugin.log", std::ios::app);
        if (log) log << message << L"\n";
    };
    BPHManifest manifest;
    copyWide(manifest.id, std::size(manifest.id), p->id.c_str());
    copyWide(manifest.name, std::size(manifest.name), p->name.empty() ? p->id.c_str() : p->name.c_str());
    copyWide(manifest.version, std::size(manifest.version), p->version.c_str());
    manifest.api = BPH_PLUGIN_ABI;
    manifest.capabilities = p->capabilities;
    bool ok = callEntry(p->entry, &host, &manifest);
    if (!ok) {
        // Always give a failing plugin the chance to clean partial state.
        callExit(p->exit);
        p->status = L"Plugin failed to start";
        FreeLibrary(p->module);
        p->module = nullptr;
        p->entry = nullptr;
        p->exit = nullptr;
        delete cx;
        p->hostCtx = nullptr;
        return false;
    }
    p->running = true;
    p->status = L"Running";
    return true;
}

void PluginHost::stop(const std::wstring& id) {
    auto* p = impl_->byId(id);
    if (!p || !p->running) return;
    impl_->workers.erase(id);
    if (p->jsRuntime) {
        auto* runtime = static_cast<bp::compat::JsCompatRuntime*>(p->jsRuntime);
        // BetterDiscord contract: module.exports.stop() before teardown.
        if (!runtime->settingsOnly() && runtime->hasLifecycle()) runtime->invokeLifecycle("stop");
        delete runtime;
        p->jsRuntime = nullptr;
    }
    callExit(p->exit);
    if (p->module) { FreeLibrary(p->module); p->module = nullptr; }
    p->entry = nullptr;
    p->exit = nullptr;
    p->running = false;
    p->status = L"Stopped";
    if (p->hostCtx) { delete static_cast<HostCtx*>(p->hostCtx); p->hostCtx = nullptr; }
}

std::wstring PluginHost::stopTimedOut() {
    if (switching()) return {};
    const HWND client = impl_->workers.empty() ? nullptr : clientWindow();
    for (auto& plugin : impl_->plugins) {
        if (const auto it = impl_->workers.find(plugin.id); it != impl_->workers.end()) {
            if (it->second->healthy(client)) continue;
            const bool saved = setEnabled(plugin.id, false, plan(plugin.id, false).also);
            if (!saved) stop(plugin.id);
            return plugin.name + (saved ? L" stopped responding and was disabled." : L" stopped responding. Check the data folder.");
        }
        const auto* runtime = static_cast<bp::compat::JsCompatRuntime*>(plugin.jsRuntime);
        if (!runtime || !runtime->timedOut()) continue;
        if (runtime->settingsOnly()) {
            stop(plugin.id);
            return plugin.name + L" settings took too long and were closed.";
        }
        const bool saved = setEnabled(plugin.id, false, plan(plugin.id, false).also);
        if (!saved) stop(plugin.id);
        return plugin.name + (saved ? L" took too long and was disabled." : L" timed out. Stopped for this session only.");
    }
    return {};
}

void PluginHost::startEnabled() {
    for (auto& p : impl_->plugins) {
        if (!p.enabled || p.running || setEnabled(p.id, true)) continue;
        const auto reason = p.status;
        setEnabled(p.id, false, plan(p.id, false).also);
        p.status = reason;
    }
}

bool PluginHost::hasRunning() const {
    return std::any_of(impl_->plugins.begin(), impl_->plugins.end(), [](const auto& plugin) { return plugin.running; });
}

void PluginHost::stopAll() {
    for (const auto& p : impl_->plugins) {
        if (!p.running) continue;
        for (const auto& key : plan(p.id, false).order) stop(key);
    }
}

PluginPlan PluginHost::plan(const std::wstring& id, bool enable) const {
    PluginPlan result;
    auto* root = impl_->byId(id);
    if (!root || !root->available) {
        result.error = L"Refresh the plugin list and try again.";
        return result;
    }
    std::set<std::wstring> visiting, done;
    const auto visit = [&](auto&& self, PluginInfo& p) -> bool {
        if (done.contains(p.id)) return true;
        if (!visiting.insert(p.id).second) {
            if (!enable) return true; // A broken graph can still be turned off.
            result.error = L"Dependency cycle at " + p.id + L". Check the plugin requirements.";
            return false;
        }
        if (enable) {
            if (visiting.size() > 64 || visiting.size() + done.size() > 128) {
                result.error = L"Too many linked plugins to start together.";
                return false;
            }
            for (const auto& name : p.dependencies) {
                auto* required = impl_->byId(name);
                if (!required || !required->available) {
                    result.error = p.id + L" needs " + name + L". Install it or check its plugin ID.";
                    return false;
                }
                if (required->runtime != L"js") {
                    result.error = p.id + L" needs " + name + L". A script cannot activate a native DLL.";
                    return false;
                }
                if (!compatible(p,*required)) {
                    result.error=p.name+L" needs "+required->name+L" "+p.versionRules.at(required->id)+L".";
                    result.error+=required->version.empty() ? L" The installed copy has no version."
                        : L" Version "+required->version+L" is installed.";
                    return false;
                }
                if (!self(self, *required)) return false;
            }
        } else {
            for (auto& peer : impl_->plugins) {
                if (!peer.available || (!peer.running && !peer.enabled)) continue;
                const auto& deps = peer.dependencies;
                if (std::find(deps.begin(), deps.end(), p.id) != deps.end() && !self(self, peer)) return false;
            }
        }
        visiting.erase(p.id);
        done.insert(p.id);
        result.order.push_back(p.id);
        if (p.id != id && p.enabled != enable) result.also.push_back(p.id);
        return true;
    };
    visit(visit, *root);
    return result;
}

bool PluginHost::switching() const { return impl_->pending.has_value(); }

PluginHost::SaveSwitch PluginHost::prepareSwitch(const std::wstring& id, bool enabled,
                                                 const std::vector<std::wstring>& approved) {
    if (switching()) return {};
    auto* root=impl_->byId(id);
    if (!root || !root->available) return {};
    auto changes=plan(id,enabled);
    if (!changes.error.empty() || changes.also!=approved) {
        if (!changes.error.empty()) root->status=changes.error;
        else if (!changes.also.empty()) root->status=(enabled ? L"Enable " : L"Disable ")+changes.also.front()+L" first.";
        else root->status=L"Plugin requirements changed. Try again.";
        return {};
    }

    // scan() keeps this inventory stable until commit or rollback. The
    // storage thread receives only paths and keys, never manager pointers.
    Impl::PendingSwitch next{root,enabled,{},{},{}};
    std::vector<std::wstring> owners;
    next.started.reserve(changes.order.size());
    for (const auto& key:changes.order) {
        auto* plugin=impl_->byId(key);
        next.order.push_back(plugin);
        if (plugin->enabled==enabled) continue;
        next.changed.push_back(plugin);
        owners.push_back(switchOwner(*plugin,impl_->workspace));
    }
    SaveSwitch persist=[workspace=impl_->workspace,owners=std::move(owners),enabled] {
        if (!owners.empty()) addon::Store(workspace,addon::Store::Access::Switches).setSwitches(owners,enabled);
    };
    auto& work=impl_->pending.emplace(std::move(next));
    if (!enabled) return persist;

    const auto fail=[&](std::wstring reason) -> SaveSwitch {
        finishSwitch(false);
        root->status=std::move(reason);
        return {};
    };
    // Initialize the new workers together, but publish the new enabled
    // registry to existing workers only after the entire group is durable.
    for (auto* plugin:work.changed) plugin->enabled=true;
    impl_->refreshRegistry(false);
    if (impl_->snapshot.keys.size()>sizeof(addon::Channel::registry))
        return fail(L"Enabled plugin names exceed the 64 KiB worker limit.");
    for (auto* plugin:work.order) {
        if (plugin->running) continue;
        try {
            if (!start(plugin->id))
                return fail(plugin==root ? plugin->status : L"Could not start "+plugin->id+L". "+plugin->status);
        } catch (const std::exception&) {
            stop(plugin->id);
            return fail(L"Could not start "+plugin->id+L". Check its installed files.");
        }
        work.started.push_back(plugin);
    }
    return persist;
}

bool PluginHost::finishSwitch(bool committed) {
    if (!impl_->pending) return false;
    const auto& work=*impl_->pending;
    if (!committed) {
        for (auto it=work.started.rbegin();it!=work.started.rend();++it) stop((*it)->id);
        for (auto* plugin:work.changed) plugin->enabled=!work.enabled;
        work.root->status=L"Could not save changes in the portable data folder.";
    } else if (!work.enabled) {
        for (auto* plugin:work.order) stop(plugin->id);
        for (auto* plugin:work.changed) plugin->enabled=false;
    }
    impl_->pending.reset();
    impl_->refreshRegistry();
    return committed;
}

bool PluginHost::setEnabled(const std::wstring& id, bool enabled, const std::vector<std::wstring>& approved) {
    auto save=prepareSwitch(id,enabled,approved);
    if (!save) return false;
    try { save(); }
    catch (...) { return finishSwitch(false); }
    return finishSwitch(true);
}

HWND PluginHost::clientWindow() const {
    return resolver_ ? resolver_() : nullptr;
}

bool PluginHost::getSetting(const std::wstring& id, const std::wstring& key, std::wstring& out) const {
    try {
        const auto data = addon::Store(impl_->workspace).load(L"native:" + id);
        auto it = data.find(wideToNarrow(key));
        if (it == data.end()) return false;
        out = narrowToWide(it->second);
        return true;
    } catch (...) { return false; }
}

bool PluginHost::setSetting(const std::wstring& id, const std::wstring& key, const std::wstring& value) {
    try {
        addon::Store db(impl_->workspace);
        const auto owner = L"native:" + id;
        auto before = db.load(owner), next = before;
        next[wideToNarrow(key)] = wideToNarrow(value);
        return db.save(owner, before, next);
    } catch (...) { return false; }
}

std::wstring PluginHost::takeNotice() {
    for (auto& pair : impl_->workers) {
        auto message = pair.second->takeNotice();
        if (!message.empty()) return message;
    }
    for (const auto& p : impl_->plugins) {
        if (!p.jsRuntime) continue;
        auto text = static_cast<compat::JsCompatRuntime*>(p.jsRuntime)->takeNotice();
        if (!text.empty()) return p.name + L"  ·  " + text;
    }
    return {};
}

uint32_t PluginHost::requestedData(const std::wstring& id) const {
    const auto* plugin=impl_->byId(id);
    return plugin ? plugin->requestedData : 0;
}

std::wstring PluginHost::status(const std::wstring& id) const {
    auto* p = impl_->byId(id);
    return p ? p->status : L"Package is no longer installed.";
}

bool PluginHost::reload(const std::wstring& id) {
    if (switching()) return false;
    auto* p = impl_->byId(id);
    if (!p || !p->enabled || !p->available) return false;
    const auto dependents = plan(id, false).also;
    if (!dependents.empty()) { p->status = L"Disable " + dependents.front() + L" before reloading " + id + L"."; return false; }
    stop(id);
    scan();
    p = impl_->byId(id);
    if (!p || !p->available || !p->enabled) return false;
    // The replacement could now need a different library version. Clear
    // a broken switch exactly as on startup, retaining the previous data.
    const auto issue=plan(id,true).error;
    if (!issue.empty()) {
        const auto saved=setEnabled(id,false,plan(id,false).also);
        p->status=issue+(saved ? L"" : L" Could not save the disabled state.");
        return false;
    }
    return setEnabled(id,true);
}

fs::path PluginHost::archiveScript(const std::wstring& id) {
    if (switching()) throw std::runtime_error("Wait for the current plugin change to finish.");
    auto* p = impl_->byId(id);
    if (!p || !p->removable()) throw std::runtime_error("Select an installed JavaScript plugin.");
    const auto dependents = plan(id, false).also;
    if (!dependents.empty()) throw std::runtime_error("Disable " + wideToNarrow(dependents.front()) + " before removing this plugin.");
    const auto workspace=fs::canonical(impl_->workspace);
    const auto file=p->folderPackage ? p->directory : p->entryFile;
    package::ordinary(file);
    if (file!=workspace/L"plugins"/file.filename())
        throw std::runtime_error("Choose a plugin directly inside your plugins folder.");
    if (p->folderPackage) {
        const auto current=package::describe(file);
        if (current.id!=id || current.runtime!=L"js" || current.entryFile!=p->entryFile ||
            current.capabilities!=p->capabilities || current.version!=p->version ||
            current.dependencies!=p->dependencies || current.versionRules!=p->versionRules)
            throw std::runtime_error("The plugin changed. Refresh the list and try again.");
    } else if (!fs::is_regular_file(file) || !isScript(file) || scriptInfo(file).id!=id)
        throw std::runtime_error("The plugin changed. Refresh the list and try again.");

    const auto backup = workspace / L".local" / L"removed-plugins";
    if (fs::canonical(backup.parent_path()) != backup.parent_path())
        throw std::runtime_error("Check the portable data folder.");
    fs::create_directory(backup);
    if (fs::canonical(backup) != backup)
        throw std::runtime_error("Choose a normal backup folder.");
    // Make a fresh directory for each removal. Keep the original filename so
    // the normal installer can restore it later without changing the ID.
    const auto dest=package::reserveBackup(backup,GetTickCount64());
    const auto copy = dest / file.filename();
    if (!setEnabled(id, false) || !MoveFileW(file.c_str(), copy.c_str())) {
        RemoveDirectoryW(dest.c_str());
        throw std::runtime_error("Could not remove the plugin. Check the file and folder permissions.");
    }
    // Retire the record immediately. Other workers may still have actions
    // waiting for review against the previous installed catalog.
    const auto removed=std::find_if(impl_->plugins.begin(),impl_->plugins.end(),
        [p](const auto& item){return &item==p;});
    if (removed!=impl_->plugins.end()) impl_->plugins.erase(removed);
    impl_->refreshCatalog();
    impl_->refreshRegistry();
    return copy;
}

std::wstring PluginHost::installScript(const fs::path& source, bool undoRemoval) {
    return installInput(source,undoRemoval,nullptr,0);
}

std::wstring PluginHost::installArchive(PluginArchive& archive, size_t index) {
    return installInput({},false,&archive,index);
}

std::shared_ptr<PluginArchive> PluginHost::cachedVencord(const fs::path& workspace) {
    try { return vencord::verifiedModules(workspace); }
    catch (const std::runtime_error&) { return {}; } // offline imports stay available
}

PluginHost::ScriptSnapshot PluginHost::reviewVencord(const fs::path& path,PluginArchive* shared) {
    auto package=vencord::compile(path,shared);
    return {L"vc-"+narrowToWide(package.name)+L".vencord.js",
            std::make_shared<const std::string>(std::move(package.script)),true};
}

PluginInfo PluginHost::inspectScript(const ScriptSnapshot& file) {
    if (!file.bytes || file.filename!=file.filename.filename() ||
        (file.compiledVencord ? !vencord::generated(file.filename) : !bd::script(file.filename)) ||
        file.filename.native().find_first_of(L":\\/")!=std::wstring::npos ||
        file.filename.native().find(L'\0')!=std::wstring::npos)
        throw std::runtime_error("Choose a local plugin with a plain filename.");
    auto info=scriptInfo(file.filename,file.bytes.get());
    if (file.compiledVencord && (!info.available || file.filename!=L"vc-"+info.id+L".vencord.js"))
        throw std::runtime_error("The compiled plugin name does not match its reviewed filename.");
    return info;
}

std::vector<std::wstring> PluginHost::installReviewed(const std::vector<ScriptSnapshot>& files) {
    std::vector<std::wstring> errors(files.size());
    if (files.empty()) return errors;
    auto inventory=scan();
    inventory.reserve(inventory.size()+files.size());
    for (size_t i=0;i<files.size();++i) {
        try { installInput(files[i].filename,false,nullptr,0,&files[i],&inventory); }
        catch (const std::exception& error) { errors[i]=narrowToWide(error.what()); }
    }
    return errors;
}

std::vector<std::wstring> PluginHost::installReviewed(PluginArchive& archive, const std::vector<ArchiveChoice>& choices) {
    std::vector<std::wstring> errors(choices.size());
    auto inventory=scan();
    inventory.reserve(inventory.size()+choices.size());
    for (size_t i=0;i<choices.size();++i) {
        const auto& choice=choices[i];
        try {
            const auto& entry=archive.entries().at(choice.index);
            if (!entry.repositoryRoot || entry.betterDiscord || entry.theme || choice.name.empty())
                throw std::runtime_error("Expected a Vencord plugin from the reviewed catalog.");
            installInput({},false,&archive,choice.index,nullptr,&inventory,&choice.name);
        } catch (const std::exception& error) { errors[i]=narrowToWide(error.what()); }
    }
    return errors;
}

std::wstring PluginHost::installInput(const fs::path& source, bool undoRemoval, PluginArchive* archive, size_t index,
                                      const ScriptSnapshot* snapshot, std::vector<PluginInfo>* inventory,
                                      const std::wstring* reviewedName) {
    if (switching()) throw std::runtime_error("Wait for the current plugin change to finish.");
    const auto* item = archive ? &archive->entries().at(index) : nullptr;
    if (item && item->theme) throw std::runtime_error("Open themes in Quick CSS.");
    vencord::Output compiled;
    PluginInfo candidate;
    auto filename = source.filename();
    const auto folder=(item || snapshot) ? fs::path{} : package::selectedRoot(source);
    if (snapshot) {
        candidate=inspectScript(*snapshot);
        if (!candidate.available) throw std::runtime_error("Expected a valid reviewed plugin.");
    } else if (item && item->betterDiscord) {
        // A fixed prefix also keeps DOS device names out of the destination.
        filename = "bd-" + item->key.substr(item->key.rfind('/')+1);
        compiled.script = archive->read(item->key,8u*1024*1024).value();
        candidate = scriptInfo(filename,&compiled.script);
        if (!candidate.available) throw std::runtime_error("Expected a BetterDiscord script with a valid name.");
    } else if (!folder.empty()) {
        candidate=package::describe(folder);
        if (candidate.runtime!=L"js")
            throw std::runtime_error("Add plugin accepts JavaScript packages. Native DLLs require manual installation.");
        filename=folder.filename();
        if (filename.empty() || filename.native().front()==L'.')
            throw std::runtime_error("Select the named folder containing the plugin.");
        candidate.folderPackage=true;
    } else if (item || fs::is_directory(source) || vencord::entry(source)) {
        const auto library=item && item->repositoryRoot ? nullptr : cachedVencord(impl_->workspace);
        compiled = item ? vencord::compile(*archive,*item,library.get()) : vencord::compile(source,library.get());
        candidate.runtime = L"js";
        candidate.capabilities = BPH_CAP_OVERLAY | BPH_CAP_SETTINGS;
        if (compiled.media) candidate.capabilities |= BPH_CAP_MEDIA_READ;
        if (compiled.control) candidate.capabilities |= BPH_CAP_MEDIA_CONTROL;
        candidate.id = narrowToWide(compiled.name);
        filename = L"vc-" + candidate.id + L".vencord.js";
    } else {
        if (!isScript(source) || !fs::is_regular_file(source))
            throw std::runtime_error("Choose a BetterDiscord .plugin.js or a Vencord .ts or .tsx plugin.");
        candidate = scriptInfo(source);
        if (!candidate.available) throw std::runtime_error("Expected a script with a valid name, up to 8 MiB.");
    }
    std::vector<PluginInfo> current;
    if (reviewedName && candidate.id!=*reviewedName)
        throw std::runtime_error("The plugin name does not match the reviewed source.");
    if (!inventory) current=scan();
    for (const auto& p : inventory ? *inventory : current)
        if (!_wcsicmp(p.id.c_str(), candidate.id.c_str())) throw std::runtime_error("This plugin is already installed.");
    const auto root = impl_->root();
    fs::create_directories(root);
    if (fs::canonical(root) != fs::canonical(impl_->workspace) / L"plugins") throw std::runtime_error("Choose a normal plugins folder.");
    if (fs::exists(root/filename))
        throw std::runtime_error("A plugin with this file or folder name already exists.");
    auto installed = candidate;
    std::vector<package::File> files;
    if (candidate.folderPackage) {
        if (undoRemoval) {
            const auto backup=fs::canonical(impl_->workspace)/L".local"/L"removed-plugins";
            if (source!=folder || folder.parent_path().parent_path()!=backup)
                throw std::runtime_error("Select the original backup to undo a removal.");
        } else {
            files=package::snapshot(folder,false);
            package::checkEntry(files,candidate.entryFile.lexically_relative(folder));
        }
        installed.directory=root/filename;
        installed.entryFile=installed.directory/candidate.entryFile.lexically_relative(folder);
    } else installed.entryFile=root/filename;
    addon::Store db(impl_->workspace);
    const auto key = switchOwner(installed, impl_->workspace);
    if (!db.save(key, db.load(key), {{"enabled", "0"}})) throw std::runtime_error("Could not save plugin preferences.");
    std::error_code ec;
    if (candidate.folderPackage && undoRemoval) {
        // A user may have edited the installed copy. Restore it intact,
        // including files that the importer would not copy from a download.
        if (!MoveFileW(folder.c_str(),installed.directory.c_str()))
            throw std::runtime_error("Could not restore the folder. Your backup was kept.");
        RemoveDirectoryW(folder.parent_path().c_str()); // Only succeeds when empty.
    } else if (candidate.folderPackage) package::publish(impl_->workspace,installed,files);
    else if (snapshot) vencord::publish(installed.entryFile,*snapshot->bytes);
    else if (!compiled.script.empty()) vencord::publish(installed.entryFile, compiled.script);
    else if (!fs::copy_file(source, installed.entryFile, fs::copy_options::none, ec))
        throw std::runtime_error("Could not copy the plugin. Check for an existing file with that name.");
    if (inventory) inventory->push_back(installed);
    return installed.id;
}

} // namespace bp