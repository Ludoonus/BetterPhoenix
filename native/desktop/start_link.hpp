// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

namespace bp::setup {
// The link starts this portable copy with ordinary launch semantics. Never
// replace Discord's shortcut, add a startup task or point at a versioned build.
class StartLink {
    using Path=std::filesystem::path;
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    using File=std::unique_ptr<void,decltype(&CloseHandle)>;
    static constexpr wchar_t caption[]=L"Open the installed Discord channel with BetterPhoenix";
    static constexpr DWORD maxBytes=256*1024;
    Path file_,exe_;
    static bool matches(const Path& path,const wchar_t* other) {
        return CompareStringOrdinal(path.c_str(),-1,other,-1,TRUE)==CSTR_EQUAL;
    }
    static bool erase(HANDLE file) {
        FILE_DISPOSITION_INFO info{TRUE};
        return SetFileInformationByHandle(file,FileDispositionInfo,&info,sizeof(info))!=FALSE;
    }
    static Ptr<IShellLinkW> link() {
        Ptr<IShellLinkW> value;
        if (FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&value)))) return {};
        return value;
    }
    bool owned(HANDLE file) const {
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(file,&info) || info.nNumberOfLinks!=1 ||
            (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) ||
            info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow>maxBytes) return false;
        std::vector<BYTE> bytes(info.nFileSizeLow);
        DWORD size{};
        if (!ReadFile(file,bytes.data(),info.nFileSizeLow,&size,nullptr) || size!=info.nFileSizeLow) return false;
        Ptr<IStream> input;
        input.Attach(SHCreateMemStream(bytes.data(),size));
        auto value=link();
        Ptr<IPersistStream> stream;
        if (!input || !value || FAILED(value.As(&stream)) || FAILED(stream->Load(input.Get()))) return false;
        wchar_t target[MAX_PATH]{},working[MAX_PATH]{},description[256]{},args[256]{};
        return value->GetPath(target,MAX_PATH,nullptr,SLGP_RAWPATH)==S_OK && matches(exe_,target) &&
            value->GetWorkingDirectory(working,MAX_PATH)==S_OK && matches(exe_.parent_path(),working) &&
            value->GetDescription(description,256)==S_OK && std::wstring_view(description)==caption &&
            value->GetArguments(args,256)==S_OK && !*args;
    }
    HANDLE open(DWORD access) const {
        return CreateFileW(file_.c_str(),access,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    }
public:
    enum class Status { absent,installed,unavailable };
    StartLink()=default;
    StartLink(const Path& folder,const Path& exe) {
        if (folder.is_absolute() && exe.is_absolute() && exe.native().size()<MAX_PATH) {
            file_=folder/L"Discord with BetterPhoenix.lnk";
            exe_=exe;
        }
    }
    static StartLink portable(const Path& exe,const Path& data) {
        std::error_code ec;
        const auto base=exe.parent_path();
        if (!std::filesystem::is_regular_file(base/L"portable.flag",ec) ||
            !std::filesystem::equivalent(base/L"data",data,ec)) return {};
        PWSTR folder=nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_Programs,0,nullptr,&folder))) return {};
        std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(folder,CoTaskMemFree);
        return {path.get(),exe};
    }
    Status status() const {
        if (file_.empty()) return Status::unavailable;
        const auto h=open(GENERIC_READ);
        if (h==INVALID_HANDLE_VALUE)
            return GetLastError()==ERROR_FILE_NOT_FOUND ? Status::absent : Status::unavailable;
        File file(h,CloseHandle);
        return owned(h) ? Status::installed : Status::unavailable;
    }
    bool install() const {
        const auto previous=status();
        if (previous!=Status::absent) return previous==Status::installed;
        auto value=link();
        Ptr<IPersistStream> stream;
        Ptr<IStream> output;
        if (!value || FAILED(value->SetPath(exe_.c_str())) ||
            FAILED(value->SetWorkingDirectory(exe_.parent_path().c_str())) ||
            FAILED(value->SetDescription(caption)) || FAILED(value.As(&stream)) ||
            FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&output)) || FAILED(stream->Save(output.Get(),TRUE))) return false;
        STATSTG info{};
        if (FAILED(output->Stat(&info,STATFLAG_NONAME)) || !info.cbSize.QuadPart || info.cbSize.QuadPart>maxBytes ||
            FAILED(output->Seek({},STREAM_SEEK_SET,nullptr))) return false;
        const auto count=info.cbSize.LowPart;
        std::vector<BYTE> bytes(count);
        ULONG copied{};
        if (FAILED(output->Read(bytes.data(),count,&copied)) || copied!=count) return false;
        const auto h=CreateFileW(file_.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        File file(h,CloseHandle);
        DWORD written{};
        if (!WriteFile(h,bytes.data(),count,&written,nullptr) || written!=count) {
            erase(h);
            return false;
        }
        file.reset();
        SHChangeNotify(SHCNE_CREATE,SHCNF_PATHW,file_.c_str(),nullptr);
        return true;
    }
    bool remove() const {
        if (file_.empty()) return false;
        // Verify and delete the very same open file. Another copy, edited
        // arguments, a replacement file or a redirect belongs to the user.
        const auto h=open(GENERIC_READ|DELETE);
        if (h==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
        File file(h,CloseHandle);
        if (!owned(h) || !erase(h)) return false;
        file.reset();
        SHChangeNotify(SHCNE_DELETE,SHCNF_PATHW,file_.c_str(),nullptr);
        return true;
    }
};
} // namespace bp::setup
