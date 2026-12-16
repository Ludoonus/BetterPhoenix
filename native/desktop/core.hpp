// SPDX-License-Identifier: Apache-2.0
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "extended_path.hpp"
#include "shortcut_grants.hpp"
#include "wallpaper_filters.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <set>
#include "../../vendor/phoenix-themes/src/framing.hpp"

namespace bp {
namespace fs = std::filesystem;

namespace theme_library { struct Source; }

struct ThemeLayer {
    std::shared_ptr<const theme_library::Source> source;
    bool enabled = true;
};

struct Theme {
    std::wstring name = L"Ember";
    std::array<COLORREF, 8> colors = { RGB(21,18,22), RGB(29,24,32), RGB(36,30,39), RGB(48,39,51), RGB(244,167,127), RGB(68,52,73), RGB(244,234,240), RGB(182,164,180) };
    double radiusScale = 1.0;
    std::wstring wallpaperAsset;
    // Only a chosen gradient belongs to the profile. Identical PNG pixels
    // can come from different sources and share a content-addressed asset.
    std::string wallpaperGradient;
    phoenix_wallpaper::Framing framing;
    double wallpaperOpacity = 0.45;
    double panelOpacity = 0.82;
    double previewBlur = 0;
    double previewFontSize = 15;
    std::wstring previewDensity = L"comfortable";
    std::wstring cssMode = L"dark";
    std::vector<ThemeLayer> layers;
    std::string quickCss;
    bool useQuickCss = true; // Pausing the final layer preserves its source and editor state.
    // Keep manual choices separate from both the base palette and sources.
    // Clearing a choice restores the current cascade, including transparency.
    std::array<std::optional<COLORREF>,8> colorOverrides{};
    unsigned overrideMask() const {
        unsigned mask=0;
        for (size_t i=0;i<colorOverrides.size();++i)
            if (colorOverrides[i]) mask|=1u<<i;
        return mask;
    }
};

struct ImageInfo {
    fs::path file;
    std::wstring assetPath;
    std::wstring displayName;
    unsigned width = 0;
    unsigned height = 0;
    unsigned sourceWidth = 0;
    unsigned sourceHeight = 0;
    std::uint64_t sourceBytes = 0;
    std::string gradient;
};

struct ClientInfo {
    fs::path executable;
    std::wstring kind;
    bool x64 = false;
    std::uint64_t bytes = 0;
    std::wstring channel, version;
    bool running = false;
};

std::vector<ClientInfo> discoverPhoenix(const fs::path& local, const fs::path& saved,
                                        const std::set<std::wstring>& running);

std::vector<ClientInfo> installationChoices(const std::vector<ClientInfo>& inventory);

void requireStoppedClient(const std::vector<ClientInfo>& clients, const fs::path& executable);

struct NativeStatus {
    bool online = false;
    bool presented = false;
    std::wstring phase = L"offline";
    std::wstring message = L"Theme off. Choose Connect Phoenix to apply it.";
    std::string requestedRevision;
    std::string reportedRevision;
    DWORD pid = 0;
    std::uint64_t processCreationTime = 0;
    std::uint64_t heartbeatUnixMs = 0;
};

std::wstring wide(const std::string& value);
std::string utf8(const std::wstring& value);
Theme preset(unsigned index);
void validateTheme(const Theme& theme);
std::string serializeTheme(const Theme& theme);
Theme parseTheme(const std::string& document);

class Model {
public:
    explicit Model(fs::path projectRoot, fs::path installRoot = {});
    const fs::path& root() const noexcept;
    void prepareBundledPlugins() const;
    std::string repositoryCache(size_t limit) const;
    bool cacheRepository(const std::string& bytes) const;
    void cachePluginData(std::string_view address,const std::string& bytes) const;
    shortcuts::Grants loadShortcuts() const;
    void saveShortcuts(const shortcuts::Grants& grants) const;
    std::wstring shortcutSource(const fs::path& entry) const;
    Theme load() const;
    std::string save(const Theme& theme, unsigned* pinnedColors = nullptr);
    ImageInfo pasteImage() const;
    ImageInfo importImage(const fs::path& source, const wallpaper::Filters& filters = {}) const;
    ImageInfo imageInfo(const std::wstring& asset) const;
    fs::path exportTheme(const Theme& theme) const;
    std::vector<ClientInfo> inspectClients() const;
    std::wstring installedChannel() const;
    void installChannel(const std::wstring& channel) const;
    void removeInstallation() const;
    void verifyRenderer() const;
    NativeStatus nativeStatus() const;
    void openNormally(const fs::path& executable) const;
    void launchClient(const fs::path& executable, bool dryRun) const;
private:
    fs::path root_;
    fs::path installRoot_;
};

// Windows native decoding: enforce byte/pixel bounds, apply EXIF orientation,
// normalize to a bounded PNG and publish only after a successful full decode.
inline constexpr size_t maxLinkedImageBytes=20u*1024*1024;
ImageInfo importLinkedImage(const fs::path& root, const std::wstring& host, const std::string& bytes, const wallpaper::Filters& filters = {});
ImageInfo importPastedImage(const fs::path& root, std::vector<BYTE> bytes, bool dib);
ImageInfo importGradient(const fs::path& root,const std::string& source,unsigned width,unsigned height,const wallpaper::Filters& filters = {});
ImageInfo importImageAsset(const fs::path& root, const fs::path& source, const wallpaper::Filters& filters = {});
ImageInfo inspectImageAsset(const fs::path& root, const std::wstring& asset);

} // namespace bp
