// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <windows.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

// A manager owns these values only for the lifetime of its window. The
// native theme reader gets colors, never paths or plugin-provided CSS.
// Keep this header C++17 compatible with the native theme library.
namespace bp::live_palette {
inline constexpr wchar_t windowClass[]=L"BetterPhoenix.Desktop";
inline std::wstring profileKey(const std::filesystem::path& physical) {
    unsigned long long hash=14695981039346656037ull;
    for (const auto c:physical.native()) hash=(hash^c)*1099511628211ull;
    return L"BetterPhoenix.Profile."+std::to_wstring(hash);
}

// An empty slot is zero. Active slots are packed as 0x01RRGGBB, including black.
using Colors=std::array<std::uint32_t,8>;
inline constexpr std::uint32_t present=0x01000000;
inline constexpr const wchar_t* names[]={
    L"BetterPhoenix.Color.Rail",L"BetterPhoenix.Color.Sidebar",L"BetterPhoenix.Color.Chat",
    L"BetterPhoenix.Color.Card",L"BetterPhoenix.Color.Accent",L"BetterPhoenix.Color.Border",
    L"BetterPhoenix.Color.Text",L"BetterPhoenix.Color.Muted"
};
inline constexpr wchar_t epoch[]=L"BetterPhoenix.Colors.v1";
inline bool valid(ULONG_PTR value) { return !value || (value>>24)==1; }
inline ULONG_PTR read(HWND owner,const wchar_t* key) {
    return reinterpret_cast<ULONG_PTR>(GetPropW(owner,key));
}
inline void clear(HWND owner) {
    RemovePropW(owner,epoch);
    for (auto* name:names) RemovePropW(owner,name);
}
inline bool publish(HWND owner,const Colors& values) {
    if (!owner || GetWindowThreadProcessId(owner,nullptr)!=GetCurrentThreadId()) return false;
    for (auto value:values) if (!valid(value)) return false;
    // Publish an even revision only after every slot has been updated.
    // Never reuse a revision after clearing a partial write. A reader
    // might have missed the empty interval while it was asleep.
    static volatile LONG serial{};
    const auto next=((static_cast<ULONG_PTR>(InterlockedIncrement(&serial))&0x1fffffffu)+1)*2;
    if (!SetPropW(owner,epoch,reinterpret_cast<HANDLE>(next-1))) return false;
    for (size_t i=0;i<values.size();++i) {
        if (!values[i]) RemovePropW(owner,names[i]);
        else if (!SetPropW(owner,names[i],reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(values[i])))) {
            clear(owner);
            return false;
        }
    }
    if (SetPropW(owner,epoch,reinterpret_cast<HANDLE>(next))) return true;
    clear(owner);
    return false;
}

// Derive the same workspace key as Session even when a launch path uses
// a different case or a directory junction. No portable root, no layer.
inline std::wstring keyForHome(const std::filesystem::path& home) {
    const auto path=home.lexically_normal();
    if (path.filename()!=L"native" || path.parent_path().filename()!=L".local") return {};
    const auto root=path.parent_path().parent_path();
    if (!root.is_absolute()) return {};
    const auto h=CreateFileW(root.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if (h==INVALID_HANDLE_VALUE) return {};
    std::wstring resolved(32768,L'\0');
    const auto n=GetFinalPathNameByHandleW(h,resolved.data(),static_cast<DWORD>(resolved.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    CloseHandle(h);
    if (!n || n>=resolved.size()) return {};
    resolved.resize(n);
    if (resolved.rfind(L"\\\\?\\UNC\\",0)==0) resolved=L"\\\\"+resolved.substr(8);
    else if (resolved.rfind(L"\\\\?\\",0)==0) resolved.erase(0,4);
    return profileKey(std::filesystem::path(resolved).lexically_normal());
}

// A signal contains no input data. The renderer always reads validated
// properties and its own config. An older manager or a second reader
// can continue to use the same periodic fallback.
inline std::wstring signalName(const std::wstring& key) {
    return L"Local\\"+key+L".ThemeChanged.v1";
}
inline bool notify(const std::wstring& key) {
    if (key.empty()) return false;
    const auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,signalName(key).c_str());
    if (!event) return false;
    const bool sent=SetEvent(event)!=FALSE;
    CloseHandle(event);
    return sent;
}

class Reader {
    HANDLE signal_{};
    std::wstring key_;
    HWND owner_{};
    ULONGLONG searchAt_{};
    ULONG_PTR seen_{};
    Colors cached_{};
    bool matches(HWND w) const { return w && read(w,key_.c_str())==1; }
public:
    explicit Reader(const std::filesystem::path& home) : key_(keyForHome(home)) {
        if (key_.empty()) return;
        const auto event=CreateEventW(nullptr,FALSE,FALSE,signalName(key_).c_str());
        if (event && GetLastError()==ERROR_ALREADY_EXISTS) CloseHandle(event);
        else signal_=event;
    }
    Reader(const Reader&)=delete;
    Reader& operator=(const Reader&)=delete;
    ~Reader() { if (signal_) CloseHandle(signal_); }
    bool waitForChange(DWORD ms) {
        const auto status=signal_ ? WaitForSingleObject(signal_,ms) : WAIT_FAILED;
        if (status==WAIT_FAILED) Sleep(ms);
        if (status!=WAIT_OBJECT_0) return false;
        searchAt_=0; // A newly started manager may have replaced the previous window.
        return true;
    }
    Colors sample() {
        if (key_.empty()) return {};
        if (!matches(owner_)) {
            owner_=nullptr;
            seen_=0;
            cached_={};
            const auto now=GetTickCount64();
            if (now<searchAt_) return {};
            searchAt_=now+1000;
            HWND w=nullptr;
            for (int i=0;i<64 && (w=FindWindowExW(nullptr,w,windowClass,nullptr));++i) {
                if (matches(w)) { owner_=w; break; }
            }
            if (!owner_) return {};
        }
        const auto stamp=read(owner_,epoch);
        if (!stamp) { seen_=0; cached_={}; return {}; }
        if (stamp==seen_ || (stamp&1)) return cached_;
        Colors values{};
        for (size_t i=0;i<values.size();++i) {
            const auto value=read(owner_,names[i]);
            if (!valid(value)) { seen_=0; cached_={}; return {}; }
            values[i]=static_cast<std::uint32_t>(value);
        }
        if (read(owner_,epoch)==stamp && matches(owner_)) {
            seen_=stamp;
            cached_=values;
        }
        return cached_;
    }
};
} // namespace bp::live_palette
