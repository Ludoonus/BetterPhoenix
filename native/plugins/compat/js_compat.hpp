// SPDX-License-Identifier: Apache-2.0
//
// Shared lightweight JS compatibility runtime for original BetterDiscord/
// Vencord JS plugins. Runs the plugin source UNCHANGED against a minimal
// DOM/window stub whose bindings are backed by the native Phoenix client
// window (layered overlay, sampled cursor, 100ms message-queue timer).
// No Electron, no WebView, no whole-web-client emulation, no busy polling.
//
// Supported surface (vertical slice for oneko.js): window.requestAnimationFrame,
// window.matchMedia, window.innerWidth/innerHeight, document.createElement,
// document.addEventListener("mousemove"), document.body.appendChild,
// element.style.{left,top,backgroundPosition}, element.isConnected.
// See docs/COMPAT_COVERAGE.md for the full coverage record.
#pragma once
#ifndef BETTERPHOENIX_JS_COMPAT_HPP
#define BETTERPHOENIX_JS_COMPAT_HPP
#include "addon_catalog.hpp"
#include "../panel_appearance.hpp"
#include "../draft_request.hpp"
#include "../panel_inspection.hpp"
#include "../visual_state.hpp"
#include <filesystem>
#include <memory>
#include <functional>
#include <string>
#include <deque>
#include <vector>
#include <windows.h>

struct JSContext;
namespace bp::music { class Player; }
namespace bp::compat::panel { class FrameExchange; }
namespace bp::vencord { class SettingViews; }

namespace bp::compat {

class JsCompatRuntime {
public:
    // clientWindow: native Phoenix window used for cursor sampling and
    // coordinate space. spriteFile: original GIF sheet. sourceFile: original
    // plugin JS, executed unmodified.
    JsCompatRuntime(HWND clientWindow, const std::filesystem::path& spriteFile,
                    const std::filesystem::path& sourceFile);
    ~JsCompatRuntime();
    JsCompatRuntime(const JsCompatRuntime&) = delete;
    JsCompatRuntime& operator=(const JsCompatRuntime&) = delete;

    // Human-readable failure reason when start() returns false.
    const std::wstring& error() const { return error_; }
    // Most recent in-run JS exception (e.g. a callback that threw). Empty
    // when no exception was observed. Reported truthfully; never swallowed.
    bool timedOut() const;
    bool loadStorage(const std::filesystem::path& workspace, const std::wstring& id);
    // A failed module or start callback must not commit partially initialized settings.
    bool flushStorage(bool accept = false);
    VisualState visuals(HWND client) const;
    HWND keyboardPanel() const;
    panel_inspection::Snapshot inspectStyles();
    bool takeStyleSource(std::string& css,RelativeRounding* rounding=nullptr);
    void setPanelCss(const std::string& css);
    void controlsChanged();
    bool wantsNavigation() const;
    void navigationChanged(HWND client);
    void setPanelAppearance(const PanelAppearance& appearance);
    bool shortcut(WORD word=0);
    std::wstring shortcutSource() const;
    void setSettingsShortcut(std::function<bool()> request) { settingsShortcut_=std::move(request); }
    bool hasSettingsShortcut() const { return !settingsOnly() && static_cast<bool>(settingsShortcut_); }
    bool requestUserSettings() { return hasSettingsShortcut() && settingsShortcut_(); }
    void setPendingModules(std::function<void(unsigned)> notify) { pendingModules_=std::move(notify); }
    void reportPendingModules(unsigned count) {
        if (pendingModules_ && !settingsOnly() && count<=128) pendingModules_(count);
    }
    void setDraftRequests(DraftRequests notify) { draftRequests_=std::move(notify); }
    bool reviewDraft(std::uint32_t ticket,std::wstring_view text) const {
        return hasCommandWindow() && draftRequests_ && draftRequests_(ticket,text);
    }
    void setCommandWindow(std::function<void(bool,bool)> notify) { commandWindow_=std::move(notify); }
    // A module may register at evaluation time. Keep those registrations in
    // its own realm without publishing a picker or allowing a command request.
    bool canRegisterCommands() const { return settingsOnly() || static_cast<bool>(commandWindow_); }
    bool hasCommandWindow() const { return !settingsOnly() && static_cast<bool>(commandWindow_); }
    void notifyCommands(bool visible,bool draftOnly) { if (hasCommandWindow()) commandWindow_(visible,draftOnly); }
    std::string commandView(const std::string& request);
    bool hasSettings();
    void enableSettingsOnly();
    bool settingsOnly() const;
    bool usesEditorLibrary() const;
    void enableSpeechOutput();
    void enableAudioOutput();
    std::uint64_t speechBytesProduced() const;
    bool settingsDialogOpen() const;
    bool fileDialogOpen() const;
    std::string editSettings(const std::string& request, const vencord::SettingViews* views = nullptr);
    std::wstring takeNotice();
    const std::wstring& lastError() const { return lastError_; }
    uint32_t requestedData() const;
    // console.* lines emitted by the plugin source, in order.
    const std::deque<std::string>& pluginLog() const;

    // Creates the runtime, evaluates the original source and starts the
    // 100ms message-queue tick timer. Returns false without side effects on
    // evaluation failure.
    // Optional native bindings must be available before a module looks
    // them up at file scope. The callback belongs to the embedding host.
    using Prepare = bool (*)(JsCompatRuntime&);
    bool start(Prepare prepare = nullptr);
    // Drives one tick: refreshes the viewport, dispatches mousemove and
    // requestAnimationFrame, then renders the styled element.
    void tick();
    // Request a first render after the host accepts startup and storage.
    void queueInitialFrame();
    music::Player* mediaPlayer() const;
    void connectMedia(std::shared_ptr<music::Player> player, bool control);
    // True when module.exports exposed function-typed start/stop (the
    // classic BetterDiscord plugin contract). The host invokes them.
    bool hasLifecycle() const;
    std::string debugRun(const char* script);
    bool remount();
    // Invokes lifecycle.start / lifecycle.stop. Returns false with lastError
    // set when the callback threw; the runtime stays usable.
    bool invokeLifecycle(const char* which);
    // Native text or styled panels for packages granted the overlay capability.
    void setThemeCatalog(ThemeCatalog& catalog) { themes_ = &catalog; }
    ThemeCatalog* themeCatalog() const { return themes_; }
    void setPluginCatalog(const PluginCatalog& catalog) { catalog_ = &catalog; }
    const PluginCatalog* pluginCatalog() const { return catalog_; }
    void setPublicControls(PublicControls bridge) { controls_=std::move(bridge); }
    const PublicControls& controls() const { return controls_; }
    void setPageRequests(PageRequests callback) { pages_ = std::move(callback); }
    bool requestPage(SettingsPage page,const std::string& id) const {
        return !settingsOnly() && pages_ && catalog_ && pages_({page,catalog_->revision,id});
    }
    void setPluginRequests(PluginRequests callback) { requests_ = std::move(callback); }
    bool requestPlugin(const std::string& id,PluginAction action) const {
        return requests_ && catalog_ && requests_({id,catalog_->revision,action});
    }
    void setPluginLookup(std::function<bool(const std::string&)> lookup) { lookup_ = std::move(lookup); }
    bool pluginEnabled(const std::string& name) const { return lookup_ && lookup_(name); }
    void setPackageRoot(const std::filesystem::path& root) { packageRoot_ = root; }
    void enableNativePanel() { nativePanel_ = true; }
    // Optional client composition output. Use a fresh exchange per attachment.
    void setFrameOutput(std::shared_ptr<panel::FrameExchange> output);
    // An embedded host can supply its own logical-to-screen density.
    void setPanelDpiResolver(std::function<UINT(HWND)> resolve) { panelDpi_ = std::move(resolve); }
    // D3D11 compositor channel: when set, every tick publishes the plugin
    // DOM tree as raw BGRA (plugin-surface.bgra) + metadata
    // (plugin-surface.json) into this directory; phoenix-themes.dll composites
    // it into the client's own frame. Empty = overlay-only rendering.
    void setSurfaceOutputDir(const std::filesystem::path& dir);
    // Explicit channel for isolated renderer probes.
    void setSurfaceName(std::string name);
    // Rasterizes the current plugin DOM tree into `out` (BGRA straight alpha).
    bool paintCompositorSurface(std::vector<uint8_t>& out, int& width, int& height,bool clockOnly=false);
    // Publishes the painted tree to the configured surface dir when set.
    void publishCompositorSurface();
    // Optional resolver for the live client window (host supplies it).
    void setClientWindowResolver(std::function<HWND()> resolver) { resolver_ = std::move(resolver); }
    void setMotionPreference(std::function<bool()> reduced) { motionPreference_ = std::move(reduced); }
    bool prefersReducedMotion() const;
    // CSS and requestAnimationFrame share a monotonic clock in milliseconds.
    void setAnimationClock(std::function<double()> now);
    // Stops the timer, destroys the overlay and frees the JS context.
    void stop();

    // Observable lifecycle counters for tests and the UI.
    unsigned long long tickCount() const;
    unsigned long long framesRendered() const;
    bool animationPending() const;
    // Owner-thread diagnostics only. Copy the last submitted layer without
    // running layout, advancing transitions or reading the user's display.
    bool copySubmittedLayer(std::vector<uint8_t>& bgra,int& width,int& height) const;
    // Current value of one element style property (test/diagnostic access).
    std::wstring styleValue(const char* key) const;
    // True while the native layer exists and is shown on screen.
    // Gate assertion: rendering ticks without a visible window is a failure.
    bool overlayVisible() const;

    // Resolves the runtime that owns a native callback invocation. Multiple
    // runtimes may coexist; dispatch never crosses instances.
    static JsCompatRuntime* fromContext(JSContext* ctx);

    // Access for the native-binding C callbacks registered below.
    struct Impl;
    Impl* impl() const { return impl_; }

private:
    bool renderSurface(std::vector<uint8_t>& out,int& width,int& height,bool clockOnly,bool forLayer);
    void deliverMedia();
    ThemeCatalog* themes_ = nullptr;
    PluginRequests requests_;
    PageRequests pages_;
    DraftRequests draftRequests_;
    PublicControls controls_;
    std::function<void(unsigned)> pendingModules_;
    std::function<void(bool,bool)> commandWindow_;
    std::function<bool()> settingsShortcut_;
    const PluginCatalog* catalog_ = nullptr;
    std::function<bool(const std::string&)> lookup_;
    Impl* impl_ = nullptr;
    bool nativePanel_ = false;
    std::filesystem::path packageRoot_;
    std::wstring error_;
    std::wstring lastError_;
    std::function<HWND()> resolver_;
    std::function<UINT(HWND)> panelDpi_;
    std::function<bool()> motionPreference_;
};

} // namespace bp::compat

#endif // BETTERPHOENIX_JS_COMPAT_HPP