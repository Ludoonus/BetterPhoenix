// SPDX-License-Identifier: Apache-2.0
#include "navigation_fields.hpp"
#include "../plugins/compat/titlebar_anchor.hpp"
#include "foreground_shortcut_tests.hpp"
#include "desktop_session.hpp"
#include "plugin_recovery.hpp"
#include "core.hpp"
#include "theme_source.hpp"
#include "theme_library.hpp"
#include "addon_import.hpp"
#include "../plugins/plugin_store.hpp"
#include <shlobj.h>
#include <winrt/Windows.Data.Json.h>
#include <winsqlite/winsqlite3.h>
#pragma comment(lib,"winsqlite3.lib")
#include <ColorDlg.h>
#pragma comment(lib,"shell32.lib")
#include "quick_css.hpp"
#include "client_refresh.hpp"
#include "client_wait.hpp"
#include "plugin_repository.hpp"
#include "../plugins/compat/public_data.hpp"
#include "updates.hpp"
#include "../probe/media_fixture.hpp"
#include "../visible_order.hpp"
#include <commctrl.h>
#include <oleacc.h>
#include <wrl/client.h>
#pragma comment(lib,"oleacc.lib")
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include <memory>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <thread>

namespace {
using namespace bp;
unsigned checks = 0;
void require(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
std::wstring quote(const std::wstring& input) {
    std::wstring result = L"\""; std::size_t slashes = 0;
    for (wchar_t c : input) {
        if (c == L'\\') { ++slashes; continue; }
        result.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\'); result.push_back(c); slashes = 0;
    }
    result.append(slashes * 2, L'\\'); return result + L'"';
}
struct OwnedApp {
    HANDLE process = nullptr;
    DWORD pid = 0;
    HWND window = nullptr;
    ~OwnedApp() {
        if (!process) return;
        if (window && IsWindow(window)) PostMessageW(window, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(process, 3000) != WAIT_OBJECT_0) { TerminateProcess(process, 1); WaitForSingleObject(process, 1000); }
        CloseHandle(process);
    }
};
// Only the disposable manager's direct children with the identical, verified
// executable are considered. Hold a handle so a stale PID can never be killed.
struct ProcessCloser {
    void operator()(HANDLE handle) const { if (handle) CloseHandle(handle); }
};
using ProcessRef = std::unique_ptr<void, ProcessCloser>;
std::vector<ProcessRef> workers(const OwnedApp& app, const fs::path& executable) {
    std::vector<ProcessRef> result;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) throw std::runtime_error("Worker snapshot unavailable");
    ProcessRef guard(snapshot);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) do {
        if (entry.th32ParentProcessID != app.pid || _wcsicmp(entry.szExeFile, L"betterphoenix.exe")) continue;
        ProcessRef child(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE | PROCESS_TERMINATE,
                                     FALSE, entry.th32ProcessID));
        if (!child || WaitForSingleObject(child.get(), 0) != WAIT_TIMEOUT) continue;
        wchar_t image[4096]{};
        DWORD count = static_cast<DWORD>(std::size(image));
        if (QueryFullProcessImageNameW(child.get(), 0, image, &count) && fs::equivalent(image, executable))
            result.push_back(std::move(child));
    } while (Process32NextW(snapshot, &entry));
    return result;
}
BOOL CALLBACK findWindow(HWND window, LPARAM parameter) {
    auto& app = *reinterpret_cast<OwnedApp*>(parameter);
    DWORD pid = 0; GetWindowThreadProcessId(window, &pid);
    if (pid != app.pid) return TRUE;
    wchar_t name[128]{}; GetClassNameW(window, name, static_cast<int>(std::size(name)));
    if (std::wstring(name) != L"BetterPhoenix.Desktop") return TRUE;
    app.window = window; return FALSE;
}
LRESULT send(HWND window, UINT message, WPARAM wparam = 0, LPARAM lparam = 0) {
    DWORD_PTR result = 0;
    const auto started=GetTickCount64();
    SetLastError(ERROR_SUCCESS);
    const auto sent=SendMessageTimeoutW(window,message,wparam,lparam,SMTO_ABORTIFHUNG | SMTO_BLOCK,2500,&result);
    const auto error=GetLastError();
    const auto elapsed=GetTickCount64()-started;
    if (!sent || elapsed>=500) {
        // Record identifiers only. Never copy control text or plugin data into test logs.
        const auto detail="control "+std::to_string(GetDlgCtrlID(window))+", message "+
            std::to_string(message)+", "+std::to_string(elapsed)+" ms";
        if (!sent) throw std::runtime_error("The owned desktop window did not respond ("+detail+
            ", error "+std::to_string(error)+")");
        std::cout<<"Slow desktop response ("<<detail<<")\n";
    }
    return static_cast<LRESULT>(result);
}
HWND control(const OwnedApp& app, int id) {
    HWND window = GetDlgItem(app.window, id);
    if (!window) {
        DWORD code{}; GetExitCodeProcess(app.process,&code);
        throw std::runtime_error("Missing desktop control "+std::to_string(id)+", manager exit code "+std::to_string(code));
    }
    return window;
}
std::wstring text(HWND window) {
    const auto length = send(window, WM_GETTEXTLENGTH);
    const auto limit=GetDlgCtrlID(window)==820 ? theme_source::maxBytes : size_t{8192};
    if (length < 0 || static_cast<size_t>(length)>limit) throw std::runtime_error("Unexpected desktop control text length");
    std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
    const auto copied = send(window, WM_GETTEXT, value.size(), reinterpret_cast<LPARAM>(value.data()));
    if (copied < 0) throw std::runtime_error("Desktop control text could not be read");
    value.resize(static_cast<std::size_t>(copied)); return value;
}
struct WindowDiagnostic {
    DWORD pid = 0;
    std::wstring details;
};
BOOL CALLBACK describeChild(HWND window, LPARAM parameter) {
    auto& diagnostic = *reinterpret_cast<WindowDiagnostic*>(parameter);
    if (diagnostic.details.size() > 6000) return FALSE;
    try {
        const auto value = text(window);
        if (!value.empty()) diagnostic.details += L" [" + value.substr(0, 1000) + L"]";
    } catch (const std::exception&) {}
    return TRUE;
}
BOOL CALLBACK describeWindow(HWND window, LPARAM parameter) {
    auto& diagnostic = *reinterpret_cast<WindowDiagnostic*>(parameter);
    DWORD pid = 0; GetWindowThreadProcessId(window, &pid);
    if (pid != diagnostic.pid || diagnostic.details.size() > 6000) return TRUE;
    wchar_t name[128]{}; GetClassNameW(window, name, static_cast<int>(std::size(name)));
    diagnostic.details += L" class=" + std::wstring(name) + (IsWindowVisible(window) ? L" visible" : L" hidden");
    try { diagnostic.details += L" title=[" + text(window).substr(0, 1000) + L"]"; } catch (const std::exception&) {}
    if (std::wstring(name) == L"#32770") EnumChildWindows(window, describeChild, parameter);
    return TRUE;
}
std::string startupDiagnostics(const OwnedApp& app) {
    WindowDiagnostic diagnostic; diagnostic.pid = app.pid;
    EnumWindows(describeWindow, reinterpret_cast<LPARAM>(&diagnostic));
    if (diagnostic.details.empty()) diagnostic.details = L" no top-level window owned by the launched PID";
    return utf8(diagnostic.details);
}
void wait(OwnedApp& app, const std::function<bool()>& ready, const char* failure, unsigned timeout = 5000) {
    const auto deadline = GetTickCount64() + timeout;
    do {
        if (WaitForSingleObject(app.process, 0) == WAIT_OBJECT_0) throw std::runtime_error("The owned desktop process exited before the test finished");
        if (ready()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    } while (GetTickCount64() < deadline);
    std::string diagnostic;
    if (app.window && IsWindow(app.window)) {
        try { diagnostic = "; footer=[" + utf8(text(control(app, 700))) + "]; connection=[" + utf8(text(control(app, 701))) + "]"; }
        catch (const std::exception&) { diagnostic = "; footer unavailable"; }
    }
    throw std::runtime_error(std::string(failure) + diagnostic);
}
void answerPrompt(OwnedApp& app, int button, const wchar_t* title, const wchar_t* peer, int answer) {
    require(PostMessageW(control(app, button), BM_CLICK, 0, 0) != FALSE, "Could not open confirmation");
    HWND dialog{};
    wait(app, [&] {
        HWND candidate = nullptr;
        while ((candidate = FindWindowExW(nullptr, candidate, L"#32770", title))) {
            DWORD pid{};
            GetWindowThreadProcessId(candidate, &pid);
            if (pid == app.pid && GetWindow(candidate, GW_OWNER) == app.window &&
                IsWindowVisible(candidate) && GetDlgItem(candidate, answer)) {
                dialog = candidate; return true;
            }
        }
        return false;
    }, "Confirmation did not appear");
    bool named = false;
    HWND label = nullptr;
    while ((label = FindWindowExW(dialog, label, L"Static", nullptr)))
        if (text(label).find(peer) != std::wstring::npos) named = true;
    require(named && LOWORD(send(dialog, DM_GETDEFID)) == IDNO, "Prompt must list the requested item and default to No");
    send(GetDlgItem(dialog, answer), BM_CLICK);
    wait(app, [&] { return !IsWindow(dialog) && IsWindowEnabled(app.window); }, "Confirmation did not close");
}
enum class PluginWindows { Isolated, Automatic, MissingSelection, Safe };
ULONGLONG launch(OwnedApp& app, const fs::path& executable, const fs::path& workspace = {}, const fs::path& image = {}, const fs::path& plugin = {},
                 PluginWindows mode=PluginWindows::Isolated, const fs::path& themeSource={}, bool library=false,
                 unsigned lifetimeMs=25000) {
    require(!app.process, "Close the previous owned desktop process before relaunching");
    auto command = quote(executable.wstring()) + L" --page appearance --no-update-check --quit-after-ms " +
        std::to_wstring(lifetimeMs);
    if (mode==PluginWindows::Isolated || mode==PluginWindows::Safe) command+=L" --no-plugin-windows";
    if (mode==PluginWindows::Safe) command+=L" --safe-mode";
    if (mode==PluginWindows::MissingSelection)
        command+=L" --client-path "+quote((executable.parent_path()/L"missing/Discord.exe").wstring());
    if (!workspace.empty()) command += L" --workspace " + quote(workspace.wstring());
    else command += L" --page plugins";
    if (!plugin.empty()) command += L" --install-plugin " + quote(plugin.wstring());
    if (!themeSource.empty()) command += L" --import-css " + quote(themeSource.wstring());
    if (library) command+=L" --page themes";
    if (!image.empty()) command += L" --import-image " + quote(image.wstring());
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_SHOWNOACTIVATE;
    PROCESS_INFORMATION process{}; const auto started = GetTickCount64();
    const auto directory = workspace.empty() ? executable.parent_path() : workspace;
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.c_str(), &startup, &process))
        throw std::runtime_error("The owned desktop executable could not be started");
    app.process = process.hProcess; app.pid = process.dwProcessId; CloseHandle(process.hThread);
    try {
        wait(app, [&] { EnumWindows(findWindow, reinterpret_cast<LPARAM>(&app)); return app.window && IsWindowVisible(app.window) && GetDlgItem(app.window, 500); }, "The owned desktop window did not appear", 6000);
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string(error.what()) + "; owned PID " + std::to_string(app.pid) + ":" + startupDiagnostics(app));
    }
    wait(app, [&] { return IsWindowEnabled(control(app, 500)) != FALSE; }, "Startup operation did not finish");
    // Save can be enabled partway through the same refresh that updates
    // Plugins. Wait for the portable startup page itself before using it.
    if (workspace.empty() && mode!=PluginWindows::MissingSelection) wait(app, [&] {
        return IsWindowVisible(control(app, 810)) && (IsWindowEnabled(control(app,811)) ||
            IsWindowVisible(control(app,826)) || IsWindowVisible(control(app,879))) &&
               send(control(app, 810), LB_GETCOUNT) > 0;
    }, "The portable Plugins page did not become ready");
    return GetTickCount64() - started;
}
void reopenProfile(OwnedApp& app, const fs::path& exe, const fs::path& profile, bool expectTray) {
    require(GetMenuState(GetSystemMenu(app.window, FALSE), desktop::quitCommand, MF_BYCOMMAND) != static_cast<UINT>(-1),
        "Missing Quit BetterPhoenix system menu command");
    const auto prior = workers(app, exe);
    require(prior.size() == 1, "Expected a single plugin worker before closing the editor");
    const DWORD worker = GetProcessId(prior.front().get());
    send(app.window, WM_SYSCOMMAND, SC_CLOSE);
    wait(app, [&] { return !IsWindowVisible(app.window) || IsIconic(app.window); }, "Closing the editor did not hide it");
    if (expectTray) require(!IsWindowVisible(app.window), "The live shell did not accept the notification icon");

    // Use an explicit data path to reopen a portable session that was
    // initially launched without --workspace. No duplicate host may start.
    OwnedApp second;
    auto command = quote(exe.wstring()) + L" --no-update-check --workspace " + quote((profile / L".").wstring());
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    require(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
        profile.c_str(), &startup, &process) != FALSE, "Could not start a second copy of the owned manager");
    CloseHandle(process.hThread);
    second.process = process.hProcess;
    second.pid = process.dwProcessId;
    DWORD result{};
    require(WaitForSingleObject(second.process, 5000) == WAIT_OBJECT_0 &&
        GetExitCodeProcess(second.process, &result) && result == 0, "Second launch did not hand off to the existing editor");
    wait(app, [&] { return IsWindowVisible(app.window) && !IsIconic(app.window); }, "Relaunch did not restore the first editor");
    if (expectTray) {
        send(app.window, WM_SYSCOMMAND, SC_CLOSE);
        require(!IsWindowVisible(app.window), "Closing the restored editor did not return to the tray");
        send(app.window, desktop::trayEvent, 0, MAKELPARAM(NIN_KEYSELECT, 1));
        wait(app, [&] { return IsWindowVisible(app.window) != FALSE; }, "Keyboard tray activation did not restore the editor");
    }
    const auto after = workers(app, exe);
    require(after.size() == 1 && GetProcessId(after.front().get()) == worker &&
        WaitForSingleObject(prior.front().get(), 0) == WAIT_TIMEOUT, "Reopening replaced or duplicated a running plugin");
}
void close(OwnedApp& app, UINT command = 0) {
    require(app.process && app.window, "Only the current owned desktop process can be closed");
    PostMessageW(app.window, command ? WM_SYSCOMMAND : WM_CLOSE, command, 0);
    require(WaitForSingleObject(app.process, 4000) == WAIT_OBJECT_0, "The owned desktop app did not close cleanly");
    DWORD exit = 1; GetExitCodeProcess(app.process, &exit); require(exit == 0, "The owned desktop app returned an error");
    CloseHandle(app.process); app.process = nullptr; app.window = nullptr; app.pid = 0;
}
// Exercise the shipping start route. Neither test presses Install nor
// launches Discord, even on a workstation with a valid installation.
void verifySetup(const fs::path& exe,const fs::path& parent) {
    const auto profile=parent/L"setup-only";
    require(fs::create_directory(profile),"Setup needs an isolated test folder");
    Model model(profile);
    for (const bool repair:{false,true}) {
        if (repair) model.installChannel(L"Discord");
        OwnedApp app;
        auto command=quote(exe.wstring())+L" --workspace "+quote(profile.wstring())+
            L" --no-update-check --quit-after-ms 15000"+(repair ? L" --setup" : L"");
        STARTUPINFOW startup{sizeof(startup)};
        startup.dwFlags=STARTF_USESHOWWINDOW;
        startup.wShowWindow=SW_SHOWNOACTIVATE;
        PROCESS_INFORMATION info{};
        require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,profile.c_str(),
            &startup,&info)!=FALSE,"Could not launch the setup-only fixture");
        CloseHandle(info.hThread);
        app.pid=info.dwProcessId;
        app.process=info.hProcess;
        wait(app,[&] {
            HWND w{};
            while ((w=FindWindowExW(nullptr,w,L"BetterPhoenix.Install",nullptr))) {
                DWORD owner{};
                if (GetWindowThreadProcessId(w,&owner) && owner==app.pid && IsWindowVisible(w) &&
                    IsWindowVisible(GetDlgItem(w,953))) { app.window=w; return true; }
            }
            return false;
        },"The installation window did not open");
        require(!GetDlgItem(app.window,100) && !GetDlgItem(app.window,810) && !GetDlgItem(app.window,820),
            "The installer must not expose application settings");
        require((IsWindowVisible(control(app,952))!=FALSE)==repair,"Uninstall belongs only to an existing installation");
        require(!GetDlgItem(app.window,958),"Setup for a custom workspace must not edit Start menu shortcuts");
        require(workers(app,exe).empty(),"Setup must not start plugin workers");
        send(control(app,951),BM_CLICK);
        require(!text(control(app,955)).empty() && !text(control(app,957)).empty(),
            "The installer needs a client selection or recovery advice");
        close(app);
        require(model.installedChannel()==(repair ? L"Discord" : L""),"Cancel changed the selected channel");
    }
    model.removeInstallation();
    std::cout<<"PASS installer: clean first run, rescan, repair, cancel, no settings or plugin workers\n";
}
// Test the wait independently from installation discovery. The only process
// that exits is this test's own desktop manager. No Discord action is sent.
void verifyQuitWaitAndClose(OwnedApp& app, const fs::path& exe) {
    using Wait = plugin_client::QuitWait;
    using Result = Wait::Result;
    FILETIME start{}, exit{}, kernel{}, user{};
    require(GetProcessTimes(app.process, &start, &exit, &kernel, &user) != FALSE,
            "Read the owned process identity");
    plugin_client::Choice choice{};
    choice.target = {app.window, app.pid,
        (std::uint64_t(start.dwHighDateTime) << 32) | start.dwLowDateTime, exe, 1};
    Wait pending;
    const auto begin = GetTickCount64();
    auto stale = choice;
    ++stale.target.created;
    require(!pending.begin(stale, exe, begin), "A reused process ID must not be watched");
    stale = choice;
    stale.ambiguous = true;
    require(!pending.begin(stale, exe, begin), "An ambiguous client must not be watched");
    stale = choice;
    stale.target.executable += L".changed";
    require(!pending.begin(stale, stale.target.executable, begin), "Check the actual executable on the wait handle");
    require(pending.begin(choice, exe, begin) && !pending.begin(choice, exe, begin), "Arm only once");
    require(pending.poll({}, exe, begin) == Result::waiting, "Hiding a window is not an exit");
    pending.cancel();
    require(pending.poll({}, exe, begin) == Result::idle, "Cancel discards the request");
    require(pending.begin(choice, exe, begin) &&
            pending.poll({}, exe, begin + Wait::durationMs) == Result::expired &&
            !pending.pending(), "Late exit must not trigger a launch");
    stale = choice;
    ++stale.target.pid;
    require(pending.begin(choice, exe, begin) && pending.poll(stale, exe, begin) == Result::changed,
            "A replacement client cancels the wait");
    require(pending.begin(choice, exe, begin) && pending.poll({}, {}, begin) == Result::changed,
            "Changing selection cancels the wait");
    require(pending.begin(choice, exe, begin) && pending.poll(choice, exe, begin) == Result::waiting,
            "Waiting must leave the process alive");
    close(app);
    require(pending.poll({}, exe, GetTickCount64()) == Result::ready &&
            pending.poll({}, exe, GetTickCount64()) == Result::idle,
            "A verified clean exit must be consumed exactly once");
    std::puts("PASS connect after quit uses only the selected process and consumes one clean exit");
}
void click(const OwnedApp& app, int id) {
    const auto window = control(app, id);
    if (!IsWindowEnabled(window)) throw std::runtime_error("Disabled control " + std::to_string(id) + ": " + utf8(text(control(app, 700))));
    send(window, BM_CLICK);
    if (id==811) {
        const auto deadline=GetTickCount64()+5000;
        while (text(window)==L"Saving...") {
            if (GetTickCount64()>=deadline) throw std::runtime_error("Plugin change did not finish");
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
void noFalseReceipt(const OwnedApp& app) {
    const auto footer = text(control(app, 700)), connection = text(control(app, 701));
    require(footer.find(L"applied") == std::wstring::npos && footer.find(L"presented") == std::wstring::npos && connection.find(L"presented") == std::wstring::npos,
            "The UI claimed application without a live matching renderer receipt");
}
void save(OwnedApp& app, const Model& model, const std::function<bool(const Theme&)>& expected) {
    click(app, 500);
    wait(app, [&] {
        if (!IsWindowEnabled(control(app, 500))) return false;
        try { return expected(model.load()); } catch (const std::exception&) { return false; }
    }, "The desktop save did not publish the expected theme");
    noFalseReceipt(app);
}
void makeBmp(const fs::path& path) {
    BITMAPFILEHEADER file{}; BITMAPINFOHEADER image{};
    constexpr DWORD width = 8, height = 4, pixelBytes = width * height * 3;
    file.bfType = 0x4d42; file.bfOffBits = sizeof(file) + sizeof(image); file.bfSize = file.bfOffBits + pixelBytes;
    image.biSize = sizeof(image); image.biWidth = width; image.biHeight = height; image.biPlanes = 1; image.biBitCount = 24; image.biCompression = BI_RGB; image.biSizeImage = pixelBytes;
    std::string pixels(pixelBytes, static_cast<char>(160));
    for (DWORD y=0; y<height; ++y) std::fill_n(pixels.begin()+y*width*3,width*3/2,'\0');
    std::ofstream output(path, std::ios::binary);
    if (!output || !output.write(reinterpret_cast<const char*>(&file), sizeof(file)) || !output.write(reinterpret_cast<const char*>(&image), sizeof(image)) || !output.write(pixels.data(), pixels.size()))
        throw std::runtime_error("The owned BMP fixture could not be written");
}

// Explicitly requested portable check. Only the manager and its own workers
// receive input. The real client is observed without being moved or restarted.
struct LayerProbe {
    DWORD worker;
    HWND client;
    HWND sprite{}, player{}, notice{}, toast{}, dialog{}, shade{}, stackedToast{};
    unsigned count{};
    int dialogWidth=440;
};
BOOL CALLBACK findLayer(HWND window, LPARAM value) {
    auto& probe=*reinterpret_cast<LayerProbe*>(value);
    DWORD pid{};
    GetWindowThreadProcessId(window,&pid);
    if (pid!=probe.worker || !IsWindowVisible(window)) return TRUE;
    const auto client=static_cast<HWND>(GetPropW(window,L"BetterPhoenix.LayerClient"));
    if (!client) {
        constexpr auto required=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE;
        RECT frame{}, view{};
        POINT start{};
        if (GetPropW(window,L"BetterPhoenix.DialogClient")==probe.client &&
            GetClientRect(probe.client,&view) && ClientToScreen(probe.client,&start) &&
            GetWindowRect(window,&frame) && frame.left==start.x && frame.top==start.y &&
            frame.right==start.x+view.right && frame.bottom==start.y+view.bottom) probe.shade=window;
        if (GetPropW(window,L"BetterPhoenix.ToastClient")==probe.client &&
            (GetWindowLongPtrW(window,GWL_EXSTYLE)&required)==required &&
            GetClientRect(probe.client,&view) && ClientToScreen(probe.client,&start) &&
            GetWindowRect(window,&frame) && frame.top>=start.y && frame.bottom<=start.y+view.bottom-40 &&
            frame.bottom-frame.top>=30 && frame.left>=start.x && frame.right<=start.x+view.right &&
            frame.left==start.x+(view.right-(frame.right-frame.left))/2) {
            if (frame.bottom==start.y+view.bottom-40) probe.toast=window;
            else probe.stackedToast=window;
        }
        return TRUE;
    }
    ++probe.count;
    RECT bounds{},area{};
    POINT origin{};
    const auto flags=GetWindowLongPtrW(window,GWL_EXSTYLE);
    if (client!=probe.client || !GetClientRect(client,&area) ||
        !ClientToScreen(client,&origin) || !GetWindowRect(window,&bounds)) return TRUE;
    if (!(flags&WS_EX_TRANSPARENT) && GetPropW(window,L"BetterPhoenix.AccountOrder") &&
        bounds.right-bounds.left>=MulDiv(200,GetDpiForWindow(client),96) &&
        bounds.left>=origin.x && bounds.right<=origin.x+area.right &&
        bounds.top>=origin.y && bounds.bottom<=origin.y+area.bottom) probe.player=window;
    if (!(flags&WS_EX_TRANSPARENT) && (flags&WS_EX_NOACTIVATE) &&
        bounds.right-bounds.left==std::min(2048L,area.right) && bounds.bottom-bounds.top==36 &&
        bounds.left==origin.x+(area.right-(bounds.right-bounds.left))/2 && bounds.top==origin.y+36)
        probe.notice=window;
    if (!(flags&WS_EX_TRANSPARENT) &&
        bounds.right-bounds.left==std::min({2048L,area.right-32,static_cast<LONG>(MulDiv(probe.dialogWidth,GetDpiForWindow(client),96))}) &&
        bounds.bottom-bounds.top>80 && bounds.bottom-bounds.top<=area.bottom-32 &&
        bounds.left==origin.x+(area.right-(bounds.right-bounds.left))/2 &&
        bounds.top==origin.y+(area.bottom-(bounds.bottom-bounds.top))/2) probe.dialog=window;
    if ((flags&WS_EX_TRANSPARENT) && (flags&WS_EX_NOACTIVATE) &&
        bounds.right-bounds.left==32 && bounds.bottom-bounds.top==32 &&
        bounds.left>=origin.x && bounds.top>=origin.y &&
        bounds.right<=origin.x+area.right && bounds.bottom<=origin.y+area.bottom) probe.sprite=window;
    return TRUE;
}
std::string pluginBytes(const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    if (!input || fs::file_size(file)>8*1024*1024) throw std::runtime_error("Missing or oversized plugin");
    return std::string(std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>());
}
void chooseFromZip(OwnedApp& app, const wchar_t* query) {
    require(IsWindowVisible(control(app,826)) && !IsWindowVisible(control(app,811)), "Expected ZIP picker");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(query));
    require(send(control(app,810),LB_GETCOUNT)==1 && IsWindowEnabled(control(app,826)), "Search must select one plugin");
    click(app,826);
}
void verifyThemeZip(const fs::path& exe,const fs::path& parent,const fs::path& input) {
    const auto root=parent/L"ZIP theme profile";
    require(fs::create_directory(root),"Expected fresh ZIP theme profile");
    const Model model(root);
    const auto bundle=root/L"collection.zip";
    fs::copy_file(input/L"collection.zip",bundle);
    const auto original=pluginBytes(bundle);
    std::ofstream(root/L"nearby.css")<<":root{--accent:#f00}";
    OwnedApp app;
    launch(app,exe,root,{},{},PluginWindows::Isolated,bundle);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Expected theme ZIP picker");
    require(send(control(app,810),LB_GETCOUNT)==5,"CSS picker listed scripts or helper CSS");
    click(app,827);
    require(IsWindowVisible(control(app,820)) && text(control(app,820)).empty(),"ZIP cancel did not return to Quick CSS");
    close(app);
    launch(app,exe,root,{},bundle);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Expected mixed ZIP picker");
    require(send(control(app,810),LB_GETCOUNT)==6,"Expected a plugin and five themes without helper sheets");
    for (auto query:{L"Escape",L"Missing",L"Circular",L"Large"}) {
        chooseFromZip(app,query);
        require(IsWindowVisible(control(app,826)) && text(control(app,820)).empty() && !text(control(app,700)).empty(),
            "Invalid theme changed the editor or escaped its ZIP");
    }
    chooseFromZip(app,L"Snow");
    wait(app,[&]{return IsWindowVisible(control(app,834));},"Expected ZIP theme background");
    const auto css=text(control(app,820));
    require(css.find(L"@name Snow")!=css.npos && css.find(L"--tint:#123456")<css.find(L"--accent:var(--tint)") &&
        css.find(L"bundle/art/sky photo.png")!=css.npos && css.find(root.wstring())==css.npos &&
        model.load().quickCss.empty() && workers(app,exe).empty() && !fs::exists(root/L"bundle"),
        "Preview lost ZIP path, order or isolation");
    require(pluginBytes(bundle)==original,"Preview changed the original archive");
    answerPrompt(app,834,L"Use theme background",L"bundle/art/sky photo.png",IDNO);
    require(model.load().wallpaperAsset.empty(),"Declining the ZIP wallpaper changed the profile");
    fs::copy_file(input/L"snow.zip",bundle,fs::copy_options::overwrite_existing);
    answerPrompt(app,834,L"Use theme background",L"collection.zip",IDYES);
    wait(app,[&]{return text(control(app,700)).find(L"ZIP changed")!=std::wstring::npos;},
         "Changed ZIP was accepted after preview");
    require(text(control(app,820))==css && model.load().wallpaperAsset.empty(),"Changed ZIP replaced the preview");
    close(app);
    launch(app,exe,root,{},{},PluginWindows::Isolated,bundle);
    wait(app,[&]{return IsWindowVisible(control(app,834));},"Single theme ZIP failed to open automatically");
    require(text(control(app,820))==css,"Single theme ZIP changed the stylesheet");
    answerPrompt(app,834,L"Use theme background",L"sky photo.png",IDYES);
    wait(app,[&]{return IsWindowEnabled(control(app,500)) && text(control(app,700)).find(L"Image ready")!=std::wstring::npos;},
        "ZIP image worker failed");
    save(app,model,[&](const Theme& t){
        return !t.wallpaperAsset.empty() && wide(t.quickCss)==css && t.framing.fit && t.framing.x==1 && t.framing.y==0;
    });
    require(pluginBytes(root/L".local/native/themes/betterphoenix.theme.css").find("--accent-color: #123456")!=std::string::npos,
        "ZIP palette did not reach the native theme");
    close(app);
    require(pluginBytes(bundle)==pluginBytes(input/L"snow.zip"),"Saving modified the archive");
    fs::remove(bundle);
    launch(app,exe,root);
    click(app,105);
    require(!IsWindowVisible(control(app,834)) && text(control(app,820))==css &&
        model.imageInfo(model.load().wallpaperAsset).width==8,"Offline restart lost ZIP theme or retained archive access");
    close(app);
    std::puts("PASS theme ZIP mixed picker nested CSS limits image consent changed archive and offline restart");
}

// All messages go to the color dialog of this disposable manager.
void pickColor(OwnedApp& app,int button,COLORREF initial,std::optional<COLORREF> choice,bool useHex=false) {
    require(PostMessageW(control(app,button),BM_CLICK,0,0)!=FALSE,"Open system color picker");
    HWND dialog{};
    wait(app,[&]{
        HWND found{};
        while ((found=FindWindowExW(nullptr,found,L"#32770",nullptr))) {
            DWORD pid{};
            GetWindowThreadProcessId(found,&pid);
            if (pid!=app.pid || GetWindow(found,GW_OWNER)!=app.window || !IsWindowVisible(found) ||
                !GetDlgItem(found,COLOR_RED) || !GetDlgItem(found,COLOR_GREEN) || !GetDlgItem(found,COLOR_BLUE)) continue;
            dialog=found;
            return true;
        }
        return false;
    },"System color picker not found on the test manager");
    const auto channels=[&](COLORREF color) {
        return text(GetDlgItem(dialog,COLOR_RED))==std::to_wstring(GetRValue(color)) &&
            text(GetDlgItem(dialog,COLOR_GREEN))==std::to_wstring(GetGValue(color)) &&
            text(GetDlgItem(dialog,COLOR_BLUE))==std::to_wstring(GetBValue(color));
    };
    wait(app,[&]{return channels(initial);},"The color picker did not start at the displayed color");
    const auto hex=GetDlgItem(dialog,4710);
    const auto matches=[&](COLORREF color) {
        wchar_t code[8]{};
        swprintf_s(code,L"#%02X%02X%02X",GetRValue(color),GetGValue(color),GetBValue(color));
        return hex && IsWindowVisible(hex) && text(hex)==code;
    };
    require(matches(initial),"Hex must start at the visible color");
    if (useHex) {
        const auto input=[&](const wchar_t* value) {
            require(send(hex,WM_SETTEXT,0,reinterpret_cast<LPARAM>(value))!=0,"Replace hex field");
        };
        HWND ok=GetDlgItem(dialog,IDOK);
        for (const auto bad:{L"",L"##ABC",L"99FG00",L"#FFAA7780",L"12 34 56",L"#123456                                            Z"}) {
            input(bad);
            require(!IsWindowEnabled(ok) && channels(initial),"Invalid hex changed RGB or enabled OK");
        }
        input(L"#aB3");
        wait(app,[&]{return IsWindowEnabled(ok) && channels(RGB(170,187,51));},"Short hex did not update RGB");
        input(L" 1752bf ");
        wait(app,[&]{return IsWindowEnabled(ok) && channels(RGB(23,82,191));},"Hex paste did not update RGB");
        if (choice) require(channels(*choice),"Unexpected confirmation color");
    } else if (choice) {
        const auto edit=[&](int id,BYTE channel) {
            const auto value=std::to_wstring(channel);
            send(GetDlgItem(dialog,id),WM_SETTEXT,0,reinterpret_cast<LPARAM>(value.c_str()));
        };
        edit(COLOR_RED,GetRValue(*choice));
        edit(COLOR_GREEN,GetGValue(*choice));
        edit(COLOR_BLUE,GetBValue(*choice));
        wait(app,[&]{return channels(*choice) && matches(*choice);},"RGB controls failed to update hex");
    }
    require(PostMessageW(GetDlgItem(dialog,choice ? IDOK : IDCANCEL),BM_CLICK,0,0)!=FALSE,"Finish native color dialog");
    wait(app,[&]{return !IsWindow(dialog) && IsWindowEnabled(app.window);},"Color picker remained open");
}

void selectRestore(OwnedApp& app,WPARAM key) {
    // Address only the menu loop on this test manager's UI thread. Avoid
    // moving the pointer, changing the foreground window or injecting input.
    const DWORD ui=GetWindowThreadProcessId(app.window,nullptr);
    const auto popup=[&] {
        GUITHREADINFO info{sizeof(info)};
        return GetGUIThreadInfo(ui,&info) && info.hwndMenuOwner==app.window && (info.flags&GUI_INMENUMODE);
    };
    require(PostMessageW(control(app,208),BM_CLICK,0,0)!=FALSE,"Open the restore menu");
    wait(app,popup,"Restore options did not open");
    const auto press=[&](WPARAM code) {
        require(PostMessageW(app.window,WM_KEYDOWN,code,1)!=FALSE,"Select restore option");
    };
    press(key);
    if (key!=VK_ESCAPE) press(VK_RETURN);
    wait(app,[&]{return !popup();},"Restore options stayed open");
}

#include "css_watch_tests.inc"

void verifyPersonalColors(const fs::path& exe,const fs::path& parent) {
    const auto root=parent/L"Color choices";
    require(fs::create_directories(root),"Expected a new color test profile");
    const auto file=root/L"Evening.theme.css";
    const std::string original=":root{--bg-primary:#426887;--accent:#cba742;}";
    std::ofstream(file,std::ios::binary)<<original;
    Model model(root);
    auto theme=preset(0);
    theme.layers={{theme_library::imported(theme_source::read(file)),true}};
    theme.quickCss=":root{--accent:#336699;}\n";
    model.save(theme);
    OwnedApp app;
    const auto start=[&]{
        launch(app,exe,root);
        wait(app,[&]{return IsWindowEnabled(control(app,204)) && IsWindowVisible(control(app,204));},
            "Open the Appearance page");
    };
    const auto expected=[&](const wchar_t* caption,bool custom){
        wait(app,[&]{
            return text(control(app,204))==caption && (IsWindowVisible(control(app,208))!=FALSE)==custom;
        },"Incorrect color source, code or restore state");
    };
    start();
    expected(L"Accent, #336699, Quick CSS",false);
    require(text(control(app,202))==L"Chat, #426887, Theme","Imported color source missing");
    click(app,105);
    require(IsWindowVisible(control(app,884)) && text(control(app,884))==L"Disable Quick CSS","Quick CSS switch");
    click(app,884);
    require(text(control(app,884))==L"Enable Quick CSS" && text(control(app,820))==wide(theme.quickCss),
            "Pausing Quick CSS discarded its source");
    click(app,100);
    expected(L"Accent, #CBA742, Theme",false);
    save(app,model,[&](const Theme& t){
        return !t.useQuickCss && t.quickCss==theme.quickCss && t.layers.size()==1 &&
            t.layers[0].enabled && t.layers[0].source->original==original;
    });
    close(app);
    start();
    expected(L"Accent, #CBA742, Theme",false);
    click(app,105);
    require(text(control(app,884))==L"Enable Quick CSS","Paused Quick CSS did not survive restart");
    click(app,884);
    click(app,100);
    expected(L"Accent, #336699, Quick CSS",false);
    save(app,model,[&](const Theme& t){return t.useQuickCss && t.quickCss==theme.quickCss;});
    std::puts("PASS native Quick CSS off and on across manager restart with unchanged theme files");
    pickColor(app,204,RGB(51,102,153),{},true);
    expected(L"Accent, #336699, Quick CSS",false);
    const auto chosen=RGB(23,82,191);
    pickColor(app,204,RGB(51,102,153),chosen,true);
    expected(L"Accent, #1752BF, Custom",true);
    click(app,131);
    expected(L"Accent, #1752BF, Custom",true);
    save(app,model,[&](const Theme& t){
        return t.colorOverrides[4]==chosen && t.colors==preset(1).colors && t.quickCss==theme.quickCss &&
            quick_css::compileProfile(t).theme.colors[4]==chosen;
    });
    close(app);
    start();
    expected(L"Accent, #1752BF, Custom",true);
    pickColor(app,204,chosen,{});
    const auto customizeChat=[&] {
        pickColor(app,202,RGB(66,104,135),RGB(1,2,3));
        wait(app,[&]{return text(control(app,202))==L"Chat, #010203, Custom";},"Chat override missing");
    };
    const auto checkChat=[&] {
        wait(app,[&]{return text(control(app,202))==L"Chat, #426887, Theme";},"Chat did not return to its theme");
    };
    customizeChat();
    selectRestore(app,VK_ESCAPE);
    expected(L"Accent, #1752BF, Custom",true);
    require(text(control(app,202))==L"Chat, #010203, Custom","Dismissing the menu discarded an edit");
    selectRestore(app,VK_DOWN);
    checkChat();
    expected(L"Accent, #1752BF, Custom",true);
    customizeChat();
    selectRestore(app,VK_UP);
    checkChat();
    expected(L"Accent, #336699, Quick CSS",false);
    pickColor(app,204,RGB(51,102,153),chosen);
    expected(L"Accent, #1752BF, Custom",true);
    std::puts("PASS native restore menu cancel one role and all roles");
    std::puts("PASS native picker hex paste shorthand invalid input bidirectional RGB and cancel");
    click(app,208);
    expected(L"Accent, #336699, Quick CSS",false);
    const auto draft=[&](const wchar_t* css) {
        click(app,105);
        require(send(control(app,820),WM_SETTEXT,0,reinterpret_cast<LPARAM>(css))!=0,"Replace Quick CSS");
        click(app,100);
    };
    draft(L":root{--accent:#135;}");
    require(text(control(app,204))==L"Accent, #113355, Quick CSS","Old swatch after leaving Quick CSS");
    draft(L":root{--accent:");
    const auto fallback=preset(1).colors[4];
    pickColor(app,204,fallback,chosen,true);
    expected(L"Accent, #1752BF, Custom",true);
    draft(wide(theme.quickCss).c_str());
    expected(L"Accent, #1752BF, Custom",true);
    click(app,208);
    expected(L"Accent, #336699, Quick CSS",false);
    std::puts("PASS native immediate Quick CSS navigation incomplete draft custom color and recovery");
    const auto base=preset(1).colors[0];
    pickColor(app,200,base,RGB(0,0,0));
    require(text(control(app,200))==L"Server rail, #000000, Palette","An unstyled slot must edit the base palette");
    save(app,model,[&](const Theme& t){
        return !t.overrideMask() && !t.colors[0] && t.quickCss==theme.quickCss && t.layers.size()==1 &&
            t.layers.front().source->original==original && quick_css::compileProfile(t).theme.colors[4]==RGB(51,102,153);
    });
    close(app);
    require(pluginBytes(file)==original,"Color edits changed the original stylesheet");
    std::puts("PASS native active swatches picker cancel edit preset restart restore and unchanged sources");
}

bool focusIn(const OwnedApp& app,int id) {
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(GetWindowThreadProcessId(app.window,nullptr),&info) &&
        info.hwndFocus==control(app,id);
}
void searchSettings(const OwnedApp& app,const wchar_t* term) {
    click(app,886);
    const auto query=control(app,887);
    require(IsWindowVisible(query) && IsWindowVisible(control(app,502)) && !IsWindowVisible(control(app,100)) &&
        send(control(app,888),LB_GETCOUNT)==8 && !IsWindowVisible(control(app,891)),
        "Find should open with all pages and no other controls behind it");
    send(query,WM_SETTEXT,0,reinterpret_cast<LPARAM>(term));
    const auto count=send(control(app,888),LB_GETCOUNT);
    if (count!=(std::wstring_view(term)==L"Edit Quick CSS" ? 2 : 1) || !IsWindowEnabled(control(app,890)))
        throw std::runtime_error("Find matches for "+utf8(term)+" = "+std::to_string(count));
}
void searchListing(OwnedApp& app,const wchar_t* term,const wchar_t* name,const wchar_t* section,const wchar_t* status) {
    searchSettings(app,term);
    const auto list=control(app,888);
    const auto count=send(list,LB_GETTEXTLEN,0);
    require(count>0 && count<2048 && send(list,LB_GETCURSEL)==0,"Missing accessible search result");
    std::wstring line(static_cast<size_t>(count)+1,wchar_t{});
    require(send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(line.data()))==count,"Could not read the result label");
    if (!line.starts_with(name) || line.find(section)==line.npos || line.find(status)==line.npos ||
        text(control(app,890))!=L"View catalog")
        throw std::runtime_error("Missing catalog source, status or action for "+utf8(term)+": "+utf8(line.c_str()));
}

void verifyFindSettings(OwnedApp& app,const Model& model) {
    const auto saved=model.load().quickCss;
    searchSettings(app,L"Edit Quick CSS");
    const auto edit=control(app,887),results=control(app,888);
    require(PostMessageW(edit,WM_KEYDOWN,VK_DOWN,1)!=FALSE,"Find navigation down");
    wait(app,[&]{return send(results,LB_GETCURSEL)==1 && focusIn(app,887);},
        "Down should change the selection while typing");
    require(PostMessageW(edit,WM_KEYDOWN,VK_UP,1)!=FALSE,"Find navigation up");
    wait(app,[&]{return send(results,LB_GETCURSEL)==0 && focusIn(app,887);},
        "Up should return to the best match while typing");
    click(app,890);
    const auto css=control(app,820);
    require(IsWindowVisible(css) && focusIn(app,820),"Quick CSS search did not focus the editor");
    const std::wstring draft=L":root { --accent: #ff6677; }";
    send(css,WM_SETTEXT,0,reinterpret_cast<LPARAM>(draft.c_str()));
    click(app,886);
    const auto query=control(app,887);
    send(query,WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"no result for this query"));
    require(!IsWindowEnabled(control(app,890)) && !IsWindowVisible(control(app,888)),"Empty search allowed navigation");
    require(PostMessageW(query,WM_KEYDOWN,VK_ESCAPE,1)!=FALSE,"Send find escape");
    wait(app,[&]{return IsWindowVisible(css) && (focusIn(app,820) || focusIn(app,886));},
        "Escape did not restore focus to the editor or the Find button");
    require(text(css)==draft,"Find replaced the unsaved editor text");
    require(model.load().quickCss==saved,"Find wrote unsaved CSS to disk");
    searchListing(app,L"bEtTeRDiscord radial-status",L"RadialStatus",L"BetterDiscord theme",L"Partial");
    click(app,889);
    searchListing(app,L"bd permissions viewer",L"PermissionsViewer",L"BetterDiscord plugin",L"Waiting");
    click(app,889);
    searchListing(app,L"Vencord copy user urls",L"CopyUserURLs",L"Vencord plugin",L"Local draft");
    require(PostMessageW(query,WM_KEYDOWN,VK_ESCAPE,1)!=FALSE,"Close the offline catalog search");
    wait(app,[&]{return IsWindowVisible(css) && !IsWindowVisible(query);},"Catalog search did not return to the editor");
    require(text(css)==draft && model.load().quickCss==saved,"Browsing names changed the active Quick CSS draft");
    searchSettings(app,L"automatic Updates");
    require(PostMessageW(query,WM_KEYDOWN,VK_RETURN,1)!=FALSE,"Open find result with Enter");
    wait(app,[&]{return IsWindowVisible(control(app,800)) && focusIn(app,800);},"Find missed automatic updates");
    searchSettings(app,L"PLUGIN preferences");
    click(app,890);
    require(IsWindowVisible(control(app,920)) && focusIn(app,920),"Find opened a file dialog or missed Discover");
    searchSettings(app,L"WiNtEr themes");
    click(app,890);
    require(focusIn(app,853) && send(control(app,853),LB_GETCURSEL)==0 && text(control(app,854))==L"Disable" &&
        text(css)==draft && model.load().quickCss==saved,"Find changed theme state or discarded Quick CSS");
    searchSettings(app,L"themes snow");
    send(app.window,WM_COMMAND,MAKEWPARAM(888,LBN_DBLCLK),reinterpret_cast<LPARAM>(results));
    require(focusIn(app,853) && send(control(app,853),LB_GETCURSEL)==1,"Theme result did not identify the right source");
    click(app,105);
    send(css,WM_SETTEXT,0,reinterpret_cast<LPARAM>(wide(saved).c_str()));
    click(app,106);
    std::cout<<"PASS in-pane Find native focus, unsaved CSS, theme selection, updates and Discover\n";
}

void launchLibraryTest(OwnedApp& app,const fs::path& exe,const fs::path& profile,const fs::path& bdRoot,const fs::path& vc) {
    // Only the test child inherits these roots. The test never looks at a user's files.
    struct Override {
        const wchar_t* key;
        std::wstring previous;
        explicit Override(const wchar_t* name,const fs::path& path) : key(name),previous(32768,L'\0') {
            const auto count=GetEnvironmentVariableW(key,previous.data(),static_cast<DWORD>(previous.size()));
            require(count<previous.size(),"Test environment value too long");
            previous.resize(count);
            require(SetEnvironmentVariableW(key,path.c_str())!=FALSE,"Cannot isolate library test");
        }
        ~Override() { SetEnvironmentVariableW(key,previous.empty() ? nullptr : previous.c_str()); }
    };
    const Override bdPath(L"BETTERDISCORD_DATA_PATH",bdRoot),vcPath(L"VENCORD_USER_DATA_DIR",vc);
    launch(app,exe,profile);
}
void verifyLocalLibraries(const fs::path& exe,const fs::path& parent) {
    const auto root=parent/L"Library search",profile=root/L"Profile",bdRoot=root/L"BetterDiscord",vc=root/L"Vencord";
    require(fs::create_directories(profile),"Expected a fresh discovery profile");
    Model model(profile);
    model.save(preset(0));
    OwnedApp app;
    launchLibraryTest(app,exe,profile,bdRoot,vc);
    click(app,107);
    require(IsWindowVisible(control(app,921)) && !IsWindowVisible(control(app,922)),"Scan needs an explicit action");
    click(app,921);
    wait(app,[&]{ return IsWindowEnabled(control(app,921)) &&
        text(control(app,700)).find(L"No local BetterDiscord")!=std::wstring::npos; },"Missing empty library hint");
    require(IsWindowVisible(control(app,918)) && !IsWindowVisible(control(app,923)),"Manual import should stay visible");
    fs::create_directories(bdRoot/L"plugins");
    fs::create_directories(vc/L"themes");
    fs::create_directories(vc/L"settings");
    const auto file=bdRoot/L"plugins/Local.plugin.js";
    std::ofstream(file)<<"/** @name Local */\nmodule.exports={start(){throw Error('Should be disabled')},stop(){}};";
    std::ofstream(bdRoot/L"plugins/Local.config.json")<<R"({"test":true})";
    std::ofstream(vc/L"themes/Frost.css")<<":root{--accent:#ddccfe}";
    std::ofstream(vc/L"settings/quickCss.css")<<":root{--accent:#cafe57}";
    const auto script=pluginBytes(file);
    const auto list=control(app,922);
    click(app,921);
    wait(app,[&]{return IsWindowVisible(list) && send(list,CB_GETCOUNT)==4 && IsWindowEnabled(control(app,923));},
         "Local search did not discover plugins, preferences, themes and CSS");
    const auto review=[&](int index) {
        require(send(list,CB_SETCURSEL,index)==index,"Cannot select a local library");
        click(app,923);
    };
    for (int i:{0,1,2}) {
        review(i);
        wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,877)) &&
            !IsWindowVisible(list) && !IsWindowVisible(control(app,921));},"Missing review for local source");
        require(send(control(app,874),LB_GETCOUNT)==1 && IsWindowEnabled(control(app,878))==(i!=1),
            "Review did not distinguish add-ons and settings for an absent plugin");
        click(app,877);
        require(IsWindowVisible(list) && send(list,CB_GETCURSEL)==i,"Cancelled review lost its source");
    }
    require(!fs::exists(profile/L"plugins/Local.plugin.js") && pluginBytes(file)==script &&
        model.load().layers.empty() && workers(app,exe).empty(),"Discover changed or executed an add-on");
    fs::remove(vc/L"themes/Frost.css");
    review(2);
    wait(app,[&]{return IsWindowEnabled(control(app,921)) &&
        text(control(app,700)).find(L"Scan again")!=std::wstring::npos;},"Stale source did not prompt a rescan");
    click(app,921);
    wait(app,[&]{return IsWindowEnabled(control(app,923)) && send(list,CB_GETCOUNT)==3;},"Rescan kept a deleted file");
    review(2);
    wait(app,[&]{return IsWindowVisible(control(app,820)) && text(control(app,820)).find(L"#cafe57")!=std::wstring::npos;},
        "Vencord Quick CSS did not reach the editor");
    require(model.load().quickCss.empty() && !IsWindowVisible(list),"Quick CSS must remain a preview until saved");
    save(app,model,[](const Theme& theme){return theme.quickCss.find("#cafe57")!=std::string::npos;});
    close(app);
    std::puts("PASS local libraries opt-in, review, cancel, rescan and Quick CSS save");
}
void verifyThemeLibrary(const fs::path& exe,const fs::path& parent,const fs::path& input) {
    const auto root=parent/L"Theme library",folder=root/L"Local example";
    require(fs::create_directories(folder),"Expected a fresh library workspace");
    Model model(root);
    auto initial=preset(0);
    initial.quickCss=":root{--accent:#56bcce;}";
    model.save(initial);
    const auto native=root/L".local/native/themes/betterphoenix.theme.css";
    const auto first=folder/L"Winter.theme.css";
    const std::string original="\xef\xbb\xbf/** @name Winter */\r\n@import 'base.css';\n"
        "@import 'https://styles.example.org/theme.css';\r\n:root{--accent:var(--ink);}";
    std::ofstream(first,std::ios::binary)<<original;
    std::ofstream(folder/L"base.css")<<":root{--ink:#739ac1;}";
    const auto collection=input/L"collection.zip";
    const auto zip=pluginBytes(collection);
    OwnedApp app;
    const auto start=[&](const fs::path& path) {
        launch(app,exe,root,{},{},PluginWindows::Isolated,path,true);
    };
    const auto rows=[&]{return send(control(app,853),LB_GETCOUNT);};
    const auto enabled=[&](int id){return IsWindowEnabled(control(app,id))!=FALSE;};
    const auto visible=[&](int id){return IsWindowVisible(control(app,id))!=FALSE;};
    const auto saved=[&](size_t count,const std::string& accent) {
        save(app,model,[&](const Theme& value) {
            return value.layers.size()==count && pluginBytes(native).find("--accent-color: "+accent)!=std::string::npos;
        });
    };
    start(folder);
    wait(app,[&]{return visible(853) && rows()==1 && enabled(500);},"Theme folder did not open in the library");
    require(visible(823) && !visible(820) && !visible(834) && text(control(app,854))==L"Disable" &&
            !enabled(855) && !enabled(856) && model.load().layers.empty(),"Unexpected initial controls or early write");
    answerPrompt(app,823,L"Load linked CSS",L"styles.example.org",IDNO);
    send(control(app,851),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"https://themes.example.org/main.css"));
    answerPrompt(app,852,L"Load linked CSS",L"themes.example.org",IDNO);
    require(rows()==1 && text(control(app,820))==wide(initial.quickCss),"Declining a download changed Quick CSS or added a theme");
    click(app,100); click(app,131); click(app,106);
    saved(1,"#56bcce");
    require(model.load().layers.at(0).source->original==original && model.load().quickCss==initial.quickCss &&
            pluginBytes(first)==original,"Changing starting palettes overwrote a theme");
    close(app);
    start(first);
    wait(app,[&]{return text(control(app,700)).find(L"Theme added")!=std::wstring::npos;},"Theme reimport did not complete");
    require(rows()==1,"Reimporting unchanged CSS duplicated a layer");
    saved(1,"#56bcce");
    close(app);
    start(collection);
    wait(app,[&]{return visible(826);},"Expected library archive picker");
    click(app,827);
    require(visible(853) && rows()==1 && !visible(820),"Archive cancel did not return to the library");
    close(app);
    start(collection);
    wait(app,[&]{return visible(826);},"Expected library theme picker");
    chooseFromZip(app,L"Snow");
    wait(app,[&]{return rows()==2 && visible(853) && visible(834);},"ZIP did not add a second theme with its own image");
    require(!visible(823) && enabled(855) && !enabled(856) && send(control(app,853),LB_GETCURSEL)==1,
            "Selection or source access leaked across themes");
    verifyFindSettings(app,model);
    answerPrompt(app,834,L"Use theme background",L"bundle/art/sky photo.png",IDNO);
    click(app,105);
    require(text(control(app,820))==wide(initial.quickCss) && !visible(834),"Opening Quick CSS picked up another source's image");
    click(app,822);
    click(app,106);
    saved(2,"#123456");
    click(app,855);
    require(!enabled(855) && enabled(856) && send(control(app,853),LB_GETCURSEL)==0,"Move up did not follow selection");
    saved(2,"#739ac1");
    click(app,856);
    click(app,854);
    require(text(control(app,854))==L"Enable","Disable label not updated");
    saved(2,"#739ac1");
    require(!model.load().layers.at(1).enabled && model.load().quickCss.empty(),"Order or disabled state lost");
    click(app,859);
    require(visible(860) && !visible(853) && send(control(app,860),LB_GETCURSEL)==4 &&
            text(control(app,861)).find(L"Winter.theme.css")!=std::wstring::npos,
            "Theme details did not follow the winning library layer");
    click(app,862);
    require(!visible(860) && visible(853) && send(control(app,853),LB_GETCURSEL)==0 && rows()==2,
            "Theme details did not select the source theme");
    close(app);
    fs::rename(folder,root/L"Original moved");
    start({});
    wait(app,[&]{return visible(853) && rows()==2;},"No offline library");
    require(visible(823) && !visible(834) && !enabled(858),"Initial selection, link permission or undo state changed on restart");
    send(control(app,853),LB_SETCURSEL,1);
    send(app.window,WM_COMMAND,MAKEWPARAM(853,LBN_SELCHANGE),reinterpret_cast<LPARAM>(control(app,853)));
    require(!visible(823) && !visible(834) && text(control(app,854))==L"Enable","Image grant persisted across restart");
    click(app,854);
    click(app,857);
    require(rows()==1 && enabled(858) && visible(823),"Remove did not restore the earlier theme");
    click(app,858);
    require(rows()==2 && !enabled(858) && !visible(823),"Undo did not restore the same selection");
    saved(2,"#123456");
    click(app,857); click(app,857);
    require(!visible(853) && !enabled(854) && !enabled(857) && enabled(858),"Last removal left stale controls");
    save(app,model,[](const Theme& t){return t.layers.empty() && t.quickCss.empty();});
    require(pluginBytes(collection)==zip && pluginBytes(root/L"Original moved/Winter.theme.css")==original &&
            workers(app,exe).empty(),"Editing a theme wrote to a source file or started a plugin");
    close(app);
    std::puts("PASS desktop theme library originals order toggle undo duplicate approvals Quick CSS restart isolation");
}

// Opt in with check-theme-sources --zip-preview --live-urls. Only the
// particular hosts listed by the pinned test manifest can be confirmed.
// Optional, restricted to a pinned local entry. Confirm only a single
// raw.githubusercontent.com origin. Every additional host is declined.
void verifyRepositoryCss(const fs::path& exe) {
    const auto folder=fs::canonical(fs::current_path());
    const auto root=folder/L"theme-profile",source=folder/L"entry.theme.css";
    require(folder.filename().wstring().starts_with(L"repository-css-") && fs::create_directory(root),
        "Use a fresh repository CSS test folder");
    const auto original=pluginBytes(source);
    Model model(root);
    OwnedApp app;
    launch(app,exe,root,{},{},PluginWindows::Isolated,source,true,55000);
    wait(app,[&]{return IsWindowVisible(control(app,823)) && IsWindowEnabled(control(app,823)) &&
        send(control(app,853),LB_GETCOUNT)==1;},"Missing linked theme");
    const auto decide=[&](const wchar_t* title,int button,bool repository) {
        HWND dialog{};
        wait(app,[&] {
            HWND candidate{};
            while ((candidate=FindWindowExW(nullptr,candidate,L"#32770",title))) {
                DWORD pid{};
                GetWindowThreadProcessId(candidate,&pid);
                if (pid==app.pid && GetWindow(candidate,GW_OWNER)==app.window && IsWindowVisible(candidate)) {
                    dialog=candidate;
                    return true;
                }
            }
            return false;
        },"Expected the repository CSS approval",20000);
        require(LOWORD(send(dialog,DM_GETDEFID))==IDCANCEL && GetDlgItem(dialog,button),
            "Repository and follow-up prompts must default to Cancel");
        std::wstring prompt;
        HWND label{};
        while ((label=FindWindowExW(dialog,label,L"Static",nullptr))) prompt+=text(label);
        if (repository) {
            const auto begin=prompt.find(L"https://");
            require(begin!=prompt.npos && prompt.substr(begin).starts_with(L"https://raw.githubusercontent.com\n") &&
                prompt.find(L"https://",begin+1)==prompt.npos && prompt.find(L"GitHub")!=prompt.npos,
                "Refusing unexpected site during repository CSS verification");
        } else require(prompt.find(L"only the files already approved")!=prompt.npos,
            "Additional domains must be optional");
        send(GetDlgItem(dialog,button),BM_CLICK);
        wait(app,[&]{return !IsWindow(dialog);},"Theme prompt stayed open");
    };
    require(PostMessageW(control(app,823),BM_CLICK,0,0)!=FALSE,"Could not review CSS");
    decide(L"Load linked CSS",IDCANCEL,true);
    require(model.load().layers.empty() && pluginBytes(source)==original,"Cancel changed the profile or entry");
    require(PostMessageW(control(app,823),BM_CLICK,0,0)!=FALSE,"Could not reload CSS");
    decide(L"Load linked CSS",IDYES,true);
    decide(L"Review linked sites",IDNO,false);
    wait(app,[&]{return text(control(app,700)).find(L"approved styles only")!=std::wstring::npos &&
        IsWindowEnabled(control(app,854));},"Declining extra sites discarded the verified copy");
    if (text(control(app,854))==L"Enable") click(app,854);
    save(app,model,[&](const Theme& theme) {
        if (theme.layers.size()!=1 || !theme.layers[0].enabled) return false;
        const auto& entry=*theme.layers[0].source;
        return entry.original==original && entry.snapshot && entry.snapshot->find("raw.githubusercontent.com/")!=std::string::npos &&
            entry.snapshot->find("Skipped import")!=std::string::npos;
    });
    const auto expected=pluginBytes(root/L".local/themes.json");
    close(app);
    launch(app,exe,root,{},{},PluginWindows::Isolated,{},true);
    wait(app,[&]{return send(control(app,853),LB_GETCOUNT)==1 && IsWindowEnabled(control(app,823));},
         "Verified theme was missing on restart");
    require(pluginBytes(root/L".local/themes.json")==expected && pluginBytes(source)==original,
        "Restart rewrote the original CSS or saved snapshot");
    close(app);
    std::puts("PASS repository CSS cancel, verified GitHub files, skip additional sites, save and offline restart");
}

void verifyOriginalUrl(const fs::path& exe) {
    const auto folder=fs::canonical(fs::current_path());
    const auto root=folder/L"url-preview";
    require(folder.filename().wstring().starts_with(L"pinned-themes-") && fs::create_directory(root),
            "Use a fresh URL fixture");
    const auto expected=pluginBytes(folder/L"Original.theme.css");
    const auto address=pluginBytes(folder/L"Entry.url.txt");
    const auto known="\n"+pluginBytes(folder/L"Hosts.txt")+"\n";
    const auto entry=linked_css::link(address);
    require(entry && known.find("\n"+entry->host+"\n")!=known.npos,"Missing initial host in theme test");
    Model model(root);
    OwnedApp app;
    launch(app,exe,root,{},{},PluginWindows::Isolated,{},true);
    const auto value=wide(address);
    send(control(app,851),WM_SETTEXT,0,reinterpret_cast<LPARAM>(value.c_str()));
    const auto review=[&](int button,bool declineExtra) {
        require(PostMessageW(control(app,button),BM_CLICK,0,0)!=FALSE,"Could not request a theme");
        std::set<std::string> confirmed;
        wait(app,[&] {
            HWND dialog{};
            while ((dialog=FindWindowExW(nullptr,dialog,L"#32770",nullptr))) {
                DWORD pid{};
                GetWindowThreadProcessId(dialog,&pid);
                if (pid!=app.pid || GetWindow(dialog,GW_OWNER)!=app.window || !IsWindowVisible(dialog)) continue;
                if (text(dialog)!=(confirmed.empty() ? L"Load linked CSS" : L"Review linked sites")) continue;
                require(LOWORD(send(dialog,DM_GETDEFID))==(confirmed.empty() ? IDNO : IDCANCEL) &&
                    GetDlgItem(dialog,IDYES),"Unexpected approval defaults");
                const auto before=confirmed.size();
                HWND label{};
                while ((label=FindWindowExW(dialog,label,L"Static",nullptr))) {
                    const auto prompt=utf8(text(label));
                    for (size_t pos=0;(pos=prompt.find("https://",pos))!=prompt.npos;) {
                        pos+=8;
                        const auto host=prompt.substr(pos,prompt.find_first_of("\r\n",pos)-pos);
                        require(known.find("\n"+host+"\n")!=known.npos && confirmed.insert(host).second,
                                "Unexpected or duplicate host in URL test");
                    }
                }
                require(confirmed.size()>before,"A download needs a named site");
                send(GetDlgItem(dialog,declineExtra && before ? IDCANCEL : IDYES),BM_CLICK);
                return false;
            }
            // A message box briefly re-enables its owner before the next
            // network job disables the controls. Wait for the actual result.
            if (confirmed.empty() || !IsWindowEnabled(app.window) || !IsWindowEnabled(control(app,852))) return false;
            if (declineExtra) return confirmed.size()>1 && text(control(app,700)).find(L"No new sites contacted")!=std::wstring::npos;
            return send(control(app,853),LB_GETCOUNT)==1 && text(control(app,851)).empty();
        },"Timed out reviewing linked styles",21000);
        return confirmed.size();
    };
    const auto sites=review(852,false);
    if (send(control(app,853),LB_GETCOUNT)!=1)
        throw std::runtime_error("URL import did not load: "+utf8(text(control(app,700))));
    require(sites>=2 && text(control(app,851)).empty() && text(control(app,820)).empty() &&
            IsWindowVisible(control(app,823)) && text(control(app,823))==L"Refresh styles...",
            "Direct link failed to request dependent styles or changed editor text");
    save(app,model,[&](const Theme& t){
        return t.layers.size()==1 && t.layers[0].enabled && t.layers[0].source->url==address &&
               t.layers[0].source->original==expected && t.layers[0].source->snapshot && t.quickCss.empty();
    });
    const auto previous=pluginBytes(root/L".local/themes.json");
    answerPrompt(app,823,L"Load linked CSS",wide(entry->host).c_str(),IDNO);
    require(pluginBytes(root/L".local/themes.json")==previous && workers(app,exe).empty(),"Cancelled refresh changed the profile");
    const auto snapshot=model.load();
    const auto palette=quick_css::compileProfile(snapshot);
    std::cout<<"Approved palette "<<palette.mapped;
    for (size_t index=0;index<8;++index) std::cout<<" "<<palette.nativeColor(index).hex();
    std::cout<<"\n";
    require(review(823,true)>1 && text(control(app,700)).find(L"No new sites contacted")!=std::wstring::npos,
            "Declining the next site did not cancel the refresh");
    require(pluginBytes(root/L".local/themes.json")==previous,"Partial refresh changed the saved library");
    save(app,model,[&](const Theme& t) {
        return t.layers.size()==1 && t.layers[0].source->snapshot==snapshot.layers[0].source->snapshot &&
               t.layers[0].source->original==expected;
    });
    close(app);
    launch(app,exe,root,{},{},PluginWindows::Isolated,{},true);
    wait(app,[&]{return send(control(app,853),LB_GETCOUNT)==1 && IsWindowEnabled(control(app,823));},
         "URL theme was missing on offline startup");
    require(pluginBytes(root/L".local/themes.json")==previous,"Offline startup rewrote the approved CSS");
    close(app);
    std::cout<<"PASS native URL import exact entry, separate approvals, cancelled refresh, offline startup. Sites "<<sites<<"\n";
}

void verifyOriginalTheme(const fs::path& exe) {
    const auto folder=fs::canonical(fs::current_path());
    require(folder.filename().wstring().starts_with(L"pinned-themes-"),"Use an isolated theme test folder");
    const auto root=folder/L"preview";
    require(fs::create_directory(root),"Original theme test requires an empty profile");
    const auto archive=folder/L"Original.zip";
    const auto bytes=pluginBytes(archive);
    auto source=pluginBytes(folder/L"Original.theme.css");
    if (source.starts_with("\xef\xbb\xbf")) source.erase(0,3);
    const auto expected=wide(theme_source::editorText(source));
    OwnedApp app;
    launch(app,exe,root,{},{},PluginWindows::Isolated,archive);
    wait(app,[&]{return IsWindowVisible(control(app,820)) && text(control(app,820))==expected;},
        "Original ZIP did not open with the expected editor text");
    require(workers(app,exe).empty() && Model(root).load().quickCss.empty(),"Theme preview changed the profile");
    close(app);
    require(pluginBytes(archive)==bytes,"Original theme ZIP changed");
    std::puts("PASS original theme ZIP preview matched source");
    Model model(root);
    auto profile=model.load();
    profile.quickCss=":root{--border-color:#536279;}";
    model.save(profile);
    launch(app,exe,root,{},{},PluginWindows::Isolated,archive,true);
    wait(app,[&]{return IsWindowVisible(control(app,853)) && send(control(app,853),LB_GETCOUNT)==1 &&
            IsWindowEnabled(control(app,500));},"Original ZIP did not open in Themes");
    const auto original=pluginBytes(folder/L"Original.theme.css");
    save(app,model,[&](const Theme& theme) {
        return theme.layers.size()==1 && theme.layers[0].source->original==original && theme.quickCss==profile.quickCss;
    });
    close(app);
    launch(app,exe,root,{},{},PluginWindows::Isolated,{},true);
    wait(app,[&]{return IsWindowVisible(control(app,853)) && IsWindowEnabled(control(app,854));},
        "Original theme did not survive restart");
    require(text(control(app,820))==wide(profile.quickCss) && workers(app,exe).empty() && pluginBytes(archive)==bytes,
        "Theme preview changed user CSS, started a worker or changed the ZIP");
    close(app);
    std::puts("PASS original theme preserved in the library with independent Quick CSS after restart");
}

void chooseTestFile(OwnedApp& app,int id,const fs::path& path) {
    const auto button=control(app,id);
    require(IsWindowVisible(button) && IsWindowEnabled(button) &&
        PostMessageW(button,BM_CLICK,0,0),"Open Discover picker");
    HWND dialog{},edit{};
    ULONGLONG readyAt{};
    wait(app,[&] {
        HWND candidate{};
        while ((candidate=FindWindowExW(nullptr,candidate,L"#32770",nullptr))) {
            DWORD pid{};
            GetWindowThreadProcessId(candidate,&pid);
            if (pid!=app.pid || GetWindow(candidate,GW_OWNER)!=app.window || !IsWindowVisible(candidate) ||
                !IsWindowEnabled(candidate) || !text(candidate).starts_with(L"Choose ")) continue;
            const auto ok=GetDlgItem(candidate,IDOK);
            if (!ok || !IsWindowVisible(ok) || !IsWindowEnabled(ok)) continue;
            // The folder chooser exposes edt1 directly. The file chooser
            // nests the filename field inside its visible combo box.
            HWND field=GetDlgItem(candidate,0x0480);
            if (!field || !IsWindowVisible(field) || !IsWindowEnabled(field)) field=nullptr;
            if (!field) EnumChildWindows(candidate,[](HWND child,LPARAM param)->BOOL {
                wchar_t name[40]{},parent[40]{};
                GetClassNameW(child,name,40);
                GetClassNameW(GetParent(child),parent,40);
                if (!_wcsicmp(name,L"Edit") && !_wcsicmp(parent,L"ComboBox") &&
                    IsWindowVisible(child) && IsWindowEnabled(child)) {
                    *reinterpret_cast<HWND*>(param)=child;
                    return FALSE;
                }
                return TRUE;
            },reinterpret_cast<LPARAM>(&field));
            if (!field) continue;
            if (candidate!=dialog || edit!=field) {
                dialog=candidate;
                edit=field;
                readyAt=GetTickCount64();
            }
            return GetTickCount64()-readyAt>=120;
        }
        return false;
    },"Owned Discover chooser unavailable",6500);
    require(GetWindow(dialog,GW_OWNER)==app.window && IsChild(dialog,edit),"Owned chooser changed");
    if (!path.empty()) {
        require(path.is_absolute() && send(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(path.c_str())),
            "Enter an isolated add-on path");
    }
    require(PostMessageW(GetDlgItem(dialog,path.empty() ? IDCANCEL : IDOK),BM_CLICK,0,0),
        "Finish owned Discover picker");
    wait(app,[&]{return !IsWindow(dialog) && IsWindowEnabled(app.window);},"Discover chooser did not close");
}

void verifyDiscoverPicker(const fs::path& exe) {
    const auto root=fs::current_path()/L"discover-test";
    const auto incoming=root/L"BetterDiscord",file=incoming/L"plugins"/L"Desk test.plugin.js";
    const auto theme=incoming/L"themes"/L"Night.theme.css";
    require(fs::create_directory(root) && fs::create_directories(file.parent_path()) &&
            fs::create_directories(theme.parent_path()),"Use a fresh Discover workspace");
    std::ofstream(file)<<"/** @name DeskTest */\nmodule.exports={start(){throw Error('Review ran a plugin')},stop(){}};";
    std::ofstream(theme)<<":root{--accent:#aecffe}";
    const auto profile=root/L"data";
    require(fs::create_directory(profile),"Create Discover data");
    const auto config=root/L"PrefsDemo.config.json";
    std::ofstream(config)<<R"({"scale":1.25,"enabled":true,"privateKey":"skip"})";
    fs::create_directories(profile/L"plugins");
    const auto installed=profile/L"plugins/PrefsDemo.plugin.js";
    std::ofstream(installed)<<R"(/** @name PrefsDemo */
module.exports={start(){
    const scale=BdApi.Data.load("PrefsDemo","scale");
    BdApi.Data.save("PrefsDemo","readBack",scale===1.25);
},stop(){}};
)";
    const auto original=pluginBytes(installed);
    Model model(profile);
    model.save(preset(0));
    OwnedApp app;
    launch(app,exe,profile);
    click(app,107);
    const auto picker=[&](int id,const fs::path& path) { chooseTestFile(app,id,path); };
    const auto clean=[&] {
        require(IsWindowVisible(control(app,918)) && IsWindowVisible(control(app,919)) &&
            !IsWindowVisible(GetDlgItem(app.window,874)) && model.load().layers.empty() &&
            !fs::exists(profile/L"plugins"/file.filename()) && workers(app,exe).empty(),
            "Cancelled Discover review installed or ran an add-on");
    };
    const auto waitReview=[&] {
        // The list and cancel button can be visible while the previous
        // page is still being hidden. Check the complete transition.
        wait(app,[&] {
            return IsWindowVisible(GetDlgItem(app.window,874)) &&
                IsWindowVisible(GetDlgItem(app.window,877)) && IsWindowEnabled(control(app,877)) &&
                !IsWindowVisible(control(app,918)) && !IsWindowVisible(control(app,919)) &&
                !IsWindowVisible(control(app,920));
        },"Discover did not finish switching to review");
    };
    picker(924,{});
    clean();
    picker(918,{});
    clean();
    for (int id:{918,919}) {
        picker(id,id==918 ? file : incoming);
        waitReview();
        require(send(control(app,874),LB_GETCOUNT)==(id==918 ? 1 : 2),"Discover reviewed unexpected files");
        require(workers(app,exe).empty(),"Add-on review started a worker");
        click(app,877);
        clean();
    }
    picker(920,{});
    clean();
    for (int pass=0;pass<2;++pass) {
        picker(920,config);
        waitReview();
        const auto list=control(app,874);
        require(send(list,LB_GETCOUNT)==1,"Settings review did not contain one row");
        require(send(list,LB_GETSELCOUNT)==1,"Importable settings were not selected");
        require(workers(app,exe).empty(),"Settings review started a worker");
        require(addon::Store(profile).load(L"js:PrefsDemo").empty(),"Review wrote plugin settings before import");
        if (!pass) {
            click(app,877);
            clean();
            continue;
        }
        click(app,876);
        require(!IsWindowEnabled(control(app,878)),"Clearing preferences did not disable Import");
        click(app,875);
        std::ofstream(config)<<R"({"scale":99})";
        click(app,878);
        wait(app,[&]{return IsWindowVisible(control(app,810)) && IsWindowEnabled(control(app,811));},
            "Imported settings did not return to Plugins");
    }
    const auto values=addon::Store(profile).load(L"js:PrefsDemo");
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty() && values.size()==1 &&
        values.at(R"(D["PrefsDemo","scale"])")=="1.25" && pluginBytes(installed)==original &&
        pluginBytes(config)==R"({"scale":99})","Import replaced files, started a plugin or lost the approved snapshot");
    click(app,811);
    wait(app,[&]{return text(control(app,811))==L"Disable" && workers(app,exe).size()==1;},"Imported preference owner did not start");
    click(app,811);
    wait(app,[&]{return text(control(app,811))==L"Enable" && workers(app,exe).empty();},"Test worker did not retire");
    close(app);
    require(addon::Store(profile).load(L"js:PrefsDemo").at(R"(D["PrefsDemo","readBack"])")=="true",
        "Plugin did not receive the imported value via BdApi.Data");
    std::puts("PASS Discover reviewed disabled plugin settings, cancelled, preserved files and verified BdApi.Data after enable");
    std::puts("PASS Discover file and folder dialogs, mixed review, cancel without installing or starting plugins");
}

void verifyAddonImport(const fs::path& exe,const fs::path& parent,const fs::path& input) {
    const auto root=parent/L"Add-on review",source=root/L"BetterDiscord";
    const auto plugins=source/L"plugins",themes=source/L"themes";
    require(fs::create_directories(plugins/L"data") && fs::create_directory(themes),"Fresh add-on profile");
    Model model(root);
    auto initial=preset(0);
    initial.quickCss=":root{--accent:#73aacc;}";
    model.save(initial);
    const auto original=input/L"WelcomeBack.plugin.js",incoming=plugins/L"WelcomeBack.plugin.js";
    const auto installed=root/L"plugins/WelcomeBack.plugin.js";
    require(fs::copy_file(original,incoming) && fs::copy_file(original,plugins/L"WelcomeBack2.PLUGIN.JS"),"Copy original plugin");
    std::ofstream(plugins/L"Broken.plugin.js")<<"bad metadata";
    std::ofstream(plugins/L"Preferences.json")<<"{}";
    std::ofstream(plugins/L"data/Hidden.plugin.js")<<"/** @name Invisible */";
    std::ofstream(plugins/L"Optional.plugin.js")<<"/** @name Optional */";
    const auto entry=themes/L"Winter.theme.css";
    const std::string css="\xef\xbb\xbf/** @name Winter */\r\n@import 'base.css';\n"
        "@import 'https://styles.example.org/base.css';\r\n:root{--accent:var(--ice);}";
    std::ofstream(entry,std::ios::binary)<<css;
    std::ofstream(themes/L"base.css")<<":root{--ice:#d3eeff;}";
    {
        // Real shell DROPFILES and Explorer buffers, including spaces and
        // Unicode. Explicit CSS files retain order and can be plain CSS.
        const auto extra=source/L"夜 Sky.css";
        std::ofstream(extra)<<"body{}";
        const std::wstring nul(1,L'\0');
        const auto names=extra.wstring()+nul+incoming.wstring()+nul+nul;
        const auto size=sizeof(DROPFILES)+names.size()*sizeof(wchar_t);
        const auto buffer=GlobalAlloc(GHND,size);
        auto* data=static_cast<DROPFILES*>(GlobalLock(buffer));
        require(data!=nullptr,"Shell drop buffer");
        data->pFiles=sizeof(DROPFILES);
        data->fWide=TRUE;
        memcpy(data+1,names.data(),names.size()*sizeof(wchar_t));
        GlobalUnlock(buffer);
        const auto drop=reinterpret_cast<HDROP>(buffer);
        const auto paths=addon_import::droppedFiles(drop);
        DragFinish(drop);
        require(paths==addon_import::Paths{extra,incoming} && addon_import::collect(paths)==paths,"Mixed drop order");
        const auto picks=plugins.wstring()+nul+L"WelcomeBack.plugin.js"+nul+L"Optional.plugin.js"+nul+nul;
        require(addon_import::chosenFiles(picks)==addon_import::Paths{incoming,plugins/L"Optional.plugin.js"} &&
            addon_import::chosenFiles(extra.wstring()+nul+nul)==addon_import::Paths{extra},"Explorer multi-file selection");
        bool rejected=false;
        try { addon_import::collect(addon_import::Paths(addon_import::maxRows+1,incoming)); }
        catch (const std::exception&) { rejected=true; }
        require(rejected,"Oversized review accepted");
    }
    OwnedApp app;
    const auto review=[&] {
        launch(app,exe,root,{},source);
        wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,877));},
             "Folder import did not open a review");
        const auto list=control(app,874);
        require(send(list,LB_GETCOUNT)==5 && !IsWindowVisible(control(app,810)) && workers(app,exe).empty(),
                "Folder review included config, nested data, helper CSS or a running worker");
        return list;
    };
    auto list=review();
    require(send(list,LB_GETSELCOUNT)==3 && !fs::exists(installed) && model.load().layers.empty(),
            "Review wrote a file, executed a plugin or selected duplicate input");
    click(app,877);
    require(!IsWindowVisible(list) && IsWindowVisible(control(app,873)) && !fs::exists(installed),"Cancel changed files");
    close(app);
    list=review();
    click(app,876);
    require(send(list,LB_GETSELCOUNT)==0 && !IsWindowEnabled(control(app,878)),"Empty import enabled");
    click(app,875);
    require(send(list,LB_GETSELCOUNT)==3 && send(list,LB_GETSEL,0)==0 &&
        send(list,LB_GETSEL,3)==0 && send(list,LB_GETSEL,4)>0,"Select all included invalid or duplicate input");
    send(list,LB_SETSEL,FALSE,1);
    send(app.window,WM_COMMAND,MAKEWPARAM(874,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
    require(text(control(app,878))==L"Import 2","Incorrect selection count");
    // Replacement after review must not switch the script or theme that the user approved.
    std::ofstream(incoming)<<"/** @name Replaced */";
    std::ofstream(entry)<<"body{}";
    click(app,878);
    wait(app,[&]{return IsWindowVisible(control(app,853)) && IsWindowEnabled(control(app,500)) &&
        send(control(app,853),LB_GETCOUNT)==1;},"Mixed import did not reach Themes");
    require(pluginBytes(installed)==pluginBytes(original) && !fs::exists(root/L"plugins/Optional.plugin.js") &&
        text(control(app,854))==L"Enable" && model.load().layers.empty() && workers(app,exe).empty(),
        "Review failed to retain source, skipped files or disabled state");
    save(app,model,[&](const Theme& theme){
        return theme.layers.size()==1 && !theme.layers.front().enabled && theme.layers.front().source->original==css &&
            theme.layers.front().source->local().find("#d3eeff")!=std::string::npos &&
            !theme.layers.front().source->snapshot && theme.quickCss==initial.quickCss;
    });
    click(app,102);
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),"Imported plugin started automatically");
    close(app);
    fs::copy_file(original,incoming,fs::copy_options::overwrite_existing);
    std::ofstream(entry,std::ios::binary)<<css;
    list=review();
    require(send(list,LB_GETSELCOUNT)==1 && send(list,LB_GETSEL,1)>0,"Duplicate folder import offered installed items");
    // A new, unrelated file appeared after the review. It must survive the install.
    const auto other=root/L"plugins/Optional.plugin.js";
    std::ofstream(other)<<"/** @name Other */";
    click(app,878);
    wait(app,[&]{return text(control(app,700)).find(L"skipped")!=std::wstring::npos;},"Conflict was not reported");
    require(pluginBytes(other)=="/** @name Other */" && pluginBytes(incoming)==pluginBytes(original) && pluginBytes(entry)==css,
            "Conflict overwrote an unrelated file or changed the originals");
    close(app);
    std::puts("PASS native bulk import review cancellation conflicts immutable originals disabled install and restart");
}

void verifyUserplugins(const fs::path& exe,const fs::path& parent,const fs::path& input) {
    const auto root=parent/L"Local plugin review", library=root/L"src/userplugins";
    const auto folder=library/L"Panel", output=root/L"plugins";
    require(fs::create_directories(folder) && fs::create_directories(library/L"node_modules/Fake"),
        "Create a local plugin library");
    fs::copy(input/L"original player",library/L"Original",fs::copy_options::recursive);
    const auto standalone=library/L"Snow 夜.tsx";
    const std::string entry=R"TS(import definePlugin from "@utils/types";
        throw new Error("Review must only compile this file");
        export default definePlugin({name:"Snowfall",description:"BeforeReview",authors:[],
            render(){return <span>Snow</span>;}});
    )TS";
    const auto installed=output/L"vc-Snowfall.vencord.js", bundle=output/L"vc-LocalPanel.vencord.js";
    std::ofstream(standalone,std::ios::binary)<<entry;
    std::ofstream(folder/L"index.ts")<<R"TS(import definePlugin from "@utils/types";
        import "./style.css";
        import { text } from "./label";
        export default definePlugin({name:"LocalPanel",description:text,authors:[]});
    )TS";
    std::ofstream(folder/L"style.css")<<".bp-card { color:#abc; }";
    std::ofstream(folder/L"label.ts")<<"export const text: string = 'FrozenFolderSource';";
    std::ofstream(library/L"Repeat.ts")<<R"TS(import definePlugin from "@utils/types";
        export default definePlugin({name:"LocalPanel",description:"A duplicate",authors:[]});)TS";
    std::ofstream(library/L"Broken.ts")<<"export default definePlugin(";
    std::ofstream(library/L"Types.d.ts")<<"declare module 'types';";
    std::ofstream(library/L"Private.txt")<<"neighbor";
    std::ofstream(library/L"Sibling.ts")<<R"TS(import definePlugin from "@utils/types";
        import sibling from "./Private.txt?raw";
        export default definePlugin({name:"Sibling",description:sibling,authors:[]});)TS";
    std::ofstream(library/L"node_modules/Fake/index.tsx")<<entry;
    std::ofstream(library/L"Mix.plugin.js")<<"/** @name MixedBatch */";
    std::ofstream(library.parent_path()/L"index.ts")<<"unrelated project entry";
    const auto files=addon_import::collect({library});
    require(files.size()==7,"Userplugins selection included support files or omitted a package");
    require(addon_import::collect({library.parent_path()})==files,"Parent folder missed userplugins");
    require(addon_import::collect({folder,standalone})==addon_import::Paths{folder/L"index.ts",standalone},
        "Explicit multi-package selection changed order");
    OwnedApp app;
    const auto review=[&](const fs::path& selection) {
        launch(app,exe,root,{},selection);
        wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,877));},
             "Local Vencord file did not reach review");
        return control(app,874);
    };
    auto list=review(standalone);
    require(send(list,LB_GETCOUNT)==1 && send(list,LB_GETSELCOUNT)==1 &&
        !fs::exists(installed) && workers(app,exe).empty(),"Standalone TSX review executed code or omitted the plugin");
    click(app,877);
    close(app);
    list=review(library);
    require(send(list,LB_GETCOUNT)==7 && send(list,LB_GETSELCOUNT)==4 &&
        !fs::exists(installed) && workers(app,exe).empty(),"Bad entries or duplicates selected for import");
    require(send(list,LB_GETSEL,0)==0 && send(list,LB_GETSEL,4)==0 && send(list,LB_GETSEL,5)==0,
        "Broken code, a duplicate or a sibling import was selected");
    std::ofstream(standalone)<<"broken after review";
    std::ofstream(folder/L"label.ts")<<"export const text = 'ReplacedAfterReview';";
    click(app,878);
    wait(app,[&]{return !IsWindowVisible(list) && fs::exists(installed) && fs::exists(bundle) &&
        fs::exists(output/L"Mix.plugin.js") && fs::exists(output/L"vc-SpotifyControls.vencord.js");},
        "Reviewed Vencord and BetterDiscord packages were not installed");
    require(workers(app,exe).empty() && text(control(app,811))==L"Enable" &&
        pluginBytes(installed).find("BeforeReview")!=std::string::npos &&
        pluginBytes(bundle).find("FrozenFolderSource")!=std::string::npos &&
        pluginBytes(bundle).find("ReplacedAfterReview")==std::string::npos &&
        !fs::exists(output/L"vc-Sibling.vencord.js"),"Review was not immutable or ran plugin code");
    close(app);
    std::ofstream(standalone,std::ios::binary)<<entry;
    list=review(library);
    require(send(list,LB_GETSELCOUNT)==0 && !IsWindowEnabled(control(app,878)) && workers(app,exe).empty(),
        "Reopening a userplugins folder offered duplicates or started a plugin");
    close(app);
    std::puts("PASS standalone Vencord TSX and mixed userplugins folder, package dependencies, review snapshots, duplicates and disabled installs");
}

auto lockPluginSettings(const fs::path& root) {
    sqlite3* handle{};
    const auto opened=sqlite3_open16((root/L".local/plugins.sqlite3").c_str(),&handle);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(handle,sqlite3_close);
    require(opened==SQLITE_OK && sqlite3_exec(db.get(),"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)==SQLITE_OK,
        "Could not hold the disposable plugin settings lock");
    return db;
}

void unlockPluginSettings(sqlite3* db) {
    require(sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr)==SQLITE_OK,
        "Could not release the test write transaction");
}

void verifyLocalCommands(const fs::path& exe,const fs::path& workspace) {
    const auto root=workspace/L"Local command window";
    require(fs::create_directories(root/L"plugins"),"Fresh command test profile");
    const auto script=root/L"plugins/DeskCommands.plugin.js";
    const std::string original=R"JS(/**
 * @name DeskCommands
 * @version 1.0.0
 * @description Test local argument entry.
 */
const api=new BdApi("DeskCommands");
let calls=0;
module.exports={
    start() {
        api.Commands.register({id:"cancel",name:"first",description:"Leave this command without running it",
            execute() {++calls;}});
        api.Commands.register({id:"note",name:"note",description:"Put together a note",
            options:[{name:"title",type:3,required:true},{name:"count",type:4,required:true},
                     {name:"urgent",type:5},{name:"color",type:3,choices:[{name:"Blue",value:"blue"}]}],
            async execute(args) {
                await Promise.resolve();
                return {content:(++calls)+"\n"+args.map(item=>item.value).join(" / ")};
            }});
    },
    stop(){api.Commands.unregisterAll();}
};
)JS";
    std::ofstream(script,std::ios::binary)<<original;
    OwnedApp app;
    launch(app,exe,root);
    click(app,102);
    const auto shown=[&](int id){return IsWindowVisible(control(app,id))!=FALSE;};
    const auto put=[&](int id,const wchar_t* value) {send(control(app,id),WM_SETTEXT,0,reinterpret_cast<LPARAM>(value));};
    const auto ready=[&]{return shown(872) && IsWindowEnabled(control(app,872));};
    put(813,L"DeskCommands");
    require(send(control(app,810),LB_GETCOUNT)==1 && !shown(863),"Unexpected commands before activation");
    // Hold a real write transaction in this test profile. The manager must
    // keep pumping messages, reject another switch and roll back on timeout.
    {
        auto db=lockPluginSettings(root);
        send(control(app,811),BM_CLICK);
        require(text(control(app,811))==L"Saving..." && !IsWindowEnabled(control(app,811)),
            "The manager waited for disk before returning from Enable");
        send(app.window,WM_NULL);
        wait(app,[&]{return text(control(app,811))==L"Enable" && IsWindowEnabled(control(app,811)) &&
            workers(app,exe).empty() && !shown(863);},"An interrupted switch left commands active");
        require(text(control(app,700)).find(L"restored")!=std::wstring::npos,
            "A failed write must show that the previous settings survived");
        unlockPluginSettings(db.get());
        std::puts("PASS plugin switch responds under SQLite contention and restores the previous state");
    }
    click(app,811);
    wait(app,[&]{return shown(863);},"Enabled command plugin did not advertise commands");
    click(app,100);
    searchSettings(app,L"local commands DeskCommands");
    require(text(control(app,890))==L"Commands" && !shown(891),"Search did not distinguish a command from settings");
    click(app,890);
    wait(app,ready,"Command list unavailable");
    require(send(control(app,865),CB_GETCOUNT)==2 && !shown(810) && !shown(866) &&
            (GetWindowLongPtrW(control(app,870),GWL_STYLE)&ES_READONLY),"Unexpected command form");
    put(864,L"missing");
    wait(app,[&]{return !ready() && send(control(app,865),CB_GETCOUNT)==0;},"Empty command filter");
    put(864,L"NO");
    put(864,L"note");
    wait(app,[&]{return ready() && shown(866) && shown(867) && shown(832);},"Filtered command fields unavailable");
    click(app,872);
    require(text(control(app,700)).find(L"required")!=std::wstring::npos,"Missing required input reached the callback");
    put(866,L"Morning 雪");
    put(867,L"2");
    click(app,832);
    require(shown(868) && shown(869) && shown(831) && !shown(866) && send(control(app,868),CB_GETCOUNT)==3,
            "Second page of command choices");
    send(control(app,868),CB_SETCURSEL,2);
    send(control(app,869),CB_SETCURSEL,1);
    click(app,831);
    require(text(control(app,866))==L"Morning 雪" && text(control(app,867))==L"2","Lost command input after paging");
    click(app,872);
    wait(app,[&]{return ready() && shown(871);},"Missing command result");
    require(text(control(app,870))==L"1\r\nMorning 雪 / 2 / false / blue","Command type, routing or execution count");
    click(app,830);
    require(shown(810) && !shown(870) && !shown(871) && text(control(app,870)).empty(),"Draft remained in a hidden control");
    click(app,863);
    wait(app,ready,"Command window did not reopen");
    require(text(control(app,864)).empty() && !shown(871),"Old command input survived reopening");
    click(app,830);
    click(app,811);
    wait(app,[&]{return !shown(863);},"Disabled plugin retained command access");
    click(app,886);
    put(887,L"local commands DeskCommands");
    require(send(control(app,888),LB_GETCOUNT)==0 && !IsWindowEnabled(control(app,890)),
        "A disabled plugin remained in command search");
    click(app,889);
    close(app);
    require(pluginBytes(script)==original,"Local command modified the original script");
    std::puts("PASS native command search, cancellation, paging, typed arguments, single invocation, output and teardown");
}

void verifyPluginZip(const fs::path& executable, const fs::path& workspace, const fs::path& input) {
    const auto folder = workspace / L"archive install";
    require(fs::create_directory(folder), "Use a fresh ZIP test directory");
    const auto exe = folder / L"betterphoenix.exe", plugins = folder / L"data/plugins";
    fs::copy_file(executable,exe);
    std::ofstream(folder / L"portable.flag") << "BetterPhoenix portable\n";
    const auto zip = input / L"plugins.zip";
    OwnedApp app;
    for (const auto file : {L"duplicate.zip",L"invalid.zip"}) {
        launch(app,exe,{},{},input/file);
        require(!IsWindowVisible(control(app,826)) && text(control(app,700)).find(L"ZIP")!=std::wstring::npos,
                "Invalid ZIP accepted");
        close(app);
    }
    launch(app,exe,{},{},zip);
    require(send(control(app,810),LB_GETCOUNT)==4, "Expected two plugin formats and two incomplete packages");
    require(!IsWindowEnabled(control(app,886)),"Search could dismiss the archive picker");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"NothingHere"));
    require(!IsWindowEnabled(control(app,826)), "Empty selection allowed");
    click(app,827);
    require(!IsWindowVisible(control(app,826)) && send(control(app,810),LB_GETCOUNT)==1 &&
        workers(app,exe).empty(), "Cancel must keep the existing library unchanged");
    close(app);
    launch(app,exe,{},{},zip);
    for (const auto query : {L"missing",L"tooLarge"}) {
        chooseFromZip(app,query);
        require(IsWindowVisible(control(app,826)) && !text(control(app,700)).empty() &&
            (!fs::exists(plugins) || fs::is_empty(plugins)), "Failed ZIP import wrote files");
    }
    chooseFromZip(app,L"WELCOMEBACK");
    const auto welcome=plugins/L"bd-WelcomeBack.plugin.js";
    require(pluginBytes(welcome)==pluginBytes(input/L"WelcomeBack.plugin.js") &&
        workers(app,exe).empty() && text(control(app,811))==L"Enable", "BetterDiscord ZIP changed or executed source");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"exclude all"));
    click(app,104);
    searchSettings(app,L"welcomeBack plugin");
    click(app,890);
    require(focusIn(app,810) && text(control(app,813)).empty() && workers(app,exe).empty() &&
            text(control(app,811))==L"Enable" && pluginBytes(welcome)==pluginBytes(input/L"WelcomeBack.plugin.js"),
            "Find changed a disabled plugin or left the selected result filtered out");
    click(app,811);
    wait(app,[&]{return text(control(app,700)).find(L"Start 1")!=std::wstring::npos;},"ZIP BetterDiscord script did not start");
    click(app,811);
    close(app);
    launch(app,exe,{},{},zip);
    chooseFromZip(app,L"WelcomeBack");
    require(IsWindowVisible(control(app,826)) && text(control(app,700)).find(L"already installed")!=std::wstring::npos &&
        pluginBytes(welcome)==pluginBytes(input/L"WelcomeBack.plugin.js"), "Duplicate ZIP plugin overwrote existing data");
    chooseFromZip(app,L"spotifyControls");
    const auto installed=plugins/L"vc-SpotifyControls.vencord.js";
    const auto bytes=pluginBytes(installed);
    require(workers(app,exe).empty() && text(control(app,811))==L"Enable" &&
        bytes.find("vc-spotify-player")!=std::string::npos, "ZIP lost CSS or started plugin before approval");
    click(app,816);
    close(app);
    launch(app,exe,{},{},input/L"original player");
    require(pluginBytes(installed)==bytes && workers(app,exe).empty(), "Folder and ZIP imports produced different plugins");
    close(app);
    std::cout << "PASS ZIP selection cancel original TSX CSS BetterDiscord source identity limits duplicates\n";
}

#include "repository_tests.inc"
#include "recovery_tests.inc"

// Real manager, genuinely isolated workers, and the same client-side color
// reader as a connected renderer. No Discord client or user profile needed.
void verifyPluginPalette(const fs::path& exe) {
    const auto dir=exe.parent_path(),data=dir/L"data",base=data/L".local",home=base/L"native";
    require(dir.filename().wstring().starts_with(L"portable-palette-") && fs::canonical(dir)==dir &&
        fs::is_regular_file(dir/L"portable.flag") && fs::is_regular_file(dir/L"Vencord.zip") &&
        fs::create_directory(data),"Expected a brand new portable palette workspace");
    Model model(data);
    auto theme=preset(0);
    theme.cssMode=L"dark";
    theme.quickCss=":root { --text-default: #fefefe; }";
    theme.colorOverrides[7]=RGB(10,20,30);
    model.save(theme);
    const auto persisted=[&] {
        return std::array{pluginBytes(base/L"theme.json"),pluginBytes(base/L"quick.css"),
            pluginBytes(home/L"config.json"),pluginBytes(home/L"themes/betterphoenix.theme.css")};
    };
    const auto saved=persisted();
    live_palette::Reader reader(home),other(dir/L".local/native");
    const auto key=live_palette::keyForHome(home);
    require(!key.empty() && live_palette::notify(key) && live_palette::notify(key) &&
        reader.waitForChange(0) && !reader.waitForChange(0) && !other.waitForChange(0),
        "Palette signals must coalesce and stay in the right profile");
    const live_palette::Colors empty{};
    OwnedApp app;
    launch(app,exe,{},{},dir/L"Vencord.zip");
    chooseFromZip(app,L"clientTheme");
    require(workers(app,exe).empty() && text(control(app,811))==L"Enable" && reader.sample()==empty,
        "A disabled theme plugin changed the live palette");
    const auto verify=[&] {
        wait(app,[&] {
            const auto layer=reader.sample();
            return layer[1]==(live_palette::present|0x313338u) && layer[0] && layer[2] && layer[3];
        },"The original theme did not reach the profile color reader");
        const auto layer=reader.sample();
        require(!layer[7] && !layer[4] && !layer[5] && !layer[6] && other.sample()==empty &&
            workers(app,exe).size()==1 && saved==persisted(),
            "The plugin overrode a pinned slot, escaped its profile or changed a saved file");
    };
    const auto enabling=std::chrono::steady_clock::now();
    send(control(app,811),BM_CLICK);
    require(reader.waitForChange(2500) && !other.waitForChange(0),"No wake on plugin activation");
    const auto elapsed=[](const auto& began) {
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
    };
    const auto activationMs=elapsed(enabling);
    wait(app,[&]{return text(control(app,811))==L"Disable";},"Plugin activation was not committed");
    verify();
    close(app);
    require(reader.waitForChange(500) && reader.sample()==empty,"Transient colors survived the manager window");
    // A custom BetterDiscord fixture contributes a separate slot and
    // changes it after startup. Plugin windows are off, so use a worker
    // message instead of a visual timer. The visible panel suite covers
    // delayed styles across hide and restore.
    const auto custom=data/L"plugins/PaletteSample.plugin.js";
    std::ofstream sample(custom,std::ios::binary);
    sample<<R"JS(/**
 * @name PaletteSample
 * @author BetterPhoenix
 * @version 1.0.0
 * @description Portable test of active styles.
 */
const { DOM }=new BdApi("PaletteSample");
module.exports=class PaletteSample {
    start() {
        DOM.addStyle(":root{--brand-500:#123456}");
        const src=new Blob(["onmessage=e=>postMessage(e.data)"], {type:"text/javascript"});
        const url=URL.createObjectURL(src);
        this.job=new Worker(url);
        URL.revokeObjectURL(url);
        this.job.onmessage=e=>DOM.addStyle(":root{--brand-500:"+e.data+";--text-default:#bad}.theme-light{--brand-500:#abcdef}");
        this.job.postMessage("#16cdbe");
    }
    stop() {
        this.job.terminate();
        DOM.removeStyle();
    }
};
)JS";
    sample.close();
    require(static_cast<bool>(sample),"Could not create BetterDiscord test fixture");
    launch(app,exe);
    verify();
    click(app,100);
    const auto swatch=[&](const wchar_t* expected) {
        wait(app,[&]{return text(control(app,201))==expected;},"Wrong sidebar swatch or source");
    };
    swatch(L"Sidebar, #313338, Plugin");
    require(text(control(app,206))==L"Text, #FEFEFE, Quick CSS" &&
        text(control(app,207))==L"Muted text, #0A141E, Custom","Palette source priority");
    pickColor(app,201,RGB(49,51,56),RGB(2,34,67));
    swatch(L"Sidebar, #022243, Custom");
    require(reader.sample()[1]==(live_palette::present|0x313338u) && persisted()==saved,
        "A draft color changed the applied native palette");
    selectRestore(app,VK_DOWN);
    swatch(L"Sidebar, #313338, Plugin");
    click(app,102);
    const auto choose=[&](const wchar_t* name) {
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(name));
        require(send(control(app,810),LB_GETCOUNT)==1,"Expected one matching plugin");
    };
    choose(L"PaletteSample");
    require(text(control(app,811))==L"Enable","New custom plugin was already running");
    click(app,811);
    const auto changed=live_palette::present|0x16cdbeu;
    wait(app,[&]{
        const auto layer=reader.sample();
        return layer[1]==(live_palette::present|0x313338u) && layer[4]==changed && !layer[6] &&
            workers(app,exe).size()==2;
    },"Second worker's updated color was missing or displaced the first");
    choose(L"ClientTheme");
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Disable",
        "Original theme plugin did not restart");
    click(app,811);
    live_palette::Colors accent{};
    accent[4]=changed;
    wait(app,[&] { return workers(app,exe).size()==1 && reader.sample()==accent; },
        "Disabling the original theme did not isolate the custom plugin");
    choose(L"PaletteSample");
    click(app,811);
    wait(app,[&] { return workers(app,exe).empty() && reader.sample()==empty; },
        "Disabling the last plugin did not restore the palette");
    std::puts("PASS BetterDiscord style updates, shared palette, swatch override and independent removal");
    close(app);
    require(persisted()==saved,"An active style leaked into saved theme files");
    // Follow a mode-specific rule through preview, Save and a pinned
    // swatch. A user draft must not change an already connected client.
    launch(app,exe);
    choose(L"PaletteSample");
    click(app,811);
    wait(app,[&]{return reader.sample()==accent;},"Expected saved dark accent");
    (void)reader.waitForChange(0);
    click(app,105);
    const auto mode=control(app,824);
    click(app,859);
    click(app,948);
    const auto choices=control(app,860);
    wait(app,[&]{return send(choices,LB_GETCOUNT)==4 && IsWindowEnabled(control(app,862));},
            "Mode comparison did not finish");
    require(send(choices,LB_GETCURSEL)==0 && text(control(app,861)).find(L"Current")!=std::wstring::npos &&
            text(control(app,862))==L"Use mode" && reader.sample()==accent && persisted()==saved,
            "Mode comparison changed the profile or lost the current selection");
    RECT viewport{};
    const auto rowHeight=send(choices,LB_GETITEMHEIGHT);
    require(rowHeight>0 && GetClientRect(choices,&viewport) && rowHeight*4==viewport.bottom &&
            send(choices,LB_GETTOPINDEX)==0,"Comparison palette rows did not fill the list");
    click(app,948);
    require(send(choices,LB_GETCOUNT)>=8 && text(control(app,948))==L"Compare modes",
            "Could not return to theme details");
    click(app,948);
    wait(app,[&]{return send(choices,LB_GETCOUNT)==4 && IsWindowEnabled(control(app,862));},
            "Mode comparison did not reopen");
    send(choices,LB_SETCURSEL,1);
    send(app.window,WM_COMMAND,MAKEWPARAM(860,LBN_SELCHANGE),reinterpret_cast<LPARAM>(choices));
    require(text(control(app,861)).starts_with(L"Light") && !IsWindowVisible(mode),"Failed to inspect Light");
    click(app,862);
    require(IsWindowVisible(mode) && send(mode,CB_GETCURSEL)==1 && !IsWindowVisible(control(app,948)) &&
            !IsWindowVisible(choices),"Choosing a mode did not return to Quick CSS");
    click(app,100);
    wait(app,[&]{return text(control(app,204))==L"Accent, #ABCDEF, Plugin";},
        "The plugin did not preview the light rule");
    require(reader.sample()==accent && persisted()==saved && !reader.waitForChange(0),
        "Draft CSS mode changed the renderer");
    const auto saving=std::chrono::steady_clock::now();
    click(app,500);
    require(reader.waitForChange(2500),"Saving CSS mode did not wake the renderer");
    const auto saveMs=elapsed(saving);
    wait(app,[&]{return IsWindowEnabled(control(app,500)) && model.load().cssMode==L"light";},
        "The window woke the renderer before committing the light mode");
    noFalseReceipt(app);
    accent[4]=live_palette::present|0xabcdefu;
    wait(app,[&]{return reader.sample()==accent;},"A saved mode did not reach the renderer");
    pickColor(app,204,RGB(171,205,239),RGB(83,90,97));
    require(reader.sample()==accent && !reader.waitForChange(0),"Unsaved override removed a live color");
    save(app,model,[](const Theme& value){return value.colorOverrides[4]==RGB(83,90,97);});
    require(reader.waitForChange(500),"Saving an override did not wake the renderer");
    wait(app,[&]{return reader.sample()==empty;},"Saved override did not protect its slot");
    std::printf("PASS native profile wakeup enable_ms=%.3f save_ms=%.3f\n",activationMs,saveMs);
    click(app,102);
    choose(L"PaletteSample");
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty();},"Palette worker remained after disable");
    close(app);
    std::puts("PASS draft and applied palette isolation, saved mode and committed override");
    std::puts("PASS original ClientTheme worker colors profile isolation Quick CSS priority restart and exact restore");

    // The two dialogs are tested with original source in the runtime suite.
    // Here a BetterDiscord listener reports exactly what another process sees.
    // Its one temporary palette slot lets us verify the manager from outside.
    const auto marker=data/L"plugins/ClockObserver.plugin.js";
    {
        std::ofstream output(marker,std::ios::binary);
        output<<R"JS(/**
 * @name ClockObserver
 * @description Test the shared relative-time preference in this profile.
 * @version 1.0.0
 */
const { DOM } = new BdApi("ClockObserver");
module.exports = class ClockObserver {
    start() {
        const clock=BdApi.Webpack.getByKeys("relativeTimeRounding");
        const show=()=>DOM.addStyle(":root{--bg-primary:#22550"+clock.relativeTimeRounding()(7.6)+"}");
        this.off=clock[Symbol.for("betterphoenix.watchTimeRounding")](show);
        show();
    }
    stop(){this.off();DOM.removeStyle();}
};
)JS";
        output.close();
        require(static_cast<bool>(output),"Could not stage the clock observer");
    }
    launch(app,exe,{},{},dir/L"Vencord.zip");
    chooseFromZip(app,L"dontRoundMyTimestamps");
    const auto status=[&](unsigned slots,int rounded) {
        live_palette::Colors value{};
        if (rounded) value[2]=live_palette::present | (0x225500u+rounded);
        wait(app,[&]{return reader.sample()==value && workers(app,exe).size()==slots;},
            "The other worker did not receive the relative time setting");
    };
    choose(L"ClockObserver");
    require(text(control(app,811))==L"Enable","The clock observer was already enabled");
    click(app,811);
    status(1,8);
    auto initial=workers(app,exe);
    require(initial.size()==1,"Missing clock observer");
    const auto observer=GetProcessId(initial.front().get());
    choose(L"DontRoundMyTimestamps");
    require(text(control(app,811))==L"Enable","The clock owner was already enabled");
    click(app,811);
    status(2,7);
    click(app,811);
    status(1,8);
    auto restored=workers(app,exe);
    require(restored.size()==1 && GetProcessId(restored.front().get())==observer,
        "Clock changes restarted an unrelated worker");
    choose(L"ClockObserver");
    click(app,811);
    status(0,0);
    close(app);
    std::puts("PASS original relative time preference reached another worker and retired without restarting it");
}

void checkDraft(OwnedApp& app,const fs::path& exe) {
    click(app,811);
    wait(app,[&]{return IsWindowVisible(control(app,863)) && text(control(app,811))==L"Disable" &&
        workers(app,exe).size()==1;},"A local draft provider needs the command picker");
    click(app,863);
    wait(app,[&]{return IsWindowEnabled(control(app,872)) && IsWindowVisible(control(app,872)) &&
        send(control(app,865),CB_GETCOUNT)==1 && text(control(app,865))==L"Local draft" &&
        text(control(app,872))==L"Open draft";},"Local draft action unavailable");
    require(!IsWindowVisible(control(app,870)) && !IsWindowVisible(control(app,871)),
        "A fresh draft cannot expose a previous command result");
    click(app,830);
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty() && !IsWindowVisible(control(app,863)) &&
        text(control(app,811))==L"Enable";},"Disabled draft retained a command");
}

// This opt-in network test must use a new, isolated portable profile. A
// pre-existing rules file or plugin cannot satisfy the approval check.
void verifyRuleDownload(const fs::path& exe) {
    const auto folder=exe.parent_path(),root=folder/L"data";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(folder/L"Vencord.zip") &&
        !fs::exists(root),"Use a fresh portable test folder");
    const auto* item=bp::data_files::find("https://raw.githubusercontent.com/ClearURLs/Rules/master/data.min.json");
    require(item && fs::create_directory(root) && Model(root).cacheRepository(pluginBytes(folder/L"Vencord.zip")),
        "Expected the pinned repository and public data entry");
    OwnedApp app;
    // This check gives the download 30 seconds after import and approval.
    // Keep the GUI alive through verification and cleanup, inside the 60s
    // outer deadline. An early self-close would mask the download result.
    launch(app,exe,{},{},folder/L"Vencord.zip",PluginWindows::Isolated,{},false,55000);
    chooseFromZip(app,L"clearURLs");
    const auto file=bp::data_files::path(root,*item);
    require(!fs::exists(file) && workers(app,exe).empty(),"An import must not download data or start a worker");
    answerPrompt(app,811,L"Download plugin data?",L"raw.githubusercontent.com",IDYES);
    wait(app,[&]{return IsWindowEnabled(control(app,811)) && text(control(app,811))==L"Enable" &&
        text(control(app,700)).find(L"Verified data saved")!=std::wstring::npos;},
        "The public data download did not finish and return to Enable",30000);
    const auto downloaded=bp::data_files::load(root,*item);
    require(!downloaded.empty() && workers(app,exe).empty(),"A download must verify its data and leave the plugin off");
    checkDraft(app,exe);
    close(app);
    require(bp::data_files::load(root,*item)==downloaded,"The verified data changed after disabling the plugin");
    std::puts("PASS approved public data download, verified cache, explicit activation and cleanup");
}

void verifyModuleRetry(const fs::path& exe) {
    const auto folder=exe.parent_path(), profile=folder/L"Module retry";
    const auto library=profile/L"userplugins", output=profile/L"plugins";
    auto bytes=pluginBytes(folder/L"Vencord.zip");
    require(repository::verified(bytes) && fs::create_directories(library),
        "Retry needs a fresh profile and the pinned archive");
    const auto file=library/L"Original.tsx";
    PluginArchive zip(folder/L"Vencord.zip");
    const auto original=std::find_if(zip.entries().begin(),zip.entries().end(),
        [](const auto& e){return e.label=="copyUserURLs";});
    require(original!=zip.entries().end(),"Find the original single-file plugin");
    const auto body=zip.read(original->key,1024*1024).value();
    std::ofstream(file,std::ios::binary)<<body;
    std::ofstream(library/L"A.plugin.js")<<"/** @name Reviewed */";
    std::ofstream(library/L"B.plugin.js")<<"/** @name Excluded */";
    Model model(profile);
    model.save(preset(0));
    // A matching byte count is insufficient. Reject a damaged cache without
    // fetching anything on the user's behalf.
    bytes.back()^=1;
    require(model.cacheRepository(bytes),"Store a changed cache fixture");
    OwnedApp app;
    launch(app,exe,profile,{},library);
    wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,925)) && IsWindowEnabled(control(app,925));},
        "Did not offer to get missing Vencord files");
    const auto list=control(app,874);
    require(send(list,LB_GETCOUNT)==3 && send(list,LB_GETSELCOUNT)==2 && send(list,LB_GETSEL,2)==0 &&
        workers(app,exe).empty() && pluginBytes(profile/L".local"/repository::cacheFile)==bytes,
        "A damaged cache enabled a missing import or was changed automatically");
    send(list,LB_SETSEL,FALSE,1);
    send(app.window,WM_COMMAND,MAKEWPARAM(874,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
    std::ofstream(library/L"A.plugin.js")<<"/** @name Later */";
    bytes.back()^=1;
    require(model.cacheRepository(bytes),"Restore verified cache before retry");
    click(app,925);
    wait(app,[&]{return !IsWindowVisible(control(app,925)) && IsWindowEnabled(control(app,878)) &&
        send(list,LB_GETSELCOUNT)==2;}, "Retry did not restore the reviewed rows");
    require(send(list,LB_GETSEL,0)>0 && send(list,LB_GETSEL,1)==0 && send(list,LB_GETSEL,2)>0 &&
        !fs::exists(output/L"A.plugin.js") && workers(app,exe).empty(),
        "Retry changed explicit exclusions or installed a plugin before confirmation");
    click(app,878);
    wait(app,[&]{return !IsWindowVisible(list) && fs::exists(output/L"vc-CopyUserURLs.vencord.js");},
        "Original standalone Vencord plugin was not imported");
    require(!fs::exists(output/L"B.plugin.js") && pluginBytes(output/L"A.plugin.js")=="/** @name Reviewed */" &&
        pluginBytes(file)==body && workers(app,exe).empty(),"Retry lost reviewed bytes, altered source or ran a plugin");
    close(app);
    std::puts("PASS standalone original Vencord import, invalid cache, verified retry, selection and frozen source");
}

void verifyVencordBackup(const fs::path& exe) {
    const auto folder=exe.parent_path(),profile=folder/L"Vencord import",vc=profile/L"Local";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::create_directories(vc/L"settings"),
        "Select a fresh portable Vencord migration fixture");
    Model model(profile);
    model.save(preset(0));
    verifyModuleRetry(exe);
    require(model.cacheRepository(pluginBytes(folder/L"Vencord.zip")),"Cache the original Vencord archive");
    const auto backup=vc/L"settings"/L"settings.json";
    std::ofstream(backup)<<R"({"settings":{"plugins":{
        "FavoriteEmojiFirst":{"enabled":true},"CopyUserURLs":{"enabled":true},"CopyEmojiMarkdown":{"enabled":true},
        "UnlistedLocal":{"enabled":true},"Ignored":{"enabled":false},"Invalid":{"enabled":"true"}}}})";
    OwnedApp app;
    launchLibraryTest(app,exe,profile,profile/L"Empty",vc);
    click(app,107);
    click(app,921);
    const auto found=control(app,922);
    wait(app,[&]{return IsWindowVisible(found) && send(found,CB_GETCOUNT)==2 &&
        IsWindowEnabled(control(app,923));},"Did not find the Vencord plugin and preference lists");
    const auto review=[&] {
        require(send(found,CB_SETCURSEL,0)==0,"Choose enabled Vencord plugins");
        click(app,923);
        wait(app,[&]{return IsWindowVisible(GetDlgItem(app.window,874)) && IsWindowEnabled(control(app,877)) &&
            !IsWindowVisible(found);},"Matching Vencord source did not complete",12000);
        const auto list=control(app,874);
        require(send(list,LB_GETCOUNT)==4 && workers(app,exe).empty(),"Unexpected names or execution during Vencord review");
        return list;
    };
    const auto list=review();
    const auto n=send(list,LB_GETTEXTLEN,0);
    require(n>0 && n<2048,"Missing plugin description in the review list");
    std::wstring label(static_cast<size_t>(n)+1,wchar_t{});
    require(send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(label.data()))==n &&
        label.starts_with(L"CopyEmojiMarkdown") && label.find(L"copy emojis")!=label.npos &&
        label.find(L"copyEmojiMarkdown")==label.npos,"The accessible list should show the original description");
    require(send(list,LB_GETSELCOUNT)==2 && send(list,LB_GETSEL,0)>0 && send(list,LB_GETSEL,1)>0 &&
        !send(list,LB_GETSEL,2) && !send(list,LB_GETSEL,3),"Startup results must determine the initial selection");
    click(app,875);
    require(send(list,LB_GETSELCOUNT)==3,"A renamed plugin should match by exported name. Unknown names cannot install.");
    require(text(control(app,700)).find(L"1 selected plugin failed")!=std::wstring::npos,
        "Select all should explain the blocked selection");
    click(app,876);
    require(!send(list,LB_GETSELCOUNT) && !IsWindowEnabled(control(app,878)) &&
        text(control(app,700)).find(L"press Space")!=std::wstring::npos,"Clear should remove the warning and selection");
    click(app,877);
    const auto dir=profile/L"plugins",first=dir/L"vc-CopyUserURLs.vencord.js",second=dir/L"vc-CopyEmojiMarkdown.vencord.js";
    require(!fs::exists(first) && !fs::exists(second) && IsWindowVisible(found),"Cancel installed a plugin");
    review();
    // The selection and original archive are fixed at Review.
    std::ofstream(backup)<<R"({"plugins":{"FavoriteEmojiFirst":{"enabled":true}}})";
    click(app,878);
    wait(app,[&]{return !IsWindowVisible(list) && IsWindowVisible(control(app,810)) &&
        IsWindowEnabled(control(app,811));},"Selected originals did not install",12000);
    require(fs::exists(first) && fs::exists(second) && !fs::exists(dir/L"vc-FavoriteEmojiFirst.vencord.js") &&
        text(control(app,811))==L"Enable" && workers(app,exe).empty(),"Changed backup, blocked selection or activation leaked through review");
    const auto original=pluginBytes(first);
    std::ofstream(backup)<<R"({"plugins":{"FavoriteEmojiFirst":{"enabled":true},"CopyUserURLs":{"enabled":true},
        "CopyEmojiMarkdown":{"enabled":true},"Unknown":{"enabled":true}}})";
    click(app,107);
    review();
    require(send(list,LB_GETSELCOUNT)==0 && !IsWindowEnabled(control(app,878)),"Already installed originals must not be selected");
    click(app,875);
    require(send(list,LB_GETSELCOUNT)==1,"Only the remaining matched source may be selected");
    click(app,877);
    require(pluginBytes(first)==original && workers(app,exe).empty(),"Rescanning changed the installed module");
    close(app);
    std::puts("PASS Vencord settings match, review, rename, skip blocked and duplicate, install verified originals disabled");
}
void verifyVencordZip(const fs::path& exe) {
    const auto folder=exe.parent_path(), plugins=folder/L"data/plugins";
    const auto file=plugins/L"vc-SpotifyControls.vencord.js";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(folder/L"Vencord.zip"),
        "Select a disposable extraction containing the pinned ZIP");
    const auto standalone=pluginBytes(file);
    OwnedApp app;
    launch(app,exe);
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"SpotifyControls"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
            "Expected a single disabled original plugin");
    click(app,816);
    require(!fs::exists(file),"Could not remove the test installation");
    close(app);
    verifyRepositoryInput(folder);
    verifyVencordBackup(exe);
    const Model cached(folder/L"data");
    require(cached.cacheRepository(pluginBytes(folder/L"Vencord.zip")),"Could not stage the original catalog fixture");
    launch(app,exe);
    searchListing(app,L"vc copy user urls",L"CopyUserURLs",L"Vencord plugin",L"Local draft");
    click(app,890);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Find did not open the cached provider",20000);
    require(text(control(app,700)).find(L"copy on this PC")!=std::wstring::npos &&
        text(control(app,813))==L"CopyUserURLs" && send(control(app,810),LB_GETCURSEL)==0 &&
        IsWindowEnabled(control(app,826)) && workers(app,exe).empty() && !fs::exists(file),
        "Opening a search result must only select the correct original in the verified offline archive");
    click(app,827);
    openRepository(app,exe,true);
    click(app,826);
    const auto browserModule=pluginBytes(file);
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),"Catalog installed an active plugin");
    click(app,816);
    require(!fs::exists(file),"Could not remove the catalog installation");
    close(app);
    launch(app,exe,{},{},folder/L"Vencord.zip");
    require(send(control(app,810),LB_GETCOUNT)==168,"Pinned repository plugin count");
    chooseFromZip(app,L"spotifyControls");
    const auto original=pluginBytes(file);
    require(original==browserModule,"The browser did not use the original repository modules");
    std::cout << "PASS offline catalog keyboard, ranked search, disabled install and byte-identical manual import\n";
    require(original.size()>standalone.size() && original.find("@components/Flex.tsx")!=std::string::npos &&
        original.find("@components/Icons.tsx")!=std::string::npos && original.find("@components/Text.css")!=std::string::npos &&
        original.find("@plugins/openInApp/index.ts")!=std::string::npos &&
        workers(app,exe).empty() && text(control(app,811))==L"Enable",
        "Repository import must include original shared components and stay disabled");
    close(app);
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"oneko");
    const auto cat=plugins/L"vc-oneko.vencord.js";
    require(fs::is_regular_file(cat) && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "Repository Oneko must install disabled");
    click(app,811);
    wait(app,[&]{ return workers(app,exe).size()==1 && text(control(app,811))==L"Disable"; },
         "Original Oneko worker did not start");
    click(app,811);
    click(app,816);
    require(!fs::exists(cat) && workers(app,exe).empty() && original==pluginBytes(file),
        "Removing the original Oneko affected another plugin");
    close(app);
    launch(app,exe);
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"SpotifyControls"));
    require(send(control(app,810),LB_GETCOUNT)==1,"Expected the original ZIP installation");
    click(app,816);
    require(!fs::exists(file),"Could not clear the ZIP installation");
    close(app);
    launch(app,exe,{},{},folder/L"Source checkout");
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Expected repository folder chooser");
    require(send(control(app,810),LB_GETCOUNT)==168,"Extracted repository plugin count");
    chooseFromZip(app,L"spotifyControls");
    require(pluginBytes(file)==original && workers(app,exe).empty() && text(control(app,811))==L"Enable",
        "Repository folder must match the original ZIP module graph and remain disabled");
    close(app);
    std::puts("PASS original repository folder and ZIP produced identical player modules");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"musicRichPresence");
    const auto presence=pluginBytes(plugins/L"vc-MusicRichPresence.vencord.js");
    require(presence.find("@shared/vencordUserAgent.ts")!=std::string::npos &&
        presence.find("exports.default=\"d2ca11f\"")!=std::string::npos &&
        presence.find("exports.default=\"Vendicated/Vencord\"")!=std::string::npos &&
        workers(app,exe).empty() && text(control(app,811))==L"Enable",
        "Expected archive build metadata and a disabled installation");
    click(app,816);
    close(app);
    std::puts("PASS repository build metadata, original MusicRichPresence installation and removal");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"silentMessageToggle");
    const auto chat=pluginBytes(plugins/L"vc-SilentMessageToggle.vencord.js");
    require(chat.find("@api/ChatButtons.tsx")!=std::string::npos && chat.find("@api/ChatButton.css")!=std::string::npos &&
        chat.find("@api/MessageEvents.ts")!=std::string::npos && workers(app,exe).empty() && text(control(app,811))==L"Enable",
        "Original chat button must include its own upstream registry, CSS and listeners and install disabled");
    checkDraft(app,exe);
    close(app);
    for (const auto* query : {L"serverListIndicators", L"readAllNotificationsButton"}) {
        launch(app,exe,{},{},folder/L"Vencord.zip");
        chooseFromZip(app,query);
        const auto addon=plugins/(std::wstring_view(query)==L"serverListIndicators" ?
            L"vc-ServerListIndicators.vencord.js" : L"vc-ReadAllNotificationsButton.vencord.js");
        const auto script=pluginBytes(addon);
        require(script.find("@api/ServerList.tsx")!=std::string::npos &&
            script.find("@dependencies ServerListAPI")==std::string::npos && workers(app,exe).empty(),
            "Server list import must include the original framework registry and stay disabled");
        click(app,811);
        wait(app,[&]{return text(control(app,700)).find(L"No Phoenix server list connection")!=std::wstring::npos;},
            "Missing server list connection was not explained");
        require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),"Disconnected server list left a worker");
        close(app);
    }
    std::puts("PASS original server list ZIP import and unavailable connection rollback");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"autoDndWhilePlaying");
    const auto activity=pluginBytes(plugins/L"vc-AutoDNDWhilePlaying.vencord.js");
    require(activity.find("@api/UserSettings.ts")!=std::string::npos &&
        activity.find("@utils/lazy.ts")!=std::string::npos && text(control(app,811))==L"Enable" &&
        workers(app,exe).empty(), "Expected original user settings sources and disabled installation");
    click(app,811);
    wait(app,[&]{return text(control(app,700)).find(L"No Phoenix user settings connection")!=std::wstring::npos;},
        "Missing user settings provider was not explained");
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "Disconnected user settings left an activated worker");
    close(app);
    std::puts("PASS original user settings ZIP import and unavailable connection rollback");
    for (const bool keys : {true, false}) {
        launch(app,exe,{},{},folder/L"Vencord.zip");
        chooseFromZip(app,keys ? L"quickReply" : L"messageClickActions");
        const auto script=pluginBytes(plugins/(keys ? L"vc-QuickReply.vencord.js" : L"vc-MessageClickActions.vencord.js"));
        require(script.find("@plugins/noReplyMention/index.tsx")!=std::string::npos &&
            (script.find("@plugins/noBlockedMessages/index.ts")!=std::string::npos)==keys &&
            workers(app,exe).empty() && text(control(app,811))==L"Enable",
            "Sibling imports must include only referenced source and stay disabled");
        click(app,811);
        const auto reason=L"No Phoenix message connection";
        wait(app,[&]{return text(control(app,700)).find(reason)!=std::wstring::npos;},
            "Missing client connection was not explained for an original cross-plugin import");
        require(text(control(app,811))==L"Enable" && workers(app,exe).empty() &&
            !fs::exists(plugins/L"vc-NoReplyMention.vencord.js") && !fs::exists(plugins/L"vc-NoBlockedMessages.vencord.js"),
            "Importing a definition must not install or start a second plugin");
        close(app);
    }
    std::puts("PASS original cross-plugin ZIP imports, dependency isolation and unavailable client rollback");
    // Test the settings proxy independently of any upstream plugin.
    launch(app,exe,{},{},folder/L"settings-test"/L"index.ts");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"NestedSettings"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable",
        "Could not install the nested settings fixture");
    click(app,811);
    const auto inspect = [&](const wchar_t* expected) {
        wait(app,[&]{ return IsWindowEnabled(control(app,818)); },"Missing worker settings");
        click(app,818);
        wait(app,[&]{ return text(control(app,700)).empty() && IsWindowEnabled(control(app,840)) &&
            text(control(app,844))==expected; },"Nested settings did not survive worker startup");
    };
    inspect(L"empty");
    for (auto expected : {L"hello/42",L"empty"}) {
        click(app,840);
        wait(app,[&]{ return text(control(app,700))==L"Saved." && IsWindowEnabled(control(app,830)); },
             "The worker rejected the nested edit");
        require(text(control(app,844))==expected,"A nested change did not reach the subscribed component");
        click(app,830);
        click(app,814);
        inspect(expected);
    }
    click(app,830);
    click(app,811);
    click(app,816);
    require(workers(app,exe).empty() && original==pluginBytes(file) &&
        !fs::exists(plugins/L"vc-NestedSettings.vencord.js"),"Settings probe left a worker or changed another plugin");
    close(app);
    std::cout << "PASS nested settings add delete push splice rerender reload\n";
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"textReplace");
    const auto ruleFile=plugins/L"vc-TextReplace.vencord.js";
    const auto rules=pluginBytes(ruleFile);
    require(rules.find("@api/MessageEvents.ts")!=std::string::npos && workers(app,exe).empty() &&
        text(control(app,811))==L"Enable","Expected the disabled original message plugin and event bus");
    checkDraft(app,exe);
    require(original==pluginBytes(file) && rules==pluginBytes(ruleFile),"A draft changed plugin source");
    click(app,816);
    require(!fs::exists(ruleFile),"Rule test cleanup failed");
    close(app);
    std::puts("PASS original TextReplace and SilentMessageToggle local draft access and independent removal");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"clearURLs");
    const auto* dataset=bp::data_files::find("https://raw.githubusercontent.com/ClearURLs/Rules/master/data.min.json");
    const auto dataRoot=folder/L"data";
    require(dataset && bp::data_files::load(dataRoot,*dataset).empty(),"Expected a clean plugin data cache");
    const auto requestData=[&] {
        answerPrompt(app,811,L"Download plugin data?",L"raw.githubusercontent.com",IDNO);
        wait(app,[&]{return workers(app,exe).empty() && text(control(app,811))==L"Enable" &&
            text(control(app,700)).find(L"skipped")!=std::wstring::npos;},"Declining optional data did not restore the disabled state");
    };
    requestData();
    const auto cache=bp::data_files::path(dataRoot,*dataset);
    require(!fs::exists(cache),"The declined request created a file");
    Model storage(dataRoot);
    const std::string bogus(dataset->bytes,'!');
    bool rejected=false;
    try { storage.cachePluginData(dataset->address,bogus); }
    catch (const std::exception&) { rejected=true; }
    require(rejected && !fs::exists(cache),"An incorrect data digest reached the cache");
    fs::create_directories(cache.parent_path());
    std::ofstream(cache,std::ios::binary)<<bogus;
    requestData();
    require(bp::data_files::load(dataRoot,*dataset).empty(),"Served an unverified local data file");
    if (fs::is_regular_file(folder/L"approved.json")) {
        const auto bytes=bp::package::readFile(folder/L"approved.json",dataset->bytes);
        storage.cachePluginData(dataset->address,bytes);
        require(bp::data_files::load(dataRoot,*dataset)==bytes,"Data cache round trip");
        checkDraft(app,exe);
        std::puts("PASS original ClearURLs reads reviewed JSON and registers a local draft offline");
    } else require(fs::remove(cache),"Remove corrupt data fixture");
    click(app,816);
    close(app);
    std::puts("PASS optional data prompt defaults to No, rejects corruption and keeps activation off");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"viewRaw");
    require(fs::is_regular_file(plugins/L"vc-ViewRaw.vencord.js") && text(control(app,811))==L"Enable" &&
        workers(app,exe).empty(),"Expected the unmodified dialog plugin disabled");
    close(app);
    std::cout << "PASS original ViewRaw ZIP disabled import\n";
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"replaceGoogleSearch");
    require(fs::is_regular_file(plugins/L"vc-ReplaceGoogleSearch.vencord.js") &&
        text(control(app,811))==L"Enable","Expected the unmodified search plugin");
    const auto search=pluginBytes(plugins/L"vc-ReplaceGoogleSearch.vencord.js");
    checkDraft(app,exe);
    require(pluginBytes(plugins/L"vc-ReplaceGoogleSearch.vencord.js")==search,"Selection draft changed its source");
    close(app);
    std::puts("PASS original ReplaceGoogleSearch import, local draft and unchanged source");
    launch(app,exe,{},{},folder/L"Vencord.zip");
    chooseFromZip(app,L"unsuppressEmbeds");
    click(app,811);
    wait(app,[&]{return text(control(app,700)).find(L"Phoenix menu unavailable: message")!=std::wstring::npos;},
        "A menu that needs real messages must explain the missing connection");
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "A failed menu activation must stay disabled");
    close(app);
    std::puts("PASS original message action with no selection path stays disabled");
    std::cout << "PASS Vencord repository ZIP 168 entries original SpotifyControls shared components disabled Oneko lifecycle\n";
}

// Only the owned worker panel and muted test players receive input.
void verifyManagedMusic(const fs::path& exe, DWORD secondPid) {
    using Playback = winrt::Windows::Media::Playback::MediaPlaybackState;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto folder = exe.parent_path(), data = folder / L"data";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder) == folder &&
        fs::is_regular_file(folder / L"portable.flag") && fs::is_regular_file(data / L"plugins/vc-SpotifyControls.vencord.js"),
        "Managed music checks require a disposable extracted app with the original source installed");
    auto fixture = test::mutedPlayer();
    const auto first = test::testPlayerId(GetCurrentProcessId()), second = test::testPlayerId(secondPid);
    fixture.Play();
    const auto actual = fixture.PlaybackSession();
    OwnedApp app;
    const auto open = [&] {
        launch(app, exe, {}, {}, {}, PluginWindows::Automatic);
        wait(app, [&]{ const auto state=text(control(app,701));
            return state==L"Plugins ready" || state==L"Separate windows"; }, "Open a supported Phoenix window");
        send(control(app,813), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"SpotifyControls"));
        require(send(control(app,810), LB_GETCOUNT) == 1, "Missing original plugin");
    };
    open();
    const auto target = plugin_client::choose(Model(data).inspectClients(), plugin_client::visible(), {}, {}).target;
    const auto client = target.current();
    require(client && workers(app,exe).empty() && text(control(app,811)) == L"Enable", "Expected disabled plugin");
    click(app,811);
    auto picker = [&]{ return control(app,825); };
    auto find = [&](const std::wstring& name) {
        const auto count = send(picker(), CB_GETCOUNT);
        for (int i = 1; i < count; ++i) {
            wchar_t label[321]{};
            const auto n = send(picker(), CB_GETLBTEXTLEN, i);
            if (n < 0 || n > 320) continue;
            send(picker(), CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(label));
            if (name == label || std::wstring(label).starts_with(name + L"  ·  ")) return i;
        }
        return -1;
    };
    auto select = [&](int index) {
        require(index >= 0 && send(picker(), CB_SETCURSEL, index) == index, "Select the requested source");
        send(app.window, WM_COMMAND, MAKEWPARAM(825, CBN_SELENDOK), reinterpret_cast<LPARAM>(picker()));
    };
    auto worker = [&] {
        const auto children = workers(app,exe);
        require(children.size() == 1, "Missing or duplicate media workers");
        return GetProcessId(children.front().get());
    };
    auto layer = [&](DWORD pid) {
        LayerProbe result{pid,client};
        require(target.current() == client && EnumWindows(findLayer, reinterpret_cast<LPARAM>(&result)),
                "Cannot observe the owned panel");
        return result.count == 1 ? result.player : nullptr;
    };
    auto connected = [&](const std::wstring& name) {
        return text(picker()) == name + L"  ·  Connected";
    };
    wait(app, [&]{ return find(first) > 0 && find(second) > 0; }, "Both test sources must appear", 8000);
    require(send(picker(), CB_GETCURSEL) == 0, "Automatic Spotify must be the initial choice");
    const DWORD original = worker();
    select(find(first));
    wait(app, [&]{ return connected(first) && actual.PlaybackState() == Playback::Playing; },
         "The original plugin did not connect to the selected test source", 8000);
    wait(app, [&]{ return layer(original)!=nullptr; }, "The selected source has no visible account panel", 8000);
    wait(app,[&]{return text(control(app,701))==L"Separate windows";},
        "A visible standalone player was not reported as a separate window");
    RECT measured{};
    // The pinned unthemed component includes its one-pixel bottom border.
    require(GetClientRect(layer(original),&measured) &&
            measured.bottom==static_cast<LONG>((156*GetDpiForWindow(client)+95)/96),
            "The pinned player height does not include its original CSS border");
    auto press = [&](int y) {
        const auto panel = layer(original);
        RECT bounds{};
        require(panel && connected(first) && GetClientRect(panel,&bounds), "Lost the owned session or layer");
        POINT pos{bounds.right / 2, MulDiv(y,GetDpiForWindow(client),96)};
        const auto point = MAKELPARAM(pos.x,pos.y);
        require(ClientToScreen(panel,&pos) && send(panel, WM_NCHITTEST, 0, MAKELPARAM(pos.x,pos.y)) == HTCLIENT,
                "Original control was not interactive");
        send(panel, WM_LBUTTONDOWN, MK_LBUTTON, point);
        send(panel, WM_LBUTTONUP, 0, point);
    };
    press(127);
    wait(app,[&]{ return actual.PlaybackState() == Playback::Paused; }, "Selected player did not pause");
    Sleep(300);
    press(80);
    wait(app,[&]{ const auto ticks=actual.Position().count(); return ticks>580000000 && ticks<620000000; },
         "Selected player did not seek");
    Sleep(300);
    press(127);
    wait(app,[&]{ return actual.PlaybackState() == Playback::Playing; }, "Selected player did not resume");
    require(worker() == original, "Changing source restarted the worker");
    {
        // A selection in the report must map back to the unsaved source,
        // even when a matching selector follows an unrelated earlier rule.
        const auto originalLayer=layer(original);
        click(app,105);
        const auto editor=control(app,820);
        const std::wstring lead=L"#search-results { color:#123; }\r\n#vc-spotify-player {\r\n";
        const std::wstring line=L"  height: 204px !important;";
        const auto input=lead+line+L"\r\n}";
        const auto edit=[&](const wchar_t* css) {
            send(editor,EM_SETSEL,0,-1);
            send(editor,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(css));
            require(text(editor)==css,"The test manager lost its local stylesheet");
        };
        edit(input.c_str());
        wait(app,[&] {
            RECT current{};
            return layer(original)==originalLayer && GetClientRect(originalLayer,&current) &&
                current.bottom>measured.bottom+MulDiv(20,GetDpiForWindow(client),96);
        },"Quick CSS preview did not change the existing player");
        click(app,859);
        const auto list=control(app,860);
        const auto findRow=[&](const wchar_t* name,const wchar_t* expected) {
            const auto count=send(list,LB_GETCOUNT);
            for (int i=0;i<count;++i) {
                const auto length=send(list,LB_GETTEXTLEN,i);
                if (length<=0 || length>4096) continue;
                std::wstring row(static_cast<size_t>(length)+1,L'\0');
                if (send(list,LB_GETTEXT,i,reinterpret_cast<LPARAM>(row.data()))==length &&
                    row.starts_with(name) && row.find(expected)!=row.npos) return i;
            }
            return -1;
        };
        wait(app,[&] { return findRow(L"#vc-spotify-player",L"1 match")>=0 &&
            findRow(L"#search-results",L"No match")>=0; },"Report did not distinguish matched and unmatched selectors");
        RECT listArea{};
        const auto rowHeight=send(list,LB_GETITEMHEIGHT);
        require(rowHeight>0 && GetClientRect(list,&listArea) && listArea.bottom%rowHeight==0,
            "Inspector clipped a partial row");
        const int matchIndex=findRow(L"#vc-spotify-player",L"1 match");
        send(list,LB_SETCURSEL,matchIndex);
        send(list,LB_SETTOPINDEX,matchIndex);
        send(app.window,WM_COMMAND,MAKEWPARAM(860,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
        require(text(control(app,861)).find(L"line 3")!=std::wstring::npos,"Missing plugin style location");
        click(app,862);
        const auto selection=static_cast<DWORD>(send(editor,EM_GETSEL));
        require(LOWORD(selection)==lead.size() && HIWORD(selection)==lead.size()+line.size() && text(editor)==input,
            "Report changed or selected the wrong Quick CSS declaration");
        edit(L"");
        wait(app,[&] {
            RECT current{};
            return layer(original)==originalLayer && GetClientRect(originalLayer,&current) &&
                EqualRect(&current,&measured) && worker()==original;
        },"Clearing inspected CSS changed the player, its worker or bounds");
        std::puts("PASS live plugin selector counts match zero source line and CSS restoration same worker");
    }
    close(app);
    open();
    const DWORD resumed = worker();
    wait(app,[&]{ return connected(first) && layer(resumed); }, "Restart lost the selected source", 8000);
    fixture.Close();
    wait(app,[&]{ return text(picker()) == first + L"  ·  Waiting for playback" && find(second)>0 && !layer(resumed); },
         "A missing source must stay selected without controlling the other player", 8000);
    select(find(second));
    wait(app,[&]{ return connected(second) && layer(resumed); }, "Explicit source change did not reconnect", 8000);
    select(0);
    wait(app,[&]{ return send(picker(),CB_GETCURSEL) == 0 && text(picker()).starts_with(L"Spotify (automatic)"); },
         "Automatic mode did not return");
    click(app,811);
    require(!IsWindowVisible(picker()) && workers(app,exe).empty(), "Disabled player retained its worker or picker");
    close(app);
    std::cout << "PASS managed music original plugin two players pause seek resume persisted source retirement explicit reconnect cleanup\n";
}

auto findDialogControl(HWND dialog,const wchar_t* name) {
    Microsoft::WRL::ComPtr<IAccessible> reader;
    VARIANT child{};
    child.vt=VT_I4;
    // A posted action can replace the control list on the next worker
    // tick. A reader for the previous list stays empty by design. Reopen
    // the current list on each poll, without repeating the action.
    const auto deadline=GetTickCount64()+1800;
    do {
        reader.Reset();
        require(SUCCEEDED(AccessibleObjectFromWindow(dialog,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader))) && reader,
            "Missing native form accessibility");
        long count{};
        require(reader->get_accChildCount(&count)==S_OK,"Unreadable settings");
        for (child.lVal=1;child.lVal<=count;++child.lVal) {
            BSTR label{};
            reader->get_accName(child,&label);
            const bool match=label && std::wstring_view(label)==name;
            SysFreeString(label);
            if (match) return std::pair{reader,child};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    } while (GetTickCount64()<deadline && IsWindow(dialog));
    std::string labels;
    long count{};
    if (reader->get_accChildCount(&count)==S_OK) {
        for (child.lVal=1;child.lVal<=count && labels.size()<512;++child.lVal) {
            BSTR label{};
            if (reader->get_accName(child,&label)==S_OK && label) labels+=" ["+utf8(label)+"]";
            SysFreeString(label);
        }
    }
    throw std::runtime_error("The original dialog did not expose "+utf8(name)+". Child count "+std::to_string(count)+labels);
}

// Route every action to the test manager or its verified child. Phoenix is
// a read-only target for the existing outline check.
void configureShortcut(OwnedApp& app,DWORD pid,HWND client,const wchar_t* name,BYTE key) {
    click(app,818);
    HWND dialog{};
    wait(app,[&]{
        LayerProbe sample{pid,client};
        sample.dialogWidth=560;
        EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample));
        dialog=sample.dialog;
        return dialog && sample.shade && sample.count==1;
    },"Missing original shortcut settings dialog");
    auto [reader,child]=findDialogControl(dialog,name);
    HWND field{};
    const auto find=[&] {
        HWND w{};
        while ((w=FindWindowExW(nullptr,w,HOTKEY_CLASSW,nullptr))) {
            DWORD worker{};
            if (GetWindowThreadProcessId(w,&worker) && worker==pid && IsWindowVisible(w) &&
                GetPropW(w,L"BetterPhoenix.PopupOwner")==dialog) { field=w; return true; }
        }
        return false;
    };
    // The first action may only scroll an offscreen field into view.
    for (int i=0;i<2 && !field;++i) {
        require(reader->accDoDefaultAction(child)==S_OK,"Cannot activate the original hotkey field");
        for (int j=0;j<60 && !find();++j) Sleep(15);
    }
    require(field!=nullptr,"No owned shortcut editor opened");
    send(field,HKM_SETHOTKEY,MAKEWORD(key,0));
    send(field,WM_KEYDOWN,VK_RETURN);
    wait(app,[&]{return !IsWindow(field);},"Shortcut editor did not finish");
    send(dialog,WM_CLOSE);
    wait(app,[&]{return !IsWindow(dialog) && IsWindowEnabled(control(app,811));},"Settings did not close");
}

void verifyDocumentShortcut(const fs::path& exe) {
    const auto folder=exe.parent_path(),profile=folder/L"data";
    const auto zip=folder/L"Vencord.zip",installed=profile/L"plugins"/L"vc-WebKeybinds.vencord.js";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(zip) && fs::create_directory(profile),
        "Use an isolated extraction for document shortcuts");
    const Model model(profile);
    const auto key=MAKEWORD(VK_OEM_COMMA,HOTKEYF_CONTROL);
    OwnedApp app;
    for (int pass=0;pass<2;++pass) {
        launch(app,exe,{},{},pass ? fs::path{} : zip,PluginWindows::Isolated);
        if (!pass) {
            chooseFromZip(app,L"webKeybinds");
            require(text(control(app,811))==L"Enable" && workers(app,exe).empty() && model.loadShortcuts().empty(),
                "Import must leave the document listener and foreground permission off");
            click(app,811);
        }
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"WebKeybinds"));
        wait(app,[&]{return send(control(app,810),LB_GETCOUNT)==1 &&
            text(control(app,811))==L"Disable" && workers(app,exe).size()==1;},
            "The original document listener did not start");
        click(app,880);
        const auto list=control(app,882),action=control(app,883);
        wait(app,[&]{return IsWindowVisible(list) && IsWindowVisible(action);},"No document shortcut controls");
        if (!pass) {
            int row=-1;
            const auto count=send(list,CB_GETCOUNT);
            for (int i=1;i<count;++i) if (send(list,CB_GETITEMDATA,i)==key) row=i;
            require(row>0,"Ctrl+Comma not available");
            send(list,CB_SETCURSEL,row);
            send(app.window,WM_COMMAND,MAKEWPARAM(882,CBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
            answerPrompt(app,883,L"Allow Phoenix shortcut",L"User Settings",IDNO);
            require(model.loadShortcuts().empty(),"Declined shortcut persisted");
            answerPrompt(app,883,L"Allow Phoenix shortcut",L"Ctrl+Comma",IDYES);
        }
        // Dialog dismissal resumes the owner. The save and selection
        // refresh happen after MessageBox returns, even on the same thread.
        wait(app,[&]{
            const auto selected=send(list,CB_GETCURSEL);
            return selected>0 && send(list,CB_GETITEMDATA,selected)==key &&
                text(action)==L"Remove shortcut";
        },pass ? "The document shortcut did not reappear after restart"
               : "The approved document shortcut was not selected for removal");
        const auto saved=model.loadShortcuts();
        require(saved.size()==1 && saved.contains(key) &&
            saved.at(key).digest==model.shortcutSource(installed),
            "Incorrect foreground grant on a source import");
        if (pass) {
            click(app,883);
            require(model.loadShortcuts().empty(),"Permission not revoked");
            click(app,830);
            click(app,811);
            wait(app,[&]{return workers(app,exe).empty() && text(control(app,811))==L"Enable";},
                "Disabling the shortcut plugin left its worker active");
        }
        close(app);
    }
    std::puts("PASS original Vencord document shortcut permission decline, digest, restart, removal and worker retirement");
}

void verifyShortcutPermissions(const fs::path& exe,bool live=false) {
    const auto folder=exe.parent_path(),profile=folder/L"shortcut-permissions";
    const auto source=folder/L"toggleYourStuff.plugin.js",installed=profile/L"plugins"/source.filename();
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(source) && fs::create_directory(profile),
        "Use a fresh disposable portable extraction for shortcut permissions");
    Model model(profile);
    const auto original=pluginBytes(source);
    // Probe one unused chord, never send keyboard input. The second launch
    // uses a disposable profile and the real foreground Phoenix selection.
    const auto available=[] {
        if (!RegisterHotKey(nullptr,19,MOD_NOREPEAT,VK_F24)) {
            require(GetLastError()==ERROR_HOTKEY_ALREADY_REGISTERED,"Could not check F24 ownership");
            return false;
        }
        require(UnregisterHotKey(nullptr,19)!=FALSE,"Could not release the test key");
        return true;
    };
    const auto selection=live ? plugin_client::choose(model.inspectClients(),plugin_client::visible(),{},{}):
        plugin_client::Choice{};
    const auto& target=selection.target;
    const auto client=target.current();
    if (live) require(client && GetForegroundWindow()==client && available(),
                      "Expected one foreground Phoenix client and an unassigned F24 key");
    OwnedApp app;
    for (int pass=0;pass<2;++pass) {
        launch(app,exe,profile,{},pass ? fs::path{} : source,pass && live ? PluginWindows::Automatic : PluginWindows::Isolated);
        click(app,102);
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Toggle-Your-Stuff"));
        require(send(control(app,810),LB_GETCOUNT)==1,"Expected one original plugin for permissions");
        if (!pass) {
            click(app,880);
            require(!IsWindowVisible(control(app,882)) && !IsWindowVisible(control(app,883)),
                "An inactive plugin offered to receive new shortcuts");
            click(app,830);
            click(app,811);
        }
        wait(app,[&]{return IsWindowEnabled(control(app,818)) && workers(app,exe).size()==1;},
            "The original plugin did not start for permissions");
        click(app,880);
        const auto list=control(app,882),action=control(app,883);
        wait(app,[&]{return IsWindowVisible(list) && IsWindowVisible(action);},"Shortcut controls did not appear");
        const auto count=send(list,CB_GETCOUNT);
        int row=-1;
        for (int i=1;i<count;++i) {
            const auto word=send(list,CB_GETITEMDATA,i);
            require(word!=CB_ERR && bp::shortcuts::supported(static_cast<WORD>(word)),"Unsafe shortcut in the list");
            if (word==VK_F24) row=i;
        }
        require(row>0,"F24 is missing from the shortcut choices");
        if (!pass) {
            require(!IsWindowEnabled(action) && model.loadShortcuts().empty(),"Shortcut access should start off");
            send(list,CB_SETCURSEL,row);
            send(app.window,WM_COMMAND,MAKEWPARAM(882,CBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
            require(IsWindowEnabled(action) && text(action)==L"Allow in Phoenix","Could not choose F24");
            answerPrompt(app,883,L"Allow Phoenix shortcut",L"F24",IDNO);
            require(model.loadShortcuts().empty(),"Declined shortcut persisted");
            // Model a same-path replacement with an independent test file.
            // The original is held unchanged outside the plugins directory.
            const auto held=profile/L"original.js";
            fs::rename(installed,held);
            std::ofstream(installed,std::ios::binary)<<"module.exports={start(){},stop(){}};";
            click(app,883);
            require(text(control(app,700)).starts_with(L"The plugin file changed.") &&
                model.loadShortcuts().empty(),"A replacement file borrowed the old worker's identity");
            fs::remove(installed);
            fs::rename(held,installed);
            answerPrompt(app,883,L"Allow Phoenix shortcut",L"F24",IDYES);
        }
        wait(app,[&]{return send(list,CB_GETCURSEL)==row && text(action)==L"Remove shortcut";},
            "The saved key was not selected for removal");
        const auto saved=model.loadShortcuts();
        require(saved.size()==1 && saved.contains(VK_F24) && saved.at(VK_F24).digest==model.shortcutSource(installed),
            "The shortcut was not bound to the exact installed source");
        if (pass) {
            if (live) {
                wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"Missing selected shortcut target");
                ShowWindowAsync(app.window,SW_MINIMIZE);
                wait(app,[&]{return IsIconic(app.window) && GetForegroundWindow()==client;},
                    "Could not observe Phoenix returning to the foreground");
                Sleep(200);
                require(client==target.current() && GetForegroundWindow()==client && !available(),
                    "The approved F24 key was not active while Phoenix had focus");
            }
            click(app,883);
            require(text(action)==L"Allow in Phoenix" && model.loadShortcuts().empty(),"The shortcut survived removal");
            if (live) {
                require(client==target.current() && GetForegroundWindow()==client && available(),
                    "Removing permission left F24 registered");
                std::puts("PASS approved key reserved while Phoenix was foreground and released on removal");
            }
        }
        close(app);
        require(pluginBytes(source)==original && pluginBytes(installed)==original,"Shortcut approval changed plugin bytes");
    }
    std::puts("PASS original plugin shortcut permission, decline, source binding, restart and removal");
}

void verifyThemeShortcut(const fs::path& exe,const fs::path& profile,HWND client,
                         const std::function<bool(bool)>& matches) {
    const auto folder=exe.parent_path(),file=folder/L"toggleYourStuff.plugin.js";
    const auto installed=folder/L"data/plugins"/file.filename();
    require(fs::is_regular_file(file) && pluginBytes(installed)==pluginBytes(file),"Expected the unmodified plugin");
    fs::create_directories(profile/L"plugins");
    const auto companion=profile/L"plugins/companion.plugin.js";
    const std::string fixture=R"JS(/**
 * @name Companion
 * @version 1
 * @author Tests
 * @description No external effects
 */
module.exports={start(){},stop(){}};
)JS";
    std::ofstream(companion,std::ios::binary)<<fixture;
    const auto css=profile/L"test.theme.css";
    const std::string original="/**\n * @name Breeze\n */\n[aria-current=page]{outline: 2px solid #28cf86}";
    std::ofstream(css,std::ios::binary)<<original;
    Model model(profile);
    auto theme=model.load();
    theme.layers={{theme_library::imported(theme_source::read(css)),false}};
    model.save(theme);
    const auto saved=[&](bool active) {
        try {
            const auto current=model.load();
            return current.layers.size()==1 && current.layers.front().enabled==active &&
                current.layers.front().source->original==original && current.quickCss.empty();
        } catch (...) { return false; }
    };
    OwnedApp app;
    for (int pass=0;pass<3;++pass) {
        const bool dirty=pass==2;
        launch(app,exe,profile,{},pass ? fs::path{} : installed,PluginWindows::Automatic);
        if (dirty) {
            const auto edit=control(app,120);
            send(edit,EM_SETSEL,0,-1);
            send(edit,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(L"Unsaved draft"));
            require(text(edit)==L"Unsaved draft","Could not create an unsaved edit");
        }
        click(app,102);
        wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"Missing live target");
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Toggle-Your-Stuff"));
        const auto list=control(app,810);
        require(send(list,LB_GETCOUNT)==1,"Expected original theme switcher");
        if (!pass) {
            require(text(control(app,811))==L"Enable","Unexpected initial activation");
            click(app,811);
        }
        wait(app,[&]{return IsWindowEnabled(control(app,818)) && workers(app,exe).size()==1;},"No plugin worker");
        if (!pass) {
            const auto children=workers(app,exe);
            const auto pid=GetProcessId(children.front().get());
            configureShortcut(app,pid,client,L"Breeze · Hotkey",VK_F8);
            configureShortcut(app,pid,client,L"Companion · Hotkey",VK_F9);
        }
        const auto focusList=[&] {
            send(list,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(16,14));
            send(list,WM_LBUTTONUP,0,MAKELPARAM(16,14));
            GUITHREADINFO gui{sizeof(gui)};
            require(GetGUIThreadInfo(GetWindowThreadProcessId(list,nullptr),&gui) && gui.hwndFocus==list,
                    "Plugin list did not take focus");
        };
        if (!pass) {
            const auto shortcut=[&] {
                focusList();
                require(PostMessageW(list,WM_KEYDOWN,VK_F9,1)!=FALSE,"Shortcut was not queued");
            };
            const auto review=[&](int answer,size_t before,size_t after) {
                wait(app,[&]{return IsWindowVisible(control(app,835)) && IsWindowEnabled(control(app,835));},
                    "No request from original plugin");
                require(workers(app,exe).size()==before,"Unapproved plugin change");
                answerPrompt(app,835,L"Review plugin change",before==1 ? L"Enable Companion" : L"Disable Companion",answer);
                wait(app,[&]{return workers(app,exe).size()==after && !IsWindowVisible(control(app,835));},
                    "Wrong number of plugin workers after review");
            };
            shortcut();
            review(IDNO,1,1);
            // Force a second key between approval and the durable registry update.
            // If the write rolls back, that key must never reach the old snapshot.
            for (const bool rollback : { true,false }) {
                auto db=lockPluginSettings(profile);
                shortcut();
                review(IDYES,1,2);
                require(text(control(app,811))==L"Saving..." && !IsWindowEnabled(control(app,811)),
                    "Expected a pending plugin switch after approval");
                shortcut();
                wait(app,[&]{return text(control(app,700)).starts_with(L"Shortcut queued");},
                    "Shortcut did not stay with the focused plugin while saving");
                require(!IsWindowVisible(control(app,835)), "A shortcut ran before the registry was durable");
                if (rollback) {
                    wait(app,[&]{return IsWindowEnabled(control(app,811)) && workers(app,exe).size()==1;},
                        "Failed to restore worker after shortcut rollback");
                    require(!IsWindowVisible(control(app,835)) && text(control(app,700)).find(L"restored")!=std::wstring::npos,
                        "Rollback ran a queued shortcut or erased its error");
                }
                unlockPluginSettings(db.get());
            }
            review(IDYES,2,1);
            std::puts("PASS focused shortcut waits for plugin commit and is cancelled on rollback");
            std::puts("PASS original plugin shortcut decline enable disable and worker isolation");
        }
        const auto previewing=[&](bool enabled) {
            const auto library=control(app,853);
            const auto length=send(library,LB_GETTEXTLEN,0);
            if (length<=0 || length>1024) return false;
            std::vector<wchar_t> row(static_cast<size_t>(length)+1);
            send(library,LB_GETTEXT,0,reinterpret_cast<LPARAM>(row.data()));
            return std::wstring_view(row.data()).ends_with(enabled ? L"·   Enabled" : L"·   Disabled");
        };
        if (!pass) {
            const auto path=profile/L".local/themes.json";
            const auto old=pluginBytes(path);
            HANDLE blocked=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            require(blocked!=INVALID_HANDLE_VALUE,"Could not hold a read-only theme viewer");
            const std::unique_ptr<void,ProcessCloser> lock(blocked);
            focusList();
            require(PostMessageW(list,WM_KEYDOWN,VK_F8,1)!=FALSE,"Could not test blocked theme switch");
            wait(app,[&]{ return previewing(true); },"No preview before the blocked save");
            require(saved(false) && IsWindowEnabled(list),"Pending switch lost keyboard focus or wrote through the lock");
            wait(app,[&]{ return text(control(app,700)).starts_with(L"Restored your saved themes.") &&
                                 previewing(false) && IsWindowEnabled(control(app,500)); },
                 "Failed plugin save did not restore its previous layer");
            require(saved(false) && old==pluginBytes(path),"Failed switch changed the saved theme library");
            std::puts("PASS original plugin preview before save, rollback, focus and unchanged theme file");
        }
        if (!pass) {
            focusList();
            require(PostMessageW(list,WM_KEYDOWN,VK_F8,1)!=FALSE,"Could not begin paired switch");
            wait(app,[&]{return previewing(true);},"First paired preview was not visible");
            const bool saving=!IsWindowEnabled(control(app,500));
            require(IsWindowEnabled(list) && PostMessageW(list,WM_KEYDOWN,VK_F8,1)!=FALSE,
                    "A second shortcut was lost during the save");
            wait(app,[&]{return previewing(false) && IsWindowEnabled(control(app,500)) && saved(false);},
                 "A stale completion overwrote the last shortcut");
            require(!text(control(app,700)).starts_with(L"Restored your saved themes."),
                    "Paired switches fell back to the old state");
            std::cout<<"PASS paired theme changes keep final state, second key during save="<<saving<<"\n";
        }
        const auto press=[&] {
            focusList();
            const auto begin=GetTickCount64();
            require(PostMessageW(list,WM_KEYDOWN,VK_F8,1)!=FALSE,"Could not send a selected plugin shortcut");
            // Measure the manager preview independently of durable publication.
            wait(app,[&]{return previewing(pass!=1);},"No preview after the selected shortcut");
            std::cout<<"Shortcut preview "<<(GetTickCount64()-begin)<<" ms, pass "<<pass<<"\n";
            wait(app,[&]{return dirty ? text(control(app,700)).starts_with(L"Preview updated") : saved(pass==0);},
                 "Theme shortcut did not persist or preview the requested state");
            std::cout<<"Shortcut response "<<(GetTickCount64()-begin)<<" ms, pass "<<pass<<"\n";
            ShowWindowAsync(app.window,SW_MINIMIZE);
            wait(app,[&]{return IsIconic(app.window) && matches(pass!=1);},"Wrong current link after a plugin request");
            if (dirty) require(saved(false) && model.load().name!=L"Unsaved draft" &&
                text(control(app,120))==L"Unsaved draft","Plugin committed or discarded an unrelated edit");
        };
        press();
        close(app);
    }
    require(saved(false) && pluginBytes(companion)==fixture && pluginBytes(file)==pluginBytes(installed) && pluginBytes(css)==original &&
            pluginBytes(profile/L"plugins"/file.filename())==pluginBytes(file),"An original source changed");
    std::cout<<"PASS live original theme shortcut native form, save, restart, outline, peer isolation and file identity\n";
}

void verifyCurrentLink(const fs::path& exe,bool shortcuts=false,bool fields=false) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto folder=exe.parent_path(),profile=folder/(shortcuts ? L"shortcut-test" : L"outline-test");
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
            fs::is_regular_file(folder/L"portable.flag") && fs::create_directory(profile),
            "Use a fresh disposable portable extraction for the current-link check");
    require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"Cannot initialize UI Automation");
    struct Cleanup { ~Cleanup() { CoUninitialize(); } } cleanup;
    Model model(profile);
    const auto target=plugin_client::choose(model.inspectClients(),plugin_client::visible(),{},{}).target;
    const auto client=target.current();
    navigation::Reader reader;
    RECT view{},link{},peer{};
    require(client && navigation::viewport(client,target.pid,view) && reader.open() &&
            reader.find(client,target.pid,view,link,&peer),"Need one visible current-page link and a peer in Phoenix");
    const auto point=[](RECT r,LONG inset=0) {return POINT{r.left+inset,(r.top+r.bottom)/2};};
    const auto pixel=[](POINT pt) {
        auto dc=GetDC(nullptr);
        const auto value=GetPixel(dc,pt.x,pt.y);
        ReleaseDC(nullptr,dc);
        return value;
    };
    const auto edge=point(link),inside=point(link,12),other=point(peer);
    // A launcher can briefly cover the source during startup. Require two
    // consecutive unobstructed observations before sampling any pixels.
    // Never activate Phoenix or move another window to obtain a reading.
    const auto exposed=[&] {
        return WindowFromPoint(edge)==client && WindowFromPoint(inside)==client &&
            WindowFromPoint(other)==client;
    };
    unsigned visible{};
    for (int i=0;i<50 && visible<2;++i) {
        visible=exposed() ? visible+1 : 0;
        if (visible<2) Sleep(20);
    }
    RECT current{},confirmed{},sibling{};
    require(visible==2 && navigation::viewport(client,target.pid,current) && EqualRect(&view,&current) &&
        reader.find(client,target.pid,current,confirmed,&sibling) && EqualRect(&link,&confirmed) &&
        EqualRect(&peer,&sibling) && exposed(),"Keep both Phoenix navigation links visible and stationary");
    // A closing test window stops hit testing before DWM has finished
    // its fade. Establish a stable unstyled sample including both peers.
    // No reading during the actual comparison changes this baseline.
    const auto sample=[&] { return std::array<COLORREF,3>{pixel(edge),pixel(inside),pixel(other)}; };
    auto before=sample();
    auto since=GetTickCount64();
    const auto deadline=since+2000;
    while (GetTickCount64()-since<250) {
        require(GetTickCount64()<deadline && exposed(),"Phoenix navigation did not settle before the comparison");
        Sleep(20);
        const auto next=sample();
        if (next!=before) { before=next; since=GetTickCount64(); }
    }
    const auto [baseline,interior,neighbor]=before;
    constexpr auto ink=RGB(40,207,134);
    require(baseline!=CLR_INVALID && neighbor!=CLR_INVALID && interior!=CLR_INVALID &&
        baseline!=ink && exposed(),"Cannot establish the unstyled Phoenix navigation colors");
    if (shortcuts) {
        verifyThemeShortcut(exe,profile,client,[&](bool active) {
            return pixel(edge)==(active ? ink : baseline) && pixel(inside)==interior && pixel(other)==neighbor &&
                   WindowFromPoint(edge)==client;
        });
        return;
    }
    OwnedApp app;
    launch(app,exe,profile,{},{},PluginWindows::Automatic);
    click(app,105);
    ShowWindowAsync(app.window,SW_MINIMIZE);
    wait(app,[&]{return IsIconic(app.window) && WindowFromPoint(edge)==client;},"Could not expose the current page link");
    auto edit=[&](const wchar_t* css) {
        const auto editor=control(app,820);
        send(editor,EM_SETSEL,0,-1);
        send(editor,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(css));
        require(text(editor)==css,"Quick CSS input did not reach the editor");
    };
    edit(L"a[aria-current='page'] { outline: 2px solid #28cf86; }");
    const auto layer=[&] {
        HWND hwnd{};
        while ((hwnd=FindWindowExW(nullptr,hwnd,L"Static",L"BetterPhoenix.CurrentLink"))) {
            DWORD pid{};
            if (GetWindowThreadProcessId(hwnd,&pid) && pid==app.pid) return hwnd;
        }
        return HWND{};
    };
    wait(app,[&]{return layer()!=nullptr;},"No current-page CSS layer",6000);
    wait(app,[&]{return pixel(edge)==ink;},"The current-page edge did not change color");
    const auto window=layer();
    const auto ex=GetWindowLongPtrW(window,GWL_EXSTYLE);
    constexpr auto passive=WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_LAYERED;
    RECT actual{},fresh{};
    require(target.current()==client && reader.refresh(target.pid,view,fresh) && EqualRect(&fresh,&link) &&
            GetWindowRect(window,&actual) && EqualRect(&link,&actual) && (ex&passive)==passive &&
            GetPropW(window,L"BetterPhoenix.NavigationClient")==client &&
            !GetPropW(window,L"BetterPhoenix.LayerClient") && !GetPropW(window,L"BetterPhoenix.ToastClient") &&
            WindowFromPoint(edge)==client && pixel(inside)==interior && pixel(other)==neighbor,
            "Outline moved, captured input or altered a peer or the interior");
    const POINT farEdge{link.right-1,edge.y};
    const auto leftPink=RGB(247,119,160),blue=RGB(83,128,245);
    edit(L":root{--stripe:#f777a0;}a[aria-current=page]{border-left:3px solid var(--stripe);border-right:2px solid #5380f5;}");
    wait(app,[&]{return pixel(edge)==leftPink && pixel(farEdge)==blue;},"Both edges of the current link must change");
    require(layer()==window && exposed() && WindowFromPoint(farEdge)==client &&
        pixel(inside)==interior && pixel(other)==neighbor && reader.refresh(target.pid,view,fresh) &&
        EqualRect(&fresh,&link),"An independent border moved input, the current link, its contents or a peer");
    edit(L"[aria-current=page]{border:2px solid #5380f5; border-left:none!important;}");
    wait(app,[&]{return pixel(edge)==baseline && pixel(farEdge)==blue;},"One-side reset changed the opposite edge");
    require(layer()==window && exposed() && pixel(inside)==interior && pixel(other)==neighbor,
        "Shorthand and side reset captured input or crossed to another row");
    std::puts("PASS live current link left and right edges, shorthand, independent reset and click-through");
    edit(L"");
    wait(app,[&]{return !layer() && pixel(edge)==baseline;},"Clear CSS left an outline or changed the original pixel");
    if (fields) {
        navigation::FieldReader controls;
        require(controls.open(),"Could not initialize native text field detection");
        const auto measured=controls.read(client,target.pid,view,true,GetTickCount64());
        const auto field=measured.front().area;
        require(!IsRectEmpty(&field) && field.right-field.left>32 && field.bottom-field.top>12,
            "Expose a visible, enabled, non-password edit field in Phoenix");
        const POINT line{(field.left+field.right)/2,field.bottom-1},center=point(field,8);
        const auto first=pixel(line),content=pixel(center);
        require(WindowFromPoint(line)==client && WindowFromPoint(center)==client &&
            first!=leftPink && first!=blue && content!=CLR_INVALID && first!=CLR_INVALID,
            "Expose a stable text field without covering the other test controls");
        const auto fieldWindow=[&] {
            HWND w{};
            while ((w=FindWindowExW(nullptr,w,L"Static",L"BetterPhoenix.TextField"))) {
                DWORD pid{};
                RECT box{};
                if (GetWindowThreadProcessId(w,&pid) && pid==app.pid && GetWindowRect(w,&box) &&
                    EqualRect(&field,&box)) return w;
            }
            return HWND{};
        };
        edit(L"[role='textbox']{border-bottom:2px solid #f777a0;}"
             L"[aria-current=page]{border-left:2px solid #28cf86;}");
        wait(app,[&]{return layer() && fieldWindow() && pixel(line)==leftPink && pixel(edge)==ink;},
            "Text field and link were not painted together",6000);
        const auto liveField=fieldWindow();
        const auto flags=GetWindowLongPtrW(liveField,GWL_EXSTYLE);
        require((flags&passive)==passive && GetPropW(liveField,L"BetterPhoenix.NavigationClient")==client &&
            WindowFromPoint(line)==client && WindowFromPoint(center)==client && pixel(center)==content &&
            pixel(other)==neighbor && pixel(inside)==interior,"Text field border affected input, contents or neighbor");
        edit(L":root{--ink:#5380f5;}[role=textbox]{outline:2px solid var(--ink);}");
        wait(app,[&]{return fieldWindow() && pixel(line)==blue && pixel(edge)==baseline && !layer();},
            "Text field did not remain independently styled when the link style was removed");
        const auto again=controls.read(client,target.pid,view,false,GetTickCount64());
        require(EqualRect(&field,&again.front().area) && WindowFromPoint(line)==client && pixel(center)==content,
            "Text field moved, captured input or modified its contents");
        edit(L"");
        wait(app,[&]{return !fieldWindow() && pixel(line)==first && !layer() && pixel(edge)==baseline;},
            "A cleared text field style left a surface behind");
        std::puts("PASS live textbox and page edges together, independent color, click-through and cleanup");
    }
    close(app);
    require(model.load().quickCss.empty(),"Preview wrote to the test profile");
    auto theme=model.load();
    theme.quickCss="[aria-current=page]{outline: 2px solid #28cf86}";
    model.save(theme);
    launch(app,exe,profile,{},{},PluginWindows::Automatic);
    ShowWindowAsync(app.window,SW_MINIMIZE);
    wait(app,[&]{return layer() && pixel(edge)==ink;},"Saved CSS did not reactivate after manager restart");
    close(app);
    // Test two independent files and a final user edit against one live,
    // read-only accessibility target. Only the test manager receives clicks.
    const auto base=profile/L"base.theme.css",top=profile/L"top.theme.css";
    const std::string baseCss="[aria-current=page]{outline:2px solid #cd4597}";
    const std::string topCss="[aria-current=page]{outline:2px solid #9267fa}";
    std::ofstream(base,std::ios::binary)<<baseCss;
    std::ofstream(top,std::ios::binary)<<topCss;
    theme.layers={{theme_library::imported(theme_source::read(base)),true},
                  {theme_library::imported(theme_source::read(top)),true}};
    model.save(theme);
    launch(app,exe,profile,{},{},PluginWindows::Automatic);
    click(app,105);
    ShowWindowAsync(app.window,SW_MINIMIZE);
    wait(app,[&]{return IsIconic(app.window) && layer() && pixel(edge)==ink;},"Quick CSS must override both themes");
    const auto expect=[&](COLORREF color,const char* error) {
        wait(app,[&]{return pixel(edge)==color && (color==baseline ? !layer() : !!layer());},error);
        require(WindowFromPoint(edge)==client && pixel(inside)==interior && pixel(other)==neighbor,
                "Theme order intercepted a click or changed a neighbor");
    };
    constexpr COLORREF pink=RGB(205,69,151),purple=RGB(146,103,250);
    require(baseline!=pink && baseline!=purple,"Outline color already present on the target");
    edit(L"");
    expect(purple,"Clearing Quick CSS did not reveal the last theme");
    click(app,106);
    click(app,856);
    expect(pink,"Moving the first theme down did not update Phoenix");
    click(app,854);
    expect(purple,"Disabling did not restore the earlier theme");
    click(app,857);
    click(app,857);
    expect(baseline,"Removing all themes left a stale outline");
    click(app,858);
    expect(purple,"Undo did not restore the removed theme");
    close(app);
    require(model.load().layers.size()==2 && model.load().quickCss==theme.quickCss &&
            pluginBytes(base)==baseCss && pluginBytes(top)==topCss,"Preview overwrote a source or the saved profile");
    std::cout<<"PASS live theme order disabled removal undo Quick CSS peer isolation and file identity\n";
    launch(app,exe,profile,{},{},PluginWindows::Isolated);
    click(app,102);
    ShowWindowAsync(app.window,SW_MINIMIZE);
    wait(app,[&]{return text(control(app,701))==L"Overlays off" && pixel(edge)==baseline;},
         "Isolated startup did not restore the desktop");
    require(!layer(),"The isolated manager created a navigation layer");
    close(app);
    std::cout<<"PASS current-page Quick CSS live edge interior peer click-through clear "
             <<utf8(target.executable.parent_path().filename().wstring())<<" dpi="<<GetDpiForWindow(client)<<"\n";
}

void verifyLiveSettings(const fs::path& exe) {
    const auto folder=exe.parent_path(), data=folder/L"data";
    const auto source=data/L"plugins/DemoPlugin.plugin.js";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(source) &&
        pluginBytes(folder/L"DemoPlugin.plugin.js")==pluginBytes(source),
        "Expected a disposable package with the original settings demo installed");
    OwnedApp app;
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    Model model(data);
    const auto choice=plugin_client::choose(model.inspectClients(),plugin_client::visible(),{},{});
    const HWND client=choice.target.current();
    require(client && !choice.ambiguous,"Open one native Phoenix client to check original plugin settings");
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"No native plugin target");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Demo Plugin"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "Expected a disabled original plugin and no workers");
    const auto enable=[&] {
        click(app,811);
        wait(app,[&]{return IsWindowEnabled(control(app,818));},"No settings for the original plugin");
        auto children=workers(app,exe);
        require(children.size()==1,"Expected exactly one settings worker");
        return GetProcessId(children.front().get());
    };
    auto pid=enable();
    const auto layer=[&] {
        LayerProbe result{pid,client};
        result.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&result)),
            "Lost the selected Phoenix window");
        return result;
    };
    const auto modal=[&] {
        HWND panel{};
        wait(app,[&]{
            auto sample=layer();
            panel=sample.dialog;
            return sample.count==1 && panel && sample.shade && bp::window_order::directlyBehind(panel,sample.shade);
        },"No centered original plugin dialog on Phoenix");
        return panel;
    };
    const auto dismiss=[&](HWND panel) {
        require(layer().dialog==panel,"Unexpected settings window");
        send(panel,WM_CLOSE);
        wait(app,[&]{return !IsWindow(panel) && !layer().count && !layer().shade;},"Settings window did not close");
    };
    // Only send input to a window owned by this installation's worker.
    dismiss(modal()); // changelog
    click(app,818);
    const auto panel=modal();
    wait(app,[&]{return text(control(app,700))==L"Settings opened in Phoenix." && IsWindowVisible(control(app,818));},
        "Settings did not return to the installed plugin");
    require(layer().dialog==panel,"Lost the settings layer");
    send(panel,WM_SETFOCUS);
    send(panel,WM_KEYDOWN,VK_TAB);
    send(panel,WM_KEYDOWN,VK_RETURN);
    click(app,828);
    wait(app,[&]{return IsWindowEnabled(control(app,833)) && IsWindowVisible(control(app,829));},"Missing settings log");
    if (text(control(app,829)).find(L"grandOverride true")==std::wstring::npos) {
        click(app,833);
        wait(app,[&]{return text(control(app,829)).find(L"grandOverride true")!=std::wstring::npos;},
            "The original switch callback was not observed");
    }
    click(app,830);
    dismiss(panel);
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty();},"Settings worker was not stopped");
    pid=enable();
    require(!layer().dialog && !layer().shade,"Changelog appeared again");
    click(app,818);
    const auto again=modal();
    wait(app,[&]{return IsWindowVisible(control(app,811)) && IsWindowEnabled(control(app,811));},"Missing disable");
    click(app,811);
    wait(app,[&]{return !IsWindow(again) && !layer().shade && workers(app,exe).empty();},
        "Worker or dialog survived disable");
    require(pluginBytes(folder/L"DemoPlugin.plugin.js")==pluginBytes(source),"Installed source changed during settings test");
    close(app);
    std::cout<<"PASS live Phoenix original BetterDiscord settings startup switch callback reload cleanup "
             <<utf8(choice.target.executable.parent_path().filename().wstring())<<" dpi="<<GetDpiForWindow(client)<<"\n";
}

// Drive only the disposable manager and its own worker. The portable
// importer verified the input archive and retained the complete source.
// Use only the disposable manager and windows owned by its one plugin worker.
// The selected Phoenix window supplies a read-only layout anchor.
HWND ownedPopup(DWORD pid,HWND dialog,const wchar_t* kind) {
    for (HWND w=nullptr;(w=FindWindowExW(nullptr,w,kind,nullptr));) {
        DWORD owner{};
        if (GetWindowThreadProcessId(w,&owner) && owner==pid && IsWindowVisible(w) &&
            GetPropW(w,L"BetterPhoenix.PopupOwner")==dialog) return w;
    }
    return nullptr;
}
HWND ownedEdit(OwnedApp& app,DWORD pid,HWND dialog) {
    HWND field{};
    wait(app,[&]{return (field=ownedPopup(pid,dialog,L"Edit"))!=nullptr;},
        "Missing plugin-owned text editor");
    return field;
}
void typeOwnedField(OwnedApp& app,DWORD pid,HWND dialog,const wchar_t* value) {
    const auto field=ownedEdit(app,pid,dialog);
    send(field,EM_SETSEL,0,-1);
    for (;*value;++value) send(field,WM_CHAR,*value,1);
    send(field,WM_KEYDOWN,VK_TAB,0);
    wait(app,[&]{return !IsWindow(field);},"Plugin editor did not commit the field");
}
#include "configuration_tests.inc"

void checkSelectionShortcut(OwnedApp& app,const fs::path& installed) {
    const Model model(installed.parent_path().parent_path());
    require(model.loadShortcuts().empty(),"Selection shortcut must be opt-in");
    click(app,880);
    const auto list=control(app,882),action=control(app,883);
    wait(app,[&]{return IsWindowVisible(list) && IsWindowVisible(action);},"No selection permission controls");
    const auto count=send(list,CB_GETCOUNT);
    int row=-1;
    for (int i=1;i<count;++i) if (send(list,CB_GETITEMDATA,i)==VK_F24) row=i;
    require(row>0,"Selection shortcut unavailable");
    send(list,CB_SETCURSEL,row);
    send(app.window,WM_COMMAND,MAKEWPARAM(882,CBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
    require(IsWindowEnabled(action) && text(action)==L"Allow in Phoenix","F24 selection permission unavailable");
    answerPrompt(app,883,L"Allow Phoenix shortcut",L"review selected text",IDNO);
    require(model.loadShortcuts().empty(),"Declined selection permission persisted");
    answerPrompt(app,883,L"Allow Phoenix shortcut",L"approve each excerpt",IDYES);
    wait(app,[&]{return send(list,CB_GETCURSEL)==row && text(action)==L"Remove shortcut";},
        "Selection approval was not saved");
    const auto saved=model.loadShortcuts();
    require(saved.size()==1 && saved.contains(VK_F24) && saved.at(VK_F24).selection &&
        saved.at(VK_F24).digest==model.shortcutSource(installed),
        "Selection approval must be specific to the installed file and action");
    click(app,883);
    wait(app,[&]{return text(action)==L"Allow in Phoenix" && model.loadShortcuts().empty();},
        "Failed to remove selection approval");
    click(app,830);
    wait(app,[&]{return IsWindowVisible(control(app,863)) && text(control(app,863))==L"Open draft";},
        "Removing the shortcut removed the local draft");
    std::puts("PASS selected text permission decline, exact source, consent and removal without reading Phoenix");
}

// Send input only to the editor and menu of this freshly started
// worker. Leave its second menu up while disabling the add-on.
void checkSelectionPopup(OwnedApp& app,const fs::path& exe,HWND client,const auto& choice,bool submenu,
                         const fs::path& installed) {
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"No native selection host");
    click(app,811);
    wait(app,[&]{return IsWindowVisible(control(app,863)) && text(control(app,863))==L"Open draft";},
        "Selection action not registered");
    auto selectionWorkers=workers(app,exe);
    require(selectionWorkers.size()==1,"Expected one selection worker");
    const auto selectionPid=GetProcessId(selectionWorkers.front().get());
    checkSelectionShortcut(app,installed);
    searchSettings(app,L"open draft");
    require(text(control(app,890))==L"Open draft" && !IsWindowVisible(control(app,891)),
        "Selection action was missing or offered configuration");
    click(app,890);
    HWND selectionDialog{};
    wait(app,[&] {
        LayerProbe sample{selectionPid,client};
        sample.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),
            "Lost the selection host");
        return (selectionDialog=sample.dialog)!=nullptr;
    },"No selection draft");
    {
        auto [reader,child]=findDialogControl(selectionDialog,L"Local draft");
        require(reader->accDoDefaultAction(child)==S_OK,"Cannot activate the selection field");
    }
    const auto field=ownedEdit(app,selectionPid,selectionDialog);
    const auto focused=[&](HWND w) {
        GUITHREADINFO state{sizeof(state)};
        DWORD process{};
        const auto thread=GetWindowThreadProcessId(w,&process);
        return thread && process==selectionPid && GetGUIThreadInfo(thread,&state) && state.hwndFocus==w;
    };
    wait(app,[&]{return focused(field);},"The selection field never received focus");
    for (const wchar_t c : std::wstring_view(L"prefix draft text")) send(field,WM_CHAR,c,1);
    send(field,EM_SETSEL,7,12);
    HWND menu{};
    for (int pass=0;pass<2;++pass) {
        POINT pt{55,12};
        require(focused(field) && ClientToScreen(field,&pt),"Lost the owned selection");
        send(field,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(field),pass ? MAKELPARAM(pt.x,pt.y) : -1);
        wait(app,[&]{return (menu=ownedPopup(selectionPid,selectionDialog,L"Static")) && focused(menu);},"No focused selection menu");
        RECT before{};
        require(GetWindowRect(menu,&before),"No menu bounds");
        send(menu,WM_KEYDOWN,VK_DOWN);
        if (submenu) {
            send(menu,WM_KEYDOWN,VK_RIGHT);
            wait(app,[&] {
                RECT after{};
                return focused(menu) && GetWindowRect(menu,&after) && after.right-after.left>before.right-before.left;
            },"The original selection submenu did not expand");
        }
        if (!pass) {
            send(menu,WM_KEYDOWN,VK_ESCAPE);
            wait(app,[&]{return !IsWindow(menu) && focused(field);},"Closing the menu lost editor focus");
            const auto range=send(field,EM_GETSEL);
            require(LOWORD(range)==7 && HIWORD(range)==12 && text(field)==L"prefix draft text",
                "Dismissing the menu changed the selection or input");
        }
    }
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty() && !IsWindow(selectionDialog) && !IsWindow(menu) && !IsWindow(field);},
        "Disabled worker retained a selection menu");
}

void verifyLiveTextActions(const fs::path& exe) {
    const auto folder=exe.parent_path(), data=folder/L"data";
    const auto original=folder/L"ADifferentSearch.plugin.js", installed=data/L"plugins"/L"ADifferentSearch.plugin.js";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && fs::is_regular_file(original) &&
        pluginBytes(installed)==pluginBytes(original),"Expected a clean package with an unchanged text action");
    OwnedApp app;
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    const auto choice=plugin_client::choose(Model(data).inspectClients(),plugin_client::visible(),{},{});
    const auto client=choice.target.current();
    require(client && !choice.ambiguous,"Open one supported native Phoenix client");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"ADifferentSearch"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "Expected the original text action to start disabled");
    checkSelectionPopup(app,exe,client,choice,false,installed);
    close(app);
    require(pluginBytes(installed)==pluginBytes(original),"The installed plugin was changed");
    std::puts("PASS live BetterDiscord text selection, direct draft, focus return and disable with menu open");
}

void verifyLiveCommands(const fs::path& exe) {
    const auto root=exe.parent_path(),data=root/L"data",archive=root/L"Vencord.zip";
    require(root.filename().wstring().starts_with(L"portable-") && fs::canonical(root)==root &&
        fs::is_regular_file(root/L"portable.flag") && repository::verified(pluginBytes(archive)),
        "Use the verified repository in a disposable portable folder");
    const auto source=data/L"plugins/vc-CustomCommands.vencord.js";
    require(!fs::exists(source),"Use a fresh command profile");
    OwnedApp app;
    launch(app,exe,{},{},archive,PluginWindows::Automatic);
    const auto choice=plugin_client::choose(Model(data).inspectClients(),plugin_client::visible(),{},{});
    const HWND client=choice.target.current();
    require(client && !choice.ambiguous,"Open one supported native Phoenix client");
    wait(app,[&]{return IsWindowVisible(control(app,826));},"No plugin archive");
    chooseFromZip(app,L"customCommands");
    const auto original=pluginBytes(source);
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"No native client for original commands");
    require(text(control(app,811))==L"Enable" && workers(app,exe).empty(),"Expected a disabled original plugin");
    click(app,811);
    const auto open=[&] {
        wait(app,[&]{return IsWindowVisible(control(app,863));},"Command window unavailable");
        require(text(control(app,863))==L"Commands","An ordinary command list advertised a draft");
        click(app,863);
        wait(app,[&]{return IsWindowVisible(control(app,872)) && IsWindowEnabled(control(app,872));},"No runnable commands");
    };
    const auto choose=[&](const wchar_t* name) {
        send(control(app,864),WM_SETTEXT,0,reinterpret_cast<LPARAM>(name));
        wait(app,[&]{return IsWindowEnabled(control(app,872)) && send(control(app,865),CB_GETCOUNT)==1 &&
            text(control(app,865))==name;},"Original command unavailable");
    };
    open();
    auto children=workers(app,exe);
    require(children.size()==1,"Expected one enabled command plugin");
    const auto pid=GetProcessId(children.front().get());
    const auto layer=[&] {
        LayerProbe sample{pid,client};
        sample.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),
            "Command editor lost the selected client");
        return sample.dialog;
    };
    choose(L"/tags create");
    click(app,872);
    HWND dialog{};
    wait(app,[&]{dialog=layer(); return dialog && IsWindowEnabled(control(app,872));},
        "The plugin did not open its original command editor");
    const auto press=[&](const wchar_t* name) {
        require(dialog && layer()==dialog,"The original dialog closed");
        auto [reader,child]=findDialogControl(dialog,name);
        require(reader->accDoDefaultAction(child)==S_OK,"No accessible command editor action");
    };
    const auto type=[&](const wchar_t* label,const wchar_t* value) {
        press(label);
        typeOwnedField(app,pid,dialog,value);
    };
    type(L"greet",L"welcome");
    type(L"Hello {{user}}! I am feeling {{mood = great}}.",L"Welcome, {{name}}! Good to see you in {{place = the lounge}}.");
    press(L"Create");
    wait(app,[&]{return !layer();},"Original command creation did not close");
    wait(app,[&]{return text(control(app,865))==L"/welcome" && IsWindowEnabled(control(app,872)) &&
        send(control(app,865),CB_GETCOUNT)==4 && IsWindowVisible(control(app,866));},
        "The new command did not appear without reopening the picker");
    send(control(app,866),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Jules"));
    click(app,872);
    wait(app,[&]{return text(control(app,870))==L"Welcome, Jules! Good to see you in the lounge." &&
        IsWindowVisible(control(app,871));},"The original handler did not return a draft");
    choose(L"/tags delete");
    send(control(app,866),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"welcome"));
    click(app,872);
    wait(app,[&]{return IsWindowEnabled(control(app,872)) && IsWindowVisible(control(app,871));},
        "The original plugin did not handle tag deletion");
    send(control(app,864),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L""));
    wait(app,[&]{return send(control(app,865),CB_GETCOUNT)==3 && IsWindowEnabled(control(app,872));},
        "Removed tag still present");
    click(app,830);
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty();},"Command worker remained alive");
    close(app);
    require(pluginBytes(source)==original && repository::verified(pluginBytes(archive)),"Original source changed");
    std::puts("PASS live original CustomCommands create modal, dynamic fields, local draft, delete and worker cleanup");

    // Install from the same pinned repository. A draft-only worker must
    // open its existing form in one action without choosing a slash command.
    const auto draftFile=data/L"plugins/vc-PreviewMessage.vencord.js";
    require(!fs::exists(draftFile),"Expected a fresh draft profile");
    launch(app,exe,{},{},archive,PluginWindows::Automatic);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Missing archive for the draft action");
    chooseFromZip(app,L"previewMessage");
    const auto draftOriginal=pluginBytes(draftFile);
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"No native client for local drafts");
    require(text(control(app,811))==L"Enable" && !IsWindowVisible(control(app,863)) &&
        workers(app,exe).empty(),"A disabled plugin offered a draft");
    click(app,811);
    const HWND action=control(app,863);
    wait(app,[&]{return IsWindowVisible(action) && IsWindowEnabled(action) && text(action)==L"Open draft";},
        "Expected one direct draft action");
    auto draftWorkers=workers(app,exe);
    require(draftWorkers.size()==1,"Expected one draft worker");
    const auto draftPid=GetProcessId(draftWorkers.front().get());
    const auto draftLayer=[&] {
        LayerProbe sample{draftPid,client};
        sample.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),
            "Lost the native draft target");
        return sample.dialog;
    };
    for (int cycle=0;cycle<2;++cycle) {
        require(!draftLayer(),"Opening Plugins must not start a draft");
        click(app,863);
        HWND draft{};
        wait(app,[&]{return (draft=draftLayer()) && IsWindowVisible(action) && IsWindowEnabled(action);},
            "The direct action did not open its local form");
        require(!IsWindowVisible(control(app,865)) && !IsWindowVisible(control(app,872)),
            "A draft-only plugin also opened a command picker");
        const auto activate=[&](const wchar_t* label) {
            require(draftLayer()==draft,"Only the owned draft can receive test actions");
            auto [reader,child]=findDialogControl(draft,label);
            require(reader->accDoDefaultAction(child)==S_OK,"Could not activate a local draft control");
        };
        if (!cycle) {
            RECT initial{};
            require(GetClientRect(draft,&initial),"Missing initial draft bounds");
            activate(L"Local draft");
            typeOwnedField(app,draftPid,draft,L"Sample for a local preview");
            activate(L"Preview Message");
            wait(app,[&]{
                RECT next{};
                return draftLayer()==draft && GetClientRect(draft,&next) && next.bottom>initial.bottom;
            },"Original preview callback produced no visible response");
            activate(L"Close");
            wait(app,[&]{return !draftLayer();},"The draft did not close");
        } else {
            click(app,811);
            wait(app,[&]{return workers(app,exe).empty() && !IsWindowVisible(action) && !draftLayer();},
                "Disabling the plugin left a draft open");
        }
    }
    close(app);
    require(pluginBytes(draftFile)==draftOriginal && repository::verified(pluginBytes(archive)),"A local preview changed its source");
    std::puts("PASS direct local draft open, original preview action, close, reopen and worker retirement");
    // Use a second worker process to exercise focus across real popup
    // windows. Only enter synthetic text and dismiss the submenu.
    const auto selectionFile=data/L"plugins"/L"vc-ReplaceGoogleSearch.vencord.js";
    require(!fs::exists(selectionFile),"Use a fresh selection profile");
    launch(app,exe,{},{},archive,PluginWindows::Automatic);
    wait(app,[&]{return IsWindowVisible(control(app,826));},"Missing selection archive");
    chooseFromZip(app,L"replaceGoogleSearch");
    const auto originalSelection=pluginBytes(selectionFile);
    checkSelectionPopup(app,exe,client,choice,true,selectionFile);
    close(app);
    require(pluginBytes(selectionFile)==originalSelection && repository::verified(pluginBytes(archive)),
        "Opening a menu changed the source");
    std::puts("PASS live local selection keyboard pointer original submenu focus restore disable and unchanged source");
}

void verifyLiveTimingPage(const fs::path& exe) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto folder=exe.parent_path(), data=folder/L"data", zip=folder/L"Vencord.zip";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && !fs::exists(data) &&
        repository::verified(pluginBytes(zip)), "Expected a clean portable folder with the pinned archive");
    OwnedApp app;
    const auto startup=launch(app,exe,{},{},zip,PluginWindows::Automatic);
    const auto choice=plugin_client::choose(Model(data).inspectClients(),plugin_client::visible(),{},{});
    const auto client=choice.target.current();
    require(client && !choice.ambiguous,"Open exactly one installed native Phoenix client and leave it visible");
    chooseFromZip(app,L"startupTimings");
    const auto path=data/L"plugins/vc-StartupTimings.vencord.js";
    const auto original=pluginBytes(path);
    require(original.find("StartupTimingPage")!=std::string::npos && text(control(app,811))==L"Enable" &&
        workers(app,exe).empty(),"Expected the original timing page to install disabled");
    click(app,811);
    wait(app,[&]{return IsWindowVisible(control(app,818)) && IsWindowEnabled(control(app,818));},
        "The active worker did not publish its original settings page");
    auto children=workers(app,exe);
    require(children.size()==1,"Expected a single timing worker");
    const auto pid=GetProcessId(children.front().get());
    const auto layer=[&] {
        LayerProbe sample{pid,client};
        sample.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),
            "Lost the original settings target");
        return sample;
    };
    LONG height{};
    for (int i=0;i<2;++i) {
        click(app,818);
        HWND panel{};
        wait(app,[&]{
            auto sample=layer();
            panel=sample.dialog;
            RECT box{};
            if (!panel || !sample.shade || sample.count!=1 || !GetWindowRect(panel,&box) ||
                !bp::window_order::directlyBehind(panel,sample.shade)) return false;
            height=box.bottom-box.top;
            // A loading placeholder and a caught render error cannot satisfy
            // this gate. Check the complete section on first open and reopen.
            return height>MulDiv(275,GetDpiForWindow(client),96) &&
                text(control(app,700))==L"Settings opened in Phoenix.";
        },"The original timing grid never appeared above the native dialog backdrop");
        send(panel,WM_CLOSE);
        wait(app,[&]{return !layer().dialog && !layer().shade;},"Timing page did not close");
    }
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty() && !layer().count && !layer().shade &&
        text(control(app,811))==L"Enable";},"Timing worker or settings did not retire");
    require(pluginBytes(path)==original,"The settings page changed original plugin modules");
    close(app);
    std::cout<<"PASS live Phoenix original StartupTimings registration measured manager events reopen and cleanup"
        <<" height="<<height<<" desktop-ready-ms="<<startup<<" dpi="<<GetDpiForWindow(client)<<"\n";
}

#include "toolbar_tests.inc"

void verifyLiveVencordSettings(const fs::path& exe,bool legacy=false) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto root=exe.parent_path(), data=root/L"data";
    const auto source=data/L"plugins/vc-SpotifyControls.vencord.js";
    require(root.filename().wstring().starts_with(L"portable-") && fs::canonical(root)==root &&
        fs::is_regular_file(root/L"portable.flag") && fs::is_regular_file(source),
        "Expected the disposable app with the original repository player installed");
    const auto original=pluginBytes(source);
    const auto sourceCache=data/L".local"/repository::cacheFile;
    require((original.find("@components/settings/tabs/plugins/components/index.ts")==std::string::npos)==legacy,
        "Expected an unchanged original package of the selected generation");
    if (legacy) require(repository::verified(pluginBytes(sourceCache)),"Expected the verified offline source");
    OwnedApp app;
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    const auto choice=plugin_client::choose(Model(data).inspectClients(),plugin_client::visible(),{},{});
    const HWND client=choice.target.current();
    require(client && !choice.ambiguous,"Open one supported native Phoenix client");
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},"No native client for original settings");
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"SpotifyControls"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable" && workers(app,exe).empty(),
        "Expected just the disabled player");
    click(app,811);
    const auto manager=[&](const wchar_t* expected) {
        wait(app,[&]{return IsWindowEnabled(control(app,818)) && IsWindowVisible(control(app,818));},
            "Manager did not offer the plugin settings");
        click(app,818);
        wait(app,[&]{return IsWindowVisible(control(app,837)) && IsWindowEnabled(control(app,837)) &&
            IsWindowVisible(control(app,840)) && text(control(app,840))==expected;},"Unknown manager setting state");
    };
    manager(L"Off");
    auto children=workers(app,exe);
    require(children.size()==1,"Expected one original player worker");
    const auto pid=GetProcessId(children.front().get());
    const auto layer=[&] {
        LayerProbe sample{pid,client};
        sample.dialogWidth=560;
        require(choice.target.current()==client && EnumWindows(findLayer,reinterpret_cast<LPARAM>(&sample)),
            "Player settings lost the native target");
        return sample;
    };
    click(app,837);
    HWND panel{};
    wait(app,[&]{
        const auto sample=layer();
        panel=sample.dialog;
        return panel && sample.shade && sample.count==1 && bp::window_order::directlyBehind(panel,sample.shade) &&
            text(control(app,700))==L"Settings opened in Phoenix.";
    },"No centered Vencord settings dialog on Phoenix");
    auto [reader,child]=findDialogControl(panel,L"Hover Controls");
    const auto checked=[&](bool expected) {
        VARIANT role{},state{};
        return reader->get_accRole(child,&role)==S_OK && role.vt==VT_I4 && role.lVal==ROLE_SYSTEM_CHECKBUTTON &&
            reader->get_accState(child,&state)==S_OK && state.vt==VT_I4 && !!(state.lVal&STATE_SYSTEM_CHECKED)==expected;
    };
    require(layer().dialog==panel && checked(false) && reader->accDoDefaultAction(child)==S_OK,
        "Original checkbox did not expose its accessible action");
    wait(app,[&]{return layer().dialog==panel && checked(true);},"No checked state after activation");
    reader.Reset();
    send(panel,WM_CLOSE);
    wait(app,[&]{return !layer().dialog && !layer().shade;},"Original dialog did not close");
    manager(L"On");
    click(app,840);
    wait(app,[&]{return IsWindowEnabled(control(app,830)) && text(control(app,840))==L"Off";},
        "Could not restore the original preference");
    click(app,830);
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty() && !layer().count && !layer().shade;},"Player worker did not stop");
    require(pluginBytes(source)==original,"Player modules changed during the live settings test");
    close(app);
    if (legacy) require(repository::verified(pluginBytes(sourceCache)),"Lost the verified source");
    std::cout<<"PASS live Phoenix original Vencord settings manager dialog checkbox synchronized restore cleanup "
        <<(legacy?"cached ":"installed ")
        <<utf8(choice.target.executable.parent_path().filename().wstring())<<" dpi="<<GetDpiForWindow(client)<<"\n";
}

void verifyConnectCancel(const fs::path& exe, const plugin_client::Window& client) {
    // A fresh manager-only folder cannot start a renderer. Never press
    // Connect on a real installation or ask the user's client to close.
    const auto folder=exe.parent_path()/L"connection-check";
    require(fs::create_directory(folder),"Expected an unused connection test folder");
    const auto manager=folder/exe.filename();
    fs::copy_file(exe,manager);
    std::ofstream(folder/L"portable.flag")<<"BetterPhoenix portable\n";
    OwnedApp app;
    launch(app,manager,{},{},{},PluginWindows::Automatic);
    const auto start=[&] {
        click(app,103);
        wait(app,[&]{return text(control(app,605))==L"Connect after quit" &&
            plugin_client::samePath(text(control(app,603)),client.executable);},
            "An open client did not offer a one-time connection");
        require(client.current() && !fs::exists(folder/L"betterphoenix-native.exe") &&
            !fs::exists(folder/L"phoenix-themes.dll"),"Expected a visible client and manager-only test folder");
        click(app,605);
        require(text(control(app,605))==L"Cancel" && !IsWindowEnabled(control(app,607)) &&
            !IsWindowEnabled(control(app,600)) && !IsWindowEnabled(control(app,606)),
            "Waiting must expose cancel and lock conflicting client actions");
    };
    start();
    wait(app,[&]{return text(control(app,701))==L"Waiting for quit";},"Wait status not visible");
    click(app,605);
    require(text(control(app,605))==L"Connect after quit" && IsWindowEnabled(control(app,607)) &&
        IsWindowEnabled(control(app,600)) && IsWindowEnabled(control(app,606)),
        "Cancel must restore the original actions");
    start();
    click(app,100);
    click(app,103);
    require(text(control(app,605))==L"Connect after quit","Leaving Client must cancel the wait");
    start();
    close(app);
    require(client.current() && !fs::exists(folder/L"data/.local/native/status.json"),
        "Cancel or close affected the open client");
    std::puts("PASS live client wait button cancellation navigation and close without restarting Discord");
}

void verifyLivePlugins(const fs::path& exe) {
    const auto folder=exe.parent_path(), data=folder/L"data";
    require(folder.filename().wstring().starts_with(L"portable-") && fs::canonical(folder)==folder &&
        fs::is_regular_file(folder/L"portable.flag") && !fs::exists(data),
        "Live plugin checks require a fresh disposable package extraction");
    OwnedApp app;
    launch(app,exe,{},{},{},PluginWindows::Automatic);
    Model model(data);
    const auto clients=model.inspectClients();
    const auto choice=plugin_client::choose(clients,plugin_client::visible(),{},{});
    const HWND client=choice.target.current();
    require(client && !choice.ambiguous,"Open exactly one installed native Phoenix client and leave it visible");
    const auto ready=[&]{
        wait(app,[&]{
            const auto state=text(control(app,701));
            return (state==L"Plugins ready" || state==L"Separate windows") &&
                plugin_client::samePath(text(control(app,603)),choice.target.executable);
        },
            "The portable manager did not automatically select the open client");
        require(!model.nativeStatus().online && !fs::exists(data/L".local/native/status.json"),
            "Overlay-only use must not report a theme session");
    };
    const auto layer=[&](DWORD pid) {
        LayerProbe result{pid,client};
        require(EnumWindows(findLayer,reinterpret_cast<LPARAM>(&result))!=FALSE,"Could not check worker windows");
        return result;
    };
    const auto checkSprite=[&] {
        auto children=workers(app,exe);
        require(children.size()==1,"Expected a single Oneko worker");
        const DWORD pid=GetProcessId(children.front().get());
        HWND sprite{};
        wait(app,[&]{
            const auto sample=layer(pid);
            sprite=sample.sprite;
            return sprite && sample.count==1 && choice.target.current()==client;
        },"No single click-through sprite inside the running client");
        return sprite;
    };
    ready();
    require(!IsWindowVisible(control(app,839)) && send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable",
        "The fresh package should list just the disabled bundled plugin");
    click(app,811);
    const auto standalone=[&]{
        wait(app,[&]{return text(control(app,701))==L"Separate windows";},
            "Standalone visuals must be distinguished from a connected frame");
    };
    const HWND first=checkSprite();
    standalone();
    const auto repair=control(app,839);
    require(IsWindowVisible(repair) && IsWindowEnabled(repair) && text(repair)==L"Sync panels...",
        "A detached surface should have a connection shortcut");
    click(app,839);
    const auto launchButton=control(app,605);
    GUITHREADINFO focus{sizeof(focus)};
    require(!IsWindowVisible(repair) && IsWindowVisible(launchButton) && IsWindowEnabled(launchButton) &&
        text(launchButton)==L"Connect after quit" && GetGUIThreadInfo(GetWindowThreadProcessId(launchButton,nullptr),&focus) &&
        focus.hwndFocus==launchButton && client==choice.target.current() && checkSprite()==first,
        "Sync panels must focus the existing connection action without scheduling it");
    click(app,102);
    standalone();
    std::puts("PASS separate panel shortcut focuses Connect after quit without changing the running client");
    reopenProfile(app, exe, data, true);
    require(checkSprite()==first,"Reopening changed the live plugin surface");
    std::puts("PASS live tray reopen keyboard session and sprite continuity");
    click(app,103);
    click(app,600);
    wait(app,[&]{return IsWindowEnabled(control(app,600))!=FALSE;},"Rescan did not finish");
    ready();
    require(text(control(app,605))==L"Connect after quit" && IsWindowEnabled(control(app,605)),
        "An open client needs the explicit connect after quit action");
    require(checkSprite()==first,"Rescan replaced or duplicated the running sprite");
    click(app,100);
    require(text(control(app,701))==L"Theme off","An overlay incorrectly reported theme activation");
    close(app, desktop::quitCommand);
    require(!IsWindow(first),"Sprite survived manager shutdown");

    launch(app,exe,{},{},{},PluginWindows::MissingSelection);
    wait(app,[&]{return IsWindowEnabled(control(app,600))!=FALSE;},"Inventory did not finish");
    auto pending=workers(app,exe);
    require(pending.size()==1,"The enabled plugin did not resume with a missing selection");
    const DWORD pendingPid=GetProcessId(pending.front().get());
    for (int n=0;n<24;++n) {
        require(layer(pendingPid).count==0,"A manual selection attached to a different client");
        Sleep(60);
    }
    click(app,600);
    ready();
    checkSprite();
    require(WaitForSingleObject(pending.front().get(),0)==WAIT_TIMEOUT,"Rebinding restarted the plugin");
    close(app);

    launch(app,exe,{},{},{},PluginWindows::Automatic);
    ready();
    const auto resumed=checkSprite();
    standalone();
    click(app,811);
    wait(app,[&]{return !IsWindow(resumed) && workers(app,exe).empty() && text(control(app,701))==L"Plugins ready";},
        "Disable left an overlay, worker or stale visual status");
    close(app, SC_CLOSE);
    // Send input only to the isolated plugin worker, never to Discord.
    const auto source=folder/L"NoticeCheck.plugin.js";
    std::ofstream(source)<<R"JS(
        /** @name NoticeCheck */
        module.exports = {
            start() {
                this.close = BdApi.UI.showNotice("BetterPhoenix notice test", {
                    type: "info", buttons: [{label: "Dismiss", onClick: close => {
                        close(true);
                        BdApi.UI.showConfirmationModal("Dismiss this notice?", [
                            "This is a local BetterPhoenix test.",
                            BdApi.React.createElement("p", null, "No Discord data will change.")
                        ], { confirmText:"Dismiss", onConfirm: () =>
                            BdApi.UI.showToast("Notice dismissed", {type:"success",timeout:1200}) });
                    }}]
                });
            },
            stop() { this.close?.(true); }
        };
    )JS";
    launch(app,exe,{},{},source,PluginWindows::Automatic);
    ready();
    send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"NoticeCheck"));
    require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==L"Enable","Missing notice test plugin");
    click(app,811);
    HWND bar{};
    auto children=workers(app,exe);
    require(children.size()==1,"Expected a single notice worker");
    const DWORD pid=GetProcessId(children.front().get());
    wait(app,[&]{
        const auto sample=layer(pid);
        bar=sample.notice;
        return bar && sample.count==1 && choice.target.current()==client;
    },"Missing notice at the top of Phoenix");
    standalone();
    RECT area{};
    require(GetClientRect(bar,&area)!=FALSE,"Lost the notice layer");
    POINT pos{area.right-84,18};
    const auto point=MAKELPARAM(pos.x,pos.y);
    require(ClientToScreen(bar,&pos) && send(bar,WM_NCHITTEST,0,MAKELPARAM(pos.x,pos.y))==HTCLIENT &&
            bar==layer(pid).notice,"Missing notice action");
    send(bar,WM_LBUTTONDOWN,MK_LBUTTON,point);
    send(bar,WM_LBUTTONUP,0,point);
    HWND dialog{}, shade{};
    wait(app,[&]{
        const auto sample=layer(pid);
        dialog=sample.dialog;
        shade=sample.shade;
        return dialog && shade && !sample.notice && sample.count==1 &&
            bp::window_order::directlyBehind(dialog,shade) && choice.target.current()==client;
    },"Missing centered plugin dialog and backdrop");
    require(GetClientRect(dialog,&area)!=FALSE && layer(pid).dialog==dialog,"Lost the dialog layer");
    const auto action=MAKELPARAM(3*area.right/4,area.bottom-MulDiv(32,GetDpiForWindow(client),96));
    send(dialog,WM_LBUTTONDOWN,MK_LBUTTON,action);
    send(dialog,WM_LBUTTONUP,0,action);
    wait(app,[&]{return !IsWindow(dialog) && !IsWindow(shade) && !layer(pid).count;},
        "Dialog layer survived dismissal");
    HWND feedback{};
    wait(app,[&]{
        feedback=layer(pid).toast;
        return feedback && choice.target.current()==client;
    },"Missing click-through feedback on Phoenix");
    wait(app,[&]{return !IsWindow(feedback) && !layer(pid).toast;},"Toast survived expiry");
    wait(app,[&]{return text(control(app,701))==L"Plugins ready";},
        "An invisible plugin still claimed a visible panel after its last toast expired");
    require(WaitForSingleObject(children.front().get(),0)==WAIT_TIMEOUT,"Dismissal stopped the worker");
    click(app,811);
    wait(app,[&]{return workers(app,exe).empty();},"Notice worker survived disable");
    click(app,816);
    close(app);
    // Exercise the manager and two separate worker processes. These
    // throwaway plugins publish only passive feedback. Send no client input.
    const auto stageToast=[&](const char* name) {
        const auto path=folder/(std::string(name)+".plugin.js");
        std::ofstream(path)<<"/** @name "<<name<<" */\n"
            "module.exports={start(){ BdApi.UI.showToast('BetterPhoenix layout test',"
            "{type:'info',timeout:30000}); },stop(){}};\n";
        launch(app,exe,{},{},path,PluginWindows::Automatic);
        ready();
        require(workers(app,exe).empty(),"Import started a feedback worker");
    };
    const auto selectToast=[&](const wchar_t* name,const wchar_t* action) {
        send(control(app,813),WM_SETTEXT,0,reinterpret_cast<LPARAM>(name));
        require(send(control(app,810),LB_GETCOUNT)==1 && text(control(app,811))==action,
                "Unexpected feedback plugin state");
        click(app,811);
    };
    stageToast("StackFirst");
    close(app);
    stageToast("StackSecond");
    selectToast(L"StackFirst",L"Enable");
    auto firstWorker=workers(app,exe);
    require(firstWorker.size()==1,"Expected one feedback worker");
    const auto firstPid=GetProcessId(firstWorker.front().get());
    HWND firstToast{};
    wait(app,[&] {
        firstToast=layer(firstPid).toast;
        return firstToast && choice.target.current()==client;
    },"Missing first feedback layer");
    selectToast(L"StackSecond",L"Enable");
    auto pair=workers(app,exe);
    require(pair.size()==2,"Expected two separate feedback workers");
    const auto secondPid=GetProcessId(pair[GetProcessId(pair[0].get())==firstPid ? 1 : 0].get());
    require(secondPid && secondPid!=firstPid,"Feedback worker identity conflict");
    HWND secondToast{};
    wait(app,[&] {
        secondToast=layer(secondPid).stackedToast;
        RECT one{},two{};
        return secondToast && layer(firstPid).toast==firstToast && choice.target.current()==client &&
            GetWindowRect(firstToast,&one) && GetWindowRect(secondToast,&two) &&
            one.top-two.bottom==10 && one.left==two.left && one.right==two.right;
    },"Independent feedback workers overlapped");
    selectToast(L"StackFirst",L"Disable");
    wait(app,[&] {
        return !IsWindow(firstToast) && workers(app,exe).size()==1 && layer(secondPid).toast==secondToast;
    },"Remaining feedback layer failed to reclaim its edge");
    click(app,816);
    selectToast(L"StackSecond",L"Disable");
    wait(app,[&] {return !IsWindow(secondToast) && workers(app,exe).empty();},
        "Feedback layer survived worker shutdown");
    click(app,816);
    close(app);
    std::puts("PASS live Phoenix separate toast workers, ten-pixel gap, reclaimed edge and cleanup");
    verifyConnectCancel(exe,choice.target);
    std::puts("PASS live separate visual status, restart, disable, dismissal and idle recovery");
    std::puts("PASS live Phoenix BetterDiscord toast after dismissal, placement, click-through and expiry");
    std::puts("PASS live Phoenix BetterDiscord centered React dialog backdrop confirmation and teardown");
    std::puts("PASS live Phoenix BetterDiscord notice width placement native action dismissal cleanup");
    std::cout<<"PASS live Phoenix automatic plugin window Oneko bounds click-through rescan manual selection restart cleanup "
             <<utf8(choice.target.executable.parent_path().filename().wstring())<<" dpi="<<GetDpiForWindow(client)<<"\n";
}
}

int wmain(int argc, wchar_t** argv) {
    // Preserve the last completed check when the build runner times out.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 3) { std::cerr << "Usage: desktop-ui-tests <betterphoenix.exe> <isolated-project-test-workspace>\n"; return 2; }
    try {
        const fs::path executable(argv[1]), inputWorkspace(argv[2]);
        require(executable.is_absolute() && fs::is_regular_file(executable), "Pass the absolute built desktop executable");
        if (inputWorkspace.wstring().starts_with(L"--managed-media=")) {
            verifyManagedMusic(executable, std::stoul(inputWorkspace.wstring().substr(16)));
            return 0;
        }
        if (inputWorkspace==L"--live-watch-css") { css_file_test::run(executable); return 0; }
        if (inputWorkspace==L"--measure-startup") {
            const auto profile=fs::current_path()/L"owned-startup";
            require(fs::create_directory(profile),"Use an empty folder for startup measurements");
            updates::Manager manager(profile,executable.parent_path(),BETTERPHOENIX_VERSION);
            updates::Settings settings;
            settings.automatic=false;
            manager.saveSettings(settings);
            OwnedApp app;
            std::array<ULONGLONG,11> warm{};
            const auto first=launch(app,executable,profile);
            close(app);
            for (auto& duration:warm) {
                duration=launch(app,executable,profile);
                require(workers(app,executable).empty(),"A plugin ran during the no-plugin baseline");
                close(app);
            }
            std::cout<<"first_launch_ms="<<first<<" warm_ms=";
            for (auto ms:warm) std::cout<<ms<<' ';
            std::sort(warm.begin(),warm.end());
            std::cout<<"median_ms="<<warm[warm.size()/2]<<" max_ms="<<warm.back()<<'\n';
            std::puts("PASS repeated launches of the same app-only profile to enabled controls");
            return 0;
        }
        if (inputWorkspace==L"--repository-css") { verifyRepositoryCss(executable); return 0; }
        if (inputWorkspace==L"--theme-url") { verifyOriginalUrl(executable); return 0; }
        if (inputWorkspace==L"--theme-zip") { verifyOriginalTheme(executable); return 0; }
        if (inputWorkspace==L"--browse-vencord") { verifyRepositoryDownload(executable); return 0; }
        if (inputWorkspace==L"--vencord-palette") { verifyPluginPalette(executable); return 0; }
        if (inputWorkspace==L"--discover-picker") {
            verifyDiscoverPicker(executable);
            verifyLibraryProfiles(executable);
            return 0;
        }
        if (inputWorkspace==L"--plugin-recovery") { verifyRecovery(executable); return 0; }
        if (inputWorkspace==L"--fetch-draft-data") { verifyRuleDownload(executable); return 0; }
        if (inputWorkspace==L"--vencord-backup") { verifyVencordBackup(executable); return 0; }
        if (inputWorkspace==L"--vencord-zip") { verifyVencordZip(executable); return 0; }
        if (inputWorkspace==L"--foreground-shortcuts") return bp::test::foregroundShortcuts()?0:1;
        if (inputWorkspace==L"--document-shortcut") { verifyDocumentShortcut(executable); return 0; }
        if (inputWorkspace==L"--shortcut-permissions") { verifyShortcutPermissions(executable); return 0; }
        if (inputWorkspace==L"--live-theme-shortcut") {
            verifyShortcutPermissions(executable,true);
            verifyCurrentLink(executable,true);
            return 0;
        }
        if (inputWorkspace==L"--live-navigation" || inputWorkspace==L"--live-text-fields") {
            verifyCurrentLink(executable,false,inputWorkspace==L"--live-text-fields"); return 0;
        }
        if (inputWorkspace==L"--live-plugins") { verifyLivePlugins(executable); return 0; }
        if (inputWorkspace==L"--configure-bd") { verifyDisabledDemo(executable); return 0; }
        if (inputWorkspace==L"--configure-plugins") { verifyConfiguration(executable); return 0; }
        if (inputWorkspace==L"--migrate-settings") { verifyConfiguration(executable,true); return 0; }
        if (inputWorkspace==L"--live-commands") { verifyLiveCommands(executable); return 0; }
        if (inputWorkspace==L"--live-bd-selection") { verifyLiveTextActions(executable); return 0; }
        if (inputWorkspace==L"--live-cached-settings") { verifyLiveVencordSettings(executable,true); return 0; }
        if (inputWorkspace==L"--live-timing-page") { verifyLiveTimingPage(executable); return 0; }
        if (inputWorkspace==L"--live-toolbar") { verifyLiveToolbar(executable); return 0; }
        if (inputWorkspace==L"--live-vencord-settings") { verifyLiveVencordSettings(executable); return 0; }
        if (inputWorkspace==L"--live-settings") { verifyLiveSettings(executable); return 0; }
        require(inputWorkspace.is_absolute() && fs::is_directory(inputWorkspace), "Pass an existing absolute project-owned test workspace");
        const auto parent = fs::canonical(inputWorkspace);
        const auto workspace = parent / (L"owned-ui-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        require(fs::create_directory(workspace), "The isolated owned-app workspace already exists");
        verifySetup(executable,workspace);
        Model model(workspace);
        updates::Manager updateManager(workspace, executable.parent_path(), BETTERPHOENIX_VERSION);
        updates::Settings updateSettings; updateSettings.automatic = false; updateManager.saveSettings(updateSettings);
        OwnedApp app;
        const auto startupMs = launch(app, executable, workspace);
        require(refresh::eligible(true, L"resources-ready", "r", "r", "r", L"2.0.101321"), "Loaded theme cannot refresh");
        require(!refresh::eligible(true, L"parsed", "r", "r", "r", L"2.0.101321") &&
                !refresh::eligible(true, L"presented", "r", "r", "old", L"2.0.101321") &&
                !refresh::eligible(true, L"presented", "r", "other", "r", L"2.0.101321") &&
                !refresh::eligible(true, L"presented", "r", "r", "r", L"2.1.0") &&
                !refresh::eligible(false, L"presented", "r", "r", "r", L"2.0.101321"),
                "Refresh accepted a stale, unsupported, or premature session");
        FILETIME born{}, ended{}, kernel{}, user{};
        require(GetProcessTimes(app.process, &born, &ended, &kernel, &user) != FALSE, "Cannot identify test process");
        const auto created = (std::uint64_t(born.dwHighDateTime) << 32) | born.dwLowDateTime;
        const DWORD appPid = GetProcessId(app.process);
        require(refresh::matches(appPid, created, executable.native()) &&
                !refresh::matches(appPid, created + 1, executable.native()) &&
                !refresh::matches(appPid, created, L"C:\\wrong.exe"), "Window identity mismatch");
        require(!refresh::redraw(app.window, GetCurrentProcessId()), "Wrong PID accepted");
        // Leave room for the two-pixel resize on small virtual displays.
        const auto dpi = GetDpiForWindow(app.window);
        require(SetWindowPos(app.window, nullptr, 16, 16, MulDiv(940, dpi, 96), MulDiv(730, dpi, 96),
                             SWP_NOACTIVATE | SWP_NOZORDER) != FALSE, "Cannot position the refresh fixture");
        RECT original{}, after{};
        require(GetWindowRect(app.window, &original) != FALSE, "Cannot read initial window bounds");
        if (GetProcAddress(GetModuleHandleW(L"user32.dll"), "IsWindowArranged")) {
            require(refresh::redraw(app.window, appPid), "Refresh rejected the normal, resizable window");
        } else {
            require(!refresh::redraw(app.window, appPid), "Refresh must decline when snap state is unavailable");
            require(GetWindowRect(app.window, &after) && EqualRect(&original, &after), "Unsupported refresh moved the window");
            require(refresh::detail::resizeAndRestore(app.window, appPid), "Owned window resize failed");
        }
        require(GetWindowRect(app.window, &after) && EqualRect(&original, &after), "Refresh did not restore the window");

        require(IsWindowVisible(control(app, 120)) && !IsWindowVisible(control(app, 400)), "Appearance controls should be visible at startup");
        // Discover is opt-in. Neither constructing the page nor returning
        // from it should start a download or replace a pending edit.
        for (int pass=0;pass<2;++pass) {
            click(app,107);
            require(IsWindowVisible(control(app,910)) && text(control(app,910))==L"Browse BetterDiscord" &&
                IsWindowVisible(control(app,911)) && text(control(app,911))==L"Browse Vencord" &&
                IsWindowEnabled(control(app,910)) && IsWindowEnabled(control(app,911)) &&
                IsWindowVisible(control(app,918)) && IsWindowEnabled(control(app,918)) &&
                IsWindowVisible(control(app,919)) && IsWindowEnabled(control(app,919)) &&
        IsWindowVisible(control(app,920)) && IsWindowEnabled(control(app,920)) &&
                !IsWindowVisible(control(app,701)) &&
                !IsWindowVisible(control(app,120)) && !IsWindowVisible(control(app,914)) &&
                send(control(app,914),LB_GETCOUNT)==0 && send(control(app,913),CB_GETCOUNT)==17 &&
                send(control(app,913),CB_GETCURSEL)==0 &&
                !IsWindowEnabled(control(app,915)),"Discover should stay offline until a source is selected");
            for (const auto* label:{L"All add-ons",L"Plugins",L"Themes",L"Started in test",L"Library mentioned",
                    L"Still waiting",L"Failed test",L"Local theme rules",L"Needs linked CSS",L"No theme rules",L"Untested",L"Settings controls",
                    L"Switch saved (off)",L"Switch saved (on)",L"Switch problems",L"Local draft",L"Menu registered"})
                require(send(control(app,913),CB_FINDSTRINGEXACT,static_cast<WPARAM>(-1),
                    reinterpret_cast<LPARAM>(label))!=CB_ERR,"Missing add-on compatibility filter");
            click(app,100);
            require(!IsWindowVisible(control(app,910)) && !IsWindowVisible(control(app,911)) &&
                    !IsWindowVisible(control(app,918)) && !IsWindowVisible(control(app,919)) && !IsWindowVisible(control(app,920)) &&
                    IsWindowVisible(control(app,701)) && IsWindowVisible(control(app,120)),
                    "Discover controls leaked into Appearance");
        }
        std::puts("PASS Discover native offline landing sources and navigation");
        click(app, 131);
        const std::wstring name = L"UI smoke — 夜の部屋";
        send(control(app, 120), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(name.c_str()));
        send(control(app, 300), TBM_SETPOS, TRUE, 0);
        send(app.window, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, 0), reinterpret_cast<LPARAM>(control(app, 300)));
        save(app, model, [&](const Theme& theme) { return theme.name == name && theme.colors == preset(1).colors && theme.radiusScale == 0; });

        click(app, 105);
        require(IsWindowVisible(control(app, 820)), "Quick CSS editor not visible");
        const auto wrappedEditor=control(app,820);
        const std::wstring lead=L"/* 雪 "+std::wstring(700,L'x')+L" */\r\n:root {\r\n";
        const std::wstring declaration=L"  --accent: #abc;";
        const auto wrapped=lead+declaration+L"\r\n}";
        send(wrappedEditor,WM_SETTEXT,0,reinterpret_cast<LPARAM>(wrapped.c_str()));
        click(app,859);
        require(IsWindowVisible(control(app,860)) && !IsWindowVisible(wrappedEditor) &&
                send(control(app,860),LB_GETCURSEL)==4 &&
                text(control(app,861)).find(L"line 3")!=std::wstring::npos,
                "Color details missed an unsaved wrapped Quick CSS declaration");
        click(app,862);
        const auto selection=static_cast<DWORD>(send(wrappedEditor,EM_GETSEL));
        require(IsWindowVisible(wrappedEditor) && !IsWindowVisible(control(app,860)) && text(wrappedEditor)==wrapped &&
                LOWORD(selection)==lead.size() && HIWORD(selection)==lead.size()+declaration.size(),
                "Go to line changed the original or selected a wrapped display line");
        const auto mode=control(app,824);
        require(IsWindowVisible(mode) && send(mode,CB_GETCURSEL)==0,"Expected dark CSS mode by default");
        const std::wstring channelSheet = L":root { --tone: 180 100% 50%; --accent: #abc; } .theme-light { --accent: hsl(var(--tone)); } .example { color: hsl(var(--tone) / 50%); }";
        send(control(app, 820), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(channelSheet.c_str()));
        send(mode,CB_SETCURSEL,1);
        send(app.window,WM_COMMAND,MAKEWPARAM(824,CBN_SELCHANGE),reinterpret_cast<LPARAM>(mode));
        save(app, model, [&](const Theme& theme) {
            if (wide(theme.quickCss)!=channelSheet || theme.cssMode!=L"light" || theme.colors!=preset(1).colors) return false;
            std::ifstream file(model.root() / L".local/native/themes/betterphoenix.theme.css");
            std::string line;
            while (std::getline(file,line)) if (line.find("--accent-color: #00ffff")!=std::string::npos) return true;
            return false;
        });
        close(app);
        launch(app, executable, workspace);
        click(app, 105);
        require(text(control(app, 820)) == channelSheet, "Quick CSS source lost across restart");
        require(send(control(app,824),CB_GETCURSEL)==1,"CSS mode lost across restart");
        std::puts("PASS desktop CSS mode selection saved renderer color and source restart");
        send(control(app, 820), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L".example { color: #101010; }"));
        save(app, model, [](const Theme& theme) { return theme.quickCss == ".example { color: #101010; }"; });
        click(app, 822);
        save(app, model, [](const Theme& theme) { return theme.quickCss.empty(); });
        // Reopen a saved folder snapshot after the originals change. Import
        // errors must leave the last good, editable stylesheet in place.
        close(app);
        const auto themeFolder=workspace/L"Local theme";
        fs::create_directories(themeFolder/L"parts");
        std::ofstream(themeFolder/L"Sky.theme.css") << "/* @name Sky */\n@import 'parts/colors.css';\n@import 'https://example.invalid/remote.css';\n:root{--accent:rgb(var(--sky));}";
        std::ofstream(themeFolder/L"parts/colors.css") << ":root{--sky:10 20 30;--background-image:url(https://art.example/cloud.png);}";
        launch(app,executable,workspace,{},{},PluginWindows::Isolated,themeFolder);
        wait(app,[&]{return IsWindowVisible(control(app,820)) && text(control(app,820)).find(L"--sky:10 20 30")!=std::wstring::npos;},
            "Imported folder did not open in the editor");
        wait(app,[&]{return text(control(app,700)).find(L"1 of 8 palette colors found. Choose Load linked CSS to review sites.")!=std::wstring::npos;},
            "A partial theme import must explain how much of the palette it can change");
        const auto snapshot=text(control(app,820));
        wait(app,[&]{return IsWindowVisible(control(app,834));},"No theme background action");
        const auto beforeImage=model.load().wallpaperAsset;
        answerPrompt(app,834,L"Use theme background",L"https://art.example/cloud.png",IDNO);
        require(text(control(app,820))==snapshot && text(control(app,700)).find(L"No sites contacted")!=std::wstring::npos &&
                model.load().wallpaperAsset==beforeImage,"Declined image changed the editor or wallpaper");
        std::puts("PASS desktop theme background separate URL consent and decline");
        answerPrompt(app,823,L"Load linked CSS",L"https://example.invalid",IDNO);
        require(text(control(app,820))==snapshot && text(control(app,700)).find(L"No sites contacted")!=std::wstring::npos,
                "Declining linked CSS changed the editor");
        std::puts("PASS desktop linked CSS named host default deny editor preserved");
        require(snapshot.find(L"/* @name Sky */")!=snapshot.npos && snapshot.find(L"/* Begin parts/colors.css */")!=snapshot.npos &&
                snapshot.find(L"https://example.invalid/remote.css")!=snapshot.npos &&
                snapshot.find(L"--sky:10 20 30")<snapshot.find(L"https://example.invalid/remote.css") &&
                model.load().quickCss.empty(),"Preview modified the profile or lost source context");
        save(app,model,[&](const Theme& theme) {
            if (wide(theme.quickCss)!=snapshot) return false;
            std::ifstream file(model.root()/L".local/native/themes/betterphoenix.theme.css");
            std::string line;
            while (std::getline(file,line)) if (line.find("--accent-color: #0a141e")!=std::string::npos) return true;
            return false;
        });
        close(app);
        std::ofstream(themeFolder/L"parts/colors.css") << "@import 'missing.css';";
        launch(app,executable,workspace,{},{},PluginWindows::Isolated,themeFolder);
        wait(app,[&]{return text(control(app,700)).find(L"missing.css")!=std::wstring::npos;},
            "Missing CSS import was not explained");
        require(text(control(app,820))==snapshot && wide(model.load().quickCss)==snapshot,"Failed import replaced saved CSS");
        click(app,822);
        save(app,model,[](const Theme& theme){return theme.quickCss.empty();});
        std::puts("PASS desktop theme folder preview save restart missing import recovery and clear");
        close(app);
        {
            const auto picture=themeFolder/L"sky photo.png";
            const auto nested=themeFolder/L"parts/colors.css";
            const std::string originalSheet=":root{--art:url('../sky photo.png');--radius:5px}"
                "body{background:var(--art) right top/contain no-repeat;filter:brightness(85%) blur(var(--radius)) saturate(calc(1 * 1.2))}";
            const auto fixture=workspace/L"theme sample.bmp";
            makeBmp(fixture);
            fs::create_directory(workspace/L"fixture-output");
            const Model generator(workspace/L"fixture-output");
            fs::copy_file(generator.importImage(fixture).file,picture);
            const auto originalImage=pluginBytes(picture);
            std::ofstream(themeFolder/L"Sky.theme.css") << "@import 'parts/colors.css';";
            std::ofstream(nested) << originalSheet;
            launch(app,executable,workspace,{},{},PluginWindows::Isolated,themeFolder);
            wait(app,[&]{return IsWindowVisible(control(app,834));},"Missing relative wallpaper action");
            const auto editor=text(control(app,820));
            require(editor.find(L"sky photo.png")!=editor.npos && editor.find(workspace.wstring())==editor.npos,
                    "Editor lost the relative image or exposed an absolute path");
            answerPrompt(app,834,L"Use theme background",picture.c_str(),IDNO);
            require(text(control(app,700)).find(L"unchanged")!=std::wstring::npos &&
                    model.load().wallpaperAsset.empty(),"Declining a local wallpaper changed the saved theme");
            answerPrompt(app,834,L"Use theme background",L"Brightness 85%\nBlur 5 px\nSaturation 120%",IDYES);
            wait(app,[&]{return IsWindowEnabled(control(app,500)) &&
                text(control(app,700)).find(L"Image ready: sky photo.png")!=std::wstring::npos;},"Local wallpaper did not decode");
            save(app,model,[&](const Theme& t){return !t.wallpaperAsset.empty() && wide(t.quickCss)==editor &&
                t.framing.fit && t.framing.x==1 && t.framing.y==0;});
            const auto saved=model.load().wallpaperAsset;
            const wallpaper::Filters approved{{wallpaper::Effect::brightness,.85},{wallpaper::Effect::blur,5},
                {wallpaper::Effect::saturate,1.2}};
            require(saved==generator.importImage(picture,approved).assetPath && pluginBytes(model.imageInfo(saved).file)!=originalImage,
                    "Saved wallpaper did not match the approved effects");
            require(pluginBytes(nested)==originalSheet && pluginBytes(picture)==originalImage,
                    "A source stylesheet or image was modified");
            close(app);
            fs::remove(picture);
            launch(app,executable,workspace);
            wait(app,[&]{return IsWindowEnabled(control(app,500)) && IsWindowEnabled(control(app,401));},
                    "Saved background failed offline");
            click(app,105);
            require(!IsWindowVisible(control(app,834)) && text(control(app,820))==editor &&
                    model.imageInfo(saved).width==8 && model.load().framing.fit && model.load().framing.x==1 &&
                    model.load().framing.y==0,"Restart retained folder access or lost wallpaper placement");
            click(app,822);
            click(app,101);
            click(app,401);
            save(app,model,[](const Theme& t){return t.wallpaperAsset.empty() && t.quickCss.empty();});
            std::puts("PASS theme wallpaper filter order, blur approval and saved PNG hash");
            std::puts("PASS desktop relative theme image consent source preservation offline restart and clear");
        }
        {
            const std::string sheet=":root{--sky:#002244;--background-image:linear-gradient(115deg,var(--sky),#44aaff)}";
            click(app,105);
            const auto css=wide(sheet);
            send(control(app,820),EM_SETSEL,0,-1);
            send(control(app,820),EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(css.c_str()));
            wait(app,[&]{return IsWindowVisible(control(app,834)) && IsWindowEnabled(control(app,834));},
                "Quick CSS did not offer the resolved gradient");
            require(model.load().wallpaperAsset.empty(),"Typing CSS silently replaced a saved image");
            click(app,834);
            wait(app,[&]{return IsWindowEnabled(control(app,500)) &&
                text(control(app,700)).find(L"Gradient ready")!=std::wstring::npos;},"Gradient preview did not load");
            save(app,model,[&](const Theme& t){return t.quickCss==sheet && !t.wallpaperAsset.empty();});
            const auto asset=model.load().wallpaperAsset;
            const auto details=model.imageInfo(asset);
            const auto chosenGradient=model.load().wallpaperGradient;
            require(chosenGradient.find("#002244")!=std::string::npos && details.width && details.height &&
                static_cast<std::uint64_t>(details.width)*details.height<=5*1024*1024,"Gradient asset or metadata");
            close(app);
            launch(app,executable,workspace);
            click(app,101);
            wait(app,[&]{return IsWindowEnabled(control(app,500)) && IsWindowEnabled(control(app,401));},
                "Gradient did not load after restart");
            click(app,401);
            require(IsWindowEnabled(control(app,403)),"Cannot undo gradient removal");
            click(app,403);
            wait(app,[&]{return IsWindowEnabled(control(app,500)) && IsWindowEnabled(control(app,401)) &&
                !IsWindowEnabled(control(app,403));},"Gradient undo did not complete");
            save(app,model,[&](const Theme& t){return t.wallpaperAsset==asset && t.quickCss==sheet &&
                t.wallpaperGradient==chosenGradient;});
            click(app,401);
            click(app,105);
            click(app,822);
            save(app,model,[](const Theme& t){return t.wallpaperAsset.empty() && t.wallpaperGradient.empty() && t.quickCss.empty();});
            std::puts("PASS gradient background preview save restart removal undo and clear");
        }
        click(app, 101);
        require(IsWindowVisible(control(app, 400)) && !IsWindowVisible(control(app, 120)), "Background navigation should switch native controls");
        const auto bmp = workspace / L"native image fixture.bmp"; makeBmp(bmp);
        close(app);
        // The explicit CLI path invokes the same App::importImage callback as the
        // file picker/drop handler. This smoke does not synthesize Explorer drops.
        launch(app, executable, workspace, bmp);
        wait(app, [&] { return IsWindowEnabled(control(app, 500)) && text(control(app, 700)).find(L"Image ready:") != std::wstring::npos; }, "The startup image import did not finish decoding");
        save(app, model, [](const Theme& theme) { return !theme.wallpaperAsset.empty(); });
        const auto asset = model.load().wallpaperAsset;
        const auto info = model.imageInfo(asset);
        require(info.width == 8 && info.height == 4 && info.displayName == bmp.filename().wstring() && info.file.extension() == L".png", "The UI image import did not retain normalized PNG metadata");
        const auto malformed = workspace / L"malformed.png";
        { std::ofstream output(malformed, std::ios::binary); output << "not an image"; }
        close(app);
        launch(app, executable, workspace, malformed);
        wait(app, [&] { const auto value = text(control(app, 700)); return IsWindowEnabled(control(app, 500)) && value.find(L"damaged") != std::wstring::npos; }, "Malformed startup image import did not show a decode error");
        save(app, model, [&](const Theme& theme) { return theme.wallpaperAsset == asset; });
        require(model.imageInfo(asset).width == 8, "Failed image upload must preserve the last good asset");
        require(IsWindowVisible(control(app, 402)) && !IsWindowEnabled(control(app, 403)), "Paste or initial Undo state");
        click(app, 305);
        save(app, model, [](const Theme& t) { return t.framing.fit && t.framing.zoom == 1; });
        click(app, 304);
        send(control(app, 303), TBM_SETPOS, TRUE, 200);
        send(app.window, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, 0), reinterpret_cast<LPARAM>(control(app, 303)));
        const auto px = [&](int value) { return MulDiv(value, GetDpiForWindow(app.window), 96); };
        RECT clientBounds{};
        GetClientRect(app.window, &clientBounds);
        const int centerX = (clientBounds.right + px(198)) / 2;
        send(app.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(centerX, px(200)));
        send(app.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(centerX - px(50), px(220)));
        send(app.window, WM_LBUTTONUP, 0, MAKELPARAM(centerX - px(50), px(220)));
        save(app, model, [](const Theme& t) { return !t.framing.fit && t.framing.zoom == 2 && t.framing.x > 0.5 && t.framing.y < 0.5; });
        const auto crop = model.load().framing;
        click(app, 401);
        require(!IsWindowEnabled(control(app, 303)), "Zoom should be disabled without a background");
        require(IsWindowEnabled(control(app, 403)), "Background removal must be reversible");
        click(app, 403);
        wait(app, [&] { return IsWindowEnabled(control(app, 500)) && IsWindowEnabled(control(app, 401)) &&
            !IsWindowEnabled(control(app, 403)); }, "Undo did not restore the last background");
        save(app, model, [&](const Theme& t) { return t.wallpaperAsset == asset && t.framing.zoom == 2 && t.framing.x == crop.x && t.framing.y == crop.y; });
        require(send(control(app, 303), TBM_GETPOS) == 200, "Undo restores zoom");
        click(app, 306);
        save(app, model, [](const Theme& t) { return t.framing.centeredFill(); });
        click(app, 401);
        save(app, model, [](const Theme& theme) { return theme.wallpaperAsset.empty(); });

        click(app, 102);
        require(IsWindowVisible(control(app, 810)) && !IsWindowVisible(control(app, 500)), "Plugins navigation should show its native page");
        click(app, 103);
        wait(app, [&] { return IsWindowEnabled(control(app, 600)) != FALSE; }, "Client inventory did not finish");
        const bool missingClient=text(control(app,603)).empty();
        require(!IsWindowVisible(control(app,603)) && !IsWindowVisible(control(app,810)),
            "Client setup must hide paths and plugin controls");
        if (missingClient) {
            require(IsWindowVisible(control(app,608)) && IsWindowVisible(control(app,609)) &&
                text(control(app,609)).find(L"Switch to Phoenix")!=std::wstring::npos &&
                text(control(app,609)).find(L"Find again")!=std::wstring::npos &&
                !IsWindowVisible(control(app,605)) && !IsWindowVisible(control(app,607)),
                "Missing clients need setup instructions and no unusable launch actions");
        } else {
            require(IsWindowVisible(control(app,605)) && !IsWindowVisible(control(app,608)) &&
                !IsWindowVisible(control(app,609)) && text(control(app,605))==L"Connect Phoenix",
                "Installed clients should show Connect instead of the setup guide");
            require(IsWindowVisible(control(app,607)) && text(control(app,607))==L"Open Discord normally",
                "Client page should offer a normal launch without opening Advanced");
        }
        require(IsWindowVisible(control(app,600)) && text(control(app,600))==L"Find again",
            "The rescan button was missing");
        if (missingClient) {
            require(IsWindowVisible(control(app,601)) && !IsWindowVisible(control(app,602)) &&
                !IsWindowVisible(control(app,604)) && !IsWindowVisible(control(app,606)),
                "An empty inventory needs Browse directly on the setup card");
        } else {
            click(app, 606);
            require(IsWindowVisible(control(app,603)) && IsWindowVisible(control(app,602)) &&
                IsWindowVisible(control(app,601)), "Advanced should expose installation details");
        }
        wait(app, [&] { return IsWindowEnabled(control(app, 600)) != FALSE; }, "Bounded client inventory did not finish");
        click(app, 100);
        require(IsWindowVisible(control(app, 120)) && !IsWindowVisible(control(app, 603)), "Appearance navigation should restore the theme editor");
        click(app, 104);
        require(IsWindowVisible(control(app, 800)) && IsWindowVisible(control(app, 801)) && !IsWindowVisible(control(app, 603)), "Updates navigation should show native update controls");
        wait(app, [&] { return IsWindowEnabled(control(app, 801)) != FALSE; }, "Offline updater initialization did not finish");
        require(send(control(app, 800), BM_GETCHECK) == BST_UNCHECKED, "Disabled automatic-update preference should persist");
        noFalseReceipt(app);
        PROCESS_MEMORY_COUNTERS memory{}; memory.cb = sizeof(memory);
        require(GetProcessMemoryInfo(app.process, &memory, sizeof(memory)) != FALSE, "Owned process memory metrics are unavailable");
        verifyQuitWaitAndClose(app, executable);

        // A release archive has no checkout metadata. Its marker must also win
        // over this test install's enclosing developer checkout.
        std::puts("Checking theme and add-on imports");
        verifyThemeZip(executable, workspace, inputWorkspace);
        verifyLocalLibraries(executable,workspace);
        verifyThemeLibrary(executable, workspace, inputWorkspace);
        verifyPersonalColors(executable,workspace);
        verifyAddonImport(executable, workspace, inputWorkspace);
        verifyUserplugins(executable,workspace,inputWorkspace);
        verifyLocalCommands(executable,workspace);
        verifyPluginZip(executable, workspace, inputWorkspace);
        std::puts("Checking portable installation and restarts");
        const auto portableInstall = workspace / L"portable install";
        require(fs::create_directory(portableInstall), "The isolated portable install already exists");
        const auto portableExecutable = portableInstall / L"betterphoenix.exe";
        require(fs::copy_file(executable, portableExecutable), "The standalone desktop executable could not be copied");
        { std::ofstream marker(portableInstall / L"portable.flag", std::ios::binary); if (!(marker << "BetterPhoenix portable\n")) throw std::runtime_error("The portable marker could not be written"); }
        const auto portableData = portableInstall / L"data";
        require(!fs::exists(portableData), "The portable data folder must be created by the app itself");
        launch(app, portableExecutable);
        require(fs::is_directory(portableData), "Standalone first launch did not create its adjacent data folder");
        require(fs::canonical(portableData).parent_path() == fs::canonical(portableInstall), "Portable data escaped the owned physical install folder");
        Model portableModel(portableData);
        require(IsWindowVisible(control(app, 810)) && IsWindowEnabled(control(app, 811)), "Opening Plugins directly must populate the page");
        require(send(control(app, 810), LB_GETCOUNT) == 1, "The portable app must discover exactly one bundled plugin");
        require(text(control(app,701))==L"Overlays off","The isolated UI suite must not target live Discord windows");
        const auto bundled = portableData / L".local/bundled/oneko-js";
        require(fs::is_regular_file(bundled / L"assets/oneko.gif") && fs::is_regular_file(bundled / L"assets/oneko-original.js"),
                "Oneko assets must be installed on first launch");
        click(app, 811);
        require(text(control(app, 700)).find(L"Enabled Oneko") == 0, "Enable should start the packaged plugin");
        click(app, 811);
        require(text(control(app, 700)).find(L"Disabled Oneko") == 0, "Disable should stop the packaged plugin");
        require(workers(app, portableExecutable).empty() && !IsWindowVisible(control(app,819)),
                "A disabled plugin started a worker or offered panel focus");
        require(!IsWindowEnabled(control(app, 816)) && !IsWindowEnabled(control(app, 817)), "The bundled plugin cannot be removed");
        require(IsWindowVisible(control(app, 812)) && IsWindowVisible(control(app, 813)), "Add and search must be available");
        const auto filter = [&](const wchar_t* value) {
            send(control(app, 813), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(value));
        };
        fs::create_directories(portableData / L"plugins");
        require(fs::copy_file(inputWorkspace / L"WelcomeBack.plugin.js", portableData / L"plugins/WelcomeBack.plugin.js"),
                "Could not copy the standalone example");
        click(app, 100); click(app, 102);
        require(send(control(app, 810), LB_GETCOUNT) == 2, "Standalone script did not appear beside Oneko");
        filter(L"no matching plugin");
        require(send(control(app, 810), LB_GETCOUNT) == 0 && !IsWindowEnabled(control(app, 811)), "Empty search left actions enabled");
        filter(L"welcome");
        require(send(control(app, 810), LB_GETCOUNT) == 1 && text(control(app, 811)) == L"Enable", "Plugin search or default state");
        require(!IsWindowEnabled(control(app,828)), "Disabled plugin offered a log");
        const auto inspectLog = [&](const wchar_t* expected, const wchar_t* absent) {
            require(IsWindowEnabled(control(app,828)), "Log unavailable");
            click(app,828);
            const auto ready = [&] {
                return IsWindowVisible(control(app,829)) && IsWindowEnabled(control(app,833)) &&
                    text(control(app,829)).find(expected)!=std::wstring::npos;
            };
            wait(app,ready,"Missing plugin log message");
            require((GetWindowLongPtrW(control(app,829),GWL_STYLE)&ES_READONLY) &&
                !IsWindowVisible(control(app,810)) && text(control(app,829)).find(absent)==std::wstring::npos,
                "Log must be read-only and contain only this worker's messages");
            const auto before = text(control(app,829));
            click(app,833);
            wait(app,ready,"Could not refresh log");
            require(text(control(app,829))==before,"Refresh duplicated a log entry");
            click(app,830);
            require(!IsWindowVisible(control(app,829)) && text(control(app,829)).empty(),"Log leaked into the next view");
        };
        click(app, 811);
        wait(app, [&] { return text(control(app, 700)).find(L"Start 1") != std::wstring::npos; }, "First plugin notice");
        require(workers(app, portableExecutable).size() == 1 && IsWindowEnabled(control(app, 814)), "Expected a separate plugin worker");
        inspectLog(L"info: [WelcomeBack] Started 1",L"Started 2");
        click(app, 814);
        wait(app, [&] { return text(control(app, 700)).find(L"Start 2") != std::wstring::npos; }, "Plugin reload lost persistent settings");
        inspectLog(L"info: [WelcomeBack] Started 2",L"Started 1");
        auto script = workers(app, portableExecutable);
        require(script.size() == 1, "Reload leaked or lost the script worker");
        filter(L"oneko");
        click(app, 811);
        require(workers(app, portableExecutable).size() == 2, "Two plugins should have separate workers");
        require(TerminateProcess(script.front().get(), 9) != FALSE, "Could not simulate a fault in our test worker");
        wait(app, [&] { return text(control(app, 700)).find(L"was disabled") != std::wstring::npos; }, "Worker failure not reported");
        require(text(control(app, 811)) == L"Disable", "The sibling plugin was disabled");
        auto survivor = workers(app, portableExecutable);
        require(survivor.size() == 1, "The failed process must leave its sibling running");
        close(app);
        require(WaitForSingleObject(survivor.front().get(), 1000) == WAIT_OBJECT_0, "A plugin outlived the manager");
        launch(app, portableExecutable);
        require(workers(app, portableExecutable).size() == 1, "Only the healthy plugin should resume at restart");
        filter(L"oneko");
        click(app, 811);
        filter(L"welcome");
        require(text(control(app, 811)) == L"Enable", "Crashed plugin was enabled after restart");
        click(app, 811);
        wait(app, [&] { return text(control(app, 700)).find(L"Start 3") != std::wstring::npos; }, "Worker restart lost stored data");
        click(app, 811);
        require(workers(app, portableExecutable).empty(), "Disable did not retire the last worker");
        click(app, 811);
        click(app, 816);
        const auto installed = portableData / L"plugins/WelcomeBack.plugin.js";
        require(!fs::exists(installed) && workers(app, portableExecutable).empty(), "Remove must archive the installed script and stop its worker");
        require(IsWindowEnabled(control(app, 817)) && send(control(app, 810), LB_GETCOUNT) == 0, "Removed script remained in search results");
        { std::ofstream replacement(installed); replacement << "unrelated"; }
        click(app, 817);
        require(fs::file_size(installed) == 9 && IsWindowEnabled(control(app, 817)), "Undo overwrote a replacement file or lost the backup");
        fs::remove(installed);
        click(app, 817);
        require(fs::is_regular_file(installed) && !IsWindowEnabled(control(app, 817)) &&
                text(control(app, 811)) == L"Enable", "Undo must restore the script disabled");
        click(app, 811);
        wait(app, [&] { return text(control(app, 700)).find(L"Start 5") != std::wstring::npos; }, "Undo lost saved settings");
        click(app, 811);
        const auto reviewFolder=portableData/L"plugins/ReviewVersion";
        fs::create_directory(reviewFolder);
        std::ofstream(reviewFolder/L"plugin.json")
            <<R"({"id":"ReviewVersion","name":"Library check","runtime":"js","author":"Sample Author",)"
              R"("version":"1.3.0","capabilities":5,"entry":"index.js","dependencies":{"WelcomeBack":">=2.0.0"}})";
        std::ofstream(reviewFolder/L"index.js")<<"module.exports={start(){throw Error('should stay off')},stop(){}}";
        click(app,100);click(app,102);
        filter(L"ReviewVersion");
        click(app,880);
        const auto detail=control(app,881);
        wait(app,[&]{return IsWindowVisible(detail) && IsWindowVisible(control(app,830));},
            "Plugin details did not open");
        const auto detailsText=text(detail);
        require(detailsText.find(L"WelcomeBack >=2.0.0")!=detailsText.npos && detailsText.find(L"1.0.0 is installed")!=detailsText.npos &&
            detailsText.find(L"Sample Author")!=detailsText.npos && detailsText.find(L"1.3.0")!=detailsText.npos &&
            detailsText.find(L"index.js")!=detailsText.npos && detailsText.find(L"Draw plugin windows")!=detailsText.npos &&
            (GetWindowLongPtrW(detail,GWL_STYLE)&ES_READONLY) && !IsWindowVisible(control(app,833)) &&
            !IsWindowVisible(control(app,810)) && workers(app,portableExecutable).empty(),
            "Plugin details hid a dependency error or started a worker");
        require(PostMessageW(detail,WM_KEYDOWN,VK_ESCAPE,1)!=FALSE,"Could not close plugin details");
        wait(app,[&]{return IsWindowVisible(control(app,810)) && !GetDlgItem(app.window,881);},
            "Escape did not restore the plugin list");
        require(text(control(app,813))==L"ReviewVersion" && text(control(app,829)).empty(),"Stale text or lost search");
        click(app,811);
        require(text(control(app,700)).find(L"1.0.0 is installed")!=std::wstring::npos &&
            workers(app,portableExecutable).empty(),"Wrong version ran or failed silently");
        std::puts("PASS read-only plugin details linked version installed version access Escape preservation and no activation");
        // Unresolved async lookups may outlive a successful start. Check
        // both the accessible list row and the details pane, then let the
        // plugin cancel its own lookups without a restart or a rescan.
        {
            const auto waiting=portableData/L"plugins/ComponentWait.plugin.js";
            require(!fs::exists(waiting),"Use a fresh lookup fixture");
            std::ofstream(waiting)<<R"JS(/**
 * @name ComponentWait
 * @version 1.0.0
 * @description Pending module status
 * @author Test
 */
const api=new BdApi("ComponentWait");
module.exports={
    start(){
        this.abort=new AbortController();
        for(const key of ["firstMissing","secondMissing"])
            BdApi.Webpack.waitForModule(BdApi.Webpack.Filters.byKeys(key),{signal:this.abort.signal});
        api.Commands.register({
            id:"cancel",name:"cancel",description:"Cancel pending lookups",
            execute:()=>{ this.abort.abort(); return {content:"Cancelled"}; }
        });
    },
    stop(){api.Commands.unregisterAll();this.abort.abort();}
};
)JS";
            click(app,100);click(app,102);
            filter(L"ComponentWait");
            const auto list=control(app,810);
            const auto hasStatus=[&](std::wstring_view expected) {
                if (send(list,LB_GETCOUNT)!=1 || send(list,LB_GETCURSEL)!=0) return false;
                const auto length=send(list,LB_GETTEXTLEN,0);
                if (length<1 || length>4096) return false;
                std::wstring row(static_cast<size_t>(length)+1,L'\0');
                return send(list,LB_GETTEXT,0,reinterpret_cast<LPARAM>(row.data()))==length &&
                    row.find(expected)!=row.npos;
            };
            click(app,811);
            wait(app,[&]{return hasStatus(L"Waiting for components");},"Missing pending module status");
            click(app,880);
            const auto statusDetails=control(app,881);
            require(text(statusDetails).find(L"Pending lookups")!=std::wstring::npos &&
                text(statusDetails).find(L"Other features can still work")!=std::wstring::npos,
                "Missing component status explanation");
            require(PostMessageW(statusDetails,WM_KEYDOWN,VK_ESCAPE,1)!=FALSE,"Could not close status");
            wait(app,[&]{return IsWindowVisible(list) && !GetDlgItem(app.window,881);},"Status stayed open");
            // The disconnected worker deliberately pauses animation timers.
            // Cancel from its own command instead of waiting on a wall clock.
            wait(app,[&]{return IsWindowVisible(control(app,863));},"Missing cancel command");
            click(app,863);
            wait(app,[&]{return IsWindowVisible(control(app,872)) && IsWindowEnabled(control(app,872));},
                "Cancel command unavailable");
            click(app,872);
            wait(app,[&]{return text(control(app,870))==L"Cancelled";},"Command did not cancel");
            click(app,830);
            wait(app,[&]{return hasStatus(L"Running");},"Cancelled lookups still shown");
            require(text(control(app,813))==L"ComponentWait" && workers(app,portableExecutable).size()==1,
                "Lost the search or active worker");
            click(app,811);
            wait(app,[&]{return workers(app,portableExecutable).empty();},"Component worker did not exit");
            require(fs::remove(waiting),"Could not retire lookup fixture");
            std::puts("PASS pending module status, accessible details, cancellation, list selection and disable");
        }
        // A dependency prompt belongs to this disposable manager. Never
        // send input to a dialog found by title alone.
        const auto folder = portableData / L"plugins/linked-example";
        fs::create_directory(folder);
        std::ofstream(folder / L"plugin.json") <<
            R"({"id":"linked-example","name":"Linked example","runtime":"js","entry":"index.js","dependencies":["WelcomeBack"]})";
        std::ofstream(folder / L"index.js") <<
            "module.exports={start(){if(!BdApi.Plugins.isEnabled('WelcomeBack')) throw Error('missing')},stop(){}};";
        click(app, 100); click(app, 102);
        filter(L"linked-example");
        const auto respond = [&](const wchar_t* title, const wchar_t* peer, int answer) {
            answerPrompt(app,811,title,peer,answer);
        };
        respond(L"Enable linked plugins?", L"WelcomeBack", IDNO);
        require(workers(app, portableExecutable).empty() && text(control(app,811)) == L"Enable",
                "Cancelling the dependency prompt started a plugin");
        respond(L"Enable linked plugins?", L"WelcomeBack", IDYES);
        wait(app, [&] { return text(control(app,811)) == L"Disable" && workers(app, portableExecutable).size() == 2; },
            "Approved dependency and its consumer did not start");
        filter(L"welcome");
        respond(L"Disable linked plugins?", L"linked-example", IDYES);
        wait(app, [&] { return text(control(app,811)) == L"Enable" && workers(app, portableExecutable).empty(); },
            "Dependent worker survived linked shutdown");
        click(app, 100);
        wait(app, [&] { return IsWindowEnabled(control(app, 801)) != FALSE; }, "Standalone update settings did not initialize offline");
        require(send(control(app, 800), BM_GETCHECK) == BST_CHECKED, "The session-only offline flag must preserve the default automatic-update preference");
        click(app, 132);
        const std::wstring portableName = L"Portable smoke — saved locally";
        send(control(app, 120), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(portableName.c_str()));
        save(app, portableModel, [&](const Theme& theme) { return theme.name == portableName && theme.colors == preset(2).colors; });
        require(fs::is_regular_file(portableData / L".local" / L"theme.json"), "Portable Save did not publish data/.local/theme.json");
        close(app);
        launch(app, portableExecutable);
        click(app, 100);
        require(text(control(app, 120)) == portableName, "Standalone restart did not retain the saved portable theme name");
        require(portableModel.load().colors == preset(2).colors, "Standalone restart did not retain the saved portable palette");
        noFalseReceipt(app);
        close(app);

        launch(app, portableExecutable, {}, {}, inputWorkspace / L"original player" / L"index.tsx");
        filter(L"SpotifyControls");
        const auto imported = portableData / L"plugins/vc-SpotifyControls.vencord.js";
        require(fs::is_regular_file(imported) && send(control(app,810), LB_GETCOUNT) == 1,
                "The portable app did not install the original TSX entry");
        require(workers(app,portableExecutable).empty() && text(control(app,811)) == L"Enable",
                "Imported source ran before Enable");
        require(!IsWindowVisible(control(app,825)), "Disabled plugin exposed the music picker");
        click(app,811);
        require(text(control(app,811)) == L"Disable" && workers(app,portableExecutable).size() == 1,
                "Imported source did not start in a worker");
        require(IsWindowVisible(control(app,825)) && send(control(app,825), CB_GETCURSEL) == 0 &&
                text(control(app,825)).starts_with(L"Spotify (automatic)"), "Default music source is missing");
        const auto openSettings = [&] {
            require(IsWindowEnabled(control(app,818)), "No settings for an enabled plugin with declarations");
            click(app,818);
            wait(app, [&] { return text(control(app,700)).empty() &&
                IsWindowVisible(control(app,840)) && IsWindowEnabled(control(app,840)); },
                "The worker did not return settings");
        };
        const auto changeOption = [&](int id) {
            click(app,id);
            wait(app, [&] { return text(control(app,700)) != L"Saving..." && IsWindowEnabled(control(app,830)); },
                "The worker did not acknowledge the change");
        };
        openSettings();
        require(!IsWindowVisible(control(app,825)), "App source selection overlapped the plugin settings");
        require(text(control(app,840)) == L"Off" && text(control(app,841)) == L"Off" && text(control(app,842)) == L"On",
                "The plugin's three original defaults were lost");
        changeOption(842);
        require(text(control(app,842)) == L"Off", "Changing the third setting failed");
        click(app,830);
        click(app,814);
        openSettings();
        require(text(control(app,842)) == L"Off", "Reload forgot the third setting");
        click(app,830);
        require(text(control(app,811)) == L"Disable" && workers(app,portableExecutable).size() == 1,
                "Imported source failed to reload");
        close(app);
        launch(app,portableExecutable);
        filter(L"SpotifyControls");
        require(text(control(app,811)) == L"Disable" && workers(app,portableExecutable).size() == 1,
                "Enabled source did not survive a portable restart");
        openSettings();
        require(text(control(app,842)) == L"Off", "Restart forgot the third setting");
        click(app,830);
        click(app,816);
        require(!fs::exists(imported) && workers(app,portableExecutable).empty(),
                "Imported source failed to stop and archive");
        click(app,817);
        require(fs::is_regular_file(imported) && text(control(app,811)) == L"Enable" && workers(app,portableExecutable).empty(),
                "Restored source should remain disabled");
        close(app);

        const auto packageFolder=workspace/L"Folder UI";
        fs::create_directories(packageFolder/L"lib");
        std::ofstream(packageFolder/L"plugin.json") << R"({"id":"folder-ui","name":"Folder UI","api":1,"runtime":"js","entry":"lib/main.cjs","capabilities":4})";
        std::ofstream(packageFolder/L"message.json") << R"({"text":"Folder loaded"})";
        std::ofstream(packageFolder/L"lib/main.cjs") << "const message=require('../message.json').text;"
            "module.exports={start(){BdApi.UI.showToast(message)},stop(){}};";
        launch(app,portableExecutable,{}, {},packageFolder);
        filter(L"Folder UI");
        const auto folderCopy=portableData/L"plugins/Folder UI";
        require(fs::is_regular_file(folderCopy/L"lib/main.cjs") && workers(app,portableExecutable).empty() &&
                text(control(app,811))==L"Enable" && IsWindowEnabled(control(app,816)), "Folder did not install disabled");
        std::ofstream(packageFolder/L"message.json") << "{}";
        {
            // Its worker publishes the toast before signalling readiness.
            // Force the status tick to land between startup and commit.
            auto db=lockPluginSettings(portableData);
            send(control(app,811),BM_CLICK);
            send(app.window,WM_TIMER,1);
            require(text(control(app,811))==L"Saving..." &&
                text(control(app,700)).find(L"Folder loaded")==std::wstring::npos,
                "Startup feedback replaced the pending save");
            unlockPluginSettings(db.get());
        }
        wait(app,[&]{return text(control(app,700)).find(L"Folder loaded")!=std::wstring::npos;},
             "The original module did not run from its installed copy");
        std::puts("PASS startup toast survives a status tick during a pending plugin save");
        require(workers(app,portableExecutable).size()==1, "Folder did not start in its own worker");
        std::ofstream(folderCopy/L".my-edits") << "saved";
        click(app,816);
        require(!fs::exists(folderCopy) && workers(app,portableExecutable).empty(), "Folder removal leaked its worker");
        click(app,817);
        require(fs::is_regular_file(folderCopy/L"message.json") && fs::file_size(folderCopy/L".my-edits")==5 &&
                text(control(app,811))==L"Enable" &&
                workers(app,portableExecutable).empty(), "Restored folder lost files or started automatically");
        close(app);

        // A second, unrelated source tree makes hardcoded player options fail.
        // Its own checks and onChange control the available settings.
        std::puts("Checking plugin settings and worker lifecycle");
        const auto probe = workspace / L"settings probe" / L"index.ts";
        fs::create_directories(probe.parent_path());
        {
            std::ofstream out(probe);
            out << R"TS(import { useEffect } from "react";
import { Logger } from "@utils/Logger";
import definePlugin, { OptionType } from "@utils/types";
import { definePluginSettings } from "@api/Settings";
const settings = definePluginSettings({
    active: { type: OptionType.BOOLEAN, description: "Enable editing", default: false,
        onChange(value) { settings.store.unlocked = value; } },
    greeting: { type: OptionType.STRING, description: "Greeting", default: "Hello" },
    scale: { type: OptionType.NUMBER, description: "Scale", default: 2, min: 1, max: 5 },
    mode: { type: OptionType.SELECT, description: "Mode", options: [
        { label: "One", value: 1 }, { label: "Two", value: 2, default: true }] },
    secret: { type: OptionType.BOOLEAN, description: "Hidden", hidden: true },
    headline: { type: OptionType.STRING, description: "Summary", disabled: true, default: "Original" }
}, {
    greeting: { disabled() { return !this.store.unlocked; },
        isValid(value) { return value.length >= 4 || "At least four letters"; } }
}).withPrivateSettings<{ unlocked: boolean }>();
export default definePlugin({ name: "SettingsProbe", description: "Shared API test", settings,
    start() {
        const logger = new Logger("Probe");
        logger.info("Ready");
        logger.errorCustomFmt(...Logger.makeTitle("white", "Sample"), "details");
    },
    patches: [{
        find: "#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
        replacement: { match: /(AccountPanel),\{/, replace: "$self.Summary,{Wrapped:$1," }
    }],
    PanelWrapper() { throw Error("An undeclared method must never be rendered"); },
    Summary({ Wrapped }) {
        if (typeof Wrapped !== "function") throw Error("Missing declared component prop");
        const { greeting, mode, scale } = settings.use(["greeting", "mode", "scale"]);
        useEffect(() => { settings.store.headline = greeting + " " + mode + " " + scale; }, [greeting, mode, scale]);
        return null;
    }
});
)TS";
            require(out.good(), "Could not write the isolated settings test source");
        }
        launch(app, portableExecutable, {}, {}, probe);
        filter(L"SettingsProbe");
        require(send(control(app,810), LB_GETCOUNT)==1 && text(control(app,811))==L"Enable" &&
            workers(app,portableExecutable).empty() && !IsWindowEnabled(control(app,818)),
            "A new plugin must begin disabled and respect the no-plugin-windows flag");
        click(app,811);
        reopenProfile(app, portableExecutable, portableExecutable.parent_path() / L"data", false);
        std::puts("PASS desktop close and reopen retains one worker");
        inspectLog(L"error: [Vencord] Probe: Sample details",L"WelcomeBack");
        std::cout << "PASS desktop plugin log refresh isolation reload and Vencord formatting\n";
        openSettings();
        require(!IsWindowEnabled(control(app,844)) && text(control(app,844)) == L"Hello",
                "The plugin disabled check did not run");
        changeOption(840);
        require(IsWindowEnabled(control(app,844)), "onChange did not unlock the dependent field");
        send(control(app,844), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"no"));
        changeOption(841);
        require(text(control(app,700)) == L"At least four letters", "Custom validation was ignored");
        send(control(app,844), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"Hello \"World\""));
        changeOption(841);
        send(control(app,845), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"99"));
        changeOption(842);
        require(text(control(app,700)) == L"Choose a valid value.", "Numeric bounds were ignored");
        send(control(app,845), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"3.5"));
        changeOption(842);
        click(app,832);
        require(send(control(app,846), CB_GETCURSEL) == 1 && !IsWindowVisible(control(app,842)),
                "Select default or hidden option mismatch");
        send(control(app,846), CB_SETCURSEL, 0);
        changeOption(840);
        require(text(control(app,844)) == L"Hello \"World\" 1 3.5", "settings.use did not update the component");
        click(app,830);
        click(app,814);
        openSettings();
        require(IsWindowEnabled(control(app,844)) && text(control(app,840)) == L"On",
                "Private state did not survive reload");
        click(app,832);
        require(text(control(app,844)) == L"Hello \"World\" 1 3.5" && !IsWindowEnabled(control(app,844)),
                "The plugin did not receive the stored text, select and number before startup");
        close(app);

        // Windows can briefly report a nonempty directory while deletion of
        // its last child is pending. Preserve other errors and the path guard.
        for (unsigned attempt=0;;++attempt) {
            const auto physical = fs::canonical(workspace);
            if (physical != workspace || physical.parent_path() != parent)
                throw std::runtime_error("Owned-app cleanup left the isolated workspace");
            std::error_code error;
            // Content-addressed PNG metadata can exceed MAX_PATH even when
            // the test root fits. Extend only the verified absolute path.
            fs::remove_all(bp::extendedFilePath(physical),error);
            if (!error) break;
            if (error != std::errc::directory_not_empty || attempt == 10)
                throw fs::filesystem_error("Owned-app cleanup",physical,error);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::cout << "Native desktop UI: PASS (" << checks << " checks; startup " << startupMs << " ms; working set " << memory.WorkingSetSize / 1024 << " KiB; CLI import callback; standalone portable save/restart).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Native desktop UI failed: " << error.what() << "\n"; return 1;
    }
}
