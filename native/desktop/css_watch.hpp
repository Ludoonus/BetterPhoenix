// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "extended_path.hpp"
#include "theme_source.hpp"
#include <windows.h>
#include <array>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>

namespace bp::css_watch {
struct Close { void operator()(void* h) const { if (h && h!=INVALID_HANDLE_VALUE) CloseHandle(h); } };
using Handle=std::unique_ptr<void,Close>;

// Watch one explicitly chosen file, never a subtree. Resolve it on every
// open: editors commonly replace the original with a new file on save.
inline void sameFile(HANDLE file,const fs::path& selected) {
    const auto expected=extendedFilePath(selected);
    std::wstring finalPath(expected.native().size()+1,L'\0');
    const auto n=GetFinalPathNameByHandleW(file,finalPath.data(),static_cast<DWORD>(finalPath.size()),0);
    if (!n || n>=finalPath.size() || _wcsicmp(expected.c_str(),finalPath.c_str()))
        throw std::runtime_error("Choose a local CSS file directly, outside linked folders.");
}

inline fs::path checkPath(fs::path selected,const fs::path& workspace) {
    selected=selected.lexically_normal().make_preferred();
    const auto& name=selected.native();
    if (!selected.is_absolute() || selected.root_name().native().size()!=2 ||
        name.find(L':',2)!=name.npos || name.size()>32760 ||
        _wcsicmp(selected.extension().c_str(),L".css"))
        throw std::runtime_error("Select one local .css file.");
    const auto drive=GetDriveTypeW(selected.root_path().c_str());
    if (drive!=DRIVE_FIXED && drive!=DRIVE_REMOVABLE)
        throw std::runtime_error("Watch files on a local drive.");
    const auto managed=(workspace/L".local"/L"").lexically_normal().native();
    if (!_wcsnicmp(name.c_str(),managed.c_str(),managed.size()))
        throw std::runtime_error("Choose a file outside the managed .local folder.");
    return selected;
}

inline std::string read(const fs::path& selected) {
    Handle file(CreateFileW(extendedFilePath(selected).c_str(),GENERIC_READ,
        FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    if (file.get()==INVALID_HANDLE_VALUE)
        throw std::runtime_error("The watched CSS file is busy or missing. Save it again to retry.");
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(file.get())!=FILE_TYPE_DISK || !GetFileInformationByHandle(file.get(),&info) ||
        (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nNumberOfLinks!=1)
        throw std::runtime_error("Choose a regular CSS file without links.");
    sameFile(file.get(),selected);
    if (info.nFileSizeHigh || info.nFileSizeLow>theme_source::maxEditorBytes)
        throw std::runtime_error("Keep the watched CSS file within 512 KiB.");
    std::string source(info.nFileSizeLow,'\0');
    DWORD received{};
    if (!ReadFile(file.get(),source.data(),info.nFileSizeLow,&received,nullptr) ||
        received!=info.nFileSizeLow || source.find('\0')!=source.npos)
        throw std::runtime_error("Save the watched file as UTF-8 text.");
    if (source.starts_with("\xef\xbb\xbf")) source.erase(0,3);
    (void)wide(source);
    if (source.find_first_not_of(" \t\r\n\f")==source.npos)
        throw std::runtime_error("The file is empty. Keep editing or choose Stop watching and Clear CSS.");
    return theme_source::editorText(source);
}

class Watch {
    static constexpr DWORD flags=FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_LAST_WRITE;
    fs::path path_;
    std::wstring leaf_;
    Handle directory_,signal_;
    PTP_WAIT wait_{};
    OVERLAPPED operation_{};
    alignas(DWORD) std::array<BYTE,8192> names_{};
    HWND owner_{};
    UINT message_{};
    WPARAM generation_{};
    bool pending_{};

    static void CALLBACK ready(PTP_CALLBACK_INSTANCE,void* context,PTP_WAIT,TP_WAIT_RESULT) {
        const auto* self=static_cast<Watch*>(context);
        PostMessageW(self->owner_,self->message_,self->generation_,0);
    }
    bool arm() {
        operation_={};
        operation_.hEvent=signal_.get();
        if (!ResetEvent(signal_.get()) ||
            !ReadDirectoryChangesW(directory_.get(),names_.data(),static_cast<DWORD>(names_.size()),
                FALSE,flags,nullptr,&operation_,nullptr)) return false;
        pending_=true;
        SetThreadpoolWait(wait_,signal_.get(),nullptr);
        return true;
    }
    bool matches(DWORD bytes) const {
        // An overflow requests a new snapshot of this file only.
        if (!bytes || bytes>names_.size()) return true;
        constexpr size_t header=offsetof(FILE_NOTIFY_INFORMATION,FileName);
        size_t offset=0;
        for (;;) {
            if (offset>bytes || bytes-offset<header) return true;
            const auto* item=reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(names_.data()+offset);
            if (item->FileNameLength>bytes-offset-header || item->FileNameLength%sizeof(wchar_t)) return true;
            if (item->FileNameLength==leaf_.size()*sizeof(wchar_t) &&
                !_wcsnicmp(item->FileName,leaf_.c_str(),leaf_.size())) return true;
            if (!item->NextEntryOffset) return false;
            if (item->NextEntryOffset%sizeof(DWORD) || item->NextEntryOffset<header ||
                item->NextEntryOffset>bytes-offset) return true;
            offset+=item->NextEntryOffset;
        }
    }

public:
    Watch()=default;
    Watch(const Watch&)=delete;
    Watch& operator=(const Watch&)=delete;
    ~Watch() { stop(); }
    const fs::path& path() const noexcept { return path_; }
    bool active() const noexcept { return pending_; }

    void stop() {
        if (wait_) {
            SetThreadpoolWait(wait_,nullptr,nullptr);
            WaitForThreadpoolWaitCallbacks(wait_,TRUE);
            CloseThreadpoolWait(wait_);
            wait_=nullptr;
        }
        if (pending_) {
            CancelIoEx(directory_.get(),&operation_);
            DWORD ignored{};
            GetOverlappedResult(directory_.get(),&operation_,&ignored,TRUE);
            pending_=false;
        }
        signal_.reset();
        directory_.reset();
        path_.clear();
        leaf_.clear();
        owner_=nullptr;
    }
    void start(HWND owner,UINT message,const fs::path& source,const fs::path& workspace) {
        stop();
        const auto selected=checkPath(source,workspace);
        const auto parent=selected.parent_path();
        try {
            directory_.reset(CreateFileW(extendedFilePath(parent).c_str(),FILE_LIST_DIRECTORY,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OVERLAPPED,nullptr));
            if (directory_.get()==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot watch this folder.");
            sameFile(directory_.get(),parent);
            owner_=owner;
            message_=message;
            ++generation_;
            path_=selected;
            leaf_=selected.filename().native();
            signal_.reset(CreateEventW(nullptr,TRUE,FALSE,nullptr));
            wait_=CreateThreadpoolWait(ready,this,nullptr);
            if (!owner || !message || !signal_ || !wait_ || !arm())
                throw std::runtime_error("Could not start watching CSS changes.");
        } catch (...) { stop(); throw; }
    }
    bool change(WPARAM generation) {
        if (!active() || generation!=generation_) return false;
        DWORD bytes{};
        const bool ok=GetOverlappedResult(directory_.get(),&operation_,&bytes,FALSE)!=FALSE;
        const auto error=ok ? ERROR_SUCCESS : GetLastError();
        if (error==ERROR_IO_INCOMPLETE) return false;
        pending_=false;
        // A folder can move even while the directory handle remains valid.
        // Never follow it or silently switch to another folder at the old path.
        try { sameFile(directory_.get(),path_.parent_path()); }
        catch (...) { stop(); throw std::runtime_error("The CSS folder moved. Choose Watch file to reconnect."); }
        const bool updated=!ok || matches(bytes);
        if ((!ok && error!=ERROR_NOTIFY_ENUM_DIR) || !arm()) {
            stop();
            throw std::runtime_error("The CSS folder is unavailable. Choose Watch file to reconnect.");
        }
        return updated;
    }
};
} // namespace bp::css_watch
