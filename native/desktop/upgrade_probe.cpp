// SPDX-License-Identifier: Apache-2.0
// Test binary only. Drive the published and restarted GUIs in one disposable
// portable installation, without adding control switches to either release.
#include "updates.hpp"
#include "builtin_catalog.hpp"
#include "../plugins/plugin_store.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace bp::updates;
constexpr auto theme = L"Upgrade rehearsal";
constexpr auto sheet = L":root { --accent: #aabbcc; }";
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

void stage(const fs::path& app, const fs::path& build, const std::string& previous) {
    const auto data = app / L"data";
    const std::string prefix = "https://github.com/Ludoonus/BetterPhoenix/releases/download/v"
        BETTERPHOENIX_VERSION "/";
    Manager manager(data, app, previous, [&](const std::string& url, std::uint64_t limit) {
        fs::path file;
        if (url == releaseEndpoint) file = app.parent_path() / L"release.json";
        else {
            require(url.starts_with(prefix), "Unexpected release URL");
            auto name = url.substr(prefix.size());
            require(!name.empty() && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-") ==
                std::string::npos && name != "." && name != "..", "Invalid release filename");
            file = name == "BetterPhoenix-windows-x64.zip" ? app.parent_path() / L"candidate.zip" : build / L"dist" / name;
        }
        const auto size = fs::file_size(file);
        require(size <= limit && fs::canonical(file) == file, "Invalid test response");
        HttpResponse response{200, std::vector<std::uint8_t>(static_cast<size_t>(size))};
        std::ifstream stream(file, std::ios::binary);
        require(!!stream.read(reinterpret_cast<char*>(response.body.data()), static_cast<std::streamsize>(size)),
                "Failed to read test response");
        return response;
    });
    require(!manager.settings().automatic && !manager.pending(), "Unexpected initial update preferences");
    const auto check = manager.check();
    require(check.state == State::Available && check.release.version == BETTERPHOENIX_VERSION,
            "Expected a newer candidate release");
    const auto pending = manager.stage(check.release);
    require(pending.files.size() == 8 && manager.pending() && !manager.settings().automatic,
            "The production manager did not stage all eight files");
}

// The first shipped package is shadowed by a user installation in this profile.
std::wstring fixtureKey() { return std::wstring(L"js:")+bp::bundled::folders[0]; }

void seedPlugin(const fs::path& data) {
    bp::addon::Store storage(data);
    require(storage.save(fixtureKey(), {}, {{"Lupgrade-fixture", "preserve me"}}), "Cannot seed plugin settings");
}

struct Desktop {
    DWORD pid;
    HANDLE process;
    HWND window = nullptr;
    bool setupExpected=false;
    ~Desktop() { if (process) CloseHandle(process); }
    static BOOL CALLBACK find(HWND candidate, LPARAM parameter) {
        auto& app = *reinterpret_cast<Desktop*>(parameter);
        DWORD owner{};
        GetWindowThreadProcessId(candidate, &owner);
        if (owner != app.pid || !IsWindowVisible(candidate)) return TRUE;
        wchar_t name[128]{};
        GetClassNameW(candidate, name, 128);
        if (std::wstring(name) != (app.setupExpected ? L"BetterPhoenix.Install" : L"BetterPhoenix.Desktop")) return TRUE;
        app.window = candidate;
        return FALSE;
    }
    template<class F> void wait(F ready, const char* reason) const {
        const auto start = GetTickCount64();
        for (;;) {
            require(WaitForSingleObject(process, 0) == WAIT_TIMEOUT, "Desktop exited unexpectedly");
            if (ready()) return;
            require(GetTickCount64() - start < 10000, reason);
            Sleep(25);
        }
    }
    void connect(const fs::path& app) {
        wchar_t image[32768]{};
        DWORD size = static_cast<DWORD>(std::size(image));
        require(process && QueryFullProcessImageNameW(process, 0, image, &size) &&
                fs::canonical(image) == app / L"betterphoenix.exe", "Wrong desktop process");
        wait([&] {
            EnumWindows(find, reinterpret_cast<LPARAM>(this));
            return window && GetDlgItem(window, setupExpected ? 953 : 500);
        }, setupExpected ? "No installer after upgrading a legacy profile" : "No visible desktop window");
    }
    HWND control(int id) const {
        DWORD owner{};
        HWND item = GetDlgItem(window, id);
        require(item && GetWindowThreadProcessId(item, &owner) && owner == pid, "Missing desktop control");
        return item;
    }
    bool enabled(int id) const { return IsWindowEnabled(control(id)) != FALSE; }
    LRESULT send(int id, UINT msg, WPARAM w = 0, LPARAM l = 0) const {
        DWORD_PTR value{};
        require(SendMessageTimeoutW(control(id), msg, w, l, SMTO_BLOCK | SMTO_ABORTIFHUNG, 3000, &value) != 0,
                "Desktop control did not respond");
        return static_cast<LRESULT>(value);
    }
    void click(int id) const {
        wait([&] { return enabled(id) && IsWindowVisible(control(id)); }, "Desktop button unavailable");
        send(id, BM_CLICK);
    }
    void set(int id, const wchar_t* value) const {
        require(send(id, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(value)) != 0, "Could not edit field");
    }
    std::wstring text(int id) const {
        wchar_t value[256]{};
        send(id, WM_GETTEXT, std::size(value), reinterpret_cast<LPARAM>(value));
        return value;
    }
    void close() const {
        require(PostMessageW(window, WM_CLOSE, 0, 0) && WaitForSingleObject(process, 6000) == WAIT_OBJECT_0,
                "Could not close test desktop");
    }
    void save(const fs::path& app, const std::string& previous) const {
        wait([&] { return enabled(401) && enabled(500); }, "Published app failed to import the background");
        click(100);
        set(120, theme);
        click(500);
        wait([&] { return enabled(500) && fs::is_regular_file(app / L"data/.local/theme.json"); },
             "Theme not saved");
        click(104);
        wait([&] { return enabled(800); }, "Update preferences unavailable");
        require(send(800, BM_GETCHECK) == BST_CHECKED, "Unexpected update default");
        click(800);
        Manager manager(app / L"data", app, previous);
        wait([&] { return enabled(800) && !manager.settings().automatic; }, "Opt-out did not persist");
    }
    // Exercise the same installed files on both sides of the update in
    // isolated workers. The test never mounts a panel over a real client.
    void addons(bool upgraded) const {
        wait([&] { return IsWindowVisible(control(813)) && enabled(813) && enabled(500); },
             "Plugin page unavailable");
        const auto start = [&](const wchar_t* name) {
            set(813, name);
            wait([&] { return send(810, LB_GETCOUNT) == 1 && enabled(811) && text(811) == L"Enable"; },
                 "Expected a single disabled imported plugin");
            click(811);
            wait([&] { return enabled(811) && text(811) == L"Disable"; }, "Imported plugin did not start");
        };
        const auto stop = [&] {
            click(811);
            wait([&] { return enabled(811) && text(811) == L"Enable"; }, "Imported plugin did not stop");
        };
        start(L"SpotifyControls");
        click(818);
        wait([&] { return IsWindowVisible(control(842)) && enabled(842) && enabled(830); },
             "Missing original Vencord settings");
        require(text(842) == (upgraded ? L"Off" : L"On"), "Vencord setting was lost or not at its original default");
        if (!upgraded) {
            click(842);
            wait([&] { return enabled(830) && text(842) == L"Off" && text(700) != L"Saving..."; },
                 "Could not change Vencord setting");
        }
        click(830);
        stop();
        start(L"WelcomeBack");
        click(828);
        const auto message = upgraded ? L"[WelcomeBack] Started 2" : L"[WelcomeBack] Started 1";
        wait([&] { return IsWindowVisible(control(829)) && text(829).find(message) != std::wstring::npos; },
             "BetterDiscord start count did not survive the restart");
        click(830);
        stop();
    }
    void restart() const {
        wait([&] { return enabled(802); }, "Published app rejected the staged update");
        require(send(800, BM_GETCHECK) == BST_UNCHECKED, "Update opt-out lost before restart");
        click(802);
    }
    void inspect(const fs::path& app) const {
        click(100);
        wait([&] { return text(120) == theme; }, "Saved theme missing on restart");
        click(101);
        // The theme name is restored before the asynchronous image decode.
        // Remove can also be available for a missing asset. Zoom requires
        // a decoded preview on the visible Background page.
        wait([&] {
            return IsWindowVisible(control(401)) && enabled(401) &&
                   IsWindowVisible(control(303)) && enabled(303);
        }, "Saved background preview missing on restart");
        click(105);
        require(text(820) == sheet, "Quick CSS missing on restart");
        click(102);
        set(813, L"Rehearsal plugin");
        wait([&] { return send(810, LB_GETCOUNT) == 1 && enabled(811) && text(811) == L"Enable"; },
             "User plugin is missing, enabled or shadowed");
        click(811);
        wait([&] { return enabled(811) && text(811) == L"Disable"; }, "Preserved plugin could not start");
        click(811);
        wait([&] { return enabled(811) && text(811) == L"Enable"; }, "Preserved plugin could not stop");
        click(104);
        wait([&] { return enabled(800); }, "Updated app did not load preferences");
        require(send(800, BM_GETCHECK) == BST_UNCHECKED && !enabled(802), "Unexpected update state after restart");
        bp::addon::Store storage(app / L"data");
        const auto values = storage.load(fixtureKey());
        require(values.at("Lupgrade-fixture") == "preserve me" && values.at("Lupgrade-readback") == "recovered",
                "The user plugin failed to read and persist its data");
    }
};
}

int wmain(int argc, wchar_t** argv) {
    try {
        require(argc >= 2, "Missing probe action");
        const auto build = fs::canonical(argv[0]).parent_path();
        const auto app = fs::canonical(fs::current_path());
        const auto test = app.parent_path();
        require(app.filename() == L"BetterPhoenix" && test.filename().wstring().starts_with(L"upgrade-") &&
                test.parent_path() == build / L"verification" && fs::is_regular_file(app / L"portable.flag") &&
                fs::canonical(app / L"data") == app / L"data", "Expected an isolated portable workspace");
        const std::wstring action(argv[1]);
        const auto sourceVersion = [&](int index) {
            require(argc == index + 1, "Missing verified previous version");
            const std::wstring version(argv[index]);
            require(!version.empty() && version.size() <= 32 &&
                    version.find_first_not_of(L"0123456789.") == std::wstring::npos, "Invalid previous version");
            std::string result;
            for (wchar_t c : version) result.push_back(static_cast<char>(c));
            return result;
        };
        if (action == L"stage" || action == L"seed") {
            if (action == L"stage") stage(app, build, sourceVersion(2));
            seedPlugin(app / L"data");
            return 0;
        }
        require(argc == (action == L"save" ? 4 : 3), "Missing owned PID or version");
        const DWORD pid = std::stoul(argv[2]);
        Desktop desktop{pid, OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid)};
        desktop.setupExpected=action==L"migration" || action==L"close-setup";
        desktop.connect(app);
        if (desktop.setupExpected) {
            require(!GetDlgItem(desktop.window,100) && !IsWindowVisible(desktop.control(952)),
                "Legacy migration must offer first installation without silently opting in");
            desktop.close();
            return 0;
        }
        if (action == L"update-status") {
            // Only the updater status label in the verified test process.
            const auto status=desktop.text(803);
            for (const wchar_t c:status) std::putchar(c>=32 && c<=126 ? static_cast<int>(c) : '?');
            std::putchar('\n');
            return 0;
        }
        if (action == L"restart") { desktop.restart(); return 0; }
        if (action == L"save") desktop.save(app, sourceVersion(3));
        else if (action == L"inspect") desktop.inspect(app);
        else if (action == L"addons-before" || action == L"addons-after")
            desktop.addons(action == L"addons-after");
        else require(action == L"close", "Unknown probe action");
        desktop.close();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Upgrade probe failed: %s\n", error.what());
        return 1;
    }
}
