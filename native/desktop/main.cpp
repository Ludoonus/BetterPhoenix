// SPDX-License-Identifier: Apache-2.0
#include "navigation_layer.hpp"
#include "css_watch.hpp"
#include "desktop_session.hpp"
#include "plugin_recovery.hpp"
#include "core.hpp"
#include "client_refresh.hpp"
#include "client_wait.hpp"
#include "quick_css.hpp"
#include "plugin_palette.hpp"
#include "theme_report.hpp"
#include "color_picker.hpp"
#include "theme_source.hpp"
#include "theme_archive.hpp"
#include "linked_download.hpp"
#include "phoenix_shortcuts.hpp"
#include "selection_review.hpp"
#include "phoenix_actions.hpp"
#include "settings_entry.hpp"
#include "start_link.hpp"
#include "plugin_options.hpp"
#include "plugin_details.hpp"
#include "command_view.hpp"
#include "plugin_preferences.hpp"
#include "local_libraries.hpp"
#include "vencord_library.hpp"
#include "betterdiscord_catalog.hpp"
#include <shlobj.h>
#include <wrl/client.h>
#include "plugin_repository.hpp"
#include "../plugins/compat/public_data.hpp"
#include "../plugins/compat/panel_access_lifetime.hpp"
#include <fstream>
#include <sstream>
#include "updates.hpp"
#include "../plugins/host.hpp"
#include "../plugins/worker.hpp"
#include "../plugins/plugin_archive.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <cderr.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include "../local_font.hpp"
#include <roapi.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <functional>
#include <iterator>
#include <memory>
#include <thread>
#include <utility>

#ifndef BETTERPHOENIX_VERSION
#define BETTERPHOENIX_VERSION "0.1.0"
#endif


namespace {
constexpr auto kWindowClass = bp::desktop::windowClass;
constexpr UINT kWorkerResult = WM_APP + 1;
constexpr UINT kRefreshResult = WM_APP + 3;
constexpr UINT kNavigationChanged = WM_APP + 6;
constexpr UINT kWatchChanged = WM_APP + 21;
constexpr UINT kUpdateResult = WM_APP + 2;
constexpr UINT_PTR kStatusTimer = 1;
constexpr UINT_PTR kQuitTimer = 2;
constexpr UINT_PTR kCssTimer = 3;
constexpr UINT_PTR kOptionsTimer = 4;
constexpr UINT_PTR kNavigationTimer = 5;
constexpr UINT_PTR kShortcutTimer = 6;
constexpr UINT_PTR kInspectTimer = 7;
constexpr UINT_PTR kSelectionTimer = 8;
constexpr UINT_PTR kWatchTimer = 9;
constexpr UINT_PTR kSettingsTimer = 10;
constexpr UINT kSettingsFrame = WM_APP + 26, kSettingsToggle = WM_APP + 27;
constexpr UINT kRailChanged = WM_APP + 28;
constexpr COLORREF kBackground = bp::settings::Palette{}.background;
constexpr COLORREF kSidebar = bp::settings::Palette{}.sidebar;
constexpr COLORREF kCard = bp::settings::Palette{}.card;
constexpr COLORREF kControl = bp::settings::Palette{}.control;
constexpr COLORREF kBorder = bp::settings::Palette{}.border;
constexpr COLORREF kText = bp::settings::Palette{}.text;
constexpr COLORREF kMuted = bp::settings::Palette{}.muted;
constexpr COLORREF kAccent = bp::settings::Palette{}.accent;
constexpr COLORREF kLavender = bp::settings::Palette{}.secondary;
constexpr COLORREF kError = bp::settings::Palette{}.error;
constexpr int kNavFirst = 100;
constexpr int kThemeName = 120;
constexpr int kPresetFirst = 130;
constexpr int kColorFirst = 200;
constexpr int kRestoreColors = 208;
constexpr int kRadius = 300;
constexpr int kOpacity = 301;
constexpr int kPanelOpacity = 302;
constexpr int kZoom = 303;
constexpr int kFill = 304;
constexpr int kFit = 305;
constexpr int kResetFrame = 306;
constexpr int kChooseImage = 400;
constexpr int kRemoveImage = 401;
constexpr int kPasteImage = 402;
constexpr int kUndoImage = 403;
constexpr int kSave = 500;
constexpr int kExport = 501;
constexpr int kReport=859, kReportList=860, kReportInfo=861, kReportGo=862, kCompareModes=948;
constexpr int kPluginCommands=863, kCommandSearch=864, kCommandList=865;
constexpr int kCommandInput=866, kCommandChoice=868, kCommandText=870, kCommandCopy=871, kCommandRun=872;
constexpr int kImportFolder=873, kImportList=874, kImportAll=875, kImportNone=876, kImportCancel=877, kImportCommit=878;
constexpr int kOpenFiles = 502;
constexpr int kOpenPlan = 503;
constexpr int kScan = 600;
constexpr int kBrowseClient = 601;
constexpr int kClientList = 602;
constexpr int kClientPath = 603;
constexpr int kDryRun = 604;
constexpr int kLaunch = 605;
constexpr int kAdvancedClient = 606;
constexpr int kNormal = 607;
constexpr int kPhoenixGuide = 608, kSetupHint = 609;
constexpr int kMessage = 700;
constexpr int kConnection = 701;
constexpr int kAutomaticUpdates = 800;
constexpr int kCheckUpdates = 801;
constexpr int kApplyUpdate = 802;
constexpr int kUpdateStatus = 803;
constexpr int kPluginList = 810;
constexpr int kArchiveAdd = 826, kArchiveBack = 827;
constexpr int kPluginToggle = 811, kResumePlugins = 879;
constexpr int kPluginAdd = 812, kPluginSearch = 813, kPluginReload = 814, kPluginFolder = 815;
constexpr int kPluginRemove = 816, kPluginUndo = 817, kPluginInfo = 880, kPluginReport = 881;
constexpr int kPluginShortcut=882, kGrantShortcut=883;
constexpr int kPluginLog = 828, kLogText = 829, kLogRefresh = 833;
constexpr int kPluginFocus = 819, kMusicSource = 825, kReviewPlugin = 835, kPluginBrowse = 836;
constexpr int kSyncPanels = 839;
constexpr int kPluginSettings = 818, kOptionsBack = 830, kOptionsPrev = 831, kOptionsNext = 832, kOptionsOpen = 837, kCatalogFilter = 838;
constexpr int kOptionAction = 840, kOptionText = 843, kOptionChoice = 846;
constexpr int kCss = 820, kImportCss = 821, kClearCss = 822, kLinkedCss = 823, kCssMode = 824, kWallpaper = 834;
constexpr int kToggleCss = 884, kWatchCss = 885;
constexpr int kFind=886,kFindQuery=887,kFindResults=888,kFindBack=889,kFindOpen=890,kFindConfigure=891;
constexpr unsigned kThemes=6,kDiscover=7;
constexpr int kStoreBrowse=910,kStoreVencord=911,kStoreSearch=912,kStoreKind=913;
constexpr int kStoreList=914,kStoreReview=915,kStoreBack=916,kStoreRefresh=917;
constexpr int kStoreFiles=918,kStoreFolder=919,kStorePreferences=920;
constexpr int kStoreLocal=921,kStoreSources=922,kStoreLocalReview=923,kStoreBackup=924;
constexpr int kImportSource=925;
constexpr std::array<int,8> kNavigationOrder={0,1,kThemes,5,2,kDiscover,3,4};
constexpr int kLayerAdd=850, kLayerUrl=851, kLayerLink=852, kLayerList=853, kLayerToggle=854;
constexpr int kLayerUp=855, kLayerDown=856, kLayerRemove=857, kLayerUndo=858;
using ThemeSource = std::shared_ptr<const bp::theme_library::Source>;
constexpr auto& kCssModes=bp::theme_report::modes;
constexpr auto& kColorNames=bp::theme_report::colorNames;
constexpr std::array<const wchar_t*, 8> kPageNames = { L"Appearance", L"Background", L"Plugins", L"Client", L"Updates", L"Quick CSS", L"Themes", L"Discover" };

struct Options {
    bp::fs::path workspace;
    bp::fs::path importImage;
    bp::fs::path importCss;
    bp::fs::path installPlugin;
    bp::fs::path clientPath;
    unsigned page = 0;
    unsigned quitAfterMs = 0;
    bool noUpdateCheck = false;
    bool noPluginWindows = false;
    bool safeMode = false;
    bool settings = false;
    bool setup = false;
    bool explicitPage = false;
    bool justInstalled = false;
    std::wstring channel;
    bool help = false;
};

bp::fs::path executablePath() {
    std::wstring value(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, value.data(), static_cast<DWORD>(value.size()));
    if (!length || length >= value.size()) throw std::runtime_error("Cannot locate the desktop executable.");
    value.resize(length);
    return value;
}

bp::fs::path physicalDirectory(const bp::fs::path& path, bool rejectReparse = false) {
    const HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (rejectReparse ? FILE_FLAG_OPEN_REPARSE_POINT : 0), nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot access the portable app folder (Windows error " + std::to_string(GetLastError()) + ").");
    std::unique_ptr<void, decltype(&CloseHandle)> directory(handle, CloseHandle);
    BY_HANDLE_FILE_INFORMATION information{};
    if (!GetFileInformationByHandle(directory.get(), &information)) throw std::runtime_error("Cannot inspect the portable app folder.");
    if (!(information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) throw std::runtime_error("The portable data path must be a folder.");
    if (rejectReparse && (information.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) throw std::runtime_error("Portable data must be a normal folder inside the app folder; linked or redirected data folders are not supported.");
    std::wstring value(32768, L'\0');
    const DWORD length = GetFinalPathNameByHandleW(directory.get(), value.data(), static_cast<DWORD>(value.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!length || length >= value.size()) throw std::runtime_error("Cannot resolve the physical portable app folder.");
    value.resize(length);
    if (value.rfind(L"\\\\?\\UNC\\", 0) == 0) value = L"\\\\" + value.substr(8);
    else if (value.rfind(L"\\\\?\\", 0) == 0) value.erase(0, 4);
    return bp::fs::path(value).lexically_normal();
}

bp::fs::path portableWorkspace(const bp::fs::path& installRoot) {
    const auto data = installRoot / L"data";
    if (!CreateDirectoryW(data.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        throw std::runtime_error("BetterPhoenix needs a writable app folder for its portable data. Move the extracted app to a folder you can write to and try again.");
    const auto physical = physicalDirectory(data, true);
    if (CompareStringOrdinal(physical.parent_path().c_str(), -1, installRoot.c_str(), -1, TRUE) != CSTR_EQUAL)
        throw std::runtime_error("The portable data folder must remain inside the physical app folder on the same volume.");
    const auto probe = physical / (L".write-check-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".tmp");
    const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("BetterPhoenix cannot write to its portable data folder. Move the extracted app to a writable folder and try again.");
    CloseHandle(file);
    return physical;
}

bp::fs::path findWorkspace() {
    const auto installRoot = physicalDirectory(executablePath().parent_path());
    if (bp::fs::is_regular_file(installRoot / L"portable.flag")) return portableWorkspace(installRoot);
    auto candidate = installRoot;
    for (unsigned depth = 0; depth < 9; ++depth) {
        if (bp::fs::exists(candidate / L"package.json") && bp::fs::exists(candidate / L"schema" / L"theme.schema.json")) return candidate;
        const auto parent = candidate.parent_path();
        if (parent == candidate) break;
        candidate = parent;
    }
    candidate = bp::fs::current_path();
    if (bp::fs::exists(candidate / L"package.json") && bp::fs::exists(candidate / L"schema" / L"theme.schema.json")) return candidate;
    return portableWorkspace(installRoot);
}

Options parseOptions() {
    int count = 0;
    wchar_t** values = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!values) throw std::runtime_error("Cannot read command-line options.");
    Options result;
    try {
        for (int i = 1; i < count; ++i) {
            const std::wstring option = values[i];
            if (option == L"--help" || option == L"-h") result.help = true;
            else if (option == L"--settings") result.settings = true;
            else if (option == L"--setup") result.setup = true;
            else if (option == L"--no-update-check") result.noUpdateCheck = true;
            else if (option == L"--no-plugin-windows") result.noPluginWindows = true;
            else if (option == L"--safe-mode") result.safeMode = true;
            else if (option == L"--workspace" && i + 1 < count) result.workspace = bp::fs::absolute(values[++i]);
            else if (option == L"--install-plugin" && i + 1 < count) {
                result.installPlugin = values[++i];
                if (!result.installPlugin.is_absolute()) throw std::runtime_error("--install-plugin requires an absolute plugin path.");
                result.page = 2;
            }
            else if (option == L"--import-css" && i+1<count) {
                result.importCss=values[++i];
                if (!result.importCss.is_absolute()) throw std::runtime_error("--import-css requires an absolute file or folder path.");
                if (result.page!=kThemes) result.page=5;
            }
            else if (option == L"--import-image" && i + 1 < count) {
                result.importImage = values[++i];
                if (!result.importImage.is_absolute()) throw std::runtime_error("--import-image requires an absolute image path.");
            }
            else if (option == L"--client-path" && i + 1 < count) {
                result.clientPath = values[++i];
                if (!result.clientPath.is_absolute()) throw std::runtime_error("--client-path requires an absolute native client path.");
            }
            else if (option == L"--page" && i + 1 < count) {
                result.explicitPage=true;
                const std::wstring page = values[++i];
                if (page == L"appearance") result.page = 0;
                else if (page == L"background") result.page = 1;
                else if (page == L"plugins") result.page = 2;
                else if (page == L"client") result.page = 3;
                else if (page == L"updates") result.page = 4;
                else if (page == L"quick-css") result.page = 5;
                else if (page == L"themes") result.page = kThemes;
                else if (page == L"discover") result.page = kDiscover;
                else throw std::runtime_error("Page must be appearance, background, plugins, client, updates, themes or quick-css.");
            } else if (option == L"--quit-after-ms" && i + 1 < count) {
                std::size_t consumed = 0;
                const std::wstring value = values[++i];
                const unsigned long parsed = std::stoul(value, &consumed);
                if (consumed != value.size() || parsed < 100 || parsed > 3600000) throw std::runtime_error("--quit-after-ms must be between 100 and 3600000.");
                result.quitAfterMs = static_cast<unsigned>(parsed);
            } else throw std::runtime_error("Unknown option or missing value. Use --help.");
        }
    } catch (...) { LocalFree(values); throw; }
    LocalFree(values);
    if ((result.setup || result.settings) && (result.noPluginWindows || result.setup==result.settings ||
            result.explicitPage || result.safeMode || !result.importCss.empty() || !result.importImage.empty() ||
            !result.installPlugin.empty() || !result.clientPath.empty()))
        throw std::runtime_error("Launch --setup or --settings on its own, without recovery or import options.");
    return result;
}

void fillRect(HDC dc, RECT bounds, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &bounds, brush);
    DeleteObject(brush);
}

void roundedRect(HDC dc, RECT bounds, COLORREF fill, COLORREF border, int radius = 10) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    const HGDIOBJ previousBrush = SelectObject(dc, brush);
    const HGDIOBJ previousPen = SelectObject(dc, pen);
    RoundRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom, radius, radius);
    SelectObject(dc, previousPen);
    SelectObject(dc, previousBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void text(HDC dc, const std::wstring& value, RECT bounds, HFONT font, COLORREF color, UINT flags = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX) {
    const HGDIOBJ previousFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, value.c_str(), static_cast<int>(value.size()), &bounds, flags);
    SelectObject(dc, previousFont);
}

void phoenix(HDC dc, int x, int y, int size, COLORREF background) {
    const auto point = [=](int px, int py) -> POINT { return { x + px * size / 128, y + py * size / 128 }; };
    const auto polygon = [&](const std::vector<POINT>& points, COLORREF color) {
        HBRUSH brush = CreateSolidBrush(color);
        const auto previousBrush = SelectObject(dc, brush);
        const auto previousPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, points.data(), static_cast<int>(points.size()));
        SelectObject(dc, previousPen); SelectObject(dc, previousBrush); DeleteObject(brush);
    };
    polygon({ point(13,30), point(43,45), point(64,62), point(85,45), point(115,30), point(98,66), point(74,88), point(64,113), point(54,88), point(30,66) }, kAccent);
    polygon({ point(64,14), point(82,31), point(71,34), point(64,45), point(53,32) }, kLavender);
    polygon({ point(22,44), point(49,62), point(38,64) }, background);
    polygon({ point(106,44), point(79,62), point(90,64) }, background);
    polygon({ point(48,73), point(64,84), point(80,73), point(71,92), point(64,108), point(57,92) }, kLavender);
}

HICON makeIcon() {
    HDC screen = GetDC(nullptr);
    HDC colorDc = CreateCompatibleDC(screen);
    HDC maskDc = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, 32, 32);
    HBITMAP mask = CreateBitmap(32, 32, 1, 1, nullptr);
    const auto oldColor = SelectObject(colorDc, color);
    const auto oldMask = SelectObject(maskDc, mask);
    fillRect(colorDc, { 0,0,32,32 }, kSidebar);
    PatBlt(maskDc, 0, 0, 32, 32, BLACKNESS);
    phoenix(colorDc, 1, 1, 30, kSidebar);
    ICONINFO info{}; info.fIcon = TRUE; info.hbmColor = color; info.hbmMask = mask;
    HICON icon = CreateIconIndirect(&info);
    SelectObject(colorDc, oldColor); SelectObject(maskDc, oldMask);
    DeleteObject(color); DeleteObject(mask); DeleteDC(colorDc); DeleteDC(maskDc); ReleaseDC(nullptr, screen);
    return icon;
}

enum class ResultKind { PluginSwitch, PluginData, LocalScan, ReadAddons, InstallAddons, Links, Repository, Store, StoreFile, Configure, SettingViews, Image, Scan, Refresh, Save, WatchedCss, PluginThemes, CompareModes, Export, Launch };
struct Result {
    ResultKind kind = ResultKind::Save;
    uint64_t reportRequest{};
    std::optional<bp::theme_report::Report> comparison;
    bp::repository::Catalog catalog;
    bp::store::Catalog store;
    bp::local_libraries::Found libraries;
    const bp::store::Assessment* storeTarget{};
    const bp::repository::Assessment* repositoryTarget{};
    std::shared_ptr<bp::addon_import::Review> addons;
    std::optional<bp::theme_source::Sheet> folderTheme;
    std::vector<std::wstring> installErrors;
    bool toLibrary=false;
    bool retryCss=false;
    std::wstring optionsOwner;
    std::unique_ptr<bp::addon::Worker> configuration;
    bp::ImageInfo image;
    std::wstring editor;
    ThemeSource previousTheme,updatedTheme;
    std::shared_ptr<bp::theme_library::Review> review;
    bp::ImageInfo fallbackImage;
    std::optional<phoenix_wallpaper::Framing> importedFrame;
    std::vector<bp::ClientInfo> clients;
    bp::Theme savedTheme;
    unsigned pinnedColors{};
    bp::fs::path output;
    std::string revision;
    std::wstring message;
    std::wstring error;
    bool markChanged = true;
    bool undoImage = false;
};

enum class UpdateKind { Inspect, Check, Preference, Apply };

// Finds the visible top-level window of the native client process so plugins
// can bind overlays to it. Returns nullptr when no session is reporting.
HWND findClientWindowForPid(DWORD pid) {
    if (!pid) return nullptr;
    HWND found = nullptr;
    struct Ctx { DWORD pid; HWND* found; long long area; } ctx{pid, &found, 0};
    EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
        auto* context = reinterpret_cast<Ctx*>(param);
        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwnd, &windowPid);
        if (windowPid != context->pid || !IsWindowVisible(hwnd)) return TRUE;
        RECT bounds{};
        if (!GetWindow(hwnd, GW_OWNER) && GetClientRect(hwnd, &bounds)) {
            const auto area = static_cast<long long>(bounds.right) * bounds.bottom;
            if (area > context->area) { *context->found = hwnd; context->area = area; }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return found;
}

struct UpdateResult {
    UpdateKind kind = UpdateKind::Inspect;
    bp::updates::Settings updateSettings;
    bp::updates::CheckResult updateCheck;
    std::optional<bp::updates::Pending> pendingUpdate;
    bool updateDue = false;
    bool settingsRead = false;
    bool restart = false;
    std::wstring error;
};

bp::PanelAppearance::Mode appearanceMode(const bp::Theme& theme) {
    const auto mode=bp::utf8(theme.cssMode);
    const auto& names=bp::PanelAppearance::names;
    const auto it=std::find(names.begin(),names.end(),mode);
    return it==names.end() ? bp::PanelAppearance::dark :
        static_cast<bp::PanelAppearance::Mode>(it-names.begin());
}

bp::PanelAppearance panelAppearance(const bp::quick_css::Result& sheet, const std::string& gradient) {
    const auto& theme=sheet.theme;
    bp::PanelAppearance result;
    result.overrides=static_cast<std::uint8_t>(theme.overrideMask());
    result.custom=sheet.mappedColors | result.overrides;
    static const auto base=bp::Theme{}.colors;
    if (gradient.size()<result.gradient.size()) std::copy(gradient.begin(),gradient.end(),result.gradient.begin());
    // The compiler already selected a scheme and resolved variables into the
    // native palette. Pass RGB values in slot order, independent of COLORREF.
    result.mode=appearanceMode(theme);
    static_assert(std::tuple_size_v<decltype(result.colors)> == std::tuple_size_v<decltype(theme.colors)>);
    for (size_t i=0;i<theme.colors.size();++i) {
        const auto c=theme.colors[i];
        if (base[i]!=c) result.custom|=1u<<i;
        result.alpha[i]=static_cast<std::uint8_t>(sheet.alpha[i]);
        result.colors[i]=(GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
    }
    result.hasColors=1;
    return result;
}

#include "installer.inc"

bool configureLaunch(Options& options,HINSTANCE instance,bool recovery) {
    if (options.settings || (!options.setup && (recovery || options.explicitPage || options.noPluginWindows)))
        return true;
    bp::Model model(options.workspace,physicalDirectory(executablePath().parent_path()));
    options.channel=model.installedChannel();
    bool needsSetup=options.setup || options.channel.empty();
    if (!needsSetup) {
        const auto choices=bp::installationChoices(model.inspectClients());
        needsSetup=std::none_of(choices.begin(),choices.end(),[&](const auto& item){
            return item.channel==options.channel;
        });
    }
    if (needsSetup) {
        // Older portable releases restart into Setup without a registration.
        // Finish the verified updater handoff even if the user cancels setup.
        bp::updates::Manager previous(model.root(),executablePath().parent_path(),BETTERPHOENIX_VERSION);
        previous.observeRestart();
        std::jthread finisher;
        if (previous.observingRestart()) finisher=std::jthread([&previous] {
            const auto hr=RoInitialize(RO_INIT_SINGLETHREADED);
            previous.finishRestart();
            if (SUCCEEDED(hr)) RoUninitialize();
        });
        Installer installer(model);
        if (installer.run(instance,nullptr,options.quitAfterMs)!=Installer::Result::installed) return false;
        options.channel=model.installedChannel();
        options.justInstalled=true;
    }
    if (options.channel.empty()) return false;
    options.settings=true;
    return true;
}

class App {
public:
    App(bp::fs::path workspace, Options options, const bp::desktop::Session& session) : session_(session), workspace_(std::move(workspace)), model_(workspace_, physicalDirectory(executablePath().parent_path())), updates_(model_.root(), executablePath().parent_path(), BETTERPHOENIX_VERSION), plugins_(workspace_), options_(std::move(options)), page_(options_.importImage.empty() ? (options_.clientPath.empty() ? options_.page : 3) : 1) {
        updates_.observeRestart();
        model_.prepareBundledPlugins();
        theme_ = model_.load();
        bp::startup::mark(bp::startup::Phase::theme);
        selectedClient_ = options_.clientPath;
        manualClient_ = selectedClient_;
        startRequested_=!options_.channel.empty();
        plugins_.isolateScripts(executablePath());
        plugins_.setClientWindowResolver([this]() -> HWND {
            return pluginClient_.target.current();
        });
        pluginList_ = plugins_.scan();
        try { savedShortcuts_=model_.loadShortcuts(); }
        catch (const std::exception&) { invalidShortcuts_=true; }
        verifyShortcutSources();
        bp::startup::mark(bp::startup::Phase::discovery);
        try {
            const auto css=bp::quick_css::compileProfile(theme_);
            appliedPins_=css.mappedColors|theme_.overrideMask();
            appliedMode_=appearanceMode(theme_);
            installPanelAppearance(css);
            outline_=css.edges();
        } catch (const std::exception&) {
            // A bad externally edited sheet must not block startup. The editor
            // reports the error after the controls have been created.
        }
        publishThemes();
        const bool enabled=std::any_of(pluginList_.begin(),pluginList_.end(),
            [](const auto& plugin){return plugin.available && plugin.enabled;});
        if (recovery_.begin(workspace_,options_.safeMode,enabled)) {
            if (enabled) {
                plugins_.startEnabled();
                // Foreground shortcuts can run before the first visit to Plugins.
                // Keep start failures and newly started dependencies in sync too.
                pluginList_=plugins_.currentPlugins();
            }
        } else page_=2;
        bp::startup::mark(bp::startup::Phase::launch);
    }
    ~App() {
        closing_.store(true); cancelLinks_.store(true);
        if (refreshThread_.joinable()) refreshThread_.join();
        plugins_.stopAll();
        updates_.cancel();
        if (updateWorker_.joinable()) updateWorker_.join();
        if (worker_.joinable()) worker_.join();
        preview_.reset();
        deleteFonts();
        if (backgroundBrush_) DeleteObject(backgroundBrush_);
        if (controlBrush_) DeleteObject(controlBrush_);
        if (cardBrush_) DeleteObject(cardBrush_);
        if (icon_) DestroyIcon(icon_);
    }

    int run(HINSTANCE instance, int show) {
        instance_ = instance;
        INITCOMMONCONTROLSEX common{ sizeof(common), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
        SetLastError(ERROR_SUCCESS);
        if (!InitCommonControlsEx(&common)) throw std::runtime_error("Cannot initialize Windows controls (Windows error " + std::to_string(GetLastError()) + ").");
        dpi_ = GetDpiForSystem();
        icon_ = makeIcon();
        WNDCLASSEXW cls{}; cls.cbSize = sizeof(cls); cls.lpfnWndProc = windowProc;
        cls.hInstance = instance; cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.lpszClassName = kWindowClass; cls.hIcon = icon_; cls.hIconSm = icon_;
        if (!RegisterClassExW(&cls)) throw std::runtime_error("Cannot register the desktop window.");
        RECT bounds{ 0, 0, scale(1080), scale(730) };
        AdjustWindowRectExForDpi(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi_);
        hwnd_ = CreateWindowExW(options_.settings ? WS_EX_TOOLWINDOW : 0, kWindowClass, L"BetterPhoenix",
            (options_.settings ? WS_POPUP : WS_OVERLAPPEDWINDOW) | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
            nullptr, nullptr, instance, this);
        if (!hwnd_) throw std::runtime_error("Cannot create the desktop window.");
        bp::startup::mark(bp::startup::Phase::controls);
        session_.attach(hwnd_);
        recovery_.ready(GetTickCount64());
        syncPluginColors();
        if (const auto menu = GetSystemMenu(hwnd_, FALSE)) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, bp::desktop::quitCommand, L"&Quit BetterPhoenix");
        }
        BOOL dark = TRUE; DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        const COLORREF caption = palette_.sidebar; DwmSetWindowAttribute(hwnd_, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
        const DWM_WINDOW_CORNER_PREFERENCE corners = options_.settings ? DWMWCP_DONOTROUND : DWMWCP_ROUND; DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        SetTimer(hwnd_, kStatusTimer, 1000, nullptr);
        if (options_.quitAfterMs) SetTimer(hwnd_, kQuitTimer, options_.quitAfterMs, nullptr);
        updateNativeStatus();
        if (page_ == 2) {
            readModuleStatus();
            refreshPlugins({},false);
        }
        if (!options_.importImage.empty()) importImage(options_.importImage);
        else if (!theme_.wallpaperAsset.empty()) loadCurrentImage();
        else scanClients();
        maybeCheckUpdates();
        if (options_.settings) {
            if (!tray_.add(hwnd_,icon_)) throw std::runtime_error("Cannot start BetterPhoenix in the notification area.");
        } else {
            ShowWindow(hwnd_, show);
            UpdateWindow(hwnd_);
        }
        bp::startup::mark(bp::startup::Phase::update);
        openStartupImports();
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (!message.hwnd && message.message==bp::addon::Channel::controlsChanged) {
                handleDraftReview();
                applyPageRequest();
                applyThemeRequests();
                continue;
            }
            if (!message.hwnd && message.message==bp::addon::Channel::paletteChanged) {
                if (!closing_) syncPluginColors();
                continue;
            }
            if (findKey(message)) continue;
            if (finding_ && message.message==WM_KEYDOWN && IsChild(hwnd_,message.hwnd)) {
                if (message.wParam==VK_RETURN && GetFocus()==message.hwnd &&
                    GetDlgCtrlID(message.hwnd)!=kFindResults && GetDlgCtrlID(message.hwnd)!=kFindQuery)
                    SendMessageW(message.hwnd,BM_CLICK,0,0);
                else if (!IsDialogMessageW(hwnd_,&message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
                if (message.wParam==VK_TAB) revealControl(GetFocus());
                continue;
            }
            if (switchSettingsTab(message)) continue;
            if (message.message == WM_KEYDOWN && canPan() && (GetKeyState(VK_CONTROL) & 0x8000) &&
                message.wParam >= VK_LEFT && message.wParam <= VK_DOWN) {
                const int step = scale(8);
                pan(theme_.framing, step * ((message.wParam == VK_RIGHT) - (message.wParam == VK_LEFT)),
                    step * ((message.wParam == VK_DOWN) - (message.wParam == VK_UP)));
                continue;
            }
            if (message.message == WM_KEYDOWN && page_ == 1 && (GetKeyState(VK_CONTROL) & 0x8000) &&
                (message.wParam == 'V' || message.wParam == 'Z')) {
                if (!busy_ && !updateRestarting_ && !(message.lParam & (1LL << 30))) {
                    if (message.wParam == 'V') importImage({}, true); else undoBackground();
                }
                continue;
            }
            // List shortcuts are local to the focused list. A separately
            // approved Phoenix accelerator arrives through WM_HOTKEY.
            if (page_==2 && pluginListInteractive() && !updateRestarting_ && !archive_ && optionsId_.empty() &&
                (message.message==WM_KEYDOWN || (message.message==WM_SYSKEYDOWN && message.wParam==VK_F10)) &&
                message.hwnd==control(kPluginList) && GetFocus()==message.hwnd && GetKeyState(VK_MENU)>=0) {
                const auto key=message.wParam;
                const bool shift=GetKeyState(VK_SHIFT)<0, ctrl=GetKeyState(VK_CONTROL)<0;
                if ((key>=VK_F1 && key<=VK_F24) || (ctrl && shift && key>='A' && key<='Z')) {
                    const auto* plugin=selectedPlugin();
                    if (plugin && plugin->running && plugins_.shortcut(plugin->id)) {
                        if (!(message.lParam&(1LL<<30))) {
                            const auto flags=(shift ? HOTKEYF_SHIFT : 0) | (ctrl ? HOTKEYF_CONTROL : 0);
                            sendPluginShortcut(plugin->id,MAKEWORD(key,flags));
                        }
                        continue;
                    }
                }
            }
            if (page_==kDiscover && message.message==WM_KEYDOWN && !updateRestarting_ &&
                message.hwnd==GetFocus() && GetKeyState(VK_MENU)>=0 &&
                storeKey(message.hwnd,message.wParam,(GetKeyState(VK_CONTROL)&0x8000)!=0,
                         (message.lParam & (1LL<<30))!=0)) continue;
            if (message.message==WM_KEYDOWN && !busy_ && !updateRestarting_) {
                const auto key=message.wParam;
                const bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
                const auto focus=GetFocus();
                const bool repeat=(message.lParam & (1LL<<30))!=0;
                if (importReview_ && message.hwnd==focus && GetKeyState(VK_MENU)>=0) {
                    if (key==VK_ESCAPE || (ctrl && key=='A') || (ctrl && key==VK_RETURN)) {
                        if (!repeat) {
                            if (key==VK_ESCAPE) closeImport();
                            else if (key=='A') selectImports(kImportAll);
                            else commitImport();
                        }
                        continue;
                    }
                }
                if (commandScreen_ && message.hwnd==focus && GetKeyState(VK_MENU)>=0) {
                    const auto id=GetDlgCtrlID(focus);
                    if (ctrl && key=='F') {
                        SetFocus(control(kCommandSearch));
                        SendMessageW(control(kCommandSearch),EM_SETSEL,0,-1);
                        continue;
                    }
                    if (!ctrl && key==VK_ESCAPE && !optionsDeadline_ &&
                        !((id==kCommandList || id==kCommandChoice || id==kCommandChoice+1) &&
                            SendMessageW(focus,CB_GETDROPPEDSTATE,0,0))) {
                        if (!repeat) command(kOptionsBack,BN_CLICKED);
                        continue;
                    }
                    if (key==VK_RETURN && !repeat && !optionsDeadline_) {
                        if (focus==control(kCommandSearch)) {
                            SetFocus(control(kCommandList));
                            SendMessageW(control(kCommandList),CB_SHOWDROPDOWN,TRUE,0);
                            continue;
                        }
                        if (ctrl && IsWindowEnabled(control(kCommandRun))) {
                            runCommand();
                            continue;
                        }
                    }
                }
                if (pluginInfo_ && !ctrl && key==VK_ESCAPE) {
                    if (!repeat) command(kOptionsBack,BN_CLICKED);
                    continue;
                }
                if (report_ && !ctrl && (key==VK_ESCAPE || (key==VK_RETURN && focus==control(kReportList)))) {
                    if (!repeat) {
                        if (key==VK_ESCAPE) toggleReport();
                        else goToReportSource();
                    }
                    continue;
                }
                if (!importReview_ && page_==2 && optionsId_.empty() && message.hwnd==focus && GetKeyState(VK_MENU)>=0) {
                    const auto search=control(kPluginSearch), list=control(kPluginList);
                    if (ctrl && key=='F') {
                        SetFocus(search);
                        SendMessageW(search,EM_SETSEL,0,-1);
                        continue;
                    }
                    if (archive_ && !ctrl && key==VK_ESCAPE &&
                        !(focus==control(kCatalogFilter) && SendMessageW(focus,CB_GETDROPPEDSTATE,0,0))) {
                        if (!repeat) {
                            if (GetWindowTextLengthW(search)) { SetWindowTextW(search,L""); SetFocus(search); }
                            else SendMessageW(control(kArchiveBack),BM_CLICK,0,0);
                        }
                        continue;
                    }
                    if (!archive_ && !ctrl && focus==list && key==VK_RETURN) {
                        if (!repeat && IsWindowEnabled(control(kPluginInfo))) showPluginInfo();
                        continue;
                    }
                    if (archive_ && !ctrl && (focus==search || focus==list)) {
                        const auto count=SendMessageW(list,LB_GETCOUNT,0,0);
                        if (focus==search && (key==VK_DOWN || (key==VK_RETURN && count>1))) {
                            if (count>0) SetFocus(list);
                            continue;
                        }
                        if (key==VK_RETURN) {
                            if (!repeat && count>0 && IsWindowEnabled(control(kArchiveAdd))) addSelected();
                            continue;
                        }
                    }
                }
                if (ctrl && key=='S' && IsWindowVisible(control(kSave))) {
                    if (!repeat) save();
                    continue;
                }
                if (page_==kThemes && key==VK_RETURN && focus==control(kLayerUrl)) {
                    if (!repeat) addThemeLink();
                    continue;
                }
                if (page_==kThemes && focus==control(kLayerList)) {
                    const int action=key==VK_SPACE || key==VK_RETURN ? kLayerToggle :
                        key==VK_DELETE ? kLayerRemove : ctrl && key==VK_UP ? kLayerUp :
                        ctrl && key==VK_DOWN ? kLayerDown : ctrl && key=='Z' ? kLayerUndo : 0;
                    if (action) {
                        if (!repeat && IsWindowEnabled(control(action))) editLayer(action);
                        continue;
                    }
                }
            }
            if (message.message == WM_KEYDOWN && message.wParam == VK_RETURN) {
                const HWND focus = GetFocus(); wchar_t type[32]{}; GetClassNameW(focus, type, static_cast<int>(std::size(type)));
                if (std::wstring(type) == L"Button") { SendMessageW(focus, BM_CLICK, 0, 0); continue; }
                if (focus == control(kThemeName) && !busy_) { save(); continue; }
            }
            if (settingsOpen_ && message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE &&
                IsWindowEnabled(hwnd_) && !(GetKeyState(VK_CONTROL)&0x8000)) {
                wchar_t name[32]{};
                const auto focus=GetFocus();
                GetClassNameW(focus,name,static_cast<int>(std::size(name)));
                if (_wcsicmp(name,L"ComboBox") || !SendMessageW(focus,CB_GETDROPPEDSTATE,0,0)) {
                    toggleSettings();
                    continue;
                }
            }
            const bool tab=scrollLimit_ && message.message==WM_KEYDOWN && message.wParam==VK_TAB;
            if (!IsDialogMessageW(hwnd_, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
            if (tab) revealControl(GetFocus());
        }
        recovery_.finish();
        return static_cast<int>(message.wParam);
    }

private:
    const bp::desktop::Session& session_;
    bp::desktop::Tray tray_;
    bp::fs::path workspace_;
    bp::Model model_;
    bp::updates::Manager updates_;
    bp::PluginHost plugins_;
    bp::desktop::PluginRecovery recovery_;
    bp::PanelAppearance baseAppearance_;
    bp::PanelAppearance::Mode appliedMode_=bp::PanelAppearance::dark;
    unsigned pinnedColors_{}, appliedPins_{};
    bp::StylePalette pluginColors_;
    std::optional<bp::live_palette::Colors> publishedColors_{bp::live_palette::Colors{}};
    std::vector<bp::PluginInfo> pluginList_;
    ULONGLONG shortcutUntil_=0;
    std::vector<std::pair<std::wstring,WORD>> queuedSwitchKeys_;
    std::unique_ptr<bp::desktop::PluginDetails> pluginInfo_;
    bool viewingLog_ = false, canOpenOptions_ = false, optionsNeedSource_ = false;
    bool commandControls_=false,pendingFilter_=false,updatingFilter_=false;
    LONG commandRevision_=0;
    bool draftAction_=false;
    std::optional<bp::commands::Screen> commandScreen_;
    bool preparingOptions_ = false;
    std::wstring optionsId_, optionsName_;
    std::unique_ptr<bp::addon::Worker> configuration_;
    ULONGLONG dialogDeadline_=0;
    std::vector<bp::options::Row> optionsRows_;
    size_t firstOption_ = 0;
    ULONGLONG optionsDeadline_ = 0;
    bp::fs::path removedScript_;
    Options options_;
    bp::Theme theme_;
    bp::ImageInfo image_;
    std::optional<std::wstring> undoAsset_;
    std::string undoGradient_;
    phoenix_wallpaper::Framing undoFrame_, dragFrame_;
    std::optional<POINT> dragStart_;
    double previewAspect_ = 16.0 / 9.0;
    std::unique_ptr<Gdiplus::Image> preview_;
    std::vector<bp::ClientInfo> clients_;
    bp::fs::path selectedClient_, manualClient_;
    bp::plugin_client::Choice pluginClient_;
    bp::plugin_client::QuitWait quitWait_;
    bp::navigation::Layer navigation_;
    bp::navigation::Styles outline_{};
    UINT navigationInterval_{};
    ULONGLONG nextInventoryCheck_ = 0;
    std::wstring connectionText_;
    bp::VisualState pluginVisuals_=bp::VisualState::none;
    bp::NativeStatus native_;
    std::string pendingRevision_;
    std::wstring nativeFeedback_;
    std::wstring cssSummary_;
    std::optional<std::array<COLORREF,8>> cssPalette_;
    std::wstring message_ = L"Ready. Choose a theme and save when you are happy with it.";
    bool messageError_ = false;
    bool dirty_ = false;
    bool updating_ = false;
    std::unique_ptr<bp::PluginArchive> archive_;
    std::vector<bp::repository::Details> catalog_;
    bool browsing_=false;
    bool storeControls_=false,storeOpen_=false,loadingStore_=false;
    bool matchingBackup_=false,gettingModules_=false;
    bp::store::Catalog store_;
    bp::local_libraries::Found libraries_;
    bool importControls_=false,installingAddons_=false,readingAddons_=false;
    unsigned importPage_=2;
    std::shared_ptr<bp::addon_import::Review> importReview_;
    bp::addon_import::Selection importSelection_;
    std::wstring importError_;
    bool archiveFromCss_ = false;
    bool archiveToThemes_=false;
    bool themeLinks_=false;
    size_t currentTheme_=0, undoThemeIndex_=0;
    std::optional<std::vector<bp::ThemeLayer>> undoThemes_;
    struct ThemeSelection {
        std::vector<bp::ThemeLayer> layers;
        bool useQuickCss;
    };
    std::optional<ThemeSelection> durableLayers_;
    bool closeAfterThemes_=false;
    bool closeAfterSwitch_=false;
    std::wstring musicOwner_;
    bool musicDirty_ = false;
    bp::MusicSources musicSources_;
    std::vector<std::wstring> musicChoices_;
    bool busy_ = false;
    bool loadingLinks_ = false;
    bool loadingWallpaper_ = false;
    bool hasWallpaper_ = false;
    bp::theme_source::ImageFiles themeImages_;
    bp::theme_source::ImportPlan themeImports_;
    std::atomic<bool> cancelLinks_{false};
    bool scanned_ = false;
    bool advancedClient_ = false;
    bp::updates::Settings updateSettings_;
    std::optional<bp::updates::Pending> pendingUpdate_;
    bool updatesLoaded_ = false;
    bool updateBusy_ = false;
    bool updateRestarting_ = false;
    bool startupUpdateDue_ = false;
    bool updateError_ = false;
    std::wstring updateMessage_ = L"Reading update settings...";
    std::atomic<bool> closing_{ false };
    std::atomic<bool> refreshing_{false};
    ULONGLONG refreshUntil_ = 0;
    std::thread refreshThread_;
    std::thread worker_;
    std::thread updateWorker_;
    HWND hwnd_ = nullptr;
    HWND hotButton_{};
    HINSTANCE instance_ = nullptr;
    UINT dpi_ = 96;
    unsigned page_ = 0;
    std::optional<bp::theme_report::Report> report_;
    uint64_t reportRequest_{};
    std::optional<bp::panel_inspection::Query> inspection_;
    int width_ = 1080;
    int height_ = 730;
    HFONT body_ = nullptr;
    HFONT small_ = nullptr;
    HFONT strong_ = nullptr;
    HFONT heading_ = nullptr;
    HFONT code_ = nullptr;
    HFONT section_ = nullptr;
    bp::quick_css::Result::Typography typography_;
    std::wstring bodyFace_=L"Segoe UI", headingFace_=L"Segoe UI", codeFace_=L"Consolas";
    HBRUSH backgroundBrush_ = nullptr;
    HBRUSH controlBrush_ = nullptr;
    HBRUSH cardBrush_ = nullptr;
    HICON icon_ = nullptr;
    std::vector<HWND> controls_;

    int scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    RECT rect(int x, int y, int width, int height) const { return { scale(x), scale(y)-scrollY_, scale(x + width), scale(y + height)-scrollY_ }; }
    HWND control(int id) const { return GetDlgItem(hwnd_, id); }
    void move(int id, int x, int y, int width, int height) const { MoveWindow(control(id), scale(x), scale(y)-scrollY_, scale(width), scale(height), TRUE); }
    void show(int id, bool visible) const {
        if (finding_ && id!=kOpenFiles && (id<kFindQuery || id>kFindConfigure)) return;
        ShowWindow(control(id), visible ? SW_SHOW : SW_HIDE);
    }
    void invalidate() const { InvalidateRect(hwnd_, nullptr, FALSE); }

    void deleteFonts() {
        for (HFONT font : { body_, small_, strong_, heading_, code_, section_ }) if (font) DeleteObject(font);
        body_ = small_ = strong_ = heading_ = code_ = section_ = nullptr;
    }
    static std::wstring installedFace(std::string_view text,const std::wstring& fallback) {
        bp::css::fonts::Families families;
        if (text.empty() || !families.read(text)) return fallback;
        const auto name=bp::css::fonts::installed(families);
        if (name.empty()) return L"Segoe UI";
        return name=="monospace" ? L"Consolas" : bp::wide(name);
    }
    void applyTypography(const bp::quick_css::Result::Typography& next) {
        if (!options_.settings || next==typography_) return;
        typography_=next;
        const auto primary=installedFace(next.primary,L"Segoe UI");
        const auto heading=installedFace(next.display,primary);
        const auto code=installedFace(next.code,L"Consolas");
        if (primary==bodyFace_ && heading==headingFace_ && code==codeFace_) return;
        bodyFace_=primary; headingFace_=heading; codeFace_=code;
        if (hwnd_ && body_) {
            refreshFonts();
            RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        }
    }
    HFONT font(int pixels, int weight,const std::wstring& face) const {
        return CreateFontW(-scale(pixels), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face.c_str());
    }
    void refreshFonts() {
        // Change control references before retiring the old GDI objects.
        const std::array<HFONT,6> old={body_,small_,strong_,heading_,code_,section_};
        const std::array<HFONT,6> next={font(14,FW_NORMAL,bodyFace_),font(12,FW_NORMAL,bodyFace_),
            font(14,FW_SEMIBOLD,bodyFace_),font(27,FW_SEMIBOLD,headingFace_),font(14,FW_NORMAL,codeFace_),
            font(18,FW_SEMIBOLD,headingFace_)};
        if (std::find(next.begin(),next.end(),nullptr)!=next.end()) {
            for (const auto handle:next) if (handle) DeleteObject(handle);
            return;
        }
        body_=next[0]; small_=next[1]; strong_=next[2]; heading_=next[3]; code_=next[4]; section_=next[5];
        for (HWND child : controls_) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(body_), TRUE);
        SendMessageW(control(kPluginList),LB_SETITEMHEIGHT,0,scale(42));
        SendMessageW(control(kLayerList),LB_SETITEMHEIGHT,0,scale(47));
        SendMessageW(control(kReportList),LB_SETITEMHEIGHT,0,scale(36));
        if (importControls_) SendMessageW(control(kImportList),LB_SETITEMHEIGHT,0,scale(51));
        sizeStore();
        if (commandControls_) sizeCommandChoices();
        SendMessageW(control(kPluginShortcut),CB_SETITEMHEIGHT,0,scale(28));
        SendMessageW(control(kPluginShortcut),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        SendMessageW(control(kMusicSource),CB_SETITEMHEIGHT,0,scale(28));
        SendMessageW(control(kMusicSource),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        SendMessageW(control(kCatalogFilter),CB_SETITEMHEIGHT,0,scale(28));
        SendMessageW(control(kCatalogFilter),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        SendMessageW(control(kCssMode),CB_SETITEMHEIGHT,0,scale(28));
        SendMessageW(control(kCssMode),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        SendMessageW(control(kMessage), WM_SETFONT, reinterpret_cast<WPARAM>(small_), TRUE);
        SendMessageW(control(kConnection), WM_SETFONT, reinterpret_cast<WPARAM>(small_), TRUE);
        SendMessageW(control(kCss), WM_SETFONT, reinterpret_cast<WPARAM>(code_), TRUE);
        for (const auto font:old) if (font) DeleteObject(font);
    }
    // Preserve the native text control, caret, IME, clipboard and accessibility.
    // Only its non-client padding and outline follow the settings palette.
    static LRESULT CALLBACK editFrame(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
        const auto& app=*reinterpret_cast<App*>(data);
        if (msg==WM_NCCALCSIZE) {
            auto& r=wp ? reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0] : *reinterpret_cast<RECT*>(lp);
            const int x=std::clamp<int>((r.right-r.left)/4,0,app.scale(11));
            const int y=std::max(0,(int(r.bottom-r.top)-app.scale(20))/2);
            InflateRect(&r,-x,-y);
            return 0;
        }
        if (msg==WM_NCPAINT) {
            RECT outer{},client{};
            if (!GetWindowRect(window,&outer) || !GetClientRect(window,&client)) return 0;
            MapWindowPoints(window,nullptr,reinterpret_cast<POINT*>(&client),2);
            OffsetRect(&client,-outer.left,-outer.top);
            OffsetRect(&outer,-outer.left,-outer.top);
            if (HDC dc=GetWindowDC(window)) {
                const auto& colors=app.palette_;
                const auto key=GetDlgCtrlID(window);
                const bool card=key>=kOptionText && key<kOptionText+3;
                ExcludeClipRect(dc,client.left,client.top,client.right,client.bottom);
                fillRect(dc,outer,card ? colors.card : colors.background);
                roundedRect(dc,outer,colors.control,GetFocus()==window ? colors.accent : colors.border,app.scale(12));
                ReleaseDC(window,dc);
            }
            return 0;
        }
        if (msg==WM_NCHITTEST) return HTCLIENT;
        if (msg==WM_NCDESTROY) RemoveWindowSubclass(window,editFrame,id);
        const auto result=DefSubclassProc(window,msg,wp,lp);
        if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS)
            RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME);
        return result;
    }
    HWND add(const wchar_t* type, const wchar_t* label, DWORD style, int id, DWORD extra = 0) {
        HWND child = CreateWindowExW(extra, type, label, WS_CHILD | WS_TABSTOP | style, 0, 0, 0, 0,
            hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        if (!child) throw std::runtime_error("Cannot create a native desktop control.");
        controls_.push_back(child);
        SetWindowTheme(child, L"DarkMode_Explorer", nullptr);
        if (!_wcsicmp(type,L"EDIT") && !(style&ES_MULTILINE))
            SetWindowSubclass(child,editFrame,1,reinterpret_cast<DWORD_PTR>(this));
        return child;
    }
    void button(const wchar_t* label, int id) { add(L"BUTTON", label, BS_OWNERDRAW, id); }
    void slider(const wchar_t* label, int id, int maximum) {
        HWND child = add(TRACKBAR_CLASSW, label, TBS_HORZ | TBS_NOTICKS, id);
        SendMessageW(child, TBM_SETRANGE, TRUE, MAKELPARAM(0, maximum));
        SendMessageW(child, TBM_SETPAGESIZE, 0, maximum == 200 ? 10 : 5);
    }
    void createControls() {
        updating_ = true;
        backgroundBrush_ = CreateSolidBrush(palette_.background); controlBrush_ = CreateSolidBrush(palette_.control); cardBrush_ = CreateSolidBrush(palette_.card);
        for (int page:kNavigationOrder) button(kPageNames[page],kNavFirst+page);
        add(L"EDIT", L"", ES_AUTOHSCROLL, kThemeName, WS_EX_CLIENTEDGE);
        SendMessageW(control(kThemeName), EM_SETLIMITTEXT, 80, 0);
        button(L"Ember", kPresetFirst); button(L"Midnight", kPresetFirst + 1); button(L"Moss", kPresetFirst + 2);
        for (unsigned i = 0; i < kColorNames.size(); ++i) button(kColorNames[i], kColorFirst + static_cast<int>(i));
        button(L"Restore colors",kRestoreColors);
        slider(L"Corner scale", kRadius, 200); slider(L"Background opacity", kOpacity, 100); slider(L"Panel opacity", kPanelOpacity, 100);
        button(L"Fill", kFill); button(L"Fit", kFit);
        slider(L"Zoom", kZoom, 400);
        SendMessageW(control(kZoom), TBM_SETRANGEMIN, TRUE, 100);
        button(L"Reset crop", kResetFrame);
        button(L"Choose image...", kChooseImage); button(L"Remove", kRemoveImage);
        button(L"Paste image", kPasteImage); button(L"Undo", kUndoImage);
        button(L"Save and apply", kSave); button(L"Export theme", kExport);
        button(L"Find   Ctrl+K",kFind);
        button(L"Data folder", kOpenFiles); button(L"View plugin platform", kOpenPlan);
        button(L"Find again", kScan); button(L"Advanced", kAdvancedClient); button(L"Browse...", kBrowseClient);
        add(L"LISTBOX", L"Installed Discord clients", LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_HSCROLL, kClientList, WS_EX_CLIENTEDGE);
        add(L"EDIT", L"", ES_AUTOHSCROLL | ES_READONLY, kClientPath, WS_EX_CLIENTEDGE);
        SetWindowTextW(control(kClientPath), selectedClient_.c_str());
        button(L"Check files", kDryRun); button(L"Connect Phoenix", kLaunch);
        button(L"Open Discord normally", kNormal);
        button(L"Open Discord's guide",kPhoenixGuide);
        add(L"STATIC",L"In Discord, open User Settings. Search for Phoenix and choose Switch to Phoenix.\r\n"
            L"After Discord restarts, choose Find again.",SS_LEFT | SS_NOPREFIX,kSetupHint);
        add(L"BUTTON", L"Check for updates automatically", BS_AUTOCHECKBOX, kAutomaticUpdates);
        button(L"Check now", kCheckUpdates); button(L"Restart to update", kApplyUpdate);
        HWND updateStatus = add(L"STATIC", updateMessage_.c_str(), SS_LEFT | SS_NOPREFIX, kUpdateStatus);
        SetWindowLongPtrW(updateStatus, GWL_STYLE, GetWindowLongPtrW(updateStatus, GWL_STYLE) & ~WS_TABSTOP);
        const auto search = add(L"EDIT", L"", ES_AUTOHSCROLL, kPluginSearch, WS_EX_CLIENTEDGE);
        SendMessageW(search, EM_SETLIMITTEXT, 128, 0);
        SendMessageW(search, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search plugins or authors"));
        add(L"COMBOBOX",L"Compatibility",CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED | WS_VSCROLL,kCatalogFilter);
        button(L"Browse Vencord",kPluginBrowse);
        button(L"Add plugin...", kPluginAdd);
        button(L"Open folder", kPluginFolder);
        button(L"Import folder",kImportFolder);
        button(L"Add selected", kArchiveAdd);
        button(L"Cancel", kArchiveBack);
        button(L"View log", kPluginLog);
        button(L"Reload", kPluginReload);
        button(L"Resume plugins", kResumePlugins);
        button(L"Remove", kPluginRemove);
        button(L"Undo remove", kPluginUndo);
        button(L"Details",kPluginInfo);
        add(L"LISTBOX", L"Installed plugins", LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT | WS_VSCROLL, kPluginList);
        button(L"Enable / Disable", kPluginToggle);
        button(L"Settings", kPluginSettings);
        button(L"Commands",kPluginCommands);
        add(L"COMBOBOX", L"Music source", CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED | WS_VSCROLL, kMusicSource);
        button(L"Focus controls", kPluginFocus);
        button(L"Sync panels...", kSyncPanels);
        button(L"Review request...", kReviewPlugin);
        button(L"Back to plugins", kOptionsBack);
        add(L"COMBOBOX",L"Phoenix shortcut",CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED | WS_VSCROLL,kPluginShortcut);
        button(L"Allow in Phoenix",kGrantShortcut);
        button(L"Open in Phoenix", kOptionsOpen);
        button(L"Previous", kOptionsPrev);
        button(L"Next", kOptionsNext);
        button(L"Refresh", kLogRefresh);
        add(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL, kLogText, WS_EX_CLIENTEDGE);
        SendMessageW(control(kLogText), EM_SETLIMITTEXT, 65536, 0);
        for (int i = 0; i < 3; ++i) {
            button(L"", kOptionAction+i);
            add(L"EDIT", L"", ES_AUTOHSCROLL, kOptionText+i, WS_EX_CLIENTEDGE);
            add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, kOptionChoice+i);
        }
        SendMessageW(control(kAutomaticUpdates), BM_SETCHECK, BST_CHECKED, 0);
        HWND status = add(L"STATIC", message_.c_str(), SS_LEFT | SS_NOPREFIX, kMessage);
        HWND connection = add(L"STATIC", L"Not connected", SS_RIGHT | SS_NOPREFIX, kConnection);
        SetWindowLongPtrW(status, GWL_STYLE, GetWindowLongPtrW(status, GWL_STYLE) & ~WS_TABSTOP);
        SetWindowLongPtrW(connection, GWL_STYLE, GetWindowLongPtrW(connection, GWL_STYLE) & ~WS_TABSTOP);
        add(L"EDIT", L"", ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL, kCss, WS_EX_CLIENTEDGE);
        SendMessageW(control(kCss), EM_SETLIMITTEXT, bp::theme_source::maxEditorBytes, 0);
        SetWindowTextW(control(kCss), bp::wide(theme_.quickCss).c_str());
        button(L"Add theme...",kLayerAdd);
        const auto url=add(L"EDIT",L"",ES_AUTOHSCROLL,kLayerUrl,WS_EX_CLIENTEDGE);
        SendMessageW(url,EM_SETLIMITTEXT,2049,0);
        SendMessageW(url,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Paste an HTTPS theme link"));
        button(L"Add link",kLayerLink);
        add(L"LISTBOX",L"Installed themes in CSS order",LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED |
            LBS_NOINTEGRALHEIGHT | WS_VSCROLL,kLayerList,WS_EX_CLIENTEDGE);
        button(L"Enable",kLayerToggle);
        button(L"Move up",kLayerUp);
        button(L"Move down",kLayerDown);
        button(L"Remove",kLayerRemove);
        button(L"Undo",kLayerUndo);
        refreshThemes(0);
        button(L"Details",kReport);
        button(L"Compare modes",kCompareModes);
        add(L"LISTBOX",L"Theme sources",LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED |
            LBS_NOINTEGRALHEIGHT | WS_VSCROLL,kReportList,WS_EX_CLIENTEDGE);
        button(L"Go to line",kReportGo);
        add(L"EDIT",L"",ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,kReportInfo,WS_EX_CLIENTEDGE);
        button(L"Import CSS...", kImportCss);
        button(L"Load linked CSS...", kLinkedCss);
        button(L"Clear CSS", kClearCss);
        button(L"Disable Quick CSS",kToggleCss);
        button(L"Watch file...",kWatchCss);
        button(L"Use background...", kWallpaper);
        add(L"COMBOBOX",L"",CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED | WS_VSCROLL,kCssMode);
        for (auto mode:kCssModes) {
            std::wstring name(mode);
            name[0]=static_cast<wchar_t>(std::towupper(name[0]));
            const auto label=L"Mode  ·  "+name;
            SendMessageW(control(kCssMode),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        refreshFonts(); syncControls(); DragAcceptFiles(hwnd_, TRUE);
        showCssSummary();
    }
    void syncFrame() {
        SendMessageW(control(kZoom), TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(theme_.framing.zoom * 100)));
        InvalidateRect(control(kFill), nullptr, FALSE);
        InvalidateRect(control(kFit), nullptr, FALSE);
    }
    void syncControls() {
        syncFrame();
        updating_ = true;
        SetWindowTextW(control(kThemeName), theme_.name.c_str());
        const auto mode=std::find(kCssModes.begin(),kCssModes.end(),theme_.cssMode);
        SendMessageW(control(kCssMode),CB_SETCURSEL,static_cast<WPARAM>(mode-kCssModes.begin()),0);
        SendMessageW(control(kRadius), TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(theme_.radiusScale * 100)));
        SendMessageW(control(kOpacity), TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(theme_.wallpaperOpacity * 100)));
        SendMessageW(control(kPanelOpacity), TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(theme_.panelOpacity * 100)));
        updating_ = false; invalidate();
    }
    bool needsPhoenixSetup() const {
        return scanned_ && selectedClient_.empty() && !quitWait_.pending();
    }
    void layoutClientActions(int left,int content) {
        const bool visible=page_==3;
        const bool missing=needsPhoenixSetup();
        const bool restoreFocus=visible &&
            ((missing && (GetFocus()==control(kLaunch) || GetFocus()==control(kNormal) ||
                GetFocus()==control(kAdvancedClient) || GetFocus()==control(kDryRun))) ||
             (!missing && (GetFocus()==control(kPhoenixGuide) ||
                (!advancedClient_ && GetFocus()==control(kBrowseClient)))));
        move(kLaunch,left+20,232,178,40); show(kLaunch,visible && !missing);
        move(kNormal,left+210,232,205,40); show(kNormal,visible && !missing);
        if (missing) move(kScan,left+20,232,150,40);
        else move(kScan,left+content-130,311,130,34);
        show(kScan,visible);
        move(kPhoenixGuide,left+182,232,194,40);
        move(kSetupHint,left+20,175,content-40,48);
        show(kPhoenixGuide,visible && missing);
        show(kSetupHint,visible && missing);
        const bool details=visible && advancedClient_ && !missing;
        move(kAdvancedClient,left+content-156,232,136,40); show(kAdvancedClient,visible && !missing);
        move(kClientList,left,350,content,102); show(kClientList,details);
        move(kClientPath,left,493,content-124,34); show(kClientPath,details);
        if (missing) move(kBrowseClient,left+content-156,232,136,40);
        else move(kBrowseClient,left+content-112,493,112,34);
        show(kBrowseClient,visible && (missing || details));
        move(kDryRun,left,548,146,38); show(kDryRun,details);
        if (restoreFocus && IsWindowEnabled(control(kScan))) SetFocus(control(kScan));
    }
    void layout() {
        if (adjustingScroll_) return;
        RECT client{}; GetClientRect(hwnd_, &client);
        sizeSettings(client);
        width_ = MulDiv(client.right, 96, static_cast<int>(dpi_));
        height_ = MulDiv(client.bottom, 96, static_cast<int>(dpi_));
        const int left = pageLeft(), content = pageWidth();
        if (finding_) { layoutFinder(); return; }
        if (options_.settings) arrangeTabs();
        else {
            int navTop=111;
            for (int page:kNavigationOrder) {
                move(kNavFirst+page,16,navTop,168,40);
                show(kNavFirst+page,true);
                navTop+=49;
            }
            move(kFind,16,height_-106,168,34); show(kFind,true);
            move(kOpenFiles, 16, height_ - 62, 168, 34); show(kOpenFiles, true);
        }
        const int statusWidth=page_==5 && !report_ ? std::clamp(content-480,120,198) : 198;
        move(kConnection, width_ - 32 - statusWidth, options_.settings ? 52 : 41, statusWidth, 22); show(kConnection, page_!=kDiscover && page_!=4 && !importReview_);
        move(kMessage, left, height_ - 65, std::max(250, content - 312), 48); show(kMessage, true);
        move(kExport, width_ - 304, height_ - 60, 122, 36); show(kExport, page_ < 2);
        const bool themes=page_==kThemes;
        move(kSave, width_ - 170, height_ - 60, 138, 36); show(kSave, page_ < 2 || page_ == 5 || themes);
        move(kLayerAdd,left,120,132,36);
        move(kLayerUrl,left+142,121,content-425,34);
        move(kLayerLink,left+content-273,120,96,36);
        move(kLayerList,left,173,content,height_-465);
        move(kLayerToggle,left,height_-279,114,36);
        move(kLayerUp,left+124,height_-279,98,36);
        move(kLayerDown,left+232,height_-279,116,36);
        move(kLayerRemove,left+content-190,height_-279,100,36);
        move(kLayerUndo,left+content-80,height_-279,80,36);
        for (int id=kLayerAdd;id<=kLayerUndo;++id) show(id,themes && (id!=kLayerList || !theme_.layers.empty()));
        move(kImportCss, left, 120, 144, 36); show(kImportCss, page_ == 5);
        if (themes) move(kLinkedCss,left+content-(hasWallpaper_ ? 356 : 172),height_-226,172,36);
        else move(kLinkedCss,left+154,120,166,36);
        show(kLinkedCss,page_==5 || (themes && (themeLinks_ || loadingLinks_)));
        move(kToggleCss,left+156,options_.settings ? 43 : 33,160,34); show(kToggleCss,page_==5 && !report_);
        move(kWatchCss,left+326,options_.settings ? 43 : 33,144,34); show(kWatchCss,page_==5 && !report_ && !importReview_);
        move(kClearCss, left + 330, 120, 106, 36); show(kClearCss, page_ == 5);
        move(kCssMode, left + content - 166, 121, 166, 210); show(kCssMode, page_ == 5 || themes);
        move(kWallpaper, left + content - 174, themes ? height_-226 : height_ - 131, 174, 36);
        show(kWallpaper,(page_==5 || themes) && hasWallpaper_);
        move(kCss, left, 176, content, height_ - 364); show(kCss, page_ == 5);
        move(kThemeName, left, 128, 246, 34); show(kThemeName, page_ == 0);
        const int presetLeft = left + 274, presetWidth = std::max(90, (content - 274 - 16) / 3);
        for (int i = 0; i < 3; ++i) { move(kPresetFirst + i, presetLeft + i * (presetWidth + 8), 128, presetWidth, 34); show(kPresetFirst + i, page_ == 0); }
        const int colorWidth = (content - 40 - 36) / 4;
        for (int i = 0; i < 8; ++i) { move(kColorFirst + i, left + 20 + (i % 4) * (colorWidth + 12), 230 + (i / 4) * 82, colorWidth, 66); show(kColorFirst + i, page_ == 0); }
        move(kRestoreColors,left+content-156,192,136,31);
        show(kRestoreColors,page_==0 && theme_.overrideMask());
        move(kRadius, left + 16, 487, content - 110, 34); show(kRadius, page_ == 0);
        move(kFill, left, 376, 65, 34); show(kFill, page_ == 1);
        move(kFit, left + 72, 376, 65, 34); show(kFit, page_ == 1);
        move(kZoom, left + 214, 378, content - 405, 30); show(kZoom, page_ == 1);
        move(kResetFrame, left + content - 112, 376, 112, 34); show(kResetFrame, page_ == 1);
        move(kChooseImage, left, 428, 154, 36); show(kChooseImage, page_ == 1);
        move(kPasteImage, left + 166, 428, 130, 36); show(kPasteImage, page_ == 1);
        move(kRemoveImage, left + 308, 428, 102, 36); show(kRemoveImage, page_ == 1);
        move(kUndoImage, left + content - 92, 428, 92, 36); show(kUndoImage, page_ == 1);
        move(kOpacity, left + 8, 507, content - 108, 30); show(kOpacity, page_ == 1);
        move(kPanelOpacity, left + 8, 574, content - 108, 30); show(kPanelOpacity, page_ == 1);
        move(kOpenPlan, left, 461, 146, 36); show(kOpenPlan, false);
        layoutClientActions(left,content);
        move(kAutomaticUpdates, left + 20, 197, content - 40, 30); show(kAutomaticUpdates, page_ == 4);
        move(kCheckUpdates, left + 20, 254, 126, 38); show(kCheckUpdates, page_ == 4);
        move(kApplyUpdate, left + 20, 470, 170, 38); show(kApplyUpdate, page_ == 4);
        move(kUpdateStatus, left + 20, 362, content - 40, 78); show(kUpdateStatus, page_ == 4);
        move(kSyncPanels, left+content-154, 71, 154, 34);
        const bool plugins = page_ == 2 && optionsId_.empty() && !importReview_;
        const bool listing = plugins && !archive_;
        const bool catalog=plugins && !catalog_.empty();
        move(kPluginSearch, left, 122, archive_ ? content-(catalog?218:0) : content-424, 36);
        show(kPluginSearch,plugins);
        move(kCatalogFilter,left+content-208,122,208,284);
        show(kCatalogFilter,catalog);
        move(kArchiveAdd, left, 490, 146, 38); show(kArchiveAdd, plugins && archive_);
        move(kArchiveBack, left + 158, 490, 104, 38); show(kArchiveBack, plugins && archive_);
        move(kPluginBrowse,left+content-414,122,158,36); show(kPluginBrowse,listing);
        move(kPluginAdd,left+content-246,122,120,36); show(kPluginAdd,listing);
        move(kPluginFolder,left+content-116,122,116,36); show(kPluginFolder,listing);
        move(kPluginList,left,174,content,listing ? 252 : 294); show(kPluginList,plugins);
        move(kPluginInfo,left+content-108,437,108,36); show(kPluginInfo,listing);
        move(kPluginToggle, left, 490, 94, 38); show(kPluginToggle, listing);
        const bool paused=recovery_.paused();
        move(kResumePlugins,left+102,490,158,38); show(kResumePlugins,listing && paused);
        move(kPluginSettings,left+102,490,92,38); show(kPluginSettings,listing && !paused);
        move(kPluginLog,left+202,490,90,38); show(kPluginLog,listing && !paused);
        move(kPluginReload,left+300,490,82,38); show(kPluginReload,listing && !paused);
        const int removeAt=left+(paused ? 268 : 390);
        move(kPluginRemove,removeAt,490,88,38); show(kPluginRemove,listing);
        move(kPluginUndo,removeAt+96,490,114,38); show(kPluginUndo,listing);
        move(kMusicSource, left + 106, 536, content - 274, 222);
        move(kPluginFocus, left + content - 154, 536, 154, 34);
        move(kReviewPlugin,left,574,158,31);
        layoutOptions(left, content);
        layoutCommands(left,content);
        move(kImportFolder,width_-304,height_-60,122,36);
        show(kImportFolder,listing);
        // Hide the outgoing controls before showing the next page.
        if (importReview_) layoutStore(left,content);
        layoutImport(left,content);
        if (!importReview_) layoutStore(left,content);
        if (report_ && !themes && page_!=5) closeReport();
        move(kReport,width_-304,height_-60,122,36);
        SetWindowTextW(control(kReport),report_ ? L"Back" : L"Details");
        show(kReport,themes || page_==5);
        move(kReportList,left,120,content,height_-376);
        if (report_) fitReportRows();
        move(kReportInfo,left,height_-207,content,114);
        move(kCompareModes,left+content-312,height_-249,160,34);
        show(kCompareModes,report_.has_value());
        if (report_) SetWindowTextW(control(kCompareModes),report_->comparing ? L"Theme details" : L"Compare modes");
        move(kReportGo,left+content-142,height_-249,142,34);
        show(kReportList,report_.has_value());
        show(kReportInfo,report_.has_value());
        const auto source=reportSelection();
        show(kReportGo,source && *source->action());
        if (report_) {
            for (int id=kLayerAdd;id<=kLayerUndo;++id) show(id,false);
            for (int id:{kCss,kCssMode,kImportCss,kLinkedCss,kClearCss,kWallpaper}) show(id,false);
        }
        refreshEnabled(); invalidate();
    }
    void refreshMusic(const bp::PluginInfo* plugin) {
        const auto picker = control(kMusicSource);
        if (!plugin || !plugin->running || plugin->runtime != L"js" || !(plugin->capabilities & BPH_CAP_MEDIA_READ)) {
            if (!musicOwner_.empty()) {
                musicOwner_.clear();
                musicChoices_.clear();
                SendMessageW(picker, CB_RESETCONTENT, 0, 0);
                show(kMusicSource, false);
                invalidate();
            }
            return;
        }
        if (musicOwner_ == plugin->id && SendMessageW(picker, CB_GETDROPPEDSTATE, 0, 0)) return;
        auto state = plugins_.musicSources(plugin->id);
        if (!musicDirty_ && musicOwner_ == plugin->id && state == musicSources_) return;
        musicDirty_ = false;
        musicOwner_ = plugin->id;
        musicSources_ = std::move(state);
        musicChoices_ = {L""};
        musicChoices_.insert(musicChoices_.end(), musicSources_.available.begin(), musicSources_.available.end());
        const auto& selected = musicSources_.selected;
        if (std::find(musicChoices_.begin(), musicChoices_.end(), selected) == musicChoices_.end())
            musicChoices_.push_back(selected);
        SendMessageW(picker, CB_RESETCONTENT, 0, 0);
        size_t active = 0;
        for (size_t i = 0; i < musicChoices_.size(); ++i) {
            const auto& source = musicChoices_[i];
            std::wstring label = source.empty() ? L"Spotify (automatic)" : source;
            if (source == selected) {
                active = i;
                label += musicSources_.connected ? L"  ·  Connected" : L"  ·  Waiting for playback";
            }
            SendMessageW(picker, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(picker, CB_SETCURSEL, active, 0);
        show(kMusicSource, true);
        invalidate();
    }
    bool needsPanelSync() const {
        return page_==2 && !importReview_ && !archive_ && catalog_.empty() && optionsId_.empty() && !commandScreen_ &&
            !pluginClient_.ambiguous && pluginClient_.target.handle &&
            (pluginVisuals_==bp::VisualState::separate || pluginVisuals_==bp::VisualState::mixed);
    }
    void refreshPanelSync() {
        const auto buttonWindow=control(kSyncPanels);
        const bool offer=needsPanelSync();
        if (offer==((GetWindowLongPtrW(buttonWindow,GWL_STYLE)&WS_VISIBLE)!=0)) return;
        if (!offer && GetFocus()==buttonWindow)
            SetFocus(control(page_==2 && optionsId_.empty() ? kPluginList : kNavFirst+static_cast<int>(page_)));
        show(kSyncPanels,offer);
        invalidate();
    }
    void refreshPanelAction() {
        refreshPanelSync();
        const auto* plugin = !importReview_ && page_==2 && optionsId_.empty() ? selectedPlugin() : nullptr;
        refreshMusic(plugin);
        const LONG commandRevision=plugin && !archive_ && plugin->running ? plugins_.commandRevision(plugin->id) : 0;
        const bool commands=commandRevision!=0;
        const bool draft=commandRevision<0 && !options_.noPluginWindows;
        if (draft!=draftAction_) {
            draftAction_=draft;
            SetWindowTextW(control(kPluginCommands),draft?L"Open draft":L"Commands");
        }
        if (commands!=((GetWindowLongPtrW(control(kPluginCommands),GWL_STYLE)&WS_VISIBLE)!=0)) {
            show(kPluginCommands,commands);
            invalidate();
        }
        const bool review=plugin && !archive_ && plugin->running && plugins_.hasRequest(plugin->id);
        if (review!=((GetWindowLongPtrW(control(kReviewPlugin),GWL_STYLE)&WS_VISIBLE)!=0)) {
            show(kReviewPlugin,review);
            invalidate();
        }
        const bool available = plugin && plugin->running && plugins_.keyboardPanel(plugin->id);
        const HWND buttonWindow=control(kPluginFocus);
        if (available != ((GetWindowLongPtrW(buttonWindow,GWL_STYLE)&WS_VISIBLE)!=0)) {
            show(kPluginFocus,available);
            invalidate();
        }
    }
    bool pluginListInteractive() const {
        return !closeAfterThemes_ && !closeAfterSwitch_ && (!busy_ || durableLayers_ || plugins_.switching());
    }
#include "shortcut_window.inc"
#include "selection_window.inc"
#include "settings_window.inc"
#include "find_settings.inc"
#include "install_session.inc"
#include "css_watch_window.inc"
    void sendPluginShortcut(const std::wstring& id,WORD key,LONG ticket=0) {
        // Existing workers still see the old registry until the save finishes.
        // Keep keys local to the focused plugin during this short interval.
        if (plugins_.switching()) {
            if (queuedSwitchKeys_.size()>=bp::addon::ShortcutQueue::capacity) {
                setMessage(L"Please wait for the plugin change to finish.",true);
                return;
            }
            queuedSwitchKeys_.emplace_back(id,key);
            setMessage(L"Shortcut queued until the plugin change is saved.");
            return;
        }
        if (!plugins_.shortcut(id,key,ticket)) {
            if (ticket) cancelShortcutRequest();
            setMessage(L"Please try that shortcut again.",true);
            return;
        }
        shortcutUntil_=GetTickCount64()+750;
        SetTimer(hwnd_,kShortcutTimer,USER_TIMER_MINIMUM,nullptr);
    }
    void refreshEnabled() {
        refreshPanelAction();
        // Rewriting an unchanged caption or enabled state triggers native
        // paint and accessibility events, even on a hidden settings page.
        const auto caption=[](HWND button,const wchar_t* value) {
            wchar_t before[96]{};
            if (!GetWindowTextW(button,before,static_cast<int>(std::size(before))) || std::wstring_view(before)!=value)
                SetWindowTextW(button,value);
        };
        for (HWND child : controls_) {
            const int id = GetDlgCtrlID(child);
            const bool permanent = (id >= kNavFirst && id < kNavFirst + static_cast<int>(kPageNames.size())) || id == kOpenFiles || id == kMessage || id == kConnection;
            bool enabled = !busy_ || permanent || (id==kPluginList && pluginListInteractive());
            if (id>=kLayerToggle && id<=kLayerUndo) {
                const auto* row=selectedTheme();
                if (id==kLayerUndo) enabled=enabled && undoThemes_.has_value();
                else {
                    enabled=enabled && row;
                    if (id==kLayerToggle) caption(child,row && row->enabled ? L"Disable" : L"Enable");
                    if (id==kLayerUp) enabled=enabled && currentTheme_>0;
                    if (id==kLayerDown) enabled=enabled && currentTheme_+1<theme_.layers.size();
                }
            }
            if (id==kWatchCss)
                caption(child,cssWatch_.active() ? L"Stop watching" : L"Watch file...");
            if (id==kToggleCss)
                caption(child,theme_.useQuickCss ? L"Disable Quick CSS" : L"Enable Quick CSS");
            if (id==kWallpaper) {
                if (loadingWallpaper_) enabled=!cancelLinks_.load();
                caption(child,loadingWallpaper_ ? L"Cancel download" : L"Use background...");
            }
            if (id==kLinkedCss) {
                if (loadingLinks_) enabled=!cancelLinks_.load();
                if (page_==kThemes) show(kLinkedCss,!report_ && (loadingLinks_ || themeLinks_));
                const auto* layer=page_==kThemes ? selectedTheme() : nullptr;
                caption(child,loadingLinks_ ? L"Cancel download" :
                    layer && layer->source->snapshot ? L"Refresh styles..." : L"Load linked CSS...");
            }
            if (id >= kZoom && id <= kResetFrame && !preview_) enabled = false;
            if (id == kRemoveImage && theme_.wallpaperAsset.empty()) enabled = false;
            if (id == kUndoImage && !undoAsset_) enabled = false;
            if ((id == kDryRun || id == kLaunch || id == kNormal) && selectedClient_.empty()) enabled = false;
            if (id==kLaunch) {
                caption(child,quitWait_.pending() ? L"Cancel" :
                    !canWaitForClient() ? L"Connect Phoenix" : native_.online ? L"Reconnect on quit" : L"Connect after quit");
                if (!quitWait_.pending() && pluginClient_.ambiguous) enabled=false;
            }
            if (quitWait_.pending() && id>=kScan && id<=kNormal && id!=kLaunch) enabled=false;
            if (id == kAutomaticUpdates || id == kCheckUpdates) enabled = !updateBusy_ && updatesLoaded_;
            if (id == kApplyUpdate) enabled = !updateBusy_ && !busy_ && updatesLoaded_ && pendingUpdate_.has_value() && !dirty_;
            if (id == kUpdateStatus) enabled = true;
            if (id==kStoreBrowse || id==kStoreRefresh) {
                const bool cancel=loadingStore_ && (storeOpen_==(id==kStoreRefresh));
                if (cancel) enabled=!cancelLinks_.load();
                caption(child,cancel ? L"Cancel" : id==kStoreBrowse ? L"Browse BetterDiscord" : L"Refresh");
            }
            if (id==kStoreBackup) {
                if (matchingBackup_) enabled=!cancelLinks_.load();
                caption(child,matchingBackup_ ? L"Cancel" : L"From backup…");
            }
            if (id==kStoreReview) enabled=enabled && storeSelection();
            if (id==kStoreLocalReview) enabled=enabled && !libraries_.sources.empty();
            if (id==kPluginBrowse) {
                if (browsing_) enabled=!cancelLinks_.load();
                caption(child,browsing_ ? L"Cancel" : L"Browse Vencord");
            }
            if (id==kFind) enabled=canFind();
            if (id==kFindOpen) enabled=canFind() && !results_.empty();
            if (id==kFindBack) enabled=true;
            if (id==kFindConfigure) enabled=finding_ && canFind() && canEditFoundPlugin();
            if (id==kImportCommit) enabled=enabled && importSelection_.size() && importError_.empty();
            if (id==kImportNone) enabled=enabled && importSelection_.size();
            if (id==kImportSource) {
                if (gettingModules_) enabled=!cancelLinks_.load();
                caption(child,gettingModules_ ? L"Cancel download" : L"Get Vencord files");
            }
            if (installingAddons_ && id>=kNavFirst && id<kNavFirst+static_cast<int>(kPageNames.size())) enabled=false;
            if (id == kArchiveAdd) enabled = enabled && archive_ && SendMessageW(control(kPluginList), LB_GETCURSEL, 0, 0) != LB_ERR;
            if (id == kPluginLog) {
                const auto* plugin = selectedPlugin();
                enabled = enabled && plugin && plugin->running && plugin->runtime == L"js";
            }
            if (id>=kCommandSearch && id<=kCommandRun) {
                if (id!=kCommandSearch || !commandScreen_ || commandScreen_->pending!=bp::commands::Request::select)
                    enabled=enabled && !optionsDeadline_;
                if (id==kCommandRun)
                    enabled=enabled && commandScreen_ && commandScreen_->revision && commandScreen_->reason.empty();
            }
            if (id==kPluginInfo) enabled=enabled && selectedPlugin();
            if (id==kGrantShortcut && shortcutEditor_) {
                const auto key=selectedShortcut();
                const bool remove=ownsShortcut(key);
                enabled=enabled && key && (remove || receivesShortcuts(shortcutOwner())) && !plugins_.switching();
                caption(child,remove ? L"Remove shortcut" : L"Allow in Phoenix");
            }
            if (id == kPluginSettings) {
                const auto* plugin = selectedPlugin();
                const bool configure=plugin && plugin->canConfigure() && !options_.noPluginWindows;
                enabled = enabled && canEditPlugin(plugin);
                caption(child, configure ? L"Configure" : L"Settings");
            }
            if (id >= kOptionAction && id < kOptionChoice+3) {
                const auto* row = option((id-kOptionAction)%3);
                enabled = enabled && row && !row->disabled && !optionsDeadline_ && !dialogDeadline_;
            }
            if (id >= kOptionsBack && id <= kLogRefresh) enabled = enabled && !optionsDeadline_ && !dialogDeadline_;
            if (id==kOptionsOpen) {
                enabled=preparingOptions_ ? !cancelLinks_.load() : enabled && !optionsDeadline_ && !dialogDeadline_;
                caption(child,preparingOptions_ ? L"Cancel" : configuration_ ? L"Open editor" : L"Open in Phoenix");
            }
            if (id == kPluginUndo) enabled = enabled && !removedScript_.empty();
            if (id == kPluginToggle || id == kPluginReload || id == kPluginRemove) {
                const auto* plugin = selectedPlugin();
                enabled = enabled && plugin && plugin->available && (id != kPluginReload || plugin->enabled);
                if (id == kPluginRemove) enabled = enabled && plugin && plugin->removable();
                if (id == kPluginToggle) caption(child, plugins_.switching() ? L"Saving..." :
                    plugin && plugin->enabled ? L"Disable" : L"Enable");
            }
            if (recovery_.paused()) {
                if (id==kPluginSettings || id==kPluginReload) enabled=false;
                if (id==kPluginToggle) {
                    const auto* item=selectedPlugin();
                    enabled=enabled && item && item->enabled;
                }
            } else if (id==kResumePlugins) enabled=false;
            if (updateRestarting_ && !permanent && id != kUpdateStatus) enabled = false;
            if ((IsWindowEnabled(child)!=FALSE)!=enabled) EnableWindow(child, enabled);
        }
    }
    void setMessage(std::wstring message, bool error = false) {
        message_ = std::move(message); messageError_ = error;
        SetWindowTextW(control(kMessage), message_.c_str()); invalidate();
    }
    void changed() {
        const bool watched=cssWatch_.active();
        if (watched) stopCssWatch();
        dirty_=true;
        refreshEnabled();
        setMessage(watched ? L"Watching stopped. Save and apply to keep your edits." :
            L"Unsaved changes. Choose Save and apply when ready.");
    }
    std::wstring nativeFeedbackKey() const {
        return native_.phase + L"|" + bp::wide(native_.reportedRevision) + (native_.online ? L"|online" : L"|offline") + (native_.presented ? L"|presented" : L"|pending");
    }
    void refreshSavedPanels() {
        if (!refreshUntil_ || GetTickCount64() > refreshUntil_ || pendingRevision_.empty()) return;
        for (const auto& client : clients_) {
            if (!bp::refresh::eligible(native_.online, native_.phase, pendingRevision_,
                                      native_.requestedRevision, native_.reportedRevision, client.version) ||
                !bp::refresh::matches(native_.pid, native_.processCreationTime, client.executable.native())) continue;
            refreshUntil_ = 0;
            const auto window = findClientWindowForPid(native_.pid);
            if (!window || refreshing_.exchange(true)) return;
            if (refreshThread_.joinable()) refreshThread_.join();
            try {
                refreshThread_ = std::thread([this, window, pid = native_.pid] {
                    const bool refreshed = bp::refresh::redraw(window, pid);
                    if (!closing_) PostMessageW(hwnd_, kRefreshResult, refreshed, 0);
                    refreshing_ = false;
                });
            } catch (...) {
                refreshing_ = false;
                setMessage(L"Saved. Resize Phoenix to refresh the colors.");
            }
            return;
        }
    }
    void updatePreviewAspect() {
        if (page_ != 1 || dragStart_ || !native_.online) return;
        const auto client = findClientWindowForPid(native_.pid);
        RECT bounds{};
        if (!client || IsIconic(client) || !GetClientRect(client, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) return;
        const double ratio = static_cast<double>(bounds.right) / bounds.bottom;
        if (ratio != previewAspect_) { previewAspect_ = ratio; invalidate(); }
    }
    void syncNavigation() {
        const bool enabled=outline_.active() && !options_.noPluginWindows && pluginClient_.target.current();
        if (!enabled) {
            if (navigationInterval_) {
                KillTimer(hwnd_,kNavigationTimer);
                navigationInterval_=0;
                navigation_.reset();
            }
            return;
        }
        try {
            navigation_.update(pluginClient_.target.handle,outline_,hwnd_,kNavigationChanged);
            const auto period=navigation_.interval();
            if (period!=navigationInterval_) {
                if (!SetTimer(hwnd_,kNavigationTimer,period,nullptr))
                    throw std::runtime_error("Could not schedule field styling.");
                navigationInterval_=period;
            }
        } catch (const std::exception&) {
            navigation_.reset();
            KillTimer(hwnd_,kNavigationTimer);
            navigationInterval_=0;
            outline_={};
            setMessage(L"Could not start native edge styles. Reopen Quick CSS to retry.",true);
        }
    }
    void updatePluginWindow(bool allowRescan=false) {
        const auto before=pluginClient_.target.handle;
        const bool ambiguous=pluginClient_.ambiguous;
        // Settings and add-ons use the same validated Phoenix window.
        const bool needed=options_.settings || outline_.active() || plugins_.hasRunning() ||
            ((page_==2 || page_==3) && IsWindowVisible(hwnd_));
        if (scanned_ && needed && !options_.noPluginWindows) {
            pluginClient_=bp::plugin_client::choose(clients_,bp::plugin_client::visible(),manualClient_,native_,options_.channel);
            if (allowRescan && !quitWait_.pending() && pluginClient_.unknownBuild && !busy_ && !updateRestarting_ &&
                GetTickCount64()>=nextInventoryCheck_) {
                // Discord updates change the executable path. Revalidate the
                // installation off the UI thread before workers receive it.
                nextInventoryCheck_=GetTickCount64()+15000;
                startJob(ResultKind::Refresh,nullptr,[this](Result& result){result.clients=model_.inspectClients();});
            }
            const auto& target=pluginClient_.target;
            if (target.handle && manualClient_.empty() && !bp::plugin_client::samePath(selectedClient_,target.executable)) {
                for (size_t n=0;n<clients_.size();++n) {
                    if (!bp::plugin_client::samePath(clients_[n].executable,target.executable)) continue;
                    selectedClient_=clients_[n].executable;
                    SetWindowTextW(control(kClientPath),selectedClient_.c_str());
                    SendMessageW(control(kClientList),LB_SETCURSEL,n,0);
                    break;
                }
            }
        } else pluginClient_={};
        syncNavigation();
        syncShortcuts();
        settingsMonitor_.navigation(hwnd_,kRailChanged,
            plugins_.wantsNavigation() ? pluginClient_.target.current() : nullptr);
        sampleSettings(before!=pluginClient_.target.handle);
        if (before!=pluginClient_.target.handle || ambiguous!=pluginClient_.ambiguous) {
            if (page_==3) refreshEnabled();
            invalidate();
        }
        const auto window=pluginClient_.target.handle;
        const auto visuals=page_==2 && window && IsWindowVisible(window) && !IsIconic(window)
            ? plugins_.visuals(window) : bp::VisualState::none;
        if (visuals!=pluginVisuals_ || before!=window || ambiguous!=pluginClient_.ambiguous) {
            pluginVisuals_=visuals;
            refreshPanelSync();
            invalidate();
        }
        std::wstring state=page_==5 || page_==kThemes ? L"Native theme off" : L"Theme off";
        if (page_==2) {
            if (recovery_.paused()) state=L"Plugins paused";
            else if (options_.noPluginWindows) state=L"Overlays off";
            else if (!scanned_) state=L"Looking for Phoenix";
            else if (pluginClient_.ambiguous) state=L"Choose a client";
            else if (visuals==bp::VisualState::attached) state=L"Attached to Phoenix";
            else if (visuals==bp::VisualState::separate) state=L"Separate windows";
            else if (visuals==bp::VisualState::mixed) state=L"Some windows separate";
            else state=window ? L"Plugins ready" : L"Waiting for Phoenix";
        } else if (page_==3 && quitWait_.pending()) state=L"Waiting for quit";
        else if (native_.online) {
            state=native_.phase==L"error" ? L"Theme unavailable" : L"Connected";
        } else if (page_==3 && pluginClient_.target.handle) state=L"Plugins ready";
        if (connectionText_!=state) {
            connectionText_=state;
            SetWindowTextW(control(kConnection),state.c_str());
        }
    }
    const wchar_t* pluginDescription() const {
        using Reason=bp::desktop::PluginRecovery::Reason;
        if (recovery_.reason()==Reason::interrupted)
            return L"Two starts were interrupted. Disable the problem plugin, then resume.";
        if (recovery_.reason()==Reason::storage)
            return L"Check that the data folder is writable, then try Resume plugins.";
        if (recovery_.paused()) return L"Safe mode. You can disable a plugin before resuming the others.";
        if (options_.noPluginWindows) return L"Plugin windows are off for this session.";
        if (pluginClient_.ambiguous) return L"Several clients are open. Pick one in Client → Advanced.";
        if (pluginVisuals_==bp::VisualState::separate || pluginVisuals_==bp::VisualState::mixed)
            return L"Reconnect to keep panels in step when you move Discord.";
        if (pluginVisuals_==bp::VisualState::attached) return L"Visible plugin panels move with the Phoenix window.";
        if (pluginClient_.target.handle) return L"Enable a plugin to use it in the open Phoenix window.";
        if (!manualClient_.empty()) return L"Open the selected Phoenix version or choose Client → Find again.";
        return L"Open Discord Phoenix to see plugin panels. You can enable plugins now.";
    }
    void updateNativeStatus() {
        const auto oldFeedback = nativeFeedbackKey();
        const auto oldMessage = native_.message;
        try { native_ = model_.nativeStatus(); }
        catch (const std::exception& error) { native_ = {}; native_.message = bp::wide(error.what()); }
        updatePreviewAspect();
        updatePluginWindow(true);
        const bool failed = native_.phase == L"error" || native_.phase == L"failed" || native_.phase == L"rejected";
        const std::wstring feedback = nativeFeedbackKey();
        if (feedback != oldFeedback || oldMessage != native_.message) {
            if (page_ == 3) { refreshEnabled(); invalidate(); }
        }
        if (!pendingRevision_.empty() && !busy_ && feedback != nativeFeedback_) {
            nativeFeedback_ = feedback;
            refreshSavedPanels();
            if (native_.online && native_.reportedRevision == pendingRevision_) {
                if (native_.presented || native_.phase == L"resources-ready") {
                    pendingRevision_.clear();
                    setMessage(dirty_ ? L"Newer changes are still unsaved." : L"Theme loaded. If the old colors remain, resize Phoenix once.");
                }
                else if (failed) { pendingRevision_.clear(); setMessage(native_.message, true); }
                else if (!dirty_) setMessage(L"Saved. Waiting for Phoenix to display the change.");
            } else if (!native_.online && !dirty_) {
                setMessage(canWaitForClient() ?
                    L"Theme saved. In Client, choose Connect after quit, then quit Discord from the tray." :
                    L"Theme saved. Open Client and choose Connect Phoenix.");
            }
        }
    }
    void startJob(ResultKind kind, const wchar_t* message, std::function<void(Result&)> work) {
        if (updateRestarting_) return;
        if (busy_) { setMessage(L"The current operation is finishing. Please try this action again in a moment."); return; }
        if (worker_.joinable()) worker_.join();
        busy_ = true;
        const auto showBusy=[&]{ refreshEnabled(); if (message) setMessage(message); };
        // Save only reads an immutable theme copy. Its disk work can begin
        // while the UI updates. The completion message runs on this thread.
        if (kind!=ResultKind::Save) showBusy();
        const bool discover = kind == ResultKind::Image && !scanned_;
        worker_ = std::thread([this, kind, discover, work = std::move(work)] {
            const HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
            auto result = std::make_unique<Result>(); result->kind = kind;
            if (discover) {
                try { result->clients = model_.inspectClients(); } catch (...) {}
            }
            try { work(*result); }
            catch (const std::exception& error) { result->error = bp::wide(error.what()); }
            catch (...) { result->error = L"The operation failed unexpectedly. The previous theme was kept."; }
            if (SUCCEEDED(initialized)) RoUninitialize();
            if (!closing_.load()) {
                Result* raw = result.release();
                if (!PostMessageW(hwnd_, kWorkerResult, 0, reinterpret_cast<LPARAM>(raw))) delete raw;
            }
        });
        if (kind==ResultKind::Save) showBusy();
    }
    void setPreview(bp::ImageInfo value) {
        auto replacement = std::make_unique<Gdiplus::Image>(value.file.c_str(), FALSE);
        if (replacement->GetLastStatus() != Gdiplus::Ok) throw std::runtime_error("The normalized image could not be displayed. The previous background was kept.");
        preview_ = std::move(replacement); image_ = std::move(value);
    }
    void complete(std::unique_ptr<Result> result) {
        if (worker_.joinable()) worker_.join();
        busy_ = false;
        if (result->kind==ResultKind::PluginSwitch) {
            const bool committed=plugins_.finishSwitch(result->error.empty());
            auto keys=std::move(queuedSwitchKeys_);
            queuedSwitchKeys_.clear();
            refreshPlugins();
            syncPluginColors();
            refreshEnabled();
            if (committed) {
                setMessage(result->message);
                const auto* current=selectedPlugin();
                if (current && current->running && pluginListInteractive() && !updateRestarting_ &&
                    page_==2 && !archive_ && optionsId_.empty() && GetFocus()==control(kPluginList)) {
                    for (const auto& [id,key]:keys)
                        if (current->id==id) sendPluginShortcut(id,key);
                }
            } else setMessage(L"Could not save the plugin change. Your previous settings were restored.",true);
            if (closeAfterSwitch_) {
                closeAfterSwitch_=false;
                PostMessageW(hwnd_,WM_CLOSE,0,0);
            }
            return;
        }
        if (loadingWallpaper_) {
            loadingWallpaper_=false;
            if (cancelLinks_.load()) result->error=L"Download cancelled. Your background is unchanged.";
        }
        if (result->kind==ResultKind::InstallAddons) installingAddons_=false;
        if (result->kind==ResultKind::ReadAddons || result->kind==ResultKind::LocalScan) {
            if (matchingBackup_ || gettingModules_) {
                if (cancelLinks_.load()) readingAddons_=false;
                matchingBackup_=false;
                gettingModules_=false;
            }
            if (!readingAddons_) { setMessage(L"Import cancelled."); refreshEnabled(); return; }
            readingAddons_=false;
        }
        if (result->kind==ResultKind::Configure) {
            if (page_!=2 || optionsId_.empty() || optionsId_!=result->optionsOwner) {
                refreshEnabled();
                return;
            }
            if (!result->error.empty()) { closeOptions(); layout(); }
        }
        if (result->kind==ResultKind::SettingViews) {
            preparingOptions_=false;
            if (cancelLinks_.load() || page_!=2 || optionsId_!=result->optionsOwner) {
                setMessage(L"Cancelled. Your plugin is unchanged.");
                refreshEnabled();
                return;
            }
        }
        if (result->kind==ResultKind::Store || result->kind==ResultKind::StoreFile) {
            loadingStore_=false;
            if (cancelLinks_.load() || page_!=kDiscover) {
                setMessage(L"Cancelled. No add-ons were imported.");
                refreshEnabled();
                return;
            }
        }
        if (result->kind==ResultKind::Repository) {
            browsing_=false;
            if (cancelLinks_.load() || page_!=2) {
                setMessage(L"Cancelled. No plugin was installed.");
                refreshEnabled();
                return;
            }
        }
        if (result->kind==ResultKind::Links) {
            loadingLinks_=false;
            if (cancelLinks_.load()) result->error=L"Download cancelled. Your CSS is unchanged.";
        }
        // A save can succeed before a launch fails. Only a committed
        // revision may change which colors plugins can supply to Phoenix.
        if (!result->revision.empty()) {
            appliedPins_=result->pinnedColors;
            appliedMode_=appearanceMode(result->savedTheme);
            syncPluginColors(nullptr,true);
        }
        if (result->kind == ResultKind::Launch) {
            refreshUntil_ = 0;
            if (startingInstalled_ && !result->error.empty()) {
                const auto message=L"Could not open Phoenix. "+result->error+
                    L"\n\nUse Manage installation from the BetterPhoenix tray icon to check your setup.";
                MessageBoxW(hwnd_,message.c_str(),L"BetterPhoenix",MB_ICONWARNING|MB_OK);
            }
            startingInstalled_=false;
        }
        if (startRequested_ && result->kind==ResultKind::Scan && !result->error.empty()) {
            startRequested_=false;
            tray_.notice(L"Could not find Discord. Choose Manage installation and try Find again.");
        }
        if (result->kind == ResultKind::Image && !scanned_)
            acceptClients(std::move(result->clients));
        if (!result->error.empty()) {
            if (result->kind==ResultKind::WatchedCss && cssWatch_.active()) {
                if (result->retryCss && watchRetries_ && !watchDue_) {
                    --watchRetries_;
                    scheduleCssWatch(500);
                }
                result->error=L"Kept your last CSS. "+result->error;
            }
            if (result->kind==ResultKind::PluginThemes && durableLayers_) {
                auto previous=std::move(*durableLayers_);
                durableLayers_.reset();
                closeAfterThemes_=false;
                previewPluginLayers(std::move(previous));
                result->error=L"Restored your saved themes. "+result->error;
            }
            if (result->kind == ResultKind::Image && !preview_ && !result->fallbackImage.file.empty()) {
                try { setPreview(std::move(result->fallbackImage)); }
                catch (...) { /* Preserve the original import error if the saved preview is unavailable. */ }
            }
            if (result->kind == ResultKind::Launch && !result->revision.empty()) {
                pendingRevision_ = result->revision; nativeFeedback_ = nativeFeedbackKey(); theme_ = result->savedTheme; dirty_ = false;
                setMessage(L"Theme saved locally. Launch failed: " + result->error, true);
            } else setMessage(result->error, true);
            refreshEnabled(); return;
        }
        try {
            switch (result->kind) {
            case ResultKind::CompareModes: {
                setMessage(L"");
                if (!report_ || result->reportRequest!=reportRequest_ || !result->comparison) break;
                cancelInspection();
                report_=std::move(result->comparison);
                displayReport(report_->initial);
                layout();
                if (GetForegroundWindow()==hwnd_) SetFocus(control(kReportList));
                break;
            }
            case ResultKind::PluginData:
                setMessage(L"Verified data saved. Choose Enable to start the plugin."); break;
            case ResultKind::PluginSwitch: break; // Completed above, including transaction errors.
            case ResultKind::Store: {
                const auto* selected=storeSelection();
                const auto id=selected ? selected->id : std::string{};
                SendMessageW(control(kStoreList),LB_RESETCONTENT,0,0);
                store_=std::move(result->store);
                if (result->storeTarget) showStoreListing(*result->storeTarget);
                else showStore(id);
                break;
            }
            case ResultKind::StoreFile:
                openImport(std::move(result->addons));
                break;
            case ResultKind::LocalScan:
                presentLibraries(std::move(result->libraries));
                break;
            case ResultKind::ReadAddons:
                if (result->folderTheme) previewCss(std::move(*result->folderTheme),result->toLibrary);
                else openImport(std::move(result->addons));
                break;
            case ResultKind::InstallAddons:
                finishImport(result->installErrors);
                break;
            case ResultKind::Configure:
                configuration_=std::move(result->configuration);
                if (configuration_) requestOptions({});
                else endConfiguration(L"Couldn't open this plugin's settings.");
                break;
            case ResultKind::SettingViews:
                if (configuration_ || pluginClient_.target.current()) requestOptions("cached-dialog");
                else setMessage(L"Open Phoenix first, then try again.",true);
                break;
            case ResultKind::Repository: {
                auto& catalog=result->catalog;
                archiveFromCss_=archiveToThemes_=false;
                showArchive(std::move(catalog.archive),std::move(catalog.details));
                refreshArchive();
                setMessage(catalog.fromCache ? L"Opened the verified copy on this PC." :
                           catalog.saved ? L"Verified the Vencord source from GitHub. Available offline." :
                           L"Verified the Vencord source. Could not keep an offline copy.");
                if (result->repositoryTarget) selectCatalogPlugin(*result->repositoryTarget);
                // A download may finish after the user has switched back to
                // Discord. Never activate the manager just to focus search.
                if (GetForegroundWindow()==hwnd_) SetFocus(control(kPluginSearch));
                break;
            }
            case ResultKind::Links:
                if (result->updatedTheme) {
                    if (!result->review->pending.empty() && !reviewTheme(result->review,result->previousTheme)) return;
                    if (const auto& missing=result->review->missing; !missing.empty()) {
                        std::wstring prompt=L"Some linked stylesheets are no longer available.\n";
                        for (const auto& url:missing) {
                            if (prompt.size()>430 || prompt.size()+url.size()>630) {
                                prompt+=L"\nSee the original theme for all links.";
                                break;
                            }
                            prompt+=L"\n"+bp::wide(url);
                        }
                        prompt+=L"\n\nUse the remaining styles? Choose No to keep your current copy.";
                        if (MessageBoxW(hwnd_,prompt.c_str(),L"Missing theme files",
                                        MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) {
                            setMessage(L"Kept your current theme. No styles were replaced.");
                            refreshEnabled();
                            break;
                        }
                        if (busy_ || closing_ || updateRestarting_) return;
                    }
                    installTheme(result->updatedTheme,result->previousTheme);
                    if (!result->review->pending.empty())
                        setMessage(L"Loaded the approved styles only. Save and apply to keep this copy.");
                    if (!result->previousTheme) SetWindowTextW(control(kLayerUrl),L"");
                    break;
                }
                if (!SetWindowTextW(control(kCss),result->editor.c_str()) || !readCssEditor())
                    throw std::runtime_error("Could not load the downloaded CSS into the editor.");
                themeImports_={};
                setMessage(result->message);
                break;
            case ResultKind::Image:
                setPreview(std::move(result->image));
                if (result->undoImage) {
                    theme_.framing = undoFrame_;
                    theme_.wallpaperGradient = std::move(undoGradient_);
                    undoAsset_.reset();
                } else if (result->markChanged && (theme_.wallpaperAsset != image_.assetPath ||
                           theme_.wallpaperGradient != image_.gradient || result->importedFrame)) {
                    undoAsset_ = theme_.wallpaperAsset;
                    undoGradient_ = theme_.wallpaperGradient;
                    theme_.wallpaperGradient = image_.gradient;
                    undoFrame_ = theme_.framing;
                    theme_.framing = result->importedFrame.value_or(phoenix_wallpaper::Framing{});
                }
                syncFrame();
                theme_.wallpaperAsset = image_.assetPath;
                showCssSummary();
                if (!result->message.empty()) { changed(); setMessage(result->message); }
                else if (result->markChanged) { changed(); setMessage(L"Image ready: " + image_.displayName + L". Save to apply this background."); }
                else setMessage(L"Saved background loaded.");
                break;
            case ResultKind::Refresh:
                acceptClients(std::move(result->clients));
                break;
            case ResultKind::Scan:
                acceptClients(std::move(result->clients));
                if (page_ == 3) setMessage(clients_.empty() ? L"Already switched? Choose Browse to locate Discord.exe." : L"Phoenix is ready to connect.");
                else setMessage(dirty_ ? L"Unsaved changes." : L"");
                break;
            case ResultKind::PluginThemes: {
                if (enabledLayers(durableLayers_->layers)!=enabledLayers(result->savedTheme.layers)) {
                    undoThemes_=std::move(durableLayers_->layers);
                    undoThemeIndex_=currentTheme_;
                }
                durableLayers_.reset();
                if (enabledThemes()!=enabledLayers(result->savedTheme.layers) ||
                    theme_.useQuickCss!=result->savedTheme.useQuickCss) {
                    // Continue from the last successful write if another switch
                    // arrived while saving. Leave all other profile fields alone.
                    durableLayers_=ThemeSelection{std::move(result->savedTheme.layers),result->savedTheme.useQuickCss};
                    result->savedTheme.layers=theme_.layers;
                    result->savedTheme.useQuickCss=theme_.useQuickCss;
                    savePluginLayers(std::move(result->savedTheme));
                    break;
                }
                if (closeAfterThemes_) {
                    closeAfterThemes_=false;
                    PostMessageW(hwnd_,WM_CLOSE,0,0);
                }
                [[fallthrough]];
            }
            case ResultKind::WatchedCss:
            case ResultKind::Save:
                if (result->kind==ResultKind::WatchedCss) {
                    if (result->revision.empty()) {
                        if (cssWatch_.active()) setMessage(L"Watching "+cssWatch_.path().filename().wstring()+L".");
                        break;
                    }
                    theme_=std::move(result->savedTheme);
                    themeImports_={};
                    themeImages_={};
                    if (!SetWindowTextW(control(kCss),result->editor.c_str())) {
                        stopCssWatch();
                        throw std::runtime_error("CSS saved. Reopen BetterPhoenix to reload the editor.");
                    }
                    showCssSummary();
                } else if (result->kind==ResultKind::Save) {
                    theme_=std::move(result->savedTheme);
                    dirty_=false;
                }
                pendingRevision_ = result->revision; nativeFeedback_.clear();
                refreshUntil_ = GetTickCount64() + 5000;
                setMessage(L"Saved. Waiting for Phoenix."); updateNativeStatus(); break;
            case ResultKind::Export:
                setMessage(L"Exported to " + result->output.wstring()); break;
            case ResultKind::Launch:
                if (!result->revision.empty()) { pendingRevision_ = result->revision; nativeFeedback_.clear(); theme_ = result->savedTheme; dirty_ = false; }
                setMessage(result->message); updateNativeStatus(); break;
            }
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()), true); }
        refreshEnabled(); invalidate();
    }
    void setUpdateMessage(std::wstring message, bool error = false) {
        updateMessage_ = std::move(message); updateError_ = error;
        SetWindowTextW(control(kUpdateStatus), updateMessage_.c_str()); invalidate();
    }
    void startUpdateJob(UpdateKind kind, std::function<void(UpdateResult&)> work) {
        if (updateBusy_ || closing_.load()) return;
        if (updateWorker_.joinable()) updateWorker_.join();
        updateBusy_ = true; refreshEnabled();
        try {
            updateWorker_ = std::thread([this, kind, work = std::move(work)] {
                const HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
                auto result = std::make_unique<UpdateResult>(); result->kind = kind;
                try { work(*result); }
                catch (const std::exception& error) { result->error = bp::wide(error.what()); }
                catch (...) { result->error = L"The update operation could not be completed. You can try again later."; }
                if (SUCCEEDED(initialized)) RoUninitialize();
                if (!closing_.load()) {
                    UpdateResult* raw = result.release();
                    if (!PostMessageW(hwnd_, kUpdateResult, 0, reinterpret_cast<LPARAM>(raw))) delete raw;
                }
            });
        } catch (...) {
            updateBusy_ = false; updateRestarting_ = false; refreshEnabled();
            setUpdateMessage(L"Windows could not start the background update operation. Please try again.", true);
        }
    }
    void completeUpdate(std::unique_ptr<UpdateResult> result) {
        if (updateWorker_.joinable()) updateWorker_.join();
        updateBusy_ = false;
        if (result->settingsRead) updateSettings_ = result->updateSettings;
        SendMessageW(control(kAutomaticUpdates), BM_SETCHECK, updateSettings_.automatic ? BST_CHECKED : BST_UNCHECKED, 0);
        if (!result->error.empty()) {
            updatesLoaded_ = true; startupUpdateDue_ = false; updateRestarting_ = false;
            setUpdateMessage(result->error, true); refreshEnabled(); return;
        }
        switch (result->kind) {
        case UpdateKind::Inspect:
            pendingUpdate_ = std::move(result->pendingUpdate); updatesLoaded_ = true; startupUpdateDue_ = result->updateDue;
            setUpdateMessage(pendingUpdate_ ? L"The update is verified and ready. Restart when you are ready to install it." : L"No update is staged. You can check for a new version at any time.");
            break;
        case UpdateKind::Check:
            pendingUpdate_ = std::move(result->pendingUpdate);
            setUpdateMessage(pendingUpdate_ ? L"The update is verified and ready. Restart when you are ready to install it." : result->updateCheck.message);
            break;
        case UpdateKind::Preference:
            startupUpdateDue_ = result->updateDue;
            setUpdateMessage(updateSettings_.automatic ? L"Automatic update checks are on. Installation waits until you choose Restart to update." : L"Automatic checks are off. You can still use Check now.");
            break;
        case UpdateKind::Apply:
            if (result->restart) {
                setUpdateMessage(L"Restarting to install the verified update...");
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            } else updateRestarting_ = false;
            break;
        }
        refreshEnabled(); invalidate();
    }
    void maybeCheckUpdates() {
        if (updateBusy_ || updateRestarting_ || closing_.load()) return;
        if (!updatesLoaded_) {
            startUpdateJob(UpdateKind::Inspect, [this](UpdateResult& result) {
                updates_.finishRestart();
                result.updateSettings = updates_.settings(); result.settingsRead = true;
                result.pendingUpdate = updates_.pending();
                result.updateDue = !options_.noUpdateCheck && updates_.due();
            });
        } else if (startupUpdateDue_) {
            startupUpdateDue_ = false; checkUpdates();
        }
    }
    void checkUpdates() {
        if (updateBusy_ || updateRestarting_ || !updatesLoaded_) return;
        startupUpdateDue_ = false;
        setUpdateMessage(L"Checking for a new version. Available updates are downloaded and verified in the background.");
        startUpdateJob(UpdateKind::Check, [this](UpdateResult& result) {
            result.updateCheck = updates_.checkAndStage(result.pendingUpdate);
            result.updateSettings = updates_.settings(); result.settingsRead = true;
        });
    }
    void changeAutomaticUpdates() {
        const bool automatic=SendMessageW(control(kAutomaticUpdates), BM_GETCHECK, 0, 0)==BST_CHECKED;
        startUpdateJob(UpdateKind::Preference, [this, automatic](UpdateResult& result) {
            auto settings=updates_.settings();
            settings.automatic=automatic;
            updates_.saveSettings(settings);
            result.updateSettings=settings; result.settingsRead=true;
            result.updateDue=!options_.noUpdateCheck && updates_.due();
        });
    }
    static std::wstring quoteArgument(const std::wstring& value) {
        std::wstring quoted = L"\""; std::size_t slashes = 0;
        for (const wchar_t character : value) {
            if (character == L'\\') { ++slashes; continue; }
            quoted.append(character == L'\"' ? slashes * 2 + 1 : slashes, L'\\');
            quoted += character; slashes = 0;
        }
        quoted.append(slashes * 2, L'\\'); quoted += L'\"'; return quoted;
    }
    void applyUpdate() {
        if (busy_ || updateBusy_ || updateRestarting_ || dirty_ || !pendingUpdate_) return;
        if (configuration_) { closeOptions(); layout(); }
        updateRestarting_ = true;
        setUpdateMessage(L"Preparing the verified update for restart...");
        startUpdateJob(UpdateKind::Apply, [this](UpdateResult& result) {
            const auto installRoot = executablePath().parent_path();
            const auto helper = installRoot / L"betterphoenix-update.exe";
            if (!bp::fs::is_regular_file(helper)) throw std::runtime_error("The update helper is missing. Rebuild or extract the complete desktop distribution.");
            std::wstring command = quoteArgument(helper.wstring()) + L" --bootstrap --workspace " + quoteArgument(model_.root().wstring()) + L" --install-root " + quoteArgument(installRoot.wstring()) + L" --parent-pid " + std::to_wstring(GetCurrentProcessId());
            STARTUPINFOW startup{}; startup.cb = sizeof(startup); startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, model_.root().c_str(), &startup, &process)) throw std::runtime_error("Cannot start the update helper (Windows error " + std::to_string(GetLastError()) + ").");
            CloseHandle(process.hThread);
            const DWORD waited = WaitForSingleObject(process.hProcess, 30000);
            DWORD failure = waited == WAIT_FAILED ? GetLastError() : ERROR_SUCCESS;
            DWORD exitCode = 1;
            if (waited == WAIT_OBJECT_0 && !GetExitCodeProcess(process.hProcess, &exitCode)) failure = GetLastError();
            CloseHandle(process.hProcess);
            if (waited == WAIT_TIMEOUT) throw std::runtime_error("The update helper did not become ready within 30 seconds. BetterPhoenix is staying open; the staged update was kept.");
            if (waited != WAIT_OBJECT_0 || failure) throw std::runtime_error("Cannot confirm the update helper is ready (Windows error " + std::to_string(failure) + "). BetterPhoenix is staying open.");
            if (exitCode != 0) throw std::runtime_error("The update helper could not prepare the restart (exit " + std::to_string(exitCode) + "). BetterPhoenix is staying open; the staged update was kept.");
            result.restart = true;
        });
    }
    void loadCurrentImage() {
        const std::wstring asset = theme_.wallpaperAsset;
        startJob(ResultKind::Image, L"Loading the saved background...", [this, asset](Result& result) { result.image = model_.imageInfo(asset); result.markChanged = false; });
    }
    void removeBackground() {
        undoAsset_ = theme_.wallpaperAsset;
        undoGradient_ = theme_.wallpaperGradient;
        theme_.wallpaperGradient.clear();
        undoFrame_ = theme_.framing;
        theme_.framing = {};
        syncFrame();
        theme_.wallpaperAsset.clear();
        image_ = {};
        preview_.reset();
        showCssSummary();
        changed();
        setMessage(L"Background removed. Save to apply or undo to restore it.");
    }
    void undoBackground() {
        if (!undoAsset_ || busy_ || updateRestarting_) return;
        if (undoAsset_->empty()) {
            removeBackground();
            undoAsset_.reset();
            refreshEnabled();
            return;
        }
        startJob(ResultKind::Image, L"Restoring your background...", [this, asset = *undoAsset_](Result& result) {
            result.image = model_.imageInfo(asset);
            result.undoImage = true;
        });
    }
    void importImage(const bp::fs::path& source, bool paste = false,
                     std::optional<phoenix_wallpaper::Framing> frame = {}, const bp::wallpaper::Filters& filters = {}) {
        const std::wstring fallbackAsset = theme_.wallpaperAsset;
        startJob(ResultKind::Image, L"Decoding and preparing your image...", [this, source, fallbackAsset, paste, frame, filters](Result& result) {
            result.importedFrame=frame;
            try { result.image = paste ? model_.pasteImage() : model_.importImage(source,filters); }
            catch (...) {
                if (!fallbackAsset.empty()) {
                    try { result.fallbackImage = model_.imageInfo(fallbackAsset); }
                    catch (...) { /* Keep the original decode error. */ }
                }
                throw;
            }
        });
    }
    void chooseImage() {
        wchar_t filename[32768]{};
        OPENFILENAMEW picker{}; picker.lStructSize = sizeof(picker); picker.hwndOwner = hwnd_;
        picker.lpstrFilter = L"Images\0*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif;*.tif;*.tiff\0All files\0*.*\0\0";
        picker.lpstrFile = filename; picker.nMaxFile = static_cast<DWORD>(std::size(filename));
        picker.lpstrTitle = L"Choose a background image";
        picker.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (GetOpenFileNameW(&picker)) importImage(filename);
        else if (CommDlgExtendedError()) setMessage(L"Windows could not open the image picker. You can also drop an image onto this window.", true);
    }
    const bp::ThemeLayer* selectedTheme() const {
        return currentTheme_<theme_.layers.size() ? &theme_.layers[currentTheme_] : nullptr;
    }
    void refreshThemes(size_t selected) {
        const auto list=control(kLayerList);
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        for (const auto& layer:theme_.layers) {
            const auto& item=*layer.source;
            const auto row=item.title()+L"   ·   "+item.fileName+(layer.enabled ? L"   ·   Enabled" : L"   ·   Disabled");
            SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row.c_str()));
        }
        currentTheme_=theme_.layers.empty() ? 0 : std::min(selected,theme_.layers.size()-1);
        SendMessageW(list,LB_SETCURSEL,currentTheme_,0);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        show(kLayerList,!report_ && page_==kThemes && !theme_.layers.empty());
        InvalidateRect(list,nullptr,FALSE);
    }
    static uint32_t enabledLayers(const std::vector<bp::ThemeLayer>& layers) {
        static_assert(bp::theme_library::maxThemes<=bp::compat::maxThemeEntries);
        uint32_t bits=0;
        for (size_t i=0;i<layers.size();++i)
            if (layers[i].enabled) bits|=uint32_t{1}<<i;
        return bits;
    }
    uint32_t enabledThemes() const { return enabledLayers(theme_.layers); }
    void publishThemes() {
        std::vector<bp::compat::PluginRecord> entries;
        for (const auto& layer:theme_.layers) {
            const auto& item=*layer.source;
            const auto name=bp::utf8(item.title());
            entries.push_back({name,name,bp::utf8(item.fileName),bp::utf8(item.field("@version")),
                               bp::utf8(item.field("@author")),bp::utf8(item.field("@description"))});
        }
        plugins_.setThemeLibrary(entries,enabledThemes(),theme_.useQuickCss);
    }
    void confirmThemes() {
        plugins_.confirmThemes(enabledThemes(),theme_.useQuickCss);
    }
    void previewPluginLayers(ThemeSelection selection) {
        theme_.layers=std::move(selection.layers);
        theme_.useQuickCss=selection.useQuickCss;
        confirmThemes();
        refreshEnabled();
        showCssSummary();
        refreshThemes(currentTheme_);
        if (page_==kThemes) layout();
    }
    void savePluginLayers(bp::Theme snapshot) {
        startJob(ResultKind::PluginThemes,L"Preview updated. Saving themes...",
            [this,snapshot=std::move(snapshot)](Result& result) mutable {
                result.revision=model_.save(snapshot,&result.pinnedColors);
                result.savedTheme=std::move(snapshot);
            });
    }
    void applyThemeRequests() {
        if ((busy_ && !durableLayers_) || updateRestarting_ || closing_ || closeAfterThemes_) return;
        const auto changes=plugins_.takeThemeChanges();
        if (changes.empty()) return;
        const auto before=enabledThemes();
        const auto next=changes.apply(before);
        const bool useQuickCss=changes.applyQuickCss(theme_.useQuickCss);
        try {
            auto layers=theme_.layers;
            for (size_t i=0;i<layers.size();++i)
                layers[i].enabled=(next & (uint32_t{1}<<i))!=0;
            const bool sameLayers=enabledLayers(layers)==before;
            if (sameLayers && theme_.useQuickCss==useQuickCss) {
                confirmThemes();
                return;
            }
            bp::theme_library::validate(layers);
            // A plugin may preview the user's draft, but cannot save it.
            if (dirty_) {
                if (sameLayers) previewPluginLayers({std::move(layers),useQuickCss});
                else {
                    theme_.useQuickCss=useQuickCss;
                    changeLayers(std::move(layers),currentTheme_,false,true);
                }
                return;
            }
            // Keep exactly one writer. Switches received during disk flushes
            // update the preview now. Completion persists the latest choice.
            const bool start=!durableLayers_;
            if (start) durableLayers_=ThemeSelection{theme_.layers,theme_.useQuickCss};
            previewPluginLayers({std::move(layers),useQuickCss});
            if (start) savePluginLayers(theme_);
        } catch (const std::exception& error) {
            if (!busy_ && durableLayers_) {
                auto previous=std::move(*durableLayers_);
                durableLayers_.reset();
                previewPluginLayers(std::move(previous));
            } else confirmThemes();
            setMessage(bp::wide(error.what()),true);
        }
    }
    void changeLayers(std::vector<bp::ThemeLayer> layers,size_t selected,bool undo=false,bool fromPlugin=false) {
        bp::theme_library::validate(layers);
        if (undo) undoThemes_.reset();
        else {
            undoThemes_=std::move(theme_.layers);
            undoThemeIndex_=currentTheme_;
        }
        theme_.layers=std::move(layers);
        if (fromPlugin) confirmThemes();
        else publishThemes();
        refreshThemes(selected);
        changed();
        showCssSummary();
        layout();
        if (!fromPlugin && page_==kThemes) SetFocus(control(theme_.layers.empty() ? kLayerAdd : kLayerList));
        setMessage(L"Preview updated. Save and apply to keep your changes.");
    }
    void editLayer(int id) {
        if (busy_ || page_!=kThemes) return;
        try {
            if (id==kLayerUndo) {
                if (undoThemes_) changeLayers(*undoThemes_,undoThemeIndex_,true);
                return;
            }
            if (!selectedTheme()) return;
            auto layers=theme_.layers;
            const size_t at=currentTheme_;
            size_t next=at;
            if (id==kLayerToggle) layers[at].enabled=!layers[at].enabled;
            else if (id==kLayerRemove) layers.erase(layers.begin()+at);
            else if (id==kLayerUp && at) std::swap(layers[at],layers[--next]);
            else if (id==kLayerDown && at+1<layers.size()) std::swap(layers[at],layers[++next]);
            else return;
            changeLayers(std::move(layers),next);
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()),true); }
    }
    void installTheme(ThemeSource source,ThemeSource replace={}) {
        auto candidate=theme_;
        auto& layers=candidate.layers;
        size_t target=layers.size();
        bool active=true;
        for (size_t i=0;i<layers.size();++i) {
            const auto& old=layers[i].source;
            const bool same=source->url.empty() ? old->url.empty() && old->fileName==source->fileName &&
                old->original==source->original && old->local()==source->local() : old->url==source->url;
            if (replace ? old!=replace : !same) continue;
            target=i;
            active=layers[i].enabled;
            if (!replace && source->url.empty() && old->snapshot) {
                // Reselecting an unchanged local file restores this session's
                // image access without discarding its approved offline styles.
                auto copy=std::make_shared<bp::theme_library::Source>(*source);
                copy->snapshot=old->snapshot;
                source=std::move(copy);
            }
            break;
        }
        if (replace && target==layers.size()) throw std::runtime_error("The selected theme is no longer installed.");
        if (target==layers.size()) layers.push_back({source,true});
        else layers[target]={source,active};
        const auto links=!bp::linked_css::origins(source->request(),source->imports).empty();
        // Parse before changing the current list. A linked entry can have
        // only imports until the user approves its sites.
        bool needsDownload=false;
        if (links && !source->snapshot) {
            // A different active sheet must not make an import-only theme
            // appear enabled before the user has approved its download.
            const auto preview=bp::quick_css::compile(candidate,source->css(),bp::quick_css::Target::importedTheme);
            needsDownload=!preview.mapped && !preview.hasEdges() && !preview.hasImage() && preview.panelCss.empty();
        }
        layers[target].enabled=active && !needsDownload;
        if (layers[target].enabled) (void)bp::quick_css::compileProfile(candidate);
        if (!replace) {
            closeOptions();
            page_=kThemes;
            if (archive_) { showArchive(nullptr); refreshPlugins(); }
        }
        changeLayers(std::move(layers),target);
        if (links && !source->snapshot)
            setMessage(needsDownload ? L"Load linked CSS, then enable the theme." :
                L"Theme added. Choose Load linked CSS to review its other stylesheets.");
        else setMessage(theme_.useQuickCss ? L"Theme ready. Quick CSS applies last. Save and apply to keep your changes."
                                          : L"Theme ready. Save and apply to keep your changes.");
    }
    void themeTools() {
        hasWallpaper_=false;
        themeLinks_=false;
        const auto* layer=page_==kThemes ? selectedTheme() : nullptr;
        if (layer) {
            const auto& item=*layer->source;
            try {
                themeLinks_=!bp::linked_css::origins(item.request(),item.imports).empty();
                const auto preview=bp::quick_css::compile(theme_,item.css(),bp::quick_css::Target::importedTheme);
                hasWallpaper_=!preview.gradient.empty() || preview.wallpaper.has_value() || item.images.contains(preview.localImage);
            } catch (const std::exception&) { /* An overlay may depend on another theme. */ }
        }
        if (page_==kThemes) move(kLinkedCss,pageLeft()+pageWidth()-(hasWallpaper_ ? 356 : 172),height_-226,172,36);
        show(kLinkedCss,!report_ && (page_==5 || (page_==kThemes && (themeLinks_ || loadingLinks_))));
        show(kWallpaper,!report_ && page_==kThemes && hasWallpaper_);
    }
    void addThemeLink() {
        if (busy_) return;
        wchar_t address[2050]{};
        GetWindowTextW(control(kLayerUrl),address,static_cast<int>(std::size(address)));
        try { loadLinks(bp::theme_library::remote(bp::utf8(address))); }
        catch (const std::exception& error) { setMessage(bp::wide(error.what()),true); }
    }
    const bp::theme_report::Row* reportSelection() const {
        if (!report_) return nullptr;
        const auto pos=static_cast<size_t>(SendMessageW(control(kReportList),LB_GETCURSEL,0,0));
        return pos<report_->rows.size() ? &report_->rows[pos] : nullptr;
    }
    void showReportDetail() {
        const auto row=reportSelection();
        SetWindowTextW(control(kReportInfo),row ? row->detail.c_str() : L"");
        SetWindowTextW(control(kReportGo),row ? row->action() : L"");
        show(kReportGo,row && *row->action());
    }
    void drawModeRow(const DRAWITEMSTRUCT& item,const bp::theme_report::Row& row,bool selected) const {
        const auto box=item.rcItem;
        const int height=box.bottom-box.top;
        const int left=box.left+scale(16),right=box.right-scale(14);
        const int start=left+scale(170);
        const bool subtitle=height>=scale(48),source=height>=scale(72);
        const auto ink=selected ? palette_.text : palette_.muted;
        const auto dc=item.hDC;
        const int title=box.top+(height-scale(22+(subtitle ? 19 : 0)+(source ? 19 : 0)))/2;
        text(dc,row.name,{left,title,start-scale(4),title+scale(22)},strong_,selected ? palette_.accent : palette_.text);
        if (subtitle) text(dc,row.value,{left,title+scale(22),start-scale(4),title+scale(41)},body_,ink);
        if (source) text(dc,row.source,{left,title+scale(41),start-scale(4),title+scale(60)},small_,ink);
        const auto& colors=report_->palettes[item.itemID];
        if (!colors) {
            text(dc,row.detail,{start,box.top,right,box.bottom},body_,ink);
            return;
        }
        const int step=(right-start)/8;
        const bool labels=step>=scale(54) && height>=scale(50);
        const bool values=step>=scale(78) && height>=scale(78);
        const int chip=std::clamp(height-scale((labels ? 22 : 0)+(values ? 21 : 0)+14),scale(14),scale(42));
        const int y=box.top+(height-chip-scale((labels ? 22 : 0)+(values ? 21 : 0)))/2;
        constexpr const wchar_t* compact[]{L"Rail",L"Side",L"Chat",L"Cards",L"Accent",L"Edge",L"Text",L"Muted"};
        for (int i=0;i<8;++i) {
            const auto x=start+i*step;
            const int end=x+step-scale(6);
            const auto top=y+scale(labels?22:0);
            if (labels) text(dc,step>=scale(78) ? bp::theme_report::colorNames[i] : compact[i],
                {x,y,end,top},small_,ink);
            roundedRect(dc,{x,top,end,top+chip},(*colors)[i],palette_.border,scale(6));
            if (values) text(dc,report_->codes[item.itemID][i],
                {x,top+chip,end,top+chip+scale(21)},small_,ink);
        }
    }
    void fitReportRows() const {
        const HWND list=control(kReportList);
        RECT frame{},client{};
        if (!GetClientRect(list,&client) || !GetWindowRect(list,&frame) || client.bottom<scale(36)) return;
        // Leave full rows at every scale. Keep the list's outer border
        // separate from the usable height reported by the native control.
        const bool comparison=report_ && report_->comparing;
        const int count=comparison ? std::clamp<int>(client.bottom/scale(36),1,4)
                                   : std::max(1,MulDiv(client.bottom,1,scale(36)));
        const int row=std::min<int>(255,client.bottom/count);
        SendMessageW(list,LB_SETITEMHEIGHT,0,row);
        if (comparison && count==4) SendMessageW(list,LB_SETTOPINDEX,0,0);
        const int remainder=client.bottom-row*count;
        if (remainder) SetWindowPos(list,nullptr,0,0,frame.right-frame.left,frame.bottom-frame.top-remainder,
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    void displayReport(size_t selection,size_t top=0) {
        const auto list=control(kReportList);
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        for (const auto& row:report_->rows) {
            const auto label=row.accessible();
            SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(list,LB_SETCURSEL,selection<report_->rows.size() ? selection : report_->initial,0);
        if (top && top<report_->rows.size()) SendMessageW(list,LB_SETTOPINDEX,top,0);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        showReportDetail();
        InvalidateRect(list,nullptr,FALSE);
        invalidate();
    }
    void cancelInspection() {
        KillTimer(hwnd_,kInspectTimer);
        inspection_.reset();
    }
    void pollInspection() {
        if (!report_ || report_->selectors.empty()) { cancelInspection(); return; }
        if (!inspection_) inspection_=plugins_.requestStyles(report_->selectorCount,report_->sheet);
        if (!plugins_.pollStyles(*inspection_)) return;
        const auto list=control(kReportList);
        const auto selection=static_cast<size_t>(SendMessageW(list,LB_GETCURSEL,0,0));
        const auto top=static_cast<size_t>(SendMessageW(list,LB_GETTOPINDEX,0,0));
        const auto before=report_->rows.size();
        report_->finish(*inspection_);
        cancelInspection();
        const auto preserve=[&](size_t index) {
            return index>report_->panelRow && index<before ? index+(report_->rows.size()-before) : index;
        };
        displayReport(preserve(selection),preserve(top));
    }
    void compareModes() {
        if (!report_ || busy_ || closing_ || updateRestarting_) return;
        if (report_->comparing) {
            closeReport();
            buildReport();
            layout();
            SetFocus(control(kReportList));
            return;
        }
        // The CSS preview or navigation can invalidate this request before
        // the worker returns. A late comparison must never reopen a report.
        startJob(ResultKind::CompareModes,L"Comparing theme modes...",
            [source=theme_,request=++reportRequest_](Result& result) mutable {
                result.reportRequest=request;
                result.comparison=bp::theme_report::compareModes(std::move(source));
            });
    }
    void buildReport() {
        ++reportRequest_;
        cancelInspection();
        const auto old=report_ ? static_cast<size_t>(SendMessageW(control(kReportList),LB_GETCURSEL,0,0)) : SIZE_MAX;
        report_=bp::theme_report::inspect(theme_);
        // Ask on the next timer turn, after the normal CSS preview is
        // published. The manager never waits for a script or paints its UI.
        if (!report_->selectors.empty() && !SetTimer(hwnd_,kInspectTimer,40,nullptr)) {
            bp::panel_inspection::Query failed;
            failed.unavailable=1;
            report_->finish(failed);
        }
        displayReport(old);
    }
    void closeReport() {
        if (!report_) return;
        cancelInspection();
        ++reportRequest_;
        report_.reset();
        SendMessageW(control(kReportList),LB_RESETCONTENT,0,0);
        SetWindowTextW(control(kReportInfo),L"");
    }
    void toggleReport() {
        if (report_) {
            closeReport();
            layout();
            SetFocus(control(kReport));
            return;
        }
        if (page_!=5 && page_!=kThemes) return;
        if (page_==5 && !readCssEditor()) return;
        buildReport();
        layout();
        SetFocus(control(kReportList));
    }
    void goToReportSource() {
        const auto* row=reportSelection();
        using bp::theme_report::Destination;
        if (!row || row->destination==Destination::none) return;
        const auto destination=row->destination;
        const auto line=row->line, sheet=row->sheet;
        const auto role=SendMessageW(control(kReportList),LB_GETCURSEL,0,0);
        if (destination==Destination::mode) {
            if (!report_->comparing || busy_ || role<0 || static_cast<size_t>(role)>=kCssModes.size()) return;
            closeReport();
            layout();
            const auto box=control(kCssMode);
            SendMessageW(box,CB_SETCURSEL,role,0);
            command(kCssMode,CBN_SELCHANGE);
            SetFocus(box);
            return;
        }
        closeReport();
        page_=destination==Destination::css ? 5u : destination==Destination::theme ? kThemes : 0u;
        if (page_==kThemes && sheet) refreshThemes(sheet-1);
        layout();
        if (!page_) {
            SetFocus(control(kColorFirst+static_cast<int>(role)));
            return;
        }
        showCssSummary();
        if (page_==kThemes) {
            SetFocus(control(kLayerList));
            return;
        }
        const auto edit=control(kCss);
        SetFocus(edit);
        const auto [first,end]=bp::theme_report::selection(bp::wide(theme_.quickCss),line);
        SendMessageW(edit,EM_SETSEL,first,static_cast<LPARAM>(end));
        SendMessageW(edit,EM_SCROLLCARET,0,0);
    }

    bool readCssEditor() {
        // Multiline EDIT controls do not send EN_CHANGE for WM_SETTEXT.
        const auto edit = control(kCss);
        const int length = GetWindowTextLengthW(edit);
        std::wstring value(static_cast<size_t>(length) + 1, L'\0');
        value.resize(GetWindowTextW(edit, value.data(), length + 1));
        try {
            auto source = bp::utf8(value);
            if (source.size()>bp::theme_source::maxEditorBytes)
                throw std::runtime_error("Quick CSS holds 512 KiB. Use Themes to add a larger stylesheet.");
            if (theme_.quickCss != source) {
                if (source.empty()) { themeImages_={}; themeImports_={}; }
                theme_.quickCss = std::move(source);
                changed();
                SetTimer(hwnd_, kCssTimer, 250, nullptr);
            }
            return true;
        } catch (const std::exception& error) {
            setMessage(bp::wide(error.what()), true);
            return false;
        }
    }
    // Explicit colors from a theme, Quick CSS or a user override win.
    // Only the transient display layer changes when a plugin is toggled.
    void installPanelAppearance(const bp::quick_css::Result& sheet) {
        applyTypography(sheet.fonts);
        baseAppearance_=panelAppearance(sheet,theme_.wallpaperGradient);
        pinnedColors_=sheet.mappedColors|baseAppearance_.overrides;
        syncPluginColors(&sheet.panelCss);
    }
    bp::settings::Palette palette_{};
    void syncSettingsPalette(const bp::PanelAppearance& theme) {
        if (!options_.settings) return;
        const auto next=bp::settings::palette(theme);
        if (next==palette_) return;
        // Replace all brushes together. Keep the previous palette on a GDI
        // allocation failure instead of mixing old field fills with new text.
        if (backgroundBrush_ || controlBrush_ || cardBrush_) {
            const auto page=CreateSolidBrush(next.background);
            const auto input=CreateSolidBrush(next.control);
            const auto card=CreateSolidBrush(next.card);
            if (!page || !input || !card) {
                if (page) DeleteObject(page);
                if (input) DeleteObject(input);
                if (card) DeleteObject(card);
                return;
            }
            if (backgroundBrush_) DeleteObject(backgroundBrush_);
            if (controlBrush_) DeleteObject(controlBrush_);
            if (cardBrush_) DeleteObject(cardBrush_);
            backgroundBrush_=page; controlBrush_=input; cardBrush_=card;
        }
        palette_=next;
        settingsEntry_.setPalette(palette_);
        if (hwnd_) RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void syncPluginColors(const std::string* sheet=nullptr,bool saved=false) {
        bp::RelativeRounding rounding{};
        const auto next=plugins_.pluginPalette(baseAppearance_.mode,pinnedColors_,&rounding);
        const bool colorsChanged=next!=pluginColors_ || baseAppearance_.appliedMode!=appliedMode_;
        if (sheet || colorsChanged || baseAppearance_.rounding!=rounding) {
            baseAppearance_.rounding=rounding;
            baseAppearance_.appliedMode=appliedMode_;
            const auto display=next.overlay(baseAppearance_);
            plugins_.setPanelCss(sheet ? *sheet : plugins_.panelCss(),display);
            syncSettingsPalette(display);
            pluginColors_=next;
            if (!sheet && colorsChanged && hwnd_ && control(kColorFirst)) {
                refreshColorControls();
                if (page_==0 || page_==5) invalidate();
            }
        }
        if (!hwnd_) return;
        const auto applied=appliedMode_==baseAppearance_.mode && appliedPins_==pinnedColors_
            ? next : plugins_.pluginPalette(appliedMode_,appliedPins_);
        bp::live_palette::Colors display{};
        for (size_t i=0;i<display.size();++i)
            if (applied.mask&(1u<<i)) display[i]=bp::live_palette::present|applied.rgb[i];
        if (!publishedColors_ || display!=*publishedColors_) {
            if (bp::live_palette::publish(hwnd_,display)) publishedColors_=display;
            else publishedColors_.reset(); // The previous layer may have been cleared. Retry.
        } else if (!saved) return;
        session_.notifyRenderer();
    }

    void showCssSummary() {
        KillTimer(hwnd_,kCssTimer);
        if (report_) buildReport();
        cssPalette_.reset();
        cssColorMask_=0;
        colorSheets_={};
        colorAlpha_.fill(255);
        try {
            themeTools();
            const auto input=bp::linked_css::stylesheet(theme_.quickCss);
            if (theme_.useQuickCss && input!=theme_.quickCss) {
                cssSummary_=L"Choose Load linked CSS in Quick CSS to review the site.";
                refreshColorControls();
                invalidate();
                return;
            }
            const auto result=bp::quick_css::compileProfile(theme_,bp::quick_css::Target::linkedPreview);
            if (page_==5) {
                if (!theme_.useQuickCss) hasWallpaper_=false;
                else if (theme_.layers.empty()) hasWallpaper_=!result.gradient.empty() || result.wallpaper.has_value() || themeImages_.contains(result.localImage);
                else try {
                    const auto editor=bp::quick_css::compile(theme_,input,bp::quick_css::Target::linkedPreview);
                    hasWallpaper_=!editor.gradient.empty() || editor.wallpaper.has_value() || themeImages_.contains(editor.localImage);
                } catch (const std::exception&) { /* Variables can depend on the enabled themes. */ }
                show(kWallpaper,!report_ && hasWallpaper_);
            }
            if (!result.mapped && !result.hasEdges() && !result.panelSelectors && result.skipped && !result.hasImage()) {
                cssSummary_=L"No local styles. Choose Load linked CSS for direct HTTPS imports.";
                refreshColorControls();
                invalidate();
                return;
            }
            installPanelAppearance(result);
            outline_=result.edges();
            syncNavigation();
            cssPalette_=result.theme.colors;
            cssColorMask_=result.mappedColors;
            colorSheets_=result.colorSheets;
            colorAlpha_=result.alpha;
            cssSummary_ = result.activeCssColors() ? std::to_wstring(result.activeCssColors()) + L" of 8 colors overridden." : L"Using your Appearance colors.";
            if (outline_.page.active()) cssSummary_+=L"  Edge style requested for the current page link.";
            if (outline_.fields.active()) cssSummary_+=L"  Text field edges enabled.";
            if (result.translucent) cssSummary_+=L"  Translucent text or accents skipped.";
            if (result.blended) cssSummary_+=L"  Panel colors blended with Appearance.";
            if (result.decorationsOmitted) cssSummary_+=L"  Large theme. Some decorative styles didn’t fit.";
            else if (result.controlSelectors) cssSummary_+=result.quickSelectors ?
                L"  Large theme. Kept Quick CSS and shared control styles." :
                L"  Large theme. Kept shared control styles.";
            else if (result.quickSelectors) cssSummary_+=result.extensionSelectors ?
                L"  Large theme. Kept Quick CSS, add-on rules and shared colors." :
                L"  Large theme. Kept Quick CSS and shared colors.";
            else if (result.extensionSelectors) cssSummary_+=L"  Large theme. Kept add-on rules and shared colors.";
            else if (result.panelLimited) cssSummary_+=L"  Only shared plugin colors fit.";
            else if (result.panelSelectors) cssSummary_+=L"  Plugin styles included.";
            if (!result.gradient.empty()) cssSummary_+=L"  Gradient available. Choose Use background to preview.";
            else if (result.wallpaper) cssSummary_=std::to_wstring(result.activeCssColors())+L" of 8 colors. Background from "+bp::wide(result.wallpaper->host)+L".";
            else if (!result.localImage.empty()) {
                if (hasWallpaper_) cssSummary_+=L"  Image: "+bp::wide(result.localImage);
                else if (theme_.wallpaperAsset.empty()) cssSummary_+=L"  Open the theme folder to use its image.";
            }
            else if (result.skipped && !result.panelLimited && !result.translucent) cssSummary_ += L"  " + bp::wide(result.firstGap) + L".";
            if (result.sampledAccent) cssSummary_+=L"  Accent uses the middle of the button gradient.";
            if (theme_.overrideMask()) cssSummary_=L"Custom colors in Appearance take priority.  "+cssSummary_;
        } catch (const std::exception& error) {
            cssSummary_ = bp::wide(error.what());
        }
        refreshColorControls();
        invalidate();
    }
    void openStartupImports() {
        // Wait until startup discovery or image loading has posted its final
        // status so it cannot erase the import result or a missing-file error.
        if (busy_ || closing_) return;
        if (!options_.installPlugin.empty()) {
            bp::fs::path plugin;
            plugin.swap(options_.installPlugin);
            installScript(plugin);
        }
        if (options_.importCss.empty()) return;
        bp::fs::path file;
        file.swap(options_.importCss);
        loadCss(file);
    }
    void loadWallpaper() {
        if (loadingWallpaper_) {
            cancelLinks_.store(true);
            refreshEnabled();
            setMessage(L"Cancelling image download...");
            return;
        }
        if (busy_ || !readCssEditor()) return;
        try {
            // Resolve only against the selected source's own image grants.
            const auto* row=page_==kThemes ? selectedTheme() : nullptr;
            if (page_==kThemes && !row) return;
            const auto chosen=row ? row->source : ThemeSource{};
            const auto& images=chosen ? chosen->images : themeImages_;
            const auto sheet=bp::quick_css::compile(theme_,chosen ? chosen->css() : theme_.quickCss,
                                                    chosen ? bp::quick_css::Target::importedTheme : bp::quick_css::Target::linkedPreview);
            const std::wstring effect=sheet.filters.empty() ? L"" :
                L"\n\nEffects on the saved copy"+bp::wallpaper::describe(sheet.filters);
            if (!sheet.gradient.empty()) {
                RECT client{};
                const auto window=pluginClient_.target.current();
                if (!window || IsIconic(window) || !GetClientRect(window,&client) || client.right<=0 || client.bottom<=0)
                    client={0,0,1920,1080};
                startJob(ResultKind::Image,L"Preparing gradient...",
                    [this,source=sheet.gradient,frame=sheet.imageFrame,filters=sheet.filters,client](Result& result) {
                        result.importedFrame=frame;
                        result.image=bp::importGradient(model_.root(),source,client.right,client.bottom,filters);
                        result.message=L"Gradient ready. Preview it under Background, then save to apply.";
                    });
                return;
            }
            if (!sheet.localImage.empty() && images.archiveImage) {
                if (!images.contains(sheet.localImage)) throw std::runtime_error("Reopen the original theme ZIP to use its images.");
                const auto prompt=L"Use this image from the theme ZIP?\n\n"+images.root.wstring()+L"\n"+
                    bp::wide(sheet.localImage)+effect+L"\n\nPreview the copy under Background before saving.";
                auto read=images.archiveImage;
                if (MessageBoxW(hwnd_,prompt.c_str(),L"Use theme background",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) {
                    setMessage(L"Your background is unchanged.");
                    return;
                }
                if (busy_ || closing_ || updateRestarting_) return;
                startJob(ResultKind::Image,L"Preparing theme background...",
                    [this,read,name=sheet.localImage,frame=sheet.imageFrame,filters=sheet.filters](Result& result) {
                        result.importedFrame=frame;
                        result.image=bp::importLinkedImage(model_.root(),bp::fs::path(bp::wide(name)).filename().wstring(),read(name),filters);
                    });
                return;
            }
            if (!sheet.localImage.empty()) {
                const auto image=images.checked(sheet.localImage);
                const auto prompt=L"Use this local image?\n\n"+image.wstring()+effect+
                    L"\n\nBetterPhoenix will keep a copy. Preview it under Background before saving.";
                if (MessageBoxW(hwnd_,prompt.c_str(),L"Use theme background",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) {
                    setMessage(L"Your background is unchanged.");
                    return;
                }
                if (busy_ || closing_ || updateRestarting_) return;
                // Recheck after the modal prompt, before opening the file.
                if (images.checked(sheet.localImage)!=image)
                    throw std::runtime_error("The theme folder changed. Reopen the theme.");
                importImage(image,false,sheet.imageFrame,sheet.filters);
                return;
            }
            const auto& target=sheet.wallpaper;
            if (!target) {
                showCssSummary();
                setMessage(L"No supported background found in this CSS.",true);
                return;
            }
            const auto prompt=L"Download this image once?\n\n"+bp::wide(target->url())+effect+
                L"\n\nThe site will see the request. Preview the local copy under Background before saving.";
            if (MessageBoxW(hwnd_,prompt.c_str(),L"Use theme background",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) {
                setMessage(L"No sites contacted. Your background is unchanged.");
                return;
            }
            if (busy_ || closing_ || updateRestarting_) return;
            loadingWallpaper_=true;
            cancelLinks_.store(false);
            startJob(ResultKind::Image,L"Preparing theme background...",[this,link=*target,frame=sheet.imageFrame,filters=sheet.filters](Result& result) {
                result.importedFrame=frame;
                bp::linked_css::Download download(cancelLinks_);
                const auto bytes=download(link,bp::maxLinkedImageBytes);
                if (cancelLinks_.load()) return;
                result.image=bp::importLinkedImage(model_.root(),bp::wide(link.host),bytes,filters);
                result.message=L"Image ready. Open Background to preview or undo. Save to apply.";
            });
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()),true); }
    }
    // True only when the user explicitly keeps the approved snapshot and skips new sites.
    bool reviewTheme(std::shared_ptr<bp::theme_library::Review> review,ThemeSource previous) {
        const auto confirmed=review->pending;
        if (confirmed.empty()) throw std::runtime_error("This theme has no supported stylesheet links.");
        const bool extra=!review->approved.empty();
        const bool recovery=!extra && !review->copies.empty();
        std::wstring prompt=recovery ?
            L"Some stylesheet links were unavailable when we tested this theme. Download matching files from the author's GitHub revision instead?\n" :
            extra ? L"Include more styles from these sites?\n" :
            L"Download this theme's stylesheets once?\n";
        for (const auto& host:confirmed) prompt+=L"\nhttps://"+bp::wide(host);
        prompt+=L"\n\nThese sites will see your request. Images require separate approval.";
        if (recovery) prompt+=L"\n\nYes downloads the verified copies. No reviews the theme's original links. Cancel keeps the current theme.";
        else if (extra) prompt+=L"\n\nYes downloads more styles. No uses only the files already approved. Cancel keeps the current theme.";
        const int answer=MessageBoxW(hwnd_,prompt.c_str(),extra ? L"Review linked sites" : L"Load linked CSS",
            MB_ICONQUESTION|(recovery || extra ? MB_YESNOCANCEL|MB_DEFBUTTON3 : MB_YESNO|MB_DEFBUTTON2));
        if (busy_ || closing_ || updateRestarting_) return false;
        if (extra && answer==IDNO) return true;
        if (recovery && answer==IDNO) {
            return reviewTheme(std::make_shared<bp::theme_library::Review>(review->source),previous);
        }
        if (answer!=IDYES) {
            setMessage(extra ? L"Download cancelled. No new sites contacted." : L"No sites contacted. Your themes are unchanged.");
            refreshEnabled();
            return false;
        }
        loadingLinks_=true;
        cancelLinks_.store(false);
        startJob(ResultKind::Links,L"Downloading theme styles...",[this,review,confirmed,previous](Result& result) {
            bp::linked_css::Download download(cancelLinks_);
            result.updatedTheme=review->load(confirmed,std::cref(download));
            result.review=review;
            result.previousTheme=previous;
        });
        return false;
    }
    void loadLinks(ThemeSource add={}) {
        if (loadingLinks_) {
            cancelLinks_.store(true);
            refreshEnabled();
            setMessage(L"Cancelling CSS download...");
            return;
        }
        if (busy_ || !readCssEditor()) return;
        try {
            const auto selected=page_==kThemes ? selectedTheme() : nullptr;
            const auto previous=!add && selected ? selected->source : ThemeSource{};
            const auto item=add ? add : previous;
            if (page_==kThemes && !item) throw std::runtime_error("Choose a theme first.");
            if (item) {
                reviewTheme(std::make_shared<bp::theme_library::Review>(item,bp::store::repositoryFor(*item)),previous);
                return;
            }
            const auto source=bp::linked_css::stylesheet(theme_.quickCss);
            const auto& plan=themeImports_;
            const auto hosts=bp::linked_css::origins(source,plan);
            if (hosts.empty()) {
                setMessage(!themeImports_.pending.empty() && !themeImports_.matches(source)
                    ? L"Reopen the original theme to review links after editing imports."
                    : L"Paste a direct HTTPS .css link or start the file with an HTTPS @import.",true);
                return;
            }
            std::wstring prompt=L"Download stylesheets from these sites once?\n";
            for (const auto& host:hosts) prompt+=L"\nhttps://"+bp::wide(host);
            prompt+=L"\n\nThese sites will see your request. Other sites and images will be skipped."
                    L"\nReview the offline copy before saving.";
            if (MessageBoxW(hwnd_,prompt.c_str(),L"Load linked CSS",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) {
                setMessage(L"No sites contacted. Your CSS is unchanged.");
                return;
            }
            if (busy_ || closing_ || updateRestarting_) return;
            loadingLinks_=true;
            cancelLinks_.store(false);
            startJob(ResultKind::Links,L"Downloading linked CSS...",[this,source,hosts,base=theme_,plan](Result& result) {
                bp::linked_css::Download download(cancelLinks_);
                const auto snapshot=bp::linked_css::expand(source,hosts,std::cref(download),plan);
                const auto compiled=bp::quick_css::compile(base,snapshot.css);
                result.editor=bp::wide(bp::theme_source::editorText(snapshot.css));
                result.message=std::to_wstring(snapshot.loaded)+L" linked, "+std::to_wstring(snapshot.skipped)+
                    L" skipped. "+std::to_wstring(compiled.mapped)+L" of 8 colors. Review before saving.";
            });
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()),true); }
    }
    void loadCss(bp::fs::path file = {},bool library=false) {
        library=library || page_==kThemes;
        if (file.empty()) {
            const auto paths=chooseAddons(library ? L"Add themes" : L"Choose Quick CSS or a Vencord backup",
                library ? L"CSS themes and ZIPs\0*.css;*.zip\0\0" :
                L"Quick CSS, themes and backups\0*.css;*.zip;*.json\0Vencord backup\0*.json\0CSS themes and ZIPs\0*.css;*.zip\0\0",library);
            if (paths.empty()) return;
            if (paths.size()>1) { reviewAddons(paths); return; }
            file=paths.front();
        }
        try {
            if (!_wcsicmp(file.extension().c_str(),L".zip")) openArchive(file,bp::PluginArchive::Filter::themes,library);
            else if (!library && !_wcsicmp(file.extension().c_str(),L".json"))
                previewCss(bp::plugin_preferences::quickCss(file),false);
            else previewCss(bp::theme_source::read(file),library);
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()), true); }
    }
    void previewCss(bp::theme_source::Sheet sheet,bool library) {
        if (library) { installTheme(bp::theme_library::imported(std::move(sheet))); return; }
        const bool linked=sheet.skipped && !bp::linked_css::origins(sheet.css,sheet.imports).empty();
        const auto mapped=bp::quick_css::compile(theme_,sheet.css,linked ? bp::quick_css::Target::linkedPreview : bp::quick_css::Target::desktop).mapped;
        const auto editor=bp::wide(bp::theme_source::editorText(sheet.css,&sheet.imports));
        if (!theme_.quickCss.empty() && MessageBoxW(hwnd_, L"Replace the current CSS in the editor? Your saved theme stays unchanged until you save.",
                L"Import CSS", MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
        closeOptions();
        page_ = 5;
        if (archive_) { showArchive(nullptr); refreshPlugins(); }
        else layout();
        if (!SetWindowTextW(control(kCss), editor.c_str()) || !readCssEditor()) return;
        themeImages_=std::move(sheet.images);
        themeImports_=std::move(sheet.imports);
        showCssSummary();
        if (sheet.skipped) {
            const std::wstring summary=mapped ? std::to_wstring(mapped)+L" of 8 palette colors found." : L"No palette changes.";
            setMessage(summary+(linked ? L" Choose Load linked CSS to review sites." : L" External or conditional imports skipped."),true);
        }
        else if (sheet.files>1) setMessage(std::to_wstring(sheet.files)+L" CSS files combined. Review the preview, then save.");
        else setMessage(L"CSS imported. Review the preview, then save.");
        SetFocus(control(kCss));
    }
    void browseClient() {
        wchar_t filename[32768]{};
        OPENFILENAMEW picker{}; picker.lStructSize = sizeof(picker); picker.hwndOwner = hwnd_;
        picker.lpstrFilter = L"Windows executables\0*.exe\0\0"; picker.lpstrFile = filename;
        picker.nMaxFile = static_cast<DWORD>(std::size(filename)); picker.lpstrTitle = L"Select your native Phoenix executable";
        picker.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (GetOpenFileNameW(&picker)) {
            selectedClient_ = manualClient_ = filename; SetWindowTextW(control(kClientPath), filename);
            SendMessageW(control(kClientList), LB_SETCURSEL, static_cast<WPARAM>(-1), 0);
            updatePluginWindow();
            setMessage(L"Location selected. Choose Connect Phoenix to continue."); layout();
            if (IsWindowEnabled(control(kLaunch))) SetFocus(control(kLaunch));
        } else if (CommDlgExtendedError()) setMessage(L"Windows could not open the executable picker.", true);
    }
    void acceptClients(std::vector<bp::ClientInfo> found) {
        const bool wasMissing=needsPhoenixSetup();
        clients_ = std::move(found);
        scanned_ = true;
        selectedClient_=manualClient_;
        SendMessageW(control(kClientList), LB_RESETCONTENT, 0, 0);
        for (const auto& client : clients_) {
            const std::wstring item = client.channel + L"   " + client.version + (client.running ? L"   (open)" : L"");
            SendMessageW(control(kClientList), LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        }
        for (size_t n=0;n<clients_.size();++n) {
            if (!manualClient_.empty() && !bp::plugin_client::samePath(manualClient_,clients_[n].executable)) continue;
            if (manualClient_.empty() && !options_.channel.empty() && clients_[n].channel!=options_.channel) continue;
            SendMessageW(control(kClientList), LB_SETCURSEL, n, 0);
            selectedClient_ = clients_[n].executable;
            break;
        }
        SetWindowTextW(control(kClientPath), selectedClient_.c_str());
        updatePluginWindow();
        if (page_==3 && wasMissing!=needsPhoenixSetup()) layoutClientActions(pageLeft(),pageWidth());
    }
    void scanClients() {
        startJob(ResultKind::Scan, L"Looking for Phoenix...", [this](Result& result) { result.clients = model_.inspectClients(); });
    }
    const bp::options::Row* option(int slot) const {
        const auto index = firstOption_ + static_cast<size_t>(slot);
        return index < optionsRows_.size() ? &optionsRows_[index] : nullptr;
    }
#include "command_window.inc"
#include "addon_import_window.inc"
#include "betterdiscord_window.inc"
    void layoutOptions(int left, int content) {
        const bool open = page_ == 2 && !optionsId_.empty();
        move(kLogRefresh, left + content - 110, 120, 110, 36); show(kLogRefresh, open && viewingLog_);
        move(kLogText, left, 174, content, height_ - 302); show(kLogText,open && viewingLog_);
        if (open && pluginInfo_) pluginInfo_->layout(scale(left),scale(174),scale(content),scale(height_-302),scale(16));
        move(kOptionsBack, left, 120, 135, 36); show(kOptionsBack, open);
        const bool keys=open && pluginInfo_ && shortcutEditor_;
        move(kPluginShortcut,left+145,120,content-319,330); show(kPluginShortcut,keys);
        move(kGrantShortcut,left+content-164,120,164,36); show(kGrantShortcut,keys);
        move(kOptionsOpen, left + 145, 120, 150, 36); show(kOptionsOpen, open && canOpenOptions_);
        move(kOptionsPrev, left + content - 220, 120, 110, 36); show(kOptionsPrev, open && firstOption_ > 0);
        move(kOptionsNext, left + content - 98, 120, 98, 36); show(kOptionsNext, open && firstOption_ + 3 < optionsRows_.size());
        for (int i = 0; i < 3; ++i) {
            const auto* row = open ? option(i) : nullptr;
            const int y = 174 + 142 * i;
            const int right = left + content - 116;
            move(kOptionAction+i, right, y + (row && row->toggle() ? 44 : 71), 96, 36);
            move(kOptionText+i, left + 20, y + 71, content - 148, 36);
            move(kOptionChoice+i, left + 20, y + 71, content - 148, 250);
            show(kOptionAction+i, row && (row->toggle() || row->select() || row->field()));
            show(kOptionText+i, row && row->field());
            show(kOptionChoice+i, row && row->select());
        }
    }
    void displayOptions() {
        for (int i = 0; i < 3; ++i) {
            const auto* row = option(i);
            if (!row) continue;
            const auto caption = row->toggle() ? (row->value == L"true" ? L"On" : L"Off") : L"Apply";
            SetWindowTextW(control(kOptionAction+i), caption);
            if (row->field()) SetWindowTextW(control(kOptionText+i), row->value.c_str());
            if (row->select()) {
                const HWND list = control(kOptionChoice+i);
                SendMessageW(list, CB_RESETCONTENT, 0, 0);
                for (const auto& choice : row->choices)
                    SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.c_str()));
                SendMessageW(list, CB_SETCURSEL, static_cast<WPARAM>(_wtoi(row->value.c_str())), 0);
            }
        }
        layout();
    }
    void configurePlugin(bp::PluginInfo plugin) {
        if (busy_ || closing_ || updateRestarting_ || options_.noPluginWindows ||
            recovery_.paused() || !plugin.canConfigure() || !optionsId_.empty()) return;
        const auto name=plugin.name.empty() ? plugin.id : plugin.name;
        const auto message=L"Open settings for "+name+L"?\n\nThis runs code from "+
            plugin.entryFile.filename().wstring()+
            L" in a temporary process. Only open plugins you trust.\n\n"
            L"The plugin stays off. Changes to its settings are saved.";
        if (MessageBoxW(hwnd_,message.c_str(),L"Configure plugin",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)
            return;
        const auto* current=selectedPlugin();
        if (busy_ || closing_ || updateRestarting_ || page_!=2 || !current || !current->canConfigure() ||
            current->id!=plugin.id || current->entryFile!=plugin.entryFile || !optionsId_.empty()) return;
        // Only this explicit command may evaluate a disabled package. Snapshot
        // the manager state on its UI thread. Startup stays off that thread.
        optionsId_=plugin.id;
        optionsName_=name;
        layout();
        startJob(ResultKind::Configure,L"Opening settings...",
            [app=executablePath(),root=workspace_,owner=hwnd_,plugin=std::move(plugin),
             css=plugins_.panelCss(),appearance=plugins_.panelAppearance(),
             registry=plugins_.registrySnapshot()](Result& result) mutable {
                result.optionsOwner=plugin.id;
                auto worker=std::make_unique<bp::addon::Worker>();
                if (!worker->launch(app,root,plugin,owner,css,registry,true,appearance)) {
                    result.error=plugin.status.empty() ? L"Couldn't open this plugin's settings." : plugin.status;
                    return;
                }
                result.configuration=std::move(worker);
            });
    }
    void endConfiguration(const wchar_t* error=nullptr) {
        closeOptions();
        layout();
        if (GetForegroundWindow()==hwnd_) SetFocus(control(kPluginSettings));
        setMessage(error ? error : L"Settings closed. The plugin is still off.",error!=nullptr);
    }
    void pollConfiguration() {
        if (!configuration_ || !dialogDeadline_) return;
        switch (configuration_->dialog()) {
        case bp::addon::Channel::Closed: endConfiguration(); break;
        case bp::addon::Channel::Waiting:
            if (IsIconic(hwnd_) || !IsWindowVisible(hwnd_)) dialogDeadline_=GetTickCount64()+5000;
            else if (GetTickCount64()>=dialogDeadline_) endConfiguration(L"Could not display the settings editor.");
            break;
        case bp::addon::Channel::Open: break;
        }
    }
    void closeOptions() {
        KillTimer(hwnd_, kOptionsTimer);
        configuration_.reset();
        dialogDeadline_=0;
        resetCommands();
        if (viewingLog_) SetWindowTextW(control(kLogText), L"");
        pluginInfo_.reset();
        shortcutEditor_=false;
        if (preparingOptions_) cancelLinks_.store(true);
        viewingLog_ = canOpenOptions_ = optionsNeedSource_ = false;
        optionsId_.clear(); optionsName_.clear(); optionsRows_.clear();
        firstOption_ = 0; optionsDeadline_ = 0;
    }
    void requestOptions(const std::string& request) {
        if (optionsDeadline_) return;
        const bool sent=configuration_ ? configuration_->requestView(request,bp::addon::Channel::Edit) :
            commandScreen_ ? plugins_.requestCommands(optionsId_,request) :
            viewingLog_ ? plugins_.requestLog(optionsId_) : plugins_.requestSettings(optionsId_,request);
        if (!sent) {
            closeOptions(); layout();
            setMessage(L"Could not reach the plugin. Reload it and try again.", true);
            return;
        }
        optionsDeadline_ = GetTickCount64() + 2500;
        SetTimer(hwnd_, kOptionsTimer, 30, nullptr);
        if (commandScreen_) {
            if (commandScreen_->pending==bp::commands::Request::openDraft) {
                // Leave the plugin list in place for this single round trip.
                EnableWindow(control(kPluginCommands),FALSE);
                setMessage(L"Opening your local draft...");
                return;
            }
            const bool running=commandScreen_->pending==bp::commands::Request::run;
            setMessage(running?L"Running command locally...":L"Loading commands...");
        } else setMessage(viewingLog_ ? L"Reading log..." : (request.empty() || request == "dialog" || request == "cached-dialog") ? L"Loading settings..." : L"Saving...");
        layout();
    }
    void pollOptions() {
        if (!optionsDeadline_) return;
        std::string response;
        const bool received = configuration_ ? configuration_->pollView(response) : plugins_.pollView(optionsId_, response);
        if (!received && GetTickCount64() < optionsDeadline_) return;
        KillTimer(hwnd_, kOptionsTimer);
        optionsDeadline_ = 0;
        try {
            if (commandScreen_) {
                if (!received) throw std::runtime_error("Command timed out");
                showCommandReply(response);
                return;
            }
            if (viewingLog_) {
                const auto edit = control(kLogText);
                if (!received || !SetWindowTextW(edit, response.empty() ? L"No messages yet." : bp::wide(response).c_str()))
                    throw std::runtime_error("Log unavailable");
                const auto end = GetWindowTextLengthW(edit);
                SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(end), end);
                SendMessageW(edit, EM_LINESCROLL, 0, SendMessageW(edit, EM_GETLINECOUNT, 0, 0));
                setMessage(L"");
                layout();
                return;
            }
            auto reply = bp::options::parse(response);
            if (configuration_ && reply.dialog && reply.error.empty()) {
                dialogDeadline_=GetTickCount64()+5000;
                SetTimer(hwnd_,kOptionsTimer,120,nullptr);
                setMessage(L"Editing settings. The plugin is still off.");
                layout();
                return;
            }
            if (reply.dialog || (reply.rows.empty() && !reply.error.empty())) {
                closeOptions();
                layout();
                if (!reply.error.empty()) { setMessage(reply.error, true); return; }
                const auto client = pluginClient_.target.current();
                if (!client) { setMessage(L"Open Phoenix to view this plugin's settings.", true); return; }
                // Only finish the user's foreground Settings command. A delayed
                // response must never steal focus from an unrelated window.
                if (GetForegroundWindow()==hwnd_) {
                    if (IsIconic(client)) ShowWindowAsync(client, SW_RESTORE);
                    SetForegroundWindow(client);
                }
                setMessage(L"Settings opened in Phoenix.");
                return;
            }
            const bool opening = optionsRows_.empty();
            if (opening && reply.error.empty()) {
                // If the plugin supplies only a page, Settings should go straight
                // there. Keep inline options and source preparation in the manager.
                const bool direct = configuration_ || (reply.rows.empty() && pluginClient_.target.current());
                if (direct && !canOpenOptions_ && reply.canOpen && !reply.needsSource) {
                    canOpenOptions_ = true; // Never redirect a second time on a non-dialog reply.
                    requestOptions("dialog");
                    return;
                }
                if (configuration_ && reply.rows.empty() && !reply.canOpen) {
                    endConfiguration(L"This plugin has no visible settings.");
                    return;
                }
            }
            canOpenOptions_ = reply.canOpen;
            optionsNeedSource_ = reply.needsSource;
            optionsRows_ = std::move(reply.rows);
            if (firstOption_ >= optionsRows_.size()) firstOption_ = 0;
            displayOptions();
            if (!reply.error.empty()) setMessage(reply.error, true);
            else if (reply.restart && !configuration_) setMessage(L"Saved. Reload the plugin to apply this change.");
            else setMessage(opening ? L"" : L"Saved.");
        } catch (...) {
            const bool commands=commandScreen_.has_value();
            const bool log = viewingLog_;
            closeOptions(); layout();
            setMessage(commands ? L"No command reply. Check the plugin before retrying." :
                log ? L"Could not read the plugin log. Try reloading the plugin." : L"Could not confirm settings. Reload the plugin and check its values.", true);
        }
    }
    void applyOption(int slot) {
        const auto* row = option(slot);
        if (!row || row->disabled || optionsDeadline_) return;
        std::wstring input;
        if (row->toggle()) input = row->value == L"true" ? L"false" : L"true";
        else if (row->select()) input = std::to_wstring(SendMessageW(control(kOptionChoice+slot), CB_GETCURSEL, 0, 0));
        else if (row->field()) {
            const auto edit = control(kOptionText+slot);
            std::vector<wchar_t> buffer(static_cast<size_t>(GetWindowTextLengthW(edit)) + 1);
            GetWindowTextW(edit, buffer.data(), static_cast<int>(buffer.size()));
            input = buffer.data();
        } else return;
        try { requestOptions(bp::options::request(*row, input)); }
        catch (...) { setMessage(L"Could not send this value.", true); }
    }
    void paintOptions(HDC dc, int left, int content) {
        if (optionsRows_.empty() && !optionsDeadline_ && !busy_ && !configuration_)
            label(dc, canOpenOptions_ ? L"Open in Phoenix to see this plugin’s panel." : L"No visible options.", left, 184, content);
        if (optionsRows_.size() > 3)
            label(dc, std::to_wstring(firstOption_ / 3 + 1) + L" of " + std::to_wstring((optionsRows_.size()+2)/3),
                  left + (canOpenOptions_ ? 305 : 156), 126, canOpenOptions_ ? 75 : 150);
        for (int i = 0; i < 3; ++i) {
            const auto* row = option(i);
            if (!row) break;
            const int y = 174 + 142 * i;
            roundedRect(dc, rect(left, y, content, 126), palette_.card, palette_.border, scale(14));
            const int span = content - (row->toggle() ? 156 : 40);
            const auto suffix = row->disabled ? L"  ·  Disabled" :
                row->kind == L"component" && canOpenOptions_ ? L"  ·  Open in Phoenix" :
                (!row->toggle() && !row->select() && !row->field()) ? L"  ·  Unsupported control" : L"";
            label(dc, row->title + suffix, left + 20, y + 12, span, 24, true, palette_.text);
            text(dc, row->description, rect(left + 20, y + 39, span, row->toggle() ? 76 : 30),
                 row->toggle() ? body_ : small_, palette_.muted, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    void openOptionsEditor() {
        if (preparingOptions_) {
            cancelLinks_.store(true);
            setMessage(L"Cancelling...");
            refreshEnabled();
            return;
        }
        if (!canOpenOptions_ || optionsId_.empty() || optionsDeadline_ || busy_ || closing_ || updateRestarting_) return;
        if (!configuration_ && !pluginClient_.target.current()) {
            setMessage(L"Open Phoenix first, then try again.",true);
            return;
        }
        if (!optionsNeedSource_) { requestOptions("dialog"); return; }
        preparingOptions_=true;
        cancelLinks_.store(false);
        startJob(ResultKind::SettingViews,L"Preparing Vencord controls...",[this,id=optionsId_](Result& result) {
            result.optionsOwner=id;
            prepareVencordFiles();
        });
    }
    void prepareVencordFiles() {
        bool cached=false;
        const auto bytes=bp::repository::verifiedSource(model_,cancelLinks_,[this](const auto& source,size_t limit) {
            return bp::linked_css::Download(cancelLinks_)(source,limit);
        },cached);
        if (!cached && !cancelLinks_.load() && !model_.cacheRepository(bytes))
            throw std::runtime_error("Could not save Vencord files. Check the data folder and try again.");
    }
    void selectCatalogPlugin(const bp::repository::Assessment& target) {
        const auto it=std::find_if(catalog_.begin(),catalog_.end(),[&](const auto& item) {
            return item.assessment.folder==target.folder;
        });
        const auto list=control(kPluginList);
        const auto name=it==catalog_.end() ? std::wstring(target.folder.begin(),target.folder.end()) : it->name;
        SendMessageW(control(kCatalogFilter),CB_SETCURSEL,0,0);
        SetWindowTextW(control(kPluginSearch),name.substr(0,128).c_str());
        refreshArchive();
        // The sorted result row is not the archive entry number.
        LRESULT selection=LB_ERR;
        if (it!=catalog_.end()) {
            const auto wanted=std::distance(catalog_.begin(),it);
            const auto size=SendMessageW(list,LB_GETCOUNT,0,0);
            for (LRESULT row=0;row<size;++row)
                if (SendMessageW(list,LB_GETITEMDATA,row,0)==wanted) { selection=row; break; }
        }
        SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(selection),0);
        refreshEnabled();
        if (selection==LB_ERR)
            setMessage(L"That plugin is unavailable in this catalog. Try a different search.",true);
    }
    void browseRepository(const bp::repository::Assessment* target=nullptr) {
        if (browsing_) {
            cancelLinks_.store(true);
            setMessage(L"Cancelling...");
            refreshEnabled();
            return;
        }
        if (page_!=2 || archive_ || !optionsId_.empty() || busy_ || closing_ || updateRestarting_) return;
        browsing_=true;
        cancelLinks_.store(false);
        startJob(ResultKind::Repository,L"Opening the Vencord source...",[this,target](Result& result) {
            result.repositoryTarget=target;
            result.catalog=bp::repository::browse(model_,cancelLinks_,[this](const auto& source,size_t limit) {
                return bp::linked_css::Download(cancelLinks_)(source,limit);
            });
        });
    }
    void openArchive(const bp::fs::path& source,bp::PluginArchive::Filter filter,bool library=false) {
        auto archive=std::make_unique<bp::PluginArchive>(source,filter);
        const auto& entries=archive->entries();
        if (entries.size()==1 && entries.front().theme) {
            previewCss(bp::theme_archive::read(*archive,0),library);
            return;
        }
        closeOptions();
        archiveFromCss_=filter==bp::PluginArchive::Filter::themes;
        archiveToThemes_=library;
        page_=2;
        showArchive(std::move(archive));
        refreshArchive();
        setMessage(archiveFromCss_ ? L"Choose a stylesheet to preview." : L"Themes open in Quick CSS. Plugins start disabled.");
        if (GetForegroundWindow()==hwnd_) SetFocus(control(kPluginSearch));
    }
    void showArchive(std::unique_ptr<bp::PluginArchive> archive,std::vector<bp::repository::Details> details={}) {
        archive_ = std::move(archive);
        catalog_=std::move(details);
        const auto filter=control(kCatalogFilter);
        SendMessageW(filter,CB_RESETCONTENT,0,0);
        if (!catalog_.empty()) {
            const wchar_t* titles[]={L"All plugins",L"Startup passed",L"Active settings",L"Commands found",L"Startup blocked",
                L"Edit while off",L"Partial editors",L"Local drafts",L"Key listeners",L"Voice panel",L"Title bar",
                L"Needs layout",L"Needs menus",L"Needs account",L"Needs messages",L"Needs server list",
                L"Needs a plugin",L"Needs network",L"Menu registered"};
            for (unsigned i=0;i<std::size(titles);++i) {
                const auto count=std::count_if(catalog_.begin(),catalog_.end(),
                    [i](const auto& info) { return info.assessment.matches(i); });
                const auto label=std::wstring(titles[i])+L" ("+std::to_wstring(count)+L")";
                SendMessageW(filter,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendMessageW(filter,CB_SETCURSEL,0,0);
        }
        SetWindowTextW(control(kArchiveAdd),catalog_.empty() ? L"Add selected" : L"Install plugin");
        SetWindowTextW(control(kArchiveBack),catalog_.empty() ? L"Cancel" : L"Back");
        const auto search = control(kPluginSearch);
        SendMessageW(search, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(
            !catalog_.empty() ? L"Search names and descriptions" :
            archive_ ? (archive_->isFolder() ? L"Search this repository" : L"Search this ZIP") : L"Search plugins or authors"));
        SetWindowTextW(search,L"");
        layout();
    }
    static std::wstring searchName(std::wstring value) {
        std::erase_if(value,[](wchar_t c) { return c==L' ' || c==L'-' || c==L'_' || c==L'.'; });
        return value;
    }
    void refreshArchive() {
        const HWND list = control(kPluginList);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        wchar_t filter[129]{};
        GetWindowTextW(control(kPluginSearch),filter,129);
        const auto& entries = archive_->entries();
        const auto compact=searchName(filter);
        const auto status=static_cast<unsigned>(SendMessageW(control(kCatalogFilter),CB_GETCURSEL,0,0));
        const auto match=[](const std::wstring& text,const wchar_t* part) {
            return text.empty() || !*part ? -1 : FindStringOrdinal(FIND_FROMSTART,text.c_str(),-1,part,-1,TRUE);
        };
        // Keep source indices in the list even when hits are ranked. Selecting
        // a description match must compile that module, not the displayed row.
        struct Row { size_t index; std::wstring text; };
        std::array<std::vector<Row>,4> groups;
        for (size_t i=0; i<entries.size(); ++i) {
            const auto& item = entries[i];
            const auto* info=i<catalog_.size() ? &catalog_[i] : nullptr;
            if (info && !info->assessment.matches(status)) continue;
            const auto name = info ? info->name : bp::wide(item.label);
            unsigned priority=0;
            if (filter[0]) {
                const auto normalized=searchName(name);
                const auto found=match(normalized,compact.c_str());
                if (found==0) priority=normalized.size()==compact.size() ? 0 : 1;
                else if (found>0 || match(name,filter)>=0 || (info && match(bp::wide(item.label),filter)>=0)) priority=2;
                else if (info && match(info->description,filter)>=0) priority=3;
                else continue;
            }
            groups[priority].push_back({i,L"  "+name+L"   ·   "+(info ? std::wstring(info->assessment.label())+L"   ·   "+info->assessment.editorHint()+info->description+L"   ·   "+info->assessment.summary() : item.type())});
        }
        for (const auto& rows:groups) for (const auto& row:rows) {
            const auto at=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row.text.c_str()));
            if (at>=0) SendMessageW(list,LB_SETITEMDATA,at,static_cast<LPARAM>(row.index));
        }
        SendMessageW(list,LB_SETCURSEL,0,0);
        refreshEnabled();
        invalidate();
    }
    const bp::PluginInfo* selectedPlugin() const {
        if (archive_) return nullptr;
        const HWND list = control(kPluginList);
        const auto row = SendMessageW(list, LB_GETCURSEL, 0, 0);
        if (row == LB_ERR) return nullptr;
        const auto index = static_cast<size_t>(SendMessageW(list, LB_GETITEMDATA, row, 0));
        return index < pluginList_.size() ? &pluginList_[index] : nullptr;
    }
    bool readModuleStatus() {
        bool changed=false;
        for (auto& item:pluginList_) {
            const auto next=item.running && item.runtime==L"js" ? plugins_.pendingModules(item.id) : 0u;
            changed |= (item.pendingModules==0)!=(next==0);
            item.pendingModules=next;
        }
        return changed;
    }
    std::wstring pluginState(const bp::PluginInfo& plugin) const {
        if (plugin.running) return plugin.pendingModules ? L"Waiting for components" : L"Running";
        if (recovery_.paused() && plugin.enabled) return L"Paused";
        return plugin.status;
    }
    static std::wstring pluginType(const bp::PluginInfo& plugin) {
        std::wstring kind = plugin.singleFile && plugin.entryFile.filename().wstring().ends_with(L".vencord.js")
            ? L"Vencord" : plugin.folderPackage ? L"JS folder" : plugin.runtime == L"js" ? L"JS" :
                plugin.runtime.empty() && !plugin.available ? L"Folder" : L"Native DLL";
        if (plugin.capabilities & BPH_CAP_MEDIA_CONTROL) kind += L" · media controls";
        else if (plugin.capabilities & BPH_CAP_MEDIA_READ) kind += L" · media information";
        return kind;
    }
    static std::wstring summaryLine(const bp::PluginInfo& plugin) {
        if (!plugin.running && !plugin.status.empty() && plugin.status!=L"Disabled" &&
            plugin.status!=L"Ready to start") return plugin.status;
        if (!plugin.description.empty()) return plugin.description;
        if (!plugin.author.empty()) return L"By "+plugin.author;
        if (!plugin.dependencies.empty()) return L"Requires "+plugin.dependencies.front()+
            (plugin.dependencies.size()>1 ? L" and other plugins." : L".");
        return plugin.entryFile.filename().wstring();
    }
    void showPluginInfo() {
        if (page_!=2 || busy_ || importReview_ || archive_ || !optionsId_.empty()) return;
        const auto* p=selectedPlugin();
        if (!p) return;
        const auto title=p->name.empty() ? p->id : p->name;
        auto pane=std::make_unique<bp::desktop::PluginDetails>();
        pane->heading(L"Status");
        pane->note(pluginState(*p));
        if (p->running && p->pendingModules) {
            pane->field(L"Pending lookups",std::to_wstring(p->pendingModules));
            pane->note(L"The plugin started, but some features may be missing. "
                L"It is waiting for components that Phoenix may not provide. "
                L"Other features can still work.");
        }
        pane->note(p->description);
        pane->heading(L"About this copy");
        pane->field(L"Author",p->author);
        pane->field(L"Version",p->version);
        pane->field(L"Format",p->singleFile && p->entryFile.filename().wstring().ends_with(L".plugin.js")
            ? std::wstring(L"BetterDiscord") : pluginType(*p));
        pane->field(L"Plugin ID",p->id);
        pane->field(L"File",p->entryFile.filename().wstring());
        if (!p->dependencies.empty()) pane->heading(L"Linked plugins");
        for (const auto& id:p->dependencies) {
            std::wstring state;
            if (const auto rule=p->versionRules.find(id); rule!=p->versionRules.end())
                state=rule->second+L"   ·   ";
            const auto peer=std::find_if(pluginList_.begin(),pluginList_.end(),
                [&](const auto& item){return item.id==id && item.available;});
            if (peer==pluginList_.end()) state+=L"Not installed";
            else {
                if (!peer->version.empty()) state+=L"Installed "+peer->version+L"   ·   ";
                state+=peer->running ? L"Running" : peer->enabled ? L"Enabled" : L"Off";
            }
            pane->field(id,state);
        }
        pane->heading(L"Access");
        if (!p->available) pane->note(L"Unavailable. Check the installed files.");
        else if (p->runtime!=L"js") pane->note(L"Native code runs inside BetterPhoenix with full app access.");
        else {
            pane->note(L"JavaScript runs in a separate process. Only enable code you trust.");
            if (p->capabilities & BPH_CAP_SETTINGS) pane->note(L"• Save local plugin settings");
            if (p->capabilities & BPH_CAP_CLIENT_WINDOW) pane->note(L"• Read the client window bounds");
            if (p->capabilities & BPH_CAP_OVERLAY) pane->note(L"• Draw plugin windows");
            if (p->capabilities & BPH_CAP_MEDIA_READ) pane->note(L"• Read media playback information");
            if (p->capabilities & BPH_CAP_MEDIA_CONTROL) pane->note(L"• Control media playback");
        }
        const bool showKeys=receivesShortcuts(p) || std::any_of(savedShortcuts_.begin(),savedShortcuts_.end(),
            [&](const auto& item){ return item.second.plugin==p->id; });
        if (showKeys) {
            if (canOpenSelection(p)) {
                pane->heading(L"Selected text shortcut");
                pane->note(L"Choose a key, then close details. In Phoenix, select text in an editable field and press the key. Review before sharing with this plugin. Select an allowed key to remove it.");
            } else {
                pane->heading(L"Phoenix shortcuts");
                pane->note(L"Allow the shortcut your plugin uses. Choose an allowed key to remove it.");
            }
        }
        if (!pane->create(hwnd_,kPluginReport,body_,palette_.card,palette_.text,palette_.muted,palette_.accent)) {
            setMessage(L"Could not open plugin details. Try reopening BetterPhoenix.",true);
            return;
        }
        optionsId_=p->id.empty() ? L"(unavailable)" : p->id;
        optionsName_=title.empty() ? L"Plugin details" : title;
        pluginInfo_=std::move(pane);
        shortcutEditor_=showKeys;
        if (showKeys) fillShortcutChoices();
        layout();
        pluginInfo_->focus();
    }
    void refreshPlugins(std::wstring preferred = {}, bool rescan = true) {
        if (archive_) { refreshArchive(); return; }
        if (const auto* current = selectedPlugin(); current && preferred.empty()) preferred = current->id;
        if (rescan) {
            pluginList_=plugins_.scan();
            readModuleStatus();
            verifyShortcutSources();
            syncShortcuts();
        }
        syncPluginColors();
        wchar_t filter[129]{};
        GetWindowTextW(control(kPluginSearch), filter, 129);
        const HWND list = control(kPluginList);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        LRESULT chosen = 0;
        for (size_t index = 0; index < pluginList_.size(); ++index) {
            const auto& plugin = pluginList_[index];
            const std::wstring item = plugin.name.empty() ? plugin.id : plugin.name;
            const auto fields = item + L" " + plugin.id + L" " + plugin.author;
            if (filter[0] && FindStringOrdinal(FIND_FROMSTART, fields.c_str(), -1, filter, -1, TRUE) < 0) continue;
            const auto type = pluginType(plugin);
            const auto version = plugin.version.empty() ? L"" : L"   v" + plugin.version;
            const std::wstring line = L"  " + item + version + L"   ·   " + type + L"   ·   " +
                pluginState(plugin);
            const auto row = SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            if (row < 0) continue;
            SendMessageW(list, LB_SETITEMDATA, row, static_cast<LPARAM>(index));
            if (plugin.id == preferred) chosen = row;
        }
        SendMessageW(list, LB_SETCURSEL, chosen, 0);
        refreshEnabled(); invalidate();
    }
    void offerPluginData(uint32_t request) {
        // Workers can only identify an entry in this build's data catalog.
        // They never supply prompt text, a download destination or a host.
        if (!request || request>std::size(bp::data_files::catalog) || busy_ || closing_) return;
        const auto item=bp::data_files::catalog[request-1];
        const auto name=bp::wide(std::string(item.name));
        const auto message=L"This plugin needs "+name+L" ("+std::to_wstring((item.bytes+1023)/1024)+
            L" KiB). Download a verified copy from "+bp::wide(std::string(item.host))+
            L"?\n\nThe manager will keep it in your portable data folder for offline use. "
            L"Your draft stays on this computer. The plugin stays off until you enable it.";
        if (MessageBoxW(hwnd_,message.c_str(),L"Download plugin data?",
                MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) {
            setMessage(L"Download skipped. The plugin is off.");
            return;
        }
        if (busy_ || closing_ || updateRestarting_) return;
        cancelLinks_.store(false);
        startJob(ResultKind::PluginData,L"Downloading plugin data...",[this,item](Result&) {
            bp::linked_css::Download fetch(cancelLinks_);
            const bp::linked_css::Link source{std::string(item.host),std::string(item.path),
                bp::linked_css::Resource::jsonData};
            auto bytes=fetch(source,item.bytes);
            if (cancelLinks_.load()) throw std::runtime_error("Download cancelled. The plugin is off.");
            model_.cachePluginData(item.address,bytes);
        });
    }
    void changePlugin(const bp::PluginInfo& plugin,bool reload,const std::wstring& owner={},
                      const bp::compat::PluginRequest* request=nullptr) {
        const bool enable=!plugin.enabled;
        if (recovery_.paused() && (enable || reload)) return;
        const auto id=plugin.id;
        const auto name=plugin.name;
        const auto changes=reload ? bp::PluginPlan{} : plugins_.plan(id,enable);
        if (!changes.error.empty()) { setMessage(changes.error,true); return; }
        if (!owner.empty() || !changes.also.empty()) {
            const std::wstring action=reload ? L"Reload" : enable ? L"Enable" : L"Disable";
            const auto describe=[](const bp::PluginInfo& item) {
                auto text=item.id;
                if (item.runtime.empty()) text+=L"  (native code with full app access)";
                else if (item.capabilities&BPH_CAP_MEDIA_CONTROL) text+=L"  (media controls)";
                else if (item.capabilities&BPH_CAP_MEDIA_READ) text+=L"  (media information)";
                return text;
            };
            std::wstring message;
            if (!owner.empty()) message=owner+L" requested this change.\n\n"+action+L" "+describe(plugin)+L"?";
            if (!changes.also.empty()) {
                if (!message.empty()) message+=L"\n\n";
                message+=name+(enable ? L" needs these plugins." : L" is used by these plugins.");
                for (const auto& key:changes.also) {
                    const auto peer=std::find_if(pluginList_.begin(),pluginList_.end(),
                        [&](const auto& item){return item.id==key;});
                    if (peer==pluginList_.end()) { refreshPlugins(id); return; }
                    message+=L"\n\n•  "+describe(*peer);
                }
                message+=L"\n\n"+action+L" them together?";
            }
            const auto title=owner.empty() ? action+L" linked plugins?" : std::wstring(L"Review plugin change");
            if (MessageBoxW(hwnd_,message.c_str(),title.c_str(),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) {
                if (!owner.empty()) setMessage(L"Request declined. Your plugins are unchanged.");
                return;
            }
        }
        if (request) {
            refreshPlugins(owner);
            if (!plugins_.requestCurrent(owner,*request)) {
                setMessage(L"The plugin list changed. Please try the shortcut again.");
                return;
            }
        }
        const auto preferred=owner.empty() ? id : owner;
        if (reload) {
            if (plugins_.reload(id)) setMessage(L"Reloaded "+name+L".");
            else setMessage(plugins_.status(id),true);
            refreshPlugins(preferred);
            return;
        }
        if (busy_ || closing_ || updateRestarting_ || plugins_.switching()) return;
        auto persist=plugins_.prepareSwitch(id,enable,changes.also);
        if (!persist) {
            const auto data=enable && !request && owner.empty() ? plugins_.requestedData(id) : 0;
            setMessage(plugins_.status(id),true);
            refreshPlugins(preferred);
            if (data) offerPluginData(data);
            return;
        }
        // The UI owns all plugin state. The job writes one transaction and
        // returns the outcome. Keep responding to input and repaint while
        // Windows flushes it, including on slow external drives.
        try {
            startJob(ResultKind::PluginSwitch,L"Saving plugin changes...",
                [save=std::move(persist),name,enable](Result& result) {
                    result.message=(enable ? L"Enabled " : L"Disabled ")+name+L".";
                    save();
                });
        } catch (...) {
            busy_=false;
            plugins_.finishSwitch(false);
            setMessage(L"Could not start saving the plugin change.",true);
            refreshPlugins(preferred);
            return;
        }
        if (enable) syncPluginColors();
    }
    void resumePlugins() {
        if (!recovery_.paused() || busy_ || closing_ || updateRestarting_ ||
            page_!=2 || archive_ || importReview_ || !optionsId_.empty()) return;
        if (!recovery_.resume(workspace_)) {
            setMessage(L"Could not record plugin startup. Check the data folder and try again.",true);
            return;
        }
        plugins_.scan();
        plugins_.startEnabled();
        recovery_.ready(GetTickCount64());
        refreshPlugins();
        updateNativeStatus();
        layout();
        SetFocus(control(kPluginList));
        setMessage(plugins_.hasRunning() ? L"Plugins resumed." : L"No plugins are running.");
    }
    void togglePlugin(bool reload=false) {
        const auto* plugin=selectedPlugin();
        if (!plugin || !plugin->available) { setMessage(L"Select an available plugin first.",true); return; }
        changePlugin(*plugin,reload);
    }
    void reviewPlugin() {
        const auto* plugin=selectedPlugin();
        if (!plugin || !plugin->running || busy_ || updateRestarting_) return;
        const auto owner=plugin->id;
        const auto request=plugins_.takeRequest(owner);
        refreshPanelAction();
        if (request) {
            const auto target=std::find_if(pluginList_.begin(),pluginList_.end(),[&](const auto& item) {
                return item.available && bp::utf8(item.id)==request->id &&
                       item.enabled!=(request->action==bp::compat::PluginAction::Enable);
            });
            if (target!=pluginList_.end()) {
                changePlugin(*target,request->action==bp::compat::PluginAction::Reload,owner,&*request);
                return;
            }
        }
        setMessage(L"That request has expired. Your plugins are unchanged.");
    }
    void removeScript() {
        const auto* plugin = selectedPlugin();
        if (!plugin || !plugin->removable()) return;
        try {
            removedScript_ = plugins_.archiveScript(plugin->id);
            setMessage(L"Removed " + plugin->name + L". A backup and your settings were kept.");
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()), true); }
        refreshPlugins();
    }
    void pluginAdded(const std::wstring& id) {
        closeOptions();
        page_ = 2;
        showArchive(nullptr);
        refreshPlugins(id);
        setMessage(L"Added " + id + L". Enable it when you trust the source.");
        SetFocus(control(kPluginList));
    }
    void addSelected() {
        if (!archive_ || busy_) return;
        const auto list = control(kPluginList);
        const auto row = SendMessageW(list, LB_GETCURSEL, 0, 0);
        if (row == LB_ERR) return;
        const auto index = static_cast<size_t>(SendMessageW(list, LB_GETITEMDATA, row, 0));
        try {
            if (archive_->entries().at(index).theme) previewCss(bp::theme_archive::read(*archive_,index),archiveToThemes_);
            else pluginAdded(plugins_.installArchive(*archive_,index));
        }
        catch (const std::exception& error) { setMessage(bp::wide(error.what()),true); }
    }
    static bool repositoryFolder(const bp::fs::path& path) {
        std::error_code error;
        return bp::fs::is_directory(path / L"src" / L"plugins",error);
    }
    void installScript(bp::fs::path source = {}) {
        if (source.empty()) {
            const auto paths=chooseAddons(L"Add local plugins",
                L"Plugin files\0*.zip;*.plugin.js;*.ts;*.tsx;index.js;index.jsx;manifest.json;plugin.json;package.json\0Vencord repository\0package.json\0Plugin ZIPs\0*.zip\0Folder manifests\0manifest.json;plugin.json\0BetterDiscord plugins\0*.plugin.js\0Vencord plugins\0*.ts;*.tsx;index.jsx;index.js\0\0",true);
            if (paths.empty()) return;
            if (paths.size()>1) { reviewAddons(paths); return; }
            source=paths.front();
        }
        try {
            if (bp::vencord::singleEntry(source) && !bp::fs::is_directory(source)) {
                reviewAddons({source}); return;
            }
            if (source.filename()==L"package.json") {
                if (!repositoryFolder(source.parent_path()))
                    throw std::runtime_error("Choose package.json at the root of the Vencord repository.");
                source=source.parent_path();
            }
            if (!_wcsicmp(source.extension().c_str(), L".zip") || repositoryFolder(source)) {
                openArchive(source,bp::PluginArchive::Filter::addons);
                return;
            }
            if (bp::fs::is_directory(source) && !bp::theme_source::pluginFolder(source)) {
                reviewAddons({source});
                return;
            }
            const auto id = plugins_.installScript(source, source == removedScript_);
            if (source == removedScript_) removedScript_.clear();
            pluginAdded(id);
        } catch (const std::exception& error) { setMessage(bp::wide(error.what()), true); }
    }
    void save() {
        if (!readCssEditor()) return;
        wchar_t value[161]{}; GetWindowTextW(control(kThemeName), value, static_cast<int>(std::size(value)));
        theme_.name = value;
        const auto snapshot = theme_;
        startJob(ResultKind::Save, L"Saving your theme...", [this, snapshot](Result& result) { result.revision = model_.save(snapshot,&result.pinnedColors); result.savedTheme = snapshot; });
    }
    void exportTheme() {
        if (!readCssEditor()) return;
        const auto snapshot = theme_;
        startJob(ResultKind::Export, L"Preparing the native theme bundle...", [this, snapshot](Result& result) { result.output = model_.exportTheme(snapshot); });
    }
    bool canWaitForClient() const {
        return !pluginClient_.ambiguous && pluginClient_.target.handle &&
            bp::plugin_client::samePath(selectedClient_,pluginClient_.target.executable);
    }
    void cancelConnect() {
        if (!quitWait_.pending()) return;
        quitWait_.cancel();
        refreshEnabled();
        updatePluginWindow();
        setMessage(L"Connection canceled.");
    }
    void connect() {
        if (page_!=3 || busy_ || closing_ || updateRestarting_) return;
        if (quitWait_.pending()) { cancelConnect(); return; }
        // Recheck the selection before acting on a potentially stale button.
        const auto selected=selectedClient_;
        const auto target=pluginClient_.target;
        updateNativeStatus();
        if (busy_ || !bp::plugin_client::samePath(selected,selectedClient_) || pluginClient_.ambiguous ||
            target.pid!=pluginClient_.target.pid || target.created!=pluginClient_.target.created) {
            setMessage(L"Check the selected Phoenix version and try again.",true);
            return;
        }
        if (!canWaitForClient()) { launch(false); return; }
        if (!quitWait_.begin(pluginClient_,selectedClient_,GetTickCount64())) {
            setMessage(L"Could not follow this window. Quit Discord from the tray, then choose Connect Phoenix.",true);
            return;
        }
        refreshEnabled();
        updatePluginWindow();
        setMessage(L"Waiting up to two minutes. Leaving Client or closing BetterPhoenix cancels.");
    }
    void checkConnect() {
        using Result=bp::plugin_client::QuitWait::Result;
        if (!quitWait_.pending()) return;
        if (page_!=3 || (!options_.settings && !IsWindowVisible(hwnd_)) || closing_ || updateRestarting_ ||
            busy_ || (pluginClient_.unknownBuild && !pluginClient_.target.handle)) { cancelConnect(); return; }
        const auto result=quitWait_.poll(pluginClient_,selectedClient_,GetTickCount64());
        if (result==Result::waiting) return;
        refreshEnabled();
        if (result==Result::ready) { launch(false,true); return; }
        updatePluginWindow();
        setMessage(result==Result::expired ? L"Still open. Choose Connect after quit to try again." :
            result==Result::changed ? L"Phoenix changed. Check the selected version and try again." :
            L"Discord did not exit normally. Choose Connect Phoenix when ready.",true);
    }
    void launch(bool dryRun, bool afterQuit=false) {
        if (!readCssEditor()) return;
        if (selectedClient_.empty()) { setMessage(L"Choose a native Phoenix executable first.", true); return; }
        const auto executable = selectedClient_;
        const auto snapshot = theme_;
        startJob(ResultKind::Launch, dryRun ? L"Validating the selected files..." : L"Starting the selected Phoenix client...", [this, executable, snapshot, dryRun, afterQuit](Result& result) {
            if (afterQuit) bp::requireStoppedClient(model_.inspectClients(),executable);
            if (!dryRun) { result.revision = model_.save(snapshot,&result.pinnedColors); result.savedTheme = snapshot; }
            model_.launchClient(executable, dryRun);
            result.message = dryRun ? L"File validation passed. No Discord process was started or modified." : L"Waiting for Phoenix to connect...";
        });
    }
    void open(const bp::fs::path& file) {
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", file.c_str(), nullptr, model_.root().c_str(), SW_SHOWNORMAL));
        if (result <= 32) setMessage(L"Windows could not open " + file.filename().wstring() + L". The file is inside your workspace.", true);
    }
#include "palette_controls.inc"
    void command(int id, int notification) {
        if (finderCommand(id,notification)) return;
        if (id==kPluginShortcut && notification==CBN_SELCHANGE) { refreshEnabled(); return; }
        if (id==kGrantShortcut && notification==BN_CLICKED) { changeShortcut(); return; }
        // Navigation only. The existing Client page owns selection,
        // confirmation and cancellation if the window changes.
        const bool sync=id==kSyncPanels;
        if (sync) {
            if (notification!=BN_CLICKED || busy_ || closing_ || updateRestarting_ || !needsPanelSync()) return;
            id=kNavFirst+3;
        }
        if (id >= kNavFirst && id < kNavFirst + static_cast<int>(kPageNames.size())) {
            if (installingAddons_) return;
            const bool fromEditor=page_==5 && IsWindowVisible(control(kCss));
            if (fromEditor && !readCssEditor()) return;
            if (id!=kNavFirst+3) cancelConnect();
            if (matchingBackup_ || gettingModules_) cancelLinks_.store(true);
            readingAddons_=false;
            closeImport();
            if (browsing_ && id!=kNavFirst+2) cancelLinks_.store(true);
            if (loadingStore_ && id!=kNavFirst+static_cast<int>(kDiscover)) cancelLinks_.store(true);
            closeOptions();
            if (archive_) { showArchive(nullptr); refreshPlugins(); setMessage(L""); }
            closeReport();
            scrollSettings(0);
            page_ = static_cast<unsigned>(id - kNavFirst); layout();
            if (page_ == 1) updatePreviewAspect();
            // Publish pending edits before another page can act on old CSS.
            if (page_ == 5 || page_==kThemes || (fromEditor && KillTimer(hwnd_,kCssTimer))) showCssSummary();
            if (page_ == 3 && selectedClient_.empty() && !scanned_ && !busy_) scanClients();
            if (page_ == 2) refreshPlugins();
            updatePluginWindow();
            if (sync && IsWindowEnabled(control(kLaunch))) {
                SetFocus(control(kLaunch));
                if (canWaitForClient()) setMessage(native_.online ?
                    L"Choose Reconnect on quit, then quit Discord from the tray." :
                    L"Choose Connect after quit, then quit Discord from the tray.");
            }
            return;
        }
        if (updateRestarting_ && id != kOpenFiles) return;
        if (id>=kStoreBrowse && id<=kStoreBackup) { storeCommand(id,notification); return; }
        if (id==kImportFolder && !busy_ && !importReview_) { chooseAddonFolder(); return; }
        if (importReview_ && id!=kOpenFiles) {
            if (id==kImportSource) { retryImportedModules(); return; }
            if (busy_) return;
            if (id==kImportCancel) closeImport();
            else if (id==kImportCommit) commitImport();
            else if (id==kImportAll || id==kImportNone || (id==kImportList && notification==LBN_SELCHANGE))
                selectImports(id);
            return;
        }
        if (id==kPluginCommands && !busy_) { openCommands(); return; }
        if (id>=kCommandSearch && id<=kCommandRun) {
            if (!commandScreen_ || busy_) return;
            if (id==kCommandSearch && notification==EN_CHANGE && !updatingFilter_) filterCommands();
            if (id==kCommandList && notification==CBN_SELCHANGE) selectCommand();
            if (id==kCommandRun && notification==BN_CLICKED) runCommand();
            if (id==kCommandCopy && notification==BN_CLICKED && !commandScreen_->text.empty()) {
                const auto output=control(kCommandText);
                SetFocus(output);
                SendMessageW(output,EM_SETSEL,0,-1);
                SendMessageW(output,WM_COPY,0,0);
            }
            return;
        }
        if (id==kCompareModes && !busy_) { compareModes(); return; }
        if (id==kReport && !busy_) { toggleReport(); return; }
        if (id==kReportGo && !busy_) { goToReportSource(); return; }
        if (id==kReportList && report_ && !busy_) {
            if (notification==LBN_SELCHANGE) showReportDetail();
            if (notification==LBN_DBLCLK) goToReportSource();
            return;
        }
        if (id==kLayerList && !busy_ && page_==kThemes) {
            if (notification==LBN_SELCHANGE) {
                const auto index=static_cast<size_t>(SendMessageW(control(kLayerList),LB_GETCURSEL,0,0));
                if (index<theme_.layers.size()) {
                    currentTheme_=index;
                    themeTools();
                    refreshEnabled();
                    invalidate();
                }
            } else if (notification==LBN_DBLCLK) editLayer(kLayerToggle);
            return;
        }
        if (id==kCatalogFilter && (notification==CBN_SELCHANGE || notification==CBN_CLOSEUP) &&
            !catalog_.empty() && !updating_ && !busy_) { refreshArchive(); return; }
        if (id == kPluginSearch && notification == EN_CHANGE && !updating_) { refreshPlugins({}, false); return; }
        if (id==kPluginList && notification==LBN_DBLCLK && plugins_.switching()) return;
        if (id == kPluginList && notification == LBN_DBLCLK && archive_) { addSelected(); return; }
        if (id==kPluginList && notification==LBN_DBLCLK) { showPluginInfo(); return; }
        if (id == kPluginList && notification == LBN_SELCHANGE) {
            refreshEnabled();
            invalidate();
            return;
        }
        if (id == kMusicSource && notification == CBN_SELENDOK && !busy_) {
            const auto index = static_cast<size_t>(SendMessageW(control(kMusicSource), CB_GETCURSEL, 0, 0));
            const auto* plugin = selectedPlugin();
            if (!plugin || plugin->id != musicOwner_ || index >= musicChoices_.size()) return;
            const auto& source = musicChoices_[index];
            if (source == musicSources_.selected) return;
            if (plugins_.selectMusicSource(plugin->id, source)) {
                musicSources_.selected = source;
                musicSources_.connected = false;
                setMessage(L"");
            } else setMessage(L"Could not switch players. Try again.", true);
            musicDirty_ = true;
            return;
        }
        if (id==kCssMode && notification==CBN_SELCHANGE && !updating_ && !busy_) {
            const auto selection=static_cast<size_t>(SendMessageW(control(kCssMode),CB_GETCURSEL,0,0));
            if (selection<kCssModes.size() && theme_.cssMode!=kCssModes[selection]) {
                theme_.cssMode=kCssModes[selection];
                changed();
                showCssSummary();
            }
            return;
        }
        if (id == kCss && notification == EN_CHANGE && !updating_) { readCssEditor(); return; }
        if (id == kThemeName && notification == EN_CHANGE && !updating_) {
            wchar_t value[161]{}; GetWindowTextW(control(kThemeName), value, static_cast<int>(std::size(value))); theme_.name = value; changed(); return;
        }
        if (id == kClientList && notification == LBN_SELCHANGE) {
            const LRESULT selected = SendMessageW(control(kClientList), LB_GETCURSEL, 0, 0);
            if (selected >= 0 && static_cast<std::size_t>(selected) < clients_.size()) {
                selectedClient_ = manualClient_ = clients_[static_cast<std::size_t>(selected)].executable;
                updatePluginWindow();
                SetWindowTextW(control(kClientPath), selectedClient_.c_str()); refreshEnabled(); invalidate();
            }
            return;
        }
        if (notification != BN_CLICKED) return;
        if (id >= kOptionAction && id < kOptionAction+3) { applyOption(id-kOptionAction); return; }
        if (id >= kPresetFirst && id < kPresetFirst + 3) {
            const auto overrides = theme_.quickCss;
            const auto personal=theme_.colorOverrides;
            auto layers=std::move(theme_.layers);
            const auto mode=theme_.cssMode;
            const auto framing = theme_.framing;
            const auto wallpaper = theme_.wallpaperAsset;
            const auto gradient = theme_.wallpaperGradient;
            const double opacity = theme_.wallpaperOpacity, panelOpacity = theme_.panelOpacity;
            theme_ = bp::preset(static_cast<unsigned>(id - kPresetFirst)); theme_.wallpaperAsset = wallpaper; theme_.wallpaperGradient=gradient;
            theme_.quickCss = overrides; theme_.cssMode=mode;
            theme_.colorOverrides=personal;
            theme_.layers=std::move(layers);
            theme_.framing = framing;
            theme_.wallpaperOpacity = opacity; theme_.panelOpacity = panelOpacity; syncControls(); changed(); showCssSummary(); return;
        }
        if (id==kRestoreColors) { restoreColors(); return; }
        if (id >= kColorFirst && id < kColorFirst + 8) { chooseColor(static_cast<unsigned>(id - kColorFirst)); return; }
        switch (id) {
        case kFit:
        case kFill:
        case kResetFrame:
            if (!busy_ && preview_) {
                theme_.framing = {};
                theme_.framing.fit = id == kFit;
                syncFrame(); changed();
            }
            break;
        case kChooseImage: chooseImage(); break;
        case kPasteImage: importImage({}, true); break;
        case kUndoImage: undoBackground(); break;
        case kRemoveImage: removeBackground(); break;
        case kSave: save(); break;
        case kLayerAdd:
        case kImportCss: loadCss(); break;
        case kLayerLink: addThemeLink(); break;
        case kLayerToggle: case kLayerRemove: case kLayerUp: case kLayerDown: case kLayerUndo:
            editLayer(id); break;
        case kWallpaper: loadWallpaper(); break;
        case kLinkedCss: loadLinks(); break;
        case kWatchCss: chooseCssWatch(); break;
        case kToggleCss:
            if (page_==5 && !report_ && !busy_ && readCssEditor()) {
                theme_.useQuickCss=!theme_.useQuickCss;
                confirmThemes();
                changed();
                showCssSummary();
            }
            break;
        case kClearCss: SetWindowTextW(control(kCss), L""); readCssEditor(); break;
        case kExport: exportTheme(); break;
        case kOpenFiles: open(model_.root()); break;
        case kOpenPlan: {
            const auto document = model_.root() / L"docs" / L"PLUGIN_PLATFORM.md";
            if (bp::fs::is_regular_file(document)) open(document);
            else if (reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", L"https://github.com/Ludoonus/BetterPhoenix/blob/main/docs/PLUGIN_PLATFORM.md", nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                setMessage(L"Windows could not open the plugin platform documentation in your browser.", true);
            break;
        }
        case kPhoenixGuide:
            if (needsPhoenixSetup() && page_==3 && reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_,L"open",
                L"https://support.discord.com/hc/en-us/articles/45653406599575-How-to-Try-Discord-Phoenix-with-Nitro-Early-Access",
                nullptr,nullptr,SW_SHOWNORMAL))<=32)
                setMessage(L"Open support.discord.com in your browser and search for Phoenix.",true);
            break;
        case kAdvancedClient:
            advancedClient_ = !advancedClient_;
            SetWindowTextW(control(kAdvancedClient), advancedClient_ ? L"Hide details" : L"Advanced");
            layout(); break;
        case kScan: manualClient_.clear(); scanClients(); break;
        case kBrowseClient: browseClient(); break;
        case kDryRun: launch(true); break;
        case kLaunch: connect(); break;
        case kNormal:
            startJob(ResultKind::Launch, L"Opening Discord...", [this, executable = selectedClient_](Result& result) {
                model_.openNormally(executable);
                result.message = L"Started Discord without a theme. Enabled plugins stay on.";
            });
            break;
        case kAutomaticUpdates: changeAutomaticUpdates(); break;
        case kCheckUpdates: checkUpdates(); break;
        case kApplyUpdate: applyUpdate(); break;
        case kPluginFocus:
            if (const auto* plugin=selectedPlugin(); plugin && plugin->running) {
                const auto panel=plugins_.keyboardPanel(plugin->id);
                if (!panel || !SetForegroundWindow(panel))
                    setMessage(L"Keep Discord and the plugin controls visible, then try again.",true);
                else setMessage(L"Tab moves between controls. Enter activates. Escape returns to Discord.");
            }
            break;
        case kPluginInfo: showPluginInfo(); break;
        case kPluginLog:
        case kPluginSettings:
            if (const auto* plugin = selectedPlugin(); id==kPluginSettings && plugin && plugin->canConfigure()) {
                configurePlugin(*plugin);
            } else if (plugin && plugin->running &&
                (id == kPluginLog ? plugin->runtime == L"js" : plugins_.hasSettings(plugin->id))) {
                viewingLog_ = id == kPluginLog;
                optionsId_ = plugin->id;
                optionsName_ = plugin->name.empty() ? plugin->id : plugin->name;
                requestOptions({});
            }
            break;
        case kOptionsOpen: openOptionsEditor(); break;
        case kLogRefresh: if (viewingLog_) requestOptions({}); break;
        case kOptionsBack: {
            const int previous=commandScreen_ ? kPluginCommands : pluginInfo_ ? kPluginInfo : viewingLog_ ? kPluginLog : kPluginSettings;
            closeOptions(); layout(); SetFocus(control(previous)); break;
        }
        case kOptionsPrev: if (commandScreen_) { pageCommands(false); break; } if (firstOption_ >= 3) { firstOption_ -= 3; displayOptions(); } break;
        case kOptionsNext: if (commandScreen_) { pageCommands(true); break; } if (firstOption_+3 < optionsRows_.size()) { firstOption_ += 3; displayOptions(); } break;
        case kArchiveAdd: addSelected(); break;
        case kArchiveBack:
            if (archiveFromCss_) page_=archiveToThemes_ ? kThemes : 5;
            showArchive(nullptr); refreshPlugins(); setMessage(L"");
            if (page_==kThemes) showCssSummary();
            SetFocus(control(page_==5 ? kCss : page_==kThemes ? kLayerAdd : kPluginSearch)); break;
        case kPluginBrowse: browseRepository(); break;
        case kPluginAdd: installScript(); break;
        case kPluginFolder: {
            const auto folder = workspace_ / L"plugins";
            std::error_code ec;
            bp::fs::create_directories(folder, ec);
            if (ec) setMessage(L"Could not create the plugins folder.", true);
            else open(folder);
            break;
        }
        case kResumePlugins: resumePlugins(); break;
            case kPluginReload: togglePlugin(true); break;
        case kPluginRemove: removeScript(); break;
        case kPluginUndo: if (!removedScript_.empty()) installScript(removedScript_); break;
        case kPluginToggle: togglePlugin(); break;
        case kReviewPlugin: reviewPlugin(); break;
        }
    }
    void drawButton(const DRAWITEMSTRUCT& item) {
        const int id = static_cast<int>(item.CtlID);
        const bool disabled = (item.itemState & ODS_DISABLED) != 0;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        const bool focused = (item.itemState & ODS_FOCUS) != 0;
        if (id==kFindResults) { drawFound(item,pressed,focused); return; }
        if (id==kImportList) { drawImport(item,pressed,focused); return; }
        if (id==kStoreList) { drawStore(item,pressed,focused); return; }
        if (id==kReportList) {
            auto bounds=item.rcItem;
            fillRect(item.hDC,bounds,pressed ? palette_.selected : palette_.control);
            if (!report_ || item.itemID>=report_->rows.size()) return;
            const auto& row=report_->rows[item.itemID];
            if (report_->comparing && item.itemID<report_->palettes.size()) {
                drawModeRow(item,row,pressed);
                if (focused) DrawFocusRect(item.hDC,&bounds);
                return;
            }
            if (row.swatch) {
                RECT dot=bounds;
                dot.left+=scale(13); dot.right=dot.left+scale(18);
                dot.top+=(bounds.bottom-bounds.top-scale(18))/2; dot.bottom=dot.top+scale(18);
                roundedRect(item.hDC,dot,*row.swatch,palette_.border,scale(5));
            }
            auto name=bounds, value=bounds, file=bounds;
            name.left+=scale(row.swatch ? 42 : 14);
            name.right=bounds.left+std::clamp<LONG>((bounds.right-bounds.left)*36/100,scale(152),scale(360));
            value.left=name.right+scale(8);
            value.right=name.right+scale(164);
            file.left=value.right+scale(10);
            file.right-=scale(14);
            text(item.hDC,row.name,name,strong_,pressed ? palette_.accent : palette_.text);
            text(item.hDC,row.value,value,body_,row.match ? palette_.success : row.swatch ? palette_.text : palette_.muted);
            text(item.hDC,row.source,file,small_,pressed ? palette_.text : palette_.muted);
            if (focused) DrawFocusRect(item.hDC,&bounds);
            return;
        }
        if (id==kLayerList) {
            auto bounds=item.rcItem;
            fillRect(item.hDC,bounds,pressed ? palette_.selected : palette_.control);
            if (item.itemID>=theme_.layers.size()) return;
            const auto& row=theme_.layers[item.itemID];
            const auto& source=*row.source;
            auto name=bounds, detail=bounds, state=bounds;
            name.left+=scale(15);
            name.right-=scale(118);
            name.bottom=name.top+scale(28);
            text(item.hDC,source.title(),name,strong_,pressed ? palette_.accent : palette_.text);
            detail.left=name.left;
            detail.right=name.right;
            detail.top+=scale(24);
            std::wstring caption=source.fileName;
            const auto version=source.field("@version"),author=source.field("@author");
            if (!version.empty()) caption+=L"   ·   "+version;
            if (!author.empty()) caption+=L"   ·   "+author;
            text(item.hDC,caption,detail,small_,palette_.muted);
            state.right-=scale(16);
            state.left=state.right-scale(96);
            text(item.hDC,row.enabled ? L"Enabled" : L"Disabled",state,strong_,row.enabled ? palette_.accent : palette_.muted,
                 DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            if (focused) DrawFocusRect(item.hDC,&bounds);
            return;
        }
        if (id==kPluginList) {
            auto bounds=item.rcItem;
            fillRect(item.hDC,bounds,pressed ? palette_.selected : palette_.control);
            if (item.itemID==static_cast<UINT>(-1)) return;
            if (pressed) {
                auto stripe=bounds;
                stripe.right=stripe.left+scale(3);
                fillRect(item.hDC,stripe,palette_.accent);
            }
            const auto index=static_cast<size_t>(item.itemData);
            std::wstring name, detail;
            if (index<catalog_.size()) {
                name=catalog_[index].name;
                detail=catalog_[index].description;
            } else if (archive_ && index<archive_->entries().size()) {
                const auto& source=archive_->entries()[index];
                name=bp::wide(source.label);
                if (!source.theme && !source.betterDiscord && !name.empty() && name[0]>=L'a' && name[0]<=L'z')
                    name[0]=static_cast<wchar_t>(name[0]-L'a'+L'A');
                detail=source.type();
            } else if (!archive_ && index<pluginList_.size()) {
                const auto& plugin=pluginList_[index];
                name=plugin.name.empty()?plugin.id:plugin.name;
                if (!plugin.version.empty()) name+=L"   v"+plugin.version;
                detail=pluginType(plugin);
                detail+=L"   ·   ";
                if (!plugin.running && !plugin.enabled && !plugin.status.empty() &&
                plugin.status!=L"Disabled" && plugin.status!=L"Ready to start")
                detail+=plugin.available ? L"Needs attention" : L"Unavailable";
            else detail+=pluginState(plugin);
            }
            auto left=bounds, right=bounds;
            left.left+=scale(16);
            right.right-=scale(16);
            const bool source=index<catalog_.size();
            right.left=source ? left.left+scale(214) : right.right-(archive_?scale(130):(bounds.right-bounds.left)/2);
            left.right=right.left-scale(10);
            if (source) {
                const auto& status=catalog_[index].assessment;
                auto badge=right;
                badge.left=right.right-scale(108);
                right.right=badge.left-scale(10);
                text(item.hDC,status.label(),badge,small_,status.passed()?palette_.secondary:palette_.muted,
                     DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            }
            text(item.hDC,name,left,strong_,pressed?palette_.accent:palette_.text);
            text(item.hDC,detail,right,small_,pressed?palette_.text:palette_.muted,(source?DT_LEFT:DT_RIGHT)|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            if (focused) DrawFocusRect(item.hDC,&bounds);
            return;
        }
        if (id==kCssMode || id==kMusicSource || id==kPluginShortcut || id==kCatalogFilter || id==kStoreKind || id==kStoreSources || id==kCommandList ||
            id==kCommandChoice || id==kCommandChoice+1) {
            const bool highlight=pressed && !(item.itemState & ODS_COMBOBOXEDIT);
            auto bounds=item.rcItem;
            fillRect(item.hDC,bounds,highlight ? palette_.accent : palette_.control);
            if (item.itemID != static_cast<UINT>(-1)) {
                const auto size = SendMessageW(item.hwndItem,CB_GETLBTEXTLEN,item.itemID,0);
                if (size<0 || size>320) return;
                wchar_t value[321]{};
                SendMessageW(item.hwndItem,CB_GETLBTEXT,item.itemID,reinterpret_cast<LPARAM>(value));
                bounds.left+=scale(8);
                text(item.hDC,value,bounds,body_,disabled ? palette_.muted : highlight ? palette_.onAccent : palette_.text);
            }
            if (focused) DrawFocusRect(item.hDC,&item.rcItem);
            return;
        }
        const bool nav = id >= kNavFirst && id < kNavFirst + static_cast<int>(kPageNames.size());
        const auto currentPage=importReview_ ? importPage_ : page_;
        const bool selectedNav = nav && static_cast<unsigned>(id - kNavFirst) == currentPage;
        const bool primary = id==kFindOpen || id==kStoreReview || id == kImportCommit || id == kPluginCommands || id == kCommandRun || id == kArchiveAdd || id == kSave || id == kLaunch || id == kApplyUpdate ||
            (id==kScan && needsPhoenixSetup());
        COLORREF fill = nav ? palette_.sidebar : palette_.control;
        COLORREF border = nav ? palette_.sidebar : palette_.border;
        COLORREF foreground = disabled ? palette_.disabled : palette_.text;
        if (selectedNav) { fill = palette_.selected; border = fill; foreground = palette_.accent; }
        if (options_.settings && nav) {
            fill=selectedNav ? palette_.nav : palette_.background;
            border=fill;
            foreground=selectedNav ? palette_.text : palette_.muted;
        }
        if (id >= kPresetFirst && id < kPresetFirst + 3 && bp::preset(static_cast<unsigned>(id - kPresetFirst)).colors == theme_.colors) { fill = palette_.selected; border = palette_.border; foreground = palette_.accent; }
        if (!disabled && id == (theme_.framing.fit ? kFit : kFill)) {
            fill = palette_.selected; border = palette_.border; foreground = palette_.accent;
        }
        if (id >= kOptionAction && id < kOptionAction+3 && !disabled) {
            const auto* row = option(id-kOptionAction);
            if (row && row->toggle() && row->value == L"true") { fill = palette_.accent; foreground = palette_.onAccent; }
        }
        if (primary && !disabled) { fill = pressed ? palette_.primaryPressed : palette_.accent; border = fill; foreground = palette_.onAccent; }
        if (pressed && !primary) fill = palette_.pressed;
        else if (!disabled && !pressed && (hotButton_==item.hwndItem || (item.itemState&ODS_HOTLIGHT))) {
            if (primary) fill=palette_.primaryPressed;
            else {
                fill=nav && !selectedNav ? palette_.control : palette_.nav;
                foreground=palette_.text;
            }
            border=fill;
        }
        if (focused && !(item.itemState&ODS_NOFOCUSRECT)) border = palette_.accent;
        RECT bounds = item.rcItem;
        if (options_.settings && (nav || id==kOpenFiles || id==kFind)) fillRect(item.hDC,bounds,palette_.background);
        roundedRect(item.hDC, bounds, fill, border, scale(options_.settings ? 14 : 10));
        if (selectedNav && options_.settings) {
            const auto middle=(bounds.right+bounds.left)/2;
            fillRect(item.hDC,{middle-scale(12),bounds.bottom-scale(2),middle+scale(12),bounds.bottom},palette_.accent);
        }
        wchar_t label[256]{}; GetWindowTextW(item.hwndItem, label, static_cast<int>(std::size(label)));
        if (id >= kColorFirst && id < kColorFirst + 8) {
            const unsigned index = static_cast<unsigned>(id - kColorFirst);
            RECT swatch{bounds.left+scale(10),bounds.top+scale(18),bounds.left+scale(38),bounds.top+scale(46)};
            roundedRect(item.hDC,swatch,activeColor(index),palette_.border,scale(8));
            const auto line=[&](int y) {
                return RECT{bounds.left+scale(45),bounds.top+scale(y),bounds.right-scale(5),bounds.top+scale(y+17)};
            };
            text(item.hDC,kColorNames[index],line(7),small_,foreground);
            text(item.hDC,colorCode(index),line(24),small_,disabled ? foreground : palette_.muted);
            const auto sourceColor=theme_.colorOverrides[index] ? palette_.accent : ((cssColorMask_|pluginColors_.mask) & (1u<<index)) ? palette_.secondary : palette_.muted;
            text(item.hDC,colorSource(index),line(41),small_,disabled ? foreground : sourceColor);
        } else {
            const bool side=nav && !options_.settings;
            bounds.left += scale(side ? 18 : nav ? 3 : 8); bounds.right -= scale(nav && !side ? 3 : 8);
            text(item.hDC, label, bounds, nav && options_.settings && width_<800 ? small_ : selectedNav || primary ? strong_ : body_, foreground, (side ? DT_LEFT : DT_CENTER) | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }
    void label(HDC dc, const std::wstring& value, int x, int y, int width, int height = 22, bool strong = false, COLORREF color = CLR_INVALID) const {
        text(dc, value, rect(x, y, width, height), strong ? strong_ : body_, color==CLR_INVALID ? palette_.muted : color);
    }
    RECT previewBounds() const { return rect(pageLeft(), 115, pageWidth(), 211); }
    RECT imageBounds() const {
        auto bounds = previewBounds();
        InflateRect(&bounds, -scale(10), -scale(10));
        const int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
        if (w > h * previewAspect_) {
            const int width = std::max(1, static_cast<int>(std::lround(h * previewAspect_)));
            bounds.left += (w - width) / 2;
            bounds.right = bounds.left + width;
        } else {
            const int height = std::max(1, static_cast<int>(std::lround(w / previewAspect_)));
            bounds.top += (h - height) / 2;
            bounds.bottom = bounds.top + height;
        }
        return bounds;
    }
    bool canPan() const { return !finding_ && page_ == 1 && preview_ && !busy_ && !updateRestarting_; }
    void pan(phoenix_wallpaper::Framing start, int dx, int dy) {
        const auto bounds = imageBounds();
        const int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
        const auto frame = phoenix_wallpaper::place(start, w, h, preview_->GetWidth(), preview_->GetHeight());
        if (std::abs(w - frame.width) >= 1) start.x = std::clamp(start.x + dx / (w - frame.width), 0.0, 1.0);
        if (std::abs(h - frame.height) >= 1) start.y = std::clamp(start.y + dy / (h - frame.height), 0.0, 1.0);
        if (start.x == theme_.framing.x && start.y == theme_.framing.y) return;
        theme_.framing = start;
        if (!dirty_) changed();
        else InvalidateRect(hwnd_, &bounds, FALSE);
    }
    void drawImage(HDC dc, RECT bounds) {
        roundedRect(dc, bounds, palette_.well, palette_.border, scale(14));
        if (!preview_) {
            RECT title{ bounds.left + scale(20), bounds.top + scale(82), bounds.right - scale(20), bounds.top + scale(116) };
            text(dc, L"Choose a background", title, strong_, palette_.text, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            title.top += scale(37); title.bottom += scale(37);
            text(dc, L"Drop an image here or press Ctrl+V to paste.", title, body_, palette_.muted, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            return;
        }
        bounds = imageBounds();
        const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
        const auto frame = phoenix_wallpaper::place(theme_.framing, width, height, preview_->GetWidth(), preview_->GetHeight());
        if (frame.width <= 0 || frame.height <= 0) return;
        fillRect(dc, bounds, theme_.colors[0]);
        Gdiplus::Graphics graphics(dc);
        graphics.SetClip(Gdiplus::Rect(bounds.left, bounds.top, width, height));
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.DrawImage(preview_.get(), Gdiplus::RectF(static_cast<float>(bounds.left + frame.left),
            static_cast<float>(bounds.top + frame.top), static_cast<float>(frame.width), static_cast<float>(frame.height)),
            0.0f, 0.0f, static_cast<float>(preview_->GetWidth()), static_cast<float>(preview_->GetHeight()), Gdiplus::UnitPixel);
    }
    void paint() {
        PAINTSTRUCT painting{}; HDC target = BeginPaint(hwnd_, &painting);
        RECT client{}; GetClientRect(hwnd_, &client);
        HDC dc = CreateCompatibleDC(target); HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
        const auto previous = SelectObject(dc, bitmap);
        fillRect(dc, client, palette_.background);
        if (!options_.settings) {
            fillRect(dc, rect(0, 0, 200, height_), palette_.sidebar);
            phoenix(dc, scale(22), scale(31), scale(28), palette_.sidebar);
            text(dc, L"BetterPhoenix", rect(57, 31, 132, 28), strong_, palette_.text);
            text(dc, L"DESKTOP", rect(26, 68, 158, 18), small_, palette_.muted);
        }
        if (finding_) paintFinder(dc);
        else paintPage(dc);
        BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, previous); DeleteObject(bitmap); DeleteDC(dc); EndPaint(hwnd_, &painting);
    }
    void paintPage(HDC dc) {
        const int left = pageLeft(), content = pageWidth();
        text(dc, reviewingPreferences() ? L"Review settings" : reviewingVencord() ? L"Review Vencord plugins" : importReview_ ? L"Review add-ons" : report_ ? (report_->comparing ? L"Compare modes" : L"Theme details") : page_==kDiscover && storeOpen_ ? L"BetterDiscord" : page_==2 && !catalog_.empty() ? L"Vencord plugins" : page_==2 && archive_ ? (archive_->isFolder() ? L"Choose a plugin" : L"Choose from ZIP") : optionsId_.empty() ? std::wstring(kPageNames[page_]) : optionsName_, rect(left, options_.settings ? 40 : 30, content - 215, 39), heading_, palette_.text);
        const std::array<const wchar_t*, 8> descriptions = { L"Choose a palette or edit individual colors.", L"Drag the image or use Ctrl + arrow keys to move it. Zoom in to crop.", pluginDescription(), L"Use your theme in Discord for Windows.", L"Keep BetterPhoenix current.", theme_.useQuickCss ? L"Edit overrides or import a copy. Use Themes to keep the original separate." : L"Quick CSS is off. You can edit and save the code without applying it.", theme_.useQuickCss ? L"Enabled themes apply from top to bottom. Quick CSS comes last." : L"Enabled themes apply from top to bottom. Quick CSS is off.",storeOpen_ ? L"Community plugins and themes. Phoenix support varies by add-on." : L"Review add-ons before installing. You decide when to enable them." };
        if (reviewingPreferences()) label(dc,L"Import missing settings for disabled plugins. Existing values stay in place.",left,76,content);
        else if (reviewingVencord()) label(dc,L"Plugins that passed the startup test are preselected.",left,76,content);
        else if (importReview_) label(dc,L"New items stay off. Click a row or press Space to select it.",left,76,content);
        else if (report_) label(dc,report_->summary,left,76,content);
        else if (page_==5 && cssWatch_.active()) label(dc,L"Watching  "+cssWatch_.path().filename().wstring()+
            L"   ·   Save in your editor to apply changes.",left,76,content);
        else if (page_==2 && !catalog_.empty()) label(dc,
            std::to_wstring(catalog_.size()) + L" original plugins. Results from offline tests. New installs start disabled.",left,76,content);
        else if (page_==2 && archive_) label(dc, std::to_wstring(archive_->entries().size()) +
            (archive_->isFolder() ? L" plugins found. Choose one to install." :
             archiveFromCss_ ? L" stylesheets found. Choose a theme to preview." :
                L" items found. Choose a theme to preview or a plugin to install."), left, 76, content);
        else if (commandScreen_) label(dc,L"Local commands   ·   Run a plugin command here. Nothing is sent to Discord.",left,76,content);
        else label(dc, optionsId_.empty() ? descriptions[page_] : pluginInfo_ ? L"Installed plugin details. You can select and copy this text." : viewingLog_ ? L"Recent messages from this plugin. Reloading or disabling it clears the log." :
            configuration_ ? (optionsNeedSource_ ? L"Plugin off. Open editor uses Vencord controls from this PC or GitHub." :
            L"The plugin stays off while you edit its settings.") :
            optionsNeedSource_ ? L"Open in Phoenix uses the local Vencord source or downloads it once from GitHub." :
            L"Plugin settings", left, 76, content-(needsPanelSync()?168:0));
        if (page_ == 0) {
            label(dc, L"Theme name", left, 103, 246, 20);
            label(dc, L"Starting palette", left + 274, 103, content - 274, 20);
            roundedRect(dc, rect(left, 186, content, 236), palette_.card, palette_.border, scale(14));
            label(dc,cssPalette_ ? L"Active colors" : L"CSS preview paused",left+20,197,content-188,22,true,palette_.text);
            label(dc,!cssPalette_ ? L"Check Themes or Quick CSS. Your edits here will take priority." :
                theme_.overrideMask() ? L"Custom colors take priority. Restore colors to follow your theme." :
                pluginColors_.mask ? L"Choose a plugin color to set your own. Restore it to follow the plugin." :
                cssColorMask_ ? L"Choose a theme or Quick CSS color to set a personal color." :
                L"Choose a color to edit your starting palette.",left+20,388,content-40,22);
            roundedRect(dc, rect(left, 444, content, 132), palette_.card, palette_.border, scale(14));
            label(dc, L"Corner scale", left + 20, 460, content - 40, 22, true, palette_.text);
            wchar_t radius[32]{}; swprintf_s(radius, L"%.2f x", theme_.radiusScale);
            label(dc, radius, left + content - 85, 492, 67, 22, true, palette_.accent);
            label(dc, L"Scales eligible existing rounded corners. Square elements may keep their shape.", left + 20, 538, content - 40, 22);
        } else if (page_ == 1) {
            drawImage(dc, previewBounds());
            std::wstring info = L"No background selected";
            if (!theme_.wallpaperAsset.empty()) info = image_.width && image_.height ? image_.displayName + L"  ·  " + std::to_wstring(image_.width) + L" × " + std::to_wstring(image_.height) : bp::fs::path(theme_.wallpaperAsset).filename().wstring() + L"  ·  Preview unavailable";
            label(dc, info, left, 334, content, 24);
            label(dc, L"Zoom", left + 158, 382, 56, 22, true, palette_.text);
            label(dc, std::to_wstring(std::lround(theme_.framing.zoom * 100)) + L"%", left + content - 180, 382, 62, 22, true, palette_.accent);
            label(dc, L"Background opacity", left, 479, content - 85, 24, true, palette_.text);
            label(dc, std::to_wstring(static_cast<int>(std::lround(theme_.wallpaperOpacity * 100))) + L"%", left + content - 73, 508, 73, 22, true, palette_.accent);
            label(dc, L"Panel opacity", left, 546, content - 85, 24, true, palette_.text);
            label(dc, std::to_wstring(static_cast<int>(std::lround(theme_.panelOpacity * 100))) + L"%", left + content - 73, 575, 73, 22, true, palette_.accent);
        } else if (importReview_) {
            paintImport(dc,left,content);
        } else if (page_==kDiscover) {
            paintStore(dc,left,content);
        } else if (page_ == 2 && archive_) {
            const bool empty = SendMessageW(control(kPluginList),LB_GETCOUNT,0,0)==0;
            const auto row=SendMessageW(control(kPluginList),LB_GETCURSEL,0,0);
            const auto selected=static_cast<size_t>(SendMessageW(control(kPluginList),LB_GETITEMDATA,row,0));
            if (selected<catalog_.size()) {
                const auto& info=catalog_[selected];
                label(dc,info.assessment.summary(),left,538,content,24,true,
                      info.assessment.passed()?palette_.secondary:palette_.accent);
                text(dc,info.assessment.editorHint()+info.description,rect(left,566,content,45),body_,palette_.text,DT_LEFT|DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
            } else label(dc, empty ? (catalog_.empty() ? L"No matches. Try a different name." : L"No matches. Change the search or filter.") :
                archiveFromCss_ ? L"Your saved theme stays unchanged until you save." :
                L"You can review themes before saving. Plugins start disabled.",left,545,content,26);
        } else if (page_ == 2 && !optionsId_.empty()) {
            if (commandScreen_) paintCommands(dc,left,content);
            else if (!viewingLog_ && !pluginInfo_) paintOptions(dc, left, content);
        } else if (page_ == 2) {
            const bool empty = SendMessageW(control(kPluginList), LB_GETCOUNT, 0, 0) == 0;
            if (const auto* p=selectedPlugin())
                text(dc,summaryLine(*p),rect(left,432,content-120,45),small_,palette_.muted,
                    DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            else label(dc,L"Select a plugin to see its details.",left,438,content-120,30);
            if (recovery_.paused()) label(dc,L"Only plugins marked Paused will start when you resume.",left,542,content,24);
            else if (!musicOwner_.empty()) label(dc, L"Music source", left, 542, 102, 24, true, palette_.text);
            else if (const auto* p=selectedPlugin(); p && p->running && plugins_.shortcut(p->id))
                label(dc,L"Use F1–F24 or Ctrl+Shift+letter in this list.",left,542,content-164,24);
            else label(dc, empty ? L"No matches. Clear the search or add a plugin."
                            : L"Drop files, a ZIP or your BetterDiscord folder here.", left, 542, content - 164, 24);
            if (IsWindowVisible(control(kReviewPlugin)))
                label(dc,L"This plugin wants to change an installed plugin.",left+172,578,content-172,24);
            else if (!recovery_.paused()) label(dc, options_.settings ? L"Plugins stay active when you leave Settings. Native DLLs have full app access." : L"Close to tray while plugins run. Native DLLs have full app access.", left, 570, content, 24);
        } else if (page_ == 3) {
            roundedRect(dc, rect(left, 118, content, 178), palette_.card, palette_.border, scale(14));
            std::wstring title = !scanned_ && selectedClient_.empty() ? L"Looking for Phoenix..." :
                selectedClient_.empty() ? L"Phoenix not found on this PC" : L"Discord Phoenix";
            for (const auto& installation : clients_) if (installation.executable == selectedClient_) {
                title = installation.channel + L" Phoenix   " + installation.version;
                if (bp::plugin_client::samePath(pluginClient_.target.executable,installation.executable)) title += L"   (open)";
            }
            label(dc, title, left + 20, 143, content - 40, 28, true, palette_.text);
            if (!needsPhoenixSetup()) label(dc, selectedClient_.empty() ? L"Checking installed Windows clients..." :
                  quitWait_.pending() ? L"Quit Discord from the tray. It will reopen with your theme." :
                  native_.online && canWaitForClient() ? L"Reconnect on quit loads the latest renderer when Discord reopens." :
                  native_.online ? L"Connected. Quit Discord from the tray before starting it again." :
                  pluginClient_.ambiguous ? L"Choose the open version you want under Advanced." :
                  canWaitForClient() ? L"Reopen Discord with your theme and keep plugins in sync as you move it." :
                  L"Open Phoenix for plugins or connect to apply a theme.", left + 20, 182, content - 40, 36);
            if (advancedClient_ && !needsPhoenixSetup()) {
                label(dc, L"Phoenix installations", left, 316, content - 150, 24, true, palette_.text);
                label(dc, L"Application location", left, 465, content, 24);
                label(dc, native_.message, left + 170, 548, content - 180, 44);
            }
        } else if (report_) {
            label(dc,report_->comparing ? L"Mode colors" : L"Source and effect",left,height_-245,content-322,26,true,palette_.text);
        } else if (page_==5 || page_==kThemes) {
            if (page_==kThemes) {
                if (theme_.layers.empty()) {
                    roundedRect(dc,rect(left,173,content,height_-465),palette_.card,palette_.border,scale(14));
                    const int center=173+(height_-465)/2;
                    label(dc,L"Drop a theme here",left+24,center-37,content-48,30,true,palette_.text);
                    label(dc,L"Use a CSS file, a folder or a ZIP. Your Quick CSS stays separate.",left+24,center,content-48);
                }
                if (const auto* row=selectedTheme()) {
                    const auto& source=*row->source;
                    std::wstring detail;
                    if (!source.url.empty()) detail=bp::wide(source.url);
                    else if (source.snapshot) detail=L"Linked styles saved for offline use.";
                    else if (themeLinks_) detail=L"Review linked styles before downloading.";
                    else detail=source.field("@description");
                    if (detail.empty()) detail=L"Double-click a theme to turn it on or off.";
                    const int reserved=(themeLinks_ || loadingLinks_ ? 182 : 0)+(hasWallpaper_ ? 186 : 0);
                    label(dc,detail,left,height_-223,content-reserved,30);
                }
            }
            if (cssPalette_) {
                for (int i=0;i<8;++i) {
                    const int x=left+i*(content+8)/8, end=left+(i+1)*(content+8)/8-8;
                    roundedRect(dc,rect(x,height_-173,end-x,20),activeColor(i),palette_.border,scale(6));
                    text(dc,kColorNames[i],rect(x,height_-151,end-x,20),small_,palette_.muted);
                }
            }
            label(dc, cssSummary_, left, height_ - 127, content - (page_==5 && hasWallpaper_ ? 186 : 0), 30, true, palette_.text);
        } else if (page_ == 4) {
            roundedRect(dc, rect(left, 118, content, 444), palette_.card, palette_.border, scale(14));
            label(dc, L"BetterPhoenix " + bp::wide(BETTERPHOENIX_VERSION), left + 20, 139, content - 40, 28, true, palette_.text);
            label(dc, L"Updates download in the background. Choose when to restart and install.", left + 20, 173, content - 40, 22);
            label(dc, pendingUpdate_ ? L"Version " + bp::wide(pendingUpdate_->version) + L" is ready to install" : L"Update status", left + 20, 324, content - 40, 28, true, palette_.text);
            label(dc, dirty_ ? L"Save your theme changes before restarting to update." : L"Your themes and background files stay in your workspace.", left + 20, 523, content - 40, 22, false, dirty_ ? palette_.accent : palette_.muted);
        }
        fillRect(dc, rect(left, height_ - 81, content, 1), palette_.border);
    }
    void applyPageRequest() {
        if (closing_ || updateRestarting_ || plugins_.switching()) return;
        plugins_.syncPublicControls(pluginClient_.ambiguous || options_.noPluginWindows ?
            nullptr : pluginClient_.target.current());
        if (busy_) return;
        const auto request=plugins_.takePageRequest(pluginClient_.target.current());
        if (!request || finding_ || pluginClient_.ambiguous || options_.noPluginWindows || !IsWindowEnabled(hwnd_) ||
            importReview_ || archive_ || commandScreen_ || configuration_ || !optionsId_.empty() ||
            !catalog_.empty() || quitWait_.pending()) return;
        using Page=bp::compat::SettingsPage;
        const unsigned page=request->page==Page::Themes ? kThemes : request->page==Page::QuickCss ? 5 : 2;
        command(kNavFirst+static_cast<int>(page),BN_CLICKED);
        if (page_!=page) return;
        showEditor();
        if (request->page==Page::Plugin) {
            const auto id=bp::wide(request->plugin);
            SetWindowTextW(control(kPluginSearch),L"");
            refreshPlugins(id,false);
            const auto* current=selectedPlugin();
            // Opening a disabled add-on can execute code. Only an explicit
            // choice in the manager can start that separate settings flow.
            if (!current || current->id!=id || !current->running) return;
            if (plugins_.hasSettings(id)) command(kPluginSettings,BN_CLICKED);
            else showPluginInfo();
            return;
        }
        SetFocus(control(page==5 ? kCss : page==2 ? kPluginSearch :
            theme_.layers.empty() ? kLayerAdd : kLayerList));
    }
    void showEditor() {
        if (options_.settings) { openSettings(); return; }
        tray_.remove();
        ShowWindow(hwnd_, IsIconic(hwnd_) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(GetLastActivePopup(hwnd_));
    }

    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam) {
        if (tray_.restarted(message)) {
            if (!tray_.add(hwnd_, icon_)) showEditor();
            return 0;
        }
        switch (message) {
        case bp::desktop::reopen:
            if (!closing_.load() && !updateRestarting_) {
                if (lparam) manageInstallation();
                else if (options_.settings) reopenInstalled();
                else showEditor();
                if (wparam) setMessage(L"Already running. Drop your file here, or quit BetterPhoenix before changing startup options.", true);
            }
            return 0;
        case kRailChanged: {
            const auto client=pluginClient_.target.current();
            if (!closing_ && settingsMonitor_.takeNavigation(client)) plugins_.navigationChanged(client);
            return 0;
        }
        case kSettingsFrame:
            if (options_.settings && !closing_) receiveSettings();
            return 0;
        case kSettingsToggle:
            toggleSettings();
            return 0;
        case bp::desktop::trayEvent:
            tray_.event(hwnd_, wparam, lparam,options_.settings);
            return 0;
        case WM_SYSCOMMAND:
            if (settingsOpen_ && (wparam&0xfff0)==SC_CLOSE) { toggleSettings(); return 0; }
            if ((wparam & 0xfff0) == SC_CLOSE) cancelConnect();
            if ((wparam & 0xfff0) == bp::desktop::quitCommand) {
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                return 0;
            }
            // Only a user's title-bar close goes to the notification area.
            // Explicit quit, updates, timed runs and shutdown still use WM_CLOSE.
            if ((wparam & 0xfff0) == SC_CLOSE && !updateRestarting_ &&
                (plugins_.hasRunning() || outline_.active() || cssWatch_.active())) {
                if (IsWindowVisible(hwnd_)) {
                    // A settings worker may still be starting. Discard the request
                    // before a late reply could open a dialog over a hidden owner.
                    if (!optionsId_.empty()) { closeOptions(); layout(); }
                    if (tray_.add(hwnd_, icon_)) ShowWindow(hwnd_, SW_HIDE);
                    else {
                        setMessage(L"No notification area. Use Alt+Space and Quit BetterPhoenix to stop plugins.");
                        ShowWindow(hwnd_, SW_MINIMIZE);
                    }
                }
                return 0;
            }
            break;
        case WM_CREATE: createControls(); layout(); return 0;
        case WM_SIZE: if (wparam != SIZE_MINIMIZED) layout(); return 0;
        case WM_GETMINMAXINFO: {
            if (options_.settings) break;
            auto info = reinterpret_cast<MINMAXINFO*>(lparam); info->ptMinTrackSize = { scale(920), scale(720) }; return 0;
        }
        case WM_DPICHANGED: {
            if (options_.settings) { sampleSettings(); return 0; }
            dpi_ = HIWORD(wparam); refreshFonts();
            const auto bounds = reinterpret_cast<RECT*>(lparam);
            SetWindowPos(hwnd_, nullptr, bounds->left, bounds->top, bounds->right - bounds->left, bounds->bottom - bounds->top, SWP_NOZORDER | SWP_NOACTIVATE);
            layout(); return 0;
        }
        case WM_LBUTTONDOWN: {
            const POINT point{ static_cast<short>(LOWORD(lparam)), static_cast<short>(HIWORD(lparam)) };
            const auto bounds = imageBounds();
            if (canPan() && PtInRect(&bounds, point)) {
                SetCapture(hwnd_); dragStart_ = point; dragFrame_ = theme_.framing;
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (dragStart_ && canPan() && GetCapture() == hwnd_ && (wparam & MK_LBUTTON))
                pan(dragFrame_, static_cast<short>(LOWORD(lparam)) - dragStart_->x,
                    static_cast<short>(HIWORD(lparam)) - dragStart_->y);
            return 0;
        case WM_LBUTTONUP:
            if (dragStart_ && GetCapture() == hwnd_) ReleaseCapture();
            dragStart_.reset();
            return 0;
        case WM_CANCELMODE:
            if (dragStart_ && GetCapture() == hwnd_) ReleaseCapture();
            dragStart_.reset();
            break;
        case WM_CAPTURECHANGED: dragStart_.reset(); break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paint(); return 0;
        case WM_DRAWITEM: drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lparam)); return TRUE;
        case WM_HOTKEY: receiveShortcut(wparam,lparam); return 0;
        case WM_COMMAND: command(LOWORD(wparam), HIWORD(wparam)); return 0;
        case WM_VSCROLL:
            if (!lparam && scrollMessage(LOWORD(wparam))) return 0;
            break;
        case WM_MOUSEWHEEL:
            if (scrollLimit_ && !(LOWORD(wparam)&(MK_CONTROL|MK_SHIFT))) {
                wheelRemainder_+=GET_WHEEL_DELTA_WPARAM(wparam);
                scrollSettings(scrollY_-scale(84)*(wheelRemainder_/WHEEL_DELTA));
                wheelRemainder_%=WHEEL_DELTA;
                return 0;
            }
            break;
        case WM_HSCROLL: {
            if (updating_ || updateRestarting_) return 0;
            const HWND sliderWindow = reinterpret_cast<HWND>(lparam);
            const int id = GetDlgCtrlID(sliderWindow);
            if (id != kRadius && id != kOpacity && id != kPanelOpacity && id != kZoom) return 0;
            const auto position = static_cast<double>(SendMessageW(sliderWindow, TBM_GETPOS, 0, 0)) / 100.0;
            if (id == kRadius) theme_.radiusScale = position;
            else if (id == kZoom) theme_.framing.zoom = position;
            else if (id == kOpacity) theme_.wallpaperOpacity = position;
            else if (id == kPanelOpacity) theme_.panelOpacity = position;
            changed(); return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wparam); const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lparam));
            if (id == kClientPath) { SetBkColor(dc, palette_.control); SetTextColor(dc, palette_.text); return reinterpret_cast<LRESULT>(controlBrush_); }
            if (id==kSetupHint) { SetBkColor(dc,palette_.card); SetTextColor(dc,palette_.text); return reinterpret_cast<LRESULT>(cardBrush_); }
            if (id == kUpdateStatus) { SetBkColor(dc, palette_.card); SetTextColor(dc, updateError_ ? palette_.error : palette_.muted); return reinterpret_cast<LRESULT>(cardBrush_); }
            if (id == kRadius) { SetBkColor(dc, palette_.card); return reinterpret_cast<LRESULT>(cardBrush_); }
            SetBkColor(dc, palette_.background); SetTextColor(dc, id == kMessage && messageError_ ? palette_.error : palette_.muted);
            return reinterpret_cast<LRESULT>(backgroundBrush_);
        }
        case WM_CTLCOLORBTN: {
            HDC dc = reinterpret_cast<HDC>(wparam); SetBkColor(dc, palette_.card); SetTextColor(dc, palette_.text);
            return reinterpret_cast<LRESULT>(cardBrush_);
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wparam);
            if (GetDlgCtrlID(reinterpret_cast<HWND>(lparam))==kFindResults) {
                SetBkColor(dc,palette_.background);
                SetTextColor(dc,palette_.text);
                return reinterpret_cast<LRESULT>(backgroundBrush_);
            }
            SetBkColor(dc, palette_.control); SetTextColor(dc, palette_.text);
            return reinterpret_cast<LRESULT>(controlBrush_);
        }
        case WM_NOTIFY: {
            const auto header = reinterpret_cast<NMHDR*>(lparam);
            if (header->code==BCN_HOTITEMCHANGE && GetParent(header->hwndFrom)==hwnd_) {
                const auto flags=reinterpret_cast<NMBCHOTITEM*>(lparam)->dwFlags;
                if (flags&HICF_ENTERING) hotButton_=header->hwndFrom;
                else if (hotButton_==header->hwndFrom && (flags&HICF_LEAVING)) hotButton_=nullptr;
                InvalidateRect(header->hwndFrom,nullptr,FALSE);
                return 0;
            }
            if ((header->idFrom == kRadius || header->idFrom == kOpacity || header->idFrom == kPanelOpacity || header->idFrom == kZoom) && header->code == NM_CUSTOMDRAW) {
                const auto draw = reinterpret_cast<NMCUSTOMDRAW*>(lparam);
                if (draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (draw->dwDrawStage == CDDS_ITEMPREPAINT) {
                    if (draw->dwItemSpec == TBCD_CHANNEL) { RECT bounds = draw->rc; bounds.top += (bounds.bottom - bounds.top) / 2 - scale(2); bounds.bottom = bounds.top + scale(4); roundedRect(draw->hdc, bounds, palette_.border, palette_.border, scale(4)); return CDRF_SKIPDEFAULT; }
                    if (draw->dwItemSpec == TBCD_THUMB) { roundedRect(draw->hdc, draw->rc, palette_.accent, palette_.accent, scale(10)); return CDRF_SKIPDEFAULT; }
                }
            }
            break;
        }
        case WM_DROPFILES: {
            hideFinder(true);
            cancelConnect();
            const HDROP dropped=reinterpret_cast<HDROP>(wparam);
            auto paths=busy_ || updateRestarting_ ? bp::addon_import::Paths{} : bp::addon_import::droppedFiles(dropped);
            DragFinish(dropped);
            if (busy_ || updateRestarting_) return 0;
            if (paths.empty()) {
                setMessage(L"Drop up to 128 local files at a time.",true);
                return 0;
            }
            if (importReview_) closeImport();
            if (report_) { closeReport(); layout(); }
            if (page_==kDiscover && !storeOpen_ && std::all_of(paths.begin(),paths.end(),[](const auto& path) {
                    const auto file=path.filename();
                    return !_wcsicmp(path.extension().c_str(),L".json") && file!=L"plugin.json" &&
                        file!=L"manifest.json" && file!=L"package.json";
                })) { choosePreferences(std::move(paths)); return 0; }
            if (page_==5 && paths.size()==1 && !_wcsicmp(paths.front().extension().c_str(),L".json")) {
                loadCss(paths.front()); return 0;
            }
            if (page_==kDiscover && (paths.size()>1 || bp::bd::script(paths.front()) || bp::vencord::entry(paths.front()) ||
                !_wcsicmp(paths.front().extension().c_str(),L".css") ||
                !_wcsicmp(paths.front().extension().c_str(),L".zip"))) {
                reviewStoreFiles(std::move(paths)); return 0;
            }
            if (paths.size()>1) { reviewAddons(std::move(paths)); return 0; }
            const auto& file=paths.front();
            const auto base=file.filename();
            std::error_code ec;
            const bool folder=bp::fs::is_directory(file,ec);
            if (folder && !repositoryFolder(file) && !bp::theme_source::pluginFolder(file)) {
                const bool collection=bp::addon_import::userFolder(file) || !_wcsicmp(base.c_str(),L"themes") || !_wcsicmp(base.c_str(),L"plugins") ||
                                      !_wcsicmp(base.c_str(),L"BetterDiscord");
                reviewAddons({file},!collection && page_!=2);
            } else if ((page_==5 || page_==kThemes) && (folder || !_wcsicmp(file.extension().c_str(),L".zip"))) loadCss(file);
            else if (bp::bd::script(file) || folder || !_wcsicmp(file.extension().c_str(),L".zip") ||
                bp::vencord::entry(file) ||
                base==L"manifest.json" || base==L"plugin.json" || base==L"package.json") installScript(file);
            else if (!_wcsicmp(file.extension().c_str(),L".css")) loadCss(file,page_!=5);
            else { page_=1; layout(); importImage(file); }
            return 0;
        }
        case kWatchChanged:
            if (!closing_) cssWatchEvent(wparam);
            return 0;
        case kNavigationChanged:
            if (navigationInterval_ && !closing_) syncNavigation();
            return 0;
        case kRefreshResult:
            if (!dirty_ && !busy_ && pendingRevision_.empty() && !closing_)
                setMessage(wparam ? L"Theme loaded. Phoenix was refreshed." : L"Theme loaded. Resize Phoenix once if the colors haven’t changed.");
            return 0;
        case kWorkerResult:
            complete(std::unique_ptr<Result>(reinterpret_cast<Result*>(lparam)));
            startInstalled();
            openStartupImports();
            return 0;
        case kUpdateResult: completeUpdate(std::unique_ptr<UpdateResult>(reinterpret_cast<UpdateResult*>(lparam))); return 0;
        case WM_TIMER:
            if (wparam==kSettingsTimer) { sampleSettings(); return 0; }
            if (wparam == kInspectTimer) { pollInspection(); return 0; }
            if (wparam == kSelectionTimer) { pollSelectedText(); return 0; }
            if (wparam == kWatchTimer) { updateWatchedCss(); return 0; }
            if (wparam == kNavigationTimer) { syncNavigation(); return 0; }
            if (wparam == kOptionsTimer) { if (dialogDeadline_) pollConfiguration(); else pollOptions(); return 0; }
            if (wparam == kCssTimer) { KillTimer(hwnd_, kCssTimer); showCssSummary(); return 0; }
            if (wparam==kShortcutTimer) {
                const bool awaitingAction=pollShortcutAction();
                if (GetTickCount64()<shortcutUntil_ && ((busy_ && !durableLayers_) || plugins_.pendingShortcut())) return 0;
                if (awaitingAction) return 0;
                KillTimer(hwnd_,kShortcutTimer);
                applyThemeRequests();
                refreshPanelAction();
                return 0;
            }
            if (wparam == kStatusTimer) {
                recovery_.tick(GetTickCount64());
                updateNativeStatus(); checkConnect(); startInstalled(); maybeCheckUpdates();
                if (configuration_ && !configuration_->healthy(hwnd_))
                    endConfiguration(L"The settings editor stopped responding. The plugin is still off.");
                handleDraftReview();
                auto warning = plugins_.stopTimedOut();
                syncPluginColors();
                applyPageRequest();
                applyThemeRequests();
                if (page_==2) {
                    // Reuse the existing status timer. Rebuild the accessible
                    // list only on a transition into or out of waiting.
                    if (!busy_ && !archive_ && !importReview_ && optionsId_.empty() &&
                        IsWindowVisible(hwnd_) && readModuleStatus()) {
                        const auto list=control(kPluginList);
                        const auto first=SendMessageW(list,LB_GETTOPINDEX,0,0);
                        refreshPlugins({},false);
                        if (first!=LB_ERR) SendMessageW(list,LB_SETTOPINDEX,static_cast<WPARAM>(first),0);
                    }
                    refreshPanelAction();
                    syncCommands();
                }
                if (!warning.empty()) { if (!configuration_ && !optionsId_.empty() && !plugins_.hasSettings(optionsId_)) { closeOptions(); layout(); } if (page_ == 2) refreshPlugins(); setMessage(std::move(warning), true); }
                else if (!busy_ && !messageError_) {
                    // Reading acknowledges the worker's notice. Leave it queued
                    // until the save has committed and the footer can show it.
                    auto notice = plugins_.takeNotice();
                    if (!notice.empty()) setMessage(std::move(notice));
                }
            }
            else if (wparam == kQuitTimer) { KillTimer(hwnd_, kQuitTimer); PostMessageW(hwnd_, WM_CLOSE, 0, 0); }
            return 0;
        case WM_CLOSE:
            cancelConnect();
            if (plugins_.switching()) { closeAfterSwitch_=true; return 0; }
            if (installingAddons_) { setMessage(L"Finishing the import..."); return 0; }
            if (durableLayers_) {
                closeAfterThemes_=true;
                refreshEnabled();
                return 0;
            }
            if (dirty_ && !options_.settings && !options_.quitAfterMs && !IsWindowVisible(hwnd_)) showEditor();
            if (dirty_ && !options_.quitAfterMs && MessageBoxW(hwnd_, L"There are unsaved theme changes. Close without saving?", L"BetterPhoenix", MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return 0;
            closing_.store(true); cancelLinks_.store(true); updates_.cancel();
            if (updateWorker_.joinable()) updateWorker_.join();
            if (worker_.joinable()) worker_.join(); DestroyWindow(hwnd_); return 0;
        case WM_DESTROY: {
            settingsMonitor_.stop();
            settingsEntry_.reset();
            settingsMotion_.reset();
            settingsAction_.cancel();
            stopCssWatch();
            cancelShortcutRequest();
            shortcutRouter_.clear();
            pluginInfo_.reset();
            configuration_.reset();
            bp::live_palette::clear(hwnd_);
            session_.detach(hwnd_);
            tray_.remove();
            KillTimer(hwnd_,kNavigationTimer);
            navigation_.reset();
            cancelInspection();
            closing_.store(true); cancelLinks_.store(true); KillTimer(hwnd_, kStatusTimer); KillTimer(hwnd_, kQuitTimer);
            updates_.cancel();
            if (updateWorker_.joinable()) updateWorker_.join();
            if (worker_.joinable()) worker_.join();
            MSG pending{}; while (PeekMessageW(&pending, hwnd_, kWorkerResult, kWorkerResult, PM_REMOVE)) delete reinterpret_cast<Result*>(pending.lParam);
            while (PeekMessageW(&pending, hwnd_, kUpdateResult, kUpdateResult, PM_REMOVE)) delete reinterpret_cast<UpdateResult*>(pending.lParam);
            PostQuitMessage(0); return 0;
        }
        }
        return DefWindowProcW(hwnd_, message, wparam, lparam);
    }
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
            app->hwnd_ = hwnd; SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        }
        if (!app) return DefWindowProcW(hwnd, message, wparam, lparam);
        try { return app->handle(message, wparam, lparam); }
        catch (const std::exception& error) { app->setMessage(bp::wide(error.what()), true); return message == WM_CREATE ? -1 : 0; }
        catch (...) { app->setMessage(L"The desktop interface encountered an unexpected error.", true); return message == WM_CREATE ? -1 : 0; }
    }
};
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int show) {
    bp::startup::begin();
    // Plugin workers also use UI Automation screen rectangles and layered windows.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    static_cast<void>(previous); static_cast<void>(commandLine);
    ULONG_PTR graphicsToken = 0;
    Gdiplus::GdiplusStartupInput graphics;
    if (Gdiplus::GdiplusStartup(&graphicsToken, &graphics, nullptr) != Gdiplus::Ok) return 1;
    const HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
    bp::startup::mark(bp::startup::Phase::platform);
    int result = 1;
    try {
        constexpr wchar_t workerPrefix[] = L"--plugin-worker ";
        if (commandLine && wcsncmp(commandLine, workerPrefix, std::size(workerPrefix) - 1) == 0) {
            wchar_t* end{};
            const auto handle = _wcstoui64(commandLine + std::size(workerPrefix) - 1, &end, 10);
            result = handle && end && !*end ? bp::addon::runWorker(reinterpret_cast<HANDLE>(handle),bp::desktop::compilePluginPalette) : 2;
            if (SUCCEEDED(initialized) && FAILED(bp::compat::panel::AccessLifetime::finishWorker()) && !result)
                result=1;
        } else {
            Options options = parseOptions();
            if (options.help) {
                std::fwprintf(stdout, L"BetterPhoenix for native Discord Phoenix\nUsage: betterphoenix.exe [--setup | --settings] [--workspace <folder>] [--page appearance|background|themes|plugins|discover|client|updates|quick-css] [--install-plugin <absolute-path>] [--import-image <absolute-path>] [--import-css <absolute-path>] [--client-path <absolute-exe>] [--no-update-check] [--safe-mode] [--no-plugin-windows] [--quit-after-ms <100..3600000>]\nFirst launch opens setup. Open BetterPhoenix again to start Discord. --setup repairs or removes the installation. --settings runs only the background host for an already open client. --page and --safe-mode open recovery tools. Without --workspace, packaged apps use their adjacent data folder. --client-path selects a client without starting it. --safe-mode pauses plugin startup without changing saved switches. --no-plugin-windows hides plugin windows only. --no-update-check skips automatic checks. Check now remains available.\n");
                result = 0;
            } else {
                if (options.workspace.empty()) options.workspace = findWorkspace();
                if (GetAsyncKeyState(VK_SHIFT)<0) options.safeMode=true;
                bp::desktop::Session session(physicalDirectory(options.workspace));
                const bool hasRequest = !options.importImage.empty() || !options.installPlugin.empty() ||
                    !options.importCss.empty() || !options.clientPath.empty() || options.safeMode;
                if (session.acquire(hasRequest,options.setup)) {
                    bp::startup::mark(bp::startup::Phase::workspace);
                    if (configureLaunch(options,instance,hasRequest)) {
                        App app(options.workspace, options, session);
                        result = app.run(instance, show);
                    } else result=0;
                } else result = hasRequest ? 2 : 0;
            }
        }
    } catch (const std::exception& error) {
        const std::wstring message = bp::wide(error.what());
        std::fwprintf(stderr, L"BetterPhoenix: %ls\n", message.c_str());
        MessageBoxW(nullptr, message.c_str(), L"BetterPhoenix", MB_OK | MB_ICONERROR);
    }
    if (SUCCEEDED(initialized)) RoUninitialize();
    Gdiplus::GdiplusShutdown(graphicsToken);
    return result;
}
