// SPDX-License-Identifier: Apache-2.0
// Native plugin host: discovers installed plugin folders under the workspace,
// validates manifests, loads DLLs, and owns the start/stop lifecycle. Desktop
// JavaScript plugins run in workers. Trusted native DLLs share the host process.
#pragma once
#ifndef BETTERPHOENIX_PLUGIN_HOST_HPP
#define BETTERPHOENIX_PLUGIN_HOST_HPP
#include "../plugins/plugin_api.hpp"
#include "compat/addon_catalog.hpp"
#include "panel_appearance.hpp"
#include "draft_request.hpp"
#include "style_palette.hpp"
#include "panel_inspection.hpp"
#include "visual_state.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bp {
namespace fs = std::filesystem;

class PluginArchive;

struct MusicSources {
    std::vector<std::wstring> available;
    std::wstring selected;
    bool connected = false;
    bool operator==(const MusicSources&) const = default;
};

// Workers scan plugin metadata locally. The manager supplies enabled keys
// and the theme library owned by the open profile.
struct PluginRegistrySnapshot {
    std::string keys;
    uint32_t revision = 0;
    compat::ThemeSnapshot themes;
    std::string menu;
    bool operator==(const PluginRegistrySnapshot&) const = default;
};

struct PluginInfo {
    std::wstring id;
    std::wstring name;
    std::wstring version, author, description;
    std::vector<std::wstring> dependencies;
    std::map<std::wstring,std::wstring> versionRules;
    bool singleFile = false;
    bool librarySettings = false; // Uses the BDFDB settings contract
    bool folderPackage = false;
    bool removable() const { return available && (singleFile || folderPackage); }
    bool canConfigure() const { return available && singleFile && runtime==L"js" && !enabled && !running; }
    uint32_t capabilities = 0;
    uint32_t requestedData = 0; // Zero, or a catalog index from a failed start.
    fs::path directory;      // <workspace>/plugins/<id>
    fs::path entryFile;      // DLL or original JS source
    std::wstring runtime;    // empty = native DLL; L"js" = shared compat runtime
    fs::path spriteFile;     // original sprite sheet for js plugins
    bool available = false;  // valid, uniquely identified package
    bool enabled = false;    // persisted state
    bool running = false;    // this session
    unsigned pendingModules = 0; // In-memory status only. Never persisted.
    std::wstring status;     // human-readable last outcome
    HMODULE module = nullptr;
    BPHPluginEntryFn entry = nullptr;
    BPHPluginExitFn exit = nullptr;
    void* hostCtx = nullptr; // per-plugin host context, freed on stop
    void* jsRuntime = nullptr; // bp::compat::JsCompatRuntime for js plugins
    BPHHost host{};          // stable host bridge; valid from start until stop
};

struct PluginPlan {
    std::vector<std::wstring> order;  // Prerequisites first on startup, dependents first on shutdown.
    std::vector<std::wstring> also;   // Other switches that need user confirmation.
    std::wstring error;
};

class PluginHost {
public:
    // Manual transport exposes the in-process API without starting a Windows
    // listener. The caller supplies events and callbacks in that runtime.
    enum class MediaMode { system, manual };
    explicit PluginHost(fs::path workspace, HWND clientWindowResolverContext = nullptr,
                        MediaMode mediaMode = MediaMode::system);
    ~PluginHost();
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;

    // Scans <workspace>/plugins/<id>/plugin.json. Invalid manifests are
    // reported in each entry's status and skipped at start.
    std::vector<PluginInfo> scan();
    // Current lifecycle state, without enumerating or reopening installed files.
    std::vector<PluginInfo> currentPlugins() const;
    // Starts one plugin by id; returns false with status set on failure.
    bool start(const std::wstring& id);
    // A separate settings worker evaluates the installed module and its UI
    // without invoking either lifecycle method or changing the enable switch.
    bool startSettings(const std::wstring& id);
    bool settingsDialogOpen(const std::wstring& id) const;
    const PluginRegistrySnapshot& registrySnapshot() const;
    const std::string& panelCss() const;
    const PanelAppearance& panelAppearance() const;
    bool takeStyleSource(const std::wstring& id,std::string& source,RelativeRounding& rounding);
    StylePalette pluginPalette(PanelAppearance::Mode mode,unsigned reserved,RelativeRounding* rounding=nullptr) const;
    // Stops one plugin by id; idempotent.
    void stop(const std::wstring& id);
    void startEnabled();
    bool hasRunning() const;
    std::wstring stopTimedOut();
    std::wstring takeNotice();
    VisualState visuals(HWND client) const;
    HWND keyboardPanel(const std::wstring& id);
    MusicSources musicSources(const std::wstring& id);
    bool selectMusicSource(const std::wstring& id, const std::wstring& source);
    void setPublicControls(compat::PublicControls bridge);
    void syncPublicControls(HWND client);
    void setDraftRequests(compat::DraftRequests requests);
    std::optional<compat::DraftRequest> takeDraftRequest(const std::wstring& id,HWND client);
    void setPageRequests(compat::PageRequests requests);
    std::optional<compat::PageRequest> takePageRequest(HWND client);
    void setPluginRequests(compat::PluginRequests requests);
    bool hasRequest(const std::wstring& owner) const;
    bool requestCurrent(const std::wstring& owner,const compat::PluginRequest& request) const;
    std::optional<compat::PluginRequest> takeRequest(const std::wstring& owner);
    bool pendingShortcut() const;
    bool shortcut(const std::wstring& id, WORD word=0,LONG ticket=0);
    LONG takeSettingsTicket(const std::wstring& id);
    void setSettingsShortcut(std::function<bool()> request);
    std::wstring shortcutSource(const std::wstring& id) const;
    void setPendingModules(std::function<void(unsigned)> notify);
    unsigned pendingModules(const std::wstring& id) const;
    void setCommandWindow(std::function<void(bool,bool)> notify);
    LONG commandRevision(const std::wstring& id) const;
    std::uint64_t workerInstance(const std::wstring& id) const;
    bool hasCommands(const std::wstring& id) const { return commandRevision(id)!=0; }
    panel_inspection::Snapshot inspectStyles(const std::wstring& id);
    panel_inspection::Query requestStyles(unsigned count,uint64_t sheet);
    bool pollStyles(panel_inspection::Query& query);
    bool requestCommands(const std::wstring& id,const std::string& request);
    std::string commandView(const std::wstring& id,const std::string& request);
    bool hasSettings(const std::wstring& id);
    bool wantsNavigation() const;
    void navigationChanged(HWND client);
    std::string editSettings(const std::wstring& id, const std::string& request);
    std::string pluginLog(const std::wstring& id) const;
    bool requestLog(const std::wstring& id);
    bool requestSettings(const std::wstring& id, const std::string& request);
    bool pollView(const std::wstring& id, std::string& response);
    void setPanelCss(const std::string& css, const PanelAppearance& appearance={});
    void setThemeLibrary(const std::vector<compat::PluginRecord>& entries, uint32_t enabled, bool useQuickCss = true);
    void confirmThemes(uint32_t enabled, bool useQuickCss = true);
    bool hasThemeChanges() const;
    compat::ThemeChanges takeThemeChanges();
    void adoptWorkerRegistry(const PluginRegistrySnapshot& snapshot);
    void isolateScripts(const fs::path& executable);
    std::wstring status(const std::wstring& id) const;
    uint32_t requestedData(const std::wstring& id) const;
    std::wstring installScript(const fs::path& source, bool undoRemoval = false);
    // The review and install steps use the same immutable file bytes.
    struct ScriptSnapshot {
        fs::path filename;
        std::shared_ptr<const std::string> bytes;
        bool compiledVencord=false;
    };
    static std::shared_ptr<PluginArchive> cachedVencord(const fs::path& workspace);
    static ScriptSnapshot reviewVencord(const fs::path& path,PluginArchive* shared=nullptr);
    static PluginInfo inspectScript(const ScriptSnapshot& file);
    // One error per file, empty on success. Never starts a plugin.
    std::vector<std::wstring> installReviewed(const std::vector<ScriptSnapshot>& files);
    std::wstring installArchive(PluginArchive& archive, size_t index);
    struct ArchiveChoice {
        size_t index{};
        std::wstring name;
    };
    std::vector<std::wstring> installReviewed(PluginArchive& archive, const std::vector<ArchiveChoice>& choices);
    fs::path archiveScript(const std::wstring& id);
    bool reload(const std::wstring& id);
    void stopAll();
    // Resolves the visible native Phoenix window for overlay plugins.
    HWND clientWindow() const;
    // Sets the resolver callback (the desktop manager).
    void setClientWindowResolver(std::function<HWND()> resolver) { resolver_ = std::move(resolver); }
    void setMotionPreference(std::function<bool()> reduced) { motionPreference_ = std::move(reduced); }
    bool getSetting(const std::wstring& id, const std::wstring& key, std::wstring& out) const;
    bool setSetting(const std::wstring& id, const std::wstring& key, const std::wstring& value);
    // Keep window and worker ownership on the calling thread. Only the
    // returned persistence operation may run on a background thread.
    // A nonempty operation must be paired with finishSwitch on the caller.
    using SaveSwitch = std::function<void()>;
    SaveSwitch prepareSwitch(const std::wstring& id, bool enabled, const std::vector<std::wstring>& approved);
    bool finishSwitch(bool committed);
    bool switching() const;

    // Startup and worker recovery use the synchronous form.
    PluginPlan plan(const std::wstring& id, bool enable) const;
    bool setEnabled(const std::wstring& id, bool enabled, const std::vector<std::wstring>& approved = {});

private:
    bool loadModule(const std::wstring& id, bool settingsOnly);
    std::wstring installInput(const fs::path& source, bool undoRemoval, PluginArchive* archive, size_t index,
                              const ScriptSnapshot* snapshot=nullptr, std::vector<PluginInfo>* inventory=nullptr,
                              const std::wstring* reviewedName=nullptr);
    struct Impl;
    Impl* impl_;
    std::function<HWND()> resolver_;
    std::function<bool()> motionPreference_;
};

} // namespace bp

#endif // BETTERPHOENIX_PLUGIN_HOST_HPP