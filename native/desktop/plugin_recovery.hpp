// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <filesystem>
#include <string_view>

namespace bp::desktop {

// Owned by the manager after it acquires the per-profile session lock.
// Closing a handle is not proof of a clean startup. A crash, process
// termination or exception before the window is ready leaves a strike.
class PluginRecovery {
public:
    enum class Reason { none, requested, interrupted, storage };
    static constexpr wchar_t marker[]=L"plugin-startup.bph";
private:
    static constexpr std::string_view signature="BetterPhoenix/Startup/";
    HANDLE file_=INVALID_HANDLE_VALUE;
    Reason reason_{Reason::none};
    ULONGLONG readyAt_{};
    void closeFile() {
        if (file_!=INVALID_HANDLE_VALUE) CloseHandle(file_);
        file_=INVALID_HANDLE_VALUE;
        readyAt_=0;
    }
    bool unavailable() {
        closeFile();
        reason_=Reason::storage;
        return false;
    }
    bool arm(const std::filesystem::path& profile, bool resume) {
        closeFile();
        const auto folder=profile/L".local";
        const auto attributes=GetFileAttributesW(folder.c_str());
        if (attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes&FILE_ATTRIBUTE_REPARSE_POINT)) return unavailable();
        const auto path=folder/marker;
        file_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,FILE_SHARE_READ,nullptr,
            OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if (file_==INVALID_HANDLE_VALUE) return unavailable();
        const bool existed=GetLastError()==ERROR_ALREADY_EXISTS;
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(file_,&info) || info.nNumberOfLinks!=1 ||
            info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT) ||
            info.nFileSizeHigh) return unavailable();

        constexpr DWORD length=static_cast<DWORD>(signature.size()+1);
        char record[length]{};
        DWORD count{};
        if (existed) {
            if (info.nFileSizeLow!=length || !ReadFile(file_,record,length,&count,nullptr) ||
                count!=length || std::string_view(record,signature.size())!=signature ||
                (record[length-1]!='1' && record[length-1]!='2')) return unavailable();
            if (record[length-1]=='2' && !resume) {
                reason_=Reason::interrupted;
                return false;
            }
        } else {
            signature.copy(record,signature.size());
        }
        record[length-1]=existed ? '2' : '1';
        LARGE_INTEGER start{};
        if (!SetFilePointerEx(file_,start,nullptr,FILE_BEGIN) ||
            !WriteFile(file_,record,length,&count,nullptr) || count!=length ||
            !FlushFileBuffers(file_)) return unavailable();
        reason_=Reason::none;
        return true;
    }
public:
    PluginRecovery()=default;
    PluginRecovery(const PluginRecovery&)=delete;
    PluginRecovery& operator=(const PluginRecovery&)=delete;
    ~PluginRecovery() { closeFile(); }
    bool begin(const std::filesystem::path& profile,bool requested,bool enabled) {
        if (requested) {
            reason_=Reason::requested;
            return false;
        }
        return !enabled || arm(profile,false);
    }
    bool resume(const std::filesystem::path& profile) { return arm(profile,true); }
    bool paused() const { return reason_!=Reason::none; }
    Reason reason() const { return reason_; }
    // Use the manager's existing heartbeat. No background thread or
    // periodic file access. Only a ready window or an orderly quit can
    // retire the exact file we created or verified, by handle.
    void ready(ULONGLONG now) {
        if (!paused() && file_!=INVALID_HANDLE_VALUE) readyAt_=now+10000;
    }
    void tick(ULONGLONG now) {
        if (readyAt_ && now>=readyAt_) finish();
    }
    void finish() {
        if (paused() || file_==INVALID_HANDLE_VALUE) return;
        FILE_DISPOSITION_INFO dispose{TRUE};
        SetFileInformationByHandle(file_,FileDispositionInfo,&dispose,sizeof(dispose));
        closeFile();
    }
};

} // namespace bp::desktop
