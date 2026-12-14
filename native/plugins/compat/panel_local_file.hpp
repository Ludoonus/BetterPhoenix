// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <objbase.h>
#include <filesystem>
#include <memory>
#include <cstdint>
#include <string_view>
#include <string>
#include <vector>

namespace bp::compat::panel::local_file {
inline constexpr size_t maxBytes = 4u * 1024 * 1024;

struct Selection {
    std::wstring name;
    std::vector<uint8_t> bytes;
    int64_t modified{};
};

// Paths passed here come only from the Windows dialog. Reject streams,
// devices and linked files. The worker receives a name and a byte snapshot.
inline bool local(const std::filesystem::path& path) {
    const auto& name=path.native();
    if (name.size()<4 || name[1]!=L':' || name[2]!=L'\\' || name.find(L':',2)!=name.npos ||
        !path.has_filename()) return false;
    const auto drive=GetDriveTypeW(path.root_path().c_str());
    return drive==DRIVE_FIXED || drive==DRIVE_REMOVABLE || drive==DRIVE_RAMDISK;
}

struct Handle {
    HANDLE value;
    explicit Handle(HANDLE h) : value(h) {}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle() { if (value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
};

inline bool read(const std::filesystem::path& path, size_t& remaining, Selection& file) {
    if (!local(path)) return false;
    Handle handle(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if (handle.value==INVALID_HANDLE_VALUE || GetFileType(handle.value)!=FILE_TYPE_DISK ||
        !GetFileInformationByHandle(handle.value,&info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh || info.nFileSizeLow>remaining) return false;
    file.name=path.filename().wstring();
    const auto stamp=(ULONGLONG(info.ftLastWriteTime.dwHighDateTime)<<32) | info.ftLastWriteTime.dwLowDateTime;
    file.modified=static_cast<int64_t>(stamp/10000)-11644473600000LL;
    file.bytes.resize(info.nFileSizeLow);
    DWORD got{};
    if (info.nFileSizeLow && (!ReadFile(handle.value,file.bytes.data(),info.nFileSizeLow,&got,nullptr) ||
        got!=info.nFileSizeLow)) return false;
    remaining-=info.nFileSizeLow;
    return true;
}

// The plugin can suggest only a plain JSON basename. The user controls
// the destination and Windows asks before replacing an existing file.
inline std::wstring suggestion(std::wstring name) {
    constexpr std::wstring_view allowed=L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    const auto stem=std::wstring_view(name).substr(0,name.find(L'.'));
    if (stem.empty() || stem.size()>96 || name.size()!=stem.size()+5 ||
        !name.ends_with(L".json") || stem.find_first_not_of(allowed)!=stem.npos) return L"export.json";
    std::wstring base(stem);
    for (auto& c:base) if (c>=L'a' && c<=L'z') c=static_cast<wchar_t>(c-L'a'+L'A');
    if (base==L"CON" || base==L"NUL" || base==L"AUX" || base==L"PRN" ||
        (base.size()==4 && (base.starts_with(L"COM") || base.starts_with(L"LPT")) &&
            base[3]>=L'0' && base[3]<=L'9')) return L"export.json";
    return name;
}

inline bool write(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    if (!local(path) || _wcsicmp(path.extension().c_str(),L".json") || bytes.empty() ||
        bytes.size()>maxBytes) return false;
    const auto attr=GetFileAttributesW(path.c_str());
    if (attr!=INVALID_FILE_ATTRIBUTES && (attr & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    GUID id{};
    wchar_t token[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,token,40)) return false;
    const auto temp=path.parent_path()/(std::wstring(L".betterphoenix-")+token+L".tmp");
    bool complete{};
    {
        Handle stage(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if (stage.value==INVALID_HANDLE_VALUE) return false;
        DWORD wrote{};
        complete=WriteFile(stage.value,bytes.data(),static_cast<DWORD>(bytes.size()),&wrote,nullptr) &&
            wrote==bytes.size() && FlushFileBuffers(stage.value);
    }
    const DWORD replace=attr==INVALID_FILE_ATTRIBUTES ? 0 : MOVEFILE_REPLACE_EXISTING;
    if (complete && MoveFileExW(temp.c_str(),path.c_str(),replace|MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}
} // namespace bp::compat::panel::local_file
