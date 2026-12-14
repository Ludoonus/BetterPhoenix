// SPDX-License-Identifier: Apache-2.0
// Records counters for a disposable manager, a BetterPhoenix worker or a native client.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include "video_counters.hpp"
#include <chrono>
#include <memory>
#include <string_view>
#include <thread>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#pragma comment(lib, "psapi.lib")
namespace fs = std::filesystem;
struct Sample {
    ULONGLONG timeMs{}, cpu{}, writeBytes{};
    SIZE_T privateBytes{}, workingSet{};
    DWORD handles{};
    ULONGLONG readBytes{},writeOps{},cycles{};
    DWORD gdi{},user{};
};
static ULONGLONG ticks(FILETIME file) {
    return (static_cast<ULONGLONG>(file.dwHighDateTime) << 32) | file.dwLowDateTime;
}
static Sample sample(HANDLE process) {
    FILETIME created{}, ended{}, kernel{}, user{};
    PROCESS_MEMORY_COUNTERS_EX memory{};
    DWORD handles{};
    ULONGLONG cycles{};
    IO_COUNTERS io{};
    if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT ||
        !GetProcessTimes(process, &created, &ended, &kernel, &user) ||
        !QueryProcessCycleTime(process,&cycles) || !GetProcessHandleCount(process, &handles) || !GetProcessIoCounters(process, &io) ||
        !GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
        throw std::runtime_error("The process exited or its counters are unavailable.");
    return {GetTickCount64(), ticks(kernel) + ticks(user), io.WriteTransferCount,
            memory.PrivateUsage, memory.WorkingSetSize, handles,io.ReadTransferCount,io.WriteOperationCount,cycles,
        GetGuiResources(process,GR_GDIOBJECTS),GetGuiResources(process,GR_USEROBJECTS)};
}
static void measure(HANDLE process, DWORD warm, DWORD seconds) {
    Sleep(warm * 1000);
    auto first = sample(process);
    std::puts("elapsedMs,cpu100ns,privateBytes,workingSetBytes,handles,writeBytes");
    for (DWORD i = 0; i <= seconds; ++i) {
        if (i) Sleep(1000);
        const auto current = sample(process);
        std::printf("%llu,%llu,%zu,%zu,%lu,%llu\n", current.timeMs - first.timeMs, current.cpu - first.cpu,
            current.privateBytes, current.workingSet, current.handles, current.writeBytes - first.writeBytes);
        std::fflush(stdout);
    }
}

static HANDLE openVerified(DWORD pid,bool manager) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!process) throw std::runtime_error("Cannot open the requested process for counters.");
    try {
        wchar_t image[4096]{};
        DWORD size = static_cast<DWORD>(std::size(image));
        if (!QueryFullProcessImageNameW(process, 0, image, &size)) throw std::runtime_error("Cannot verify the process.");
        const fs::path path(image);
        const auto name = path.filename().wstring();
        if (manager) {
            if (name != L"betterphoenix.exe") throw std::runtime_error("Select a running BetterPhoenix manager or worker.");
        } else if ((name != L"Discord.exe" && name != L"DiscordCanary.exe" && name != L"DiscordPTB.exe") ||
            path.parent_path().filename().wstring().find(L"phoenix-") != 0)
            throw std::runtime_error("Select a running native Discord Phoenix process.");
        return process;
    } catch (...) {
        CloseHandle(process);
        throw;
    }
}

// Hold verified process handles across warm-up and all samples. A process
// that exits invalidates the capture even if Windows reuses its PID.
struct Target {
    DWORD pid;
    const char* role;
    HANDLE process;
    Sample first{},current{};
    Target(DWORD id,const char* label,bool manager):pid(id),role(label),process(openVerified(id,manager)) {}
    Target(const Target&)=delete;
    Target& operator=(const Target&)=delete;
    ~Target(){ CloseHandle(process); }
};

static DWORD decimal(const wchar_t* text) {
    if (!text || !*text) throw std::runtime_error("Expected a nonnegative integer.");
    DWORD result=0;
    while (*text) {
        const auto c=*text++;
        if (c<L'0' || c>L'9' || result>(MAXDWORD-DWORD(c-L'0'))/10)
            throw std::runtime_error("Invalid decimal argument.");
        result=result*10+DWORD(c-L'0');
    }
    return result;
}

static int measureGroup(int argc,wchar_t** argv) {
    if (argc<6 || argc>68 || argc%2!=0)
        throw std::runtime_error("Usage: manager-idle.exe --group warmup seconds [--client PID] [--manager PID] [--worker PID ...]");
    const auto warm=decimal(argv[2]),seconds=decimal(argv[3]);
    if (warm>600 || !seconds || seconds>3600) throw std::runtime_error("Invalid sample duration.");
    std::vector<std::unique_ptr<Target>> targets;
    bool client=false, manager=false;
    for (int n=4;n<argc;n+=2) {
        const auto pid=decimal(argv[n+1]);
        const std::wstring_view option(argv[n]);
        const char* role=nullptr;
        if (option==L"--client" && !client) { client=true; role="client"; }
        else if (option==L"--manager" && !manager) { manager=true; role="manager"; }
        else if (option==L"--worker") role="worker";
        if (!role || !pid) throw std::runtime_error("Invalid group role or PID.");
        for (const auto& item:targets) if (item->pid==pid) throw std::runtime_error("Duplicate process in sample group.");
        targets.push_back(std::make_unique<Target>(pid,role,option!=L"--client"));
    }
    bp::metrics::VideoCounters gpu;
    gpu.collect();
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now()+std::chrono::seconds(warm);
    std::puts("index,elapsedUs,spanUs,role,pid,cpu100ns,privateBytes,workingSetBytes,handles,readBytes,writeBytes,writeOps,cycles,gdiObjects,userObjects,gpuDedicatedBytes,gpuSharedBytes");
    for (DWORD i=0;i<=seconds;++i) {
        std::this_thread::sleep_until(start+std::chrono::seconds(i));
        const auto before=Clock::now();
        for (auto& item:targets) {
            item->current=sample(item->process);
            if (!i) item->first=item->current;
        }
        gpu.collect();
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(before-start).count();
        const auto span=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-before).count();
        for (const auto& item:targets) {
            const auto& a=item->first;
            const auto& b=item->current;
            const auto video=gpu.read(item->pid);
            std::printf("%lu,%lld,%lld,%s,%lu,%llu,%zu,%zu,%lu,%llu,%llu,%llu,%llu,%lu,%lu,%lld,%lld\n",
                i,elapsed,span,item->role,item->pid,b.cpu-a.cpu,b.privateBytes,b.workingSet,b.handles,
                b.readBytes-a.readBytes,b.writeBytes-a.writeBytes,b.writeOps-a.writeOps,b.cycles-a.cycles,
                b.gdi,b.user,video.dedicated,video.shared);
        }
        std::fflush(stdout);
    }
    return 0;
}

static void measureRunning(DWORD pid, DWORD warm, DWORD seconds, bool manager) {
    if (!pid || warm > 600 || !seconds || seconds > 1800) throw std::runtime_error("Invalid PID or interval.");
    HANDLE process=openVerified(pid,manager);
    try {
        measure(process, warm, seconds);
    } catch (...) {
        CloseHandle(process);
        throw;
    }
    CloseHandle(process);
}

int wmain(int argc, wchar_t** argv) {
    HANDLE owned = nullptr;
    try {
        if (argc>1 && std::wstring_view(argv[1])==L"--group") return measureGroup(argc,argv);
        if (argc != 5) throw std::runtime_error("Usage: manager-idle.exe (betterphoenix.exe scratch-parent | --client PID | --manager PID) settle-seconds sample-seconds");
        const bool manager = std::wstring(argv[1]) == L"--manager";
        if (manager || std::wstring(argv[1]) == L"--client") {
            measureRunning(std::stoul(argv[2]), std::stoul(argv[3]), std::stoul(argv[4]), manager);
            return 0;
        }
        const auto exe = fs::canonical(argv[1]), parent = fs::canonical(argv[2]);
        const auto warm = std::stoul(argv[3]), seconds = std::stoul(argv[4]);
        if (exe.filename() != L"betterphoenix.exe" || !fs::is_regular_file(exe) ||
            !fs::is_directory(parent) || warm > 600 || !seconds || seconds > 1800)
            throw std::runtime_error("Invalid manager, parent or measurement interval.");
        const auto root = parent / (L"bp-idle-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        if (!fs::create_directory(root)) throw std::runtime_error("Scratch workspace already exists.");
        auto command = L"\"" + exe.wstring() + L"\" --no-update-check --workspace \"" + root.wstring() +
            L"\" --quit-after-ms " + std::to_wstring((warm + seconds + 1) * 1000);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_SHOWNOACTIVATE;
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &startup, &child))
            throw std::runtime_error("Cannot start the owned manager.");
        CloseHandle(child.hThread);
        owned = child.hProcess;
        if (WaitForInputIdle(owned, 5000) != 0) throw std::runtime_error("Manager did not become ready.");
        measure(owned, warm, seconds);
        DWORD code = 1;
        if (WaitForSingleObject(owned, 7000) != WAIT_OBJECT_0 || !GetExitCodeProcess(owned, &code) || code)
            throw std::runtime_error("Manager did not exit cleanly.");
        CloseHandle(owned);
        owned = nullptr;
        if (fs::canonical(root) != root || root.parent_path() != parent || root.filename().wstring().find(L"bp-idle-") != 0)
            throw std::runtime_error("Scratch workspace changed.");
        fs::remove_all(root);
        return 0;
    } catch (const std::exception& error) {
        if (owned) CloseHandle(owned);
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
