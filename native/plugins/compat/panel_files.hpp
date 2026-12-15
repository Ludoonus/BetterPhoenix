// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <shobjidl.h>
#include <wrl/client.h>
#include <mutex>
#include <thread>
#include "panel_paint.hpp"
#include "panel_local_file.hpp"

namespace bp::compat::panel {

// IFileDialog::Show runs a modal message loop. Keep it on its own STA so a
// user can spend time choosing a file without stalling the worker heartbeat.
// The STA owns no JS handles. Path-only prompts never read file contents.
class FilePicker {
public:
    enum class Kind { paths, content, json };
    struct Result {
        Kind kind{Kind::paths};
        std::vector<local_file::Selection> selected;
        uint32_t control{};
        bool failed{};
        std::vector<std::wstring> paths;
    };
    static std::wstring filter(std::string_view accept) {
        std::wstring patterns;
        for (unsigned i=0; i<16 && !accept.empty(); ++i) {
            const auto end=accept.find(',');
            auto entry=accept.substr(0,end);
            accept=end==accept.npos ? std::string_view{} : accept.substr(end+1);
            while (entry.starts_with(' ')) entry.remove_prefix(1);
            while (entry.ends_with(' ')) entry.remove_suffix(1);
            std::wstring next;
            if (entry=="image/*") next=L"*.png;*.jpg;*.jpeg;*.webp;*.gif;*.bmp;*.svg;*.avif;*.ico";
            else if (entry=="audio/*") next=L"*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.opus";
            else if (entry=="video/*") next=L"*.mp4;*.mkv;*.mov;*.webm;*.avi";
            else if (entry=="text/plain") next=L"*.txt";
            else if (entry=="application/json") next=L"*.json";
            else if (entry=="image/png") next=L"*.png";
            else if (entry=="image/jpeg") next=L"*.jpg;*.jpeg";
            else if (entry=="image/gif") next=L"*.gif";
            else if (entry=="image/webp") next=L"*.webp";
            else if (entry=="image/bmp") next=L"*.bmp";
            else if (entry=="image/avif") next=L"*.avif";
            else if (entry=="image/x-icon") next=L"*.ico";
            else if (entry=="image/svg+xml") next=L"*.svg";
            else if (entry.starts_with('.') && entry.size()>1 && entry.size()<=20 &&
                entry.substr(1).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==entry.npos) {
                next=L"*";
                for (const auto c:entry) next+=static_cast<wchar_t>(c);
            }
            if (next.empty()) continue;
            if (!patterns.empty()) patterns+=L';';
            patterns+=next;
        }
        return patterns;
    }
private:
    struct Session {
        std::mutex guard;
        HWND dispatcher{};
        std::wstring requester;
        bool cancelled{}, done{};
        Result result;
    };
    std::shared_ptr<Session> active_;
    std::wstring requester_=L"this plugin";
    static constexpr UINT dismiss=WM_APP+52;
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR ctx) {
        if (msg==dismiss) {
            reinterpret_cast<IFileDialog*>(ctx)->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
            return 0;
        }
        return DefSubclassProc(w,msg,wp,lp);
    }
    static bool read(IFileOpenDialog* picker, Result& out, bool multiple) {
        Microsoft::WRL::ComPtr<IShellItemArray> items;
        DWORD count{};
        if (FAILED(picker->GetResults(&items)) || FAILED(items->GetCount(&count)) ||
            !count || count>(multiple ? 32u : 1u)) return false;
        size_t total=0;
        for (DWORD n=0;n<count;++n) {
            Microsoft::WRL::ComPtr<IShellItem> item;
            PWSTR path=nullptr;
            if (FAILED(items->GetItemAt(n,&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)) || !path)
                return false;
            std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(path,CoTaskMemFree);
            total+=std::wcslen(path);
            if (total>32768) return false;
            out.paths.emplace_back(path);
        }
        return true;
    }
    static HRESULT showDialog(Session& state, HWND owner, IFileDialog* picker) {
        // Close() is always called on the dialog's own apartment. Subclass
        // a message-only window so cancellation also works inside Show().
        const auto gate=CreateWindowExW(0,L"STATIC",nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!gate) return E_FAIL;
        const bool ready=SetWindowSubclass(gate,dispatch,1,reinterpret_cast<DWORD_PTR>(picker))!=FALSE;
        bool show=false;
        {
            std::lock_guard lock(state.guard);
            if (ready && !state.cancelled) {
                state.dispatcher=gate;
                show=true;
            }
        }
        const auto status=show && IsWindowVisible(owner) ? picker->Show(owner) : E_ABORT;
        bool stopped{};
        {
            std::lock_guard lock(state.guard);
            state.dispatcher=nullptr;
            stopped=state.cancelled;
        }
        RemoveWindowSubclass(gate,dispatch,1);
        DestroyWindow(gate);
        return stopped || !IsWindowVisible(owner) ? E_ABORT : status;
    }
    static bool choose(Session& state,HWND owner,bool multiple,const std::wstring& patterns,Result& out) {
        Microsoft::WRL::ComPtr<IFileOpenDialog> picker;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))))
            return false;
        FILEOPENDIALOGOPTIONS flags{};
        if (FAILED(picker->GetOptions(&flags)) ||
            FAILED(picker->SetOptions(flags|FOS_DONTADDTORECENT|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|
                FOS_FILEMUSTEXIST|FOS_NOCHANGEDIR|(multiple ? FOS_ALLOWMULTISELECT : 0)))) return false;
        const COMDLG_FILTERSPEC types[]={{L"Suggested files",patterns.c_str()},{L"All files",L"*.*"}};
        if (!patterns.empty()) picker->SetFileTypes(2,types);
        const bool content=out.kind==Kind::content;
        const auto title=content ? L"BetterPhoenix — Share file contents with "+state.requester+L" (4 MiB total)" :
            L"BetterPhoenix — Share selected file paths with "+state.requester;
        if (FAILED(picker->SetTitle(title.c_str())) ||
            FAILED(picker->SetOkButtonLabel(content ? L"Share contents" : L"Share paths"))) return false;
        const auto status=showDialog(state,owner,picker.Get());
        if (status==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return true;
        if (status!=S_OK || !read(picker.Get(),out,multiple)) return false;
        if (content) {
            size_t remaining=local_file::maxBytes;
            for (const auto& path:out.paths) {
                if (!local_file::read(path,remaining,out.selected.emplace_back())) return false;
            }
            out.paths.clear();
        }
        return true;
    }
    static bool save(Session& state,HWND owner,const std::wstring& name,const std::vector<uint8_t>& bytes) {
        Microsoft::WRL::ComPtr<IFileSaveDialog> picker;
        if (FAILED(CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker)))) return false;
        FILEOPENDIALOGOPTIONS flags{};
        const COMDLG_FILTERSPEC type{L"JSON document",L"*.json"};
        if (FAILED(picker->GetOptions(&flags)) ||
            FAILED(picker->SetOptions(flags|FOS_DONTADDTORECENT|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|
                FOS_NOCHANGEDIR|FOS_STRICTFILETYPES|FOS_OVERWRITEPROMPT)) ||
            FAILED(picker->SetFileTypes(1,&type)) || FAILED(picker->SetDefaultExtension(L"json")) ||
            FAILED(picker->SetFileName(local_file::suggestion(name).c_str())) ||
            FAILED(picker->SetTitle((L"BetterPhoenix — Save JSON from "+state.requester).c_str()))) return false;
        const auto status=showDialog(state,owner,picker.Get());
        if (status==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return true;
        Microsoft::WRL::ComPtr<IShellItem> target;
        PWSTR path=nullptr;
        if (status!=S_OK || FAILED(picker->GetResult(&target)) ||
            FAILED(target->GetDisplayName(SIGDN_FILESYSPATH,&path)) || !path) return false;
        std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(path,CoTaskMemFree);
        return local_file::write(path,bytes);
    }
    template<class Action>
    bool launch(HWND owner,uint32_t control,Kind kind,Action action) {
        if (active_ || !control || !IsWindowVisible(owner)) return false;
        auto state=std::make_shared<Session>();
        state->requester=requester_;
        active_=state;
        try {
            std::thread([state,owner,control,kind,action=std::move(action)] {
                Result out;
                out.control=control;
                out.kind=kind;
                out.failed=true;
                if (SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE))) {
                    try { out.failed=!action(*state,owner,out); }
                    catch (...) { out.failed=true; }
                    CoUninitialize();
                }
                std::lock_guard lock(state->guard);
                state->result=std::move(out);
                state->done=true;
            }).detach();
        } catch (...) {
            active_.reset();
            return false;
        }
        return true;
    }
public:
    ~FilePicker() { cancel(); }
    // Show the host's local installation ID, never plugin-supplied display text.
    void setRequester(std::wstring_view id) {
        constexpr auto allowed=L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-";
        if (id.empty() || id.size()>96 || id.find_first_not_of(allowed)!=id.npos)
            requester_=L"this plugin";
        else requester_=id;
    }
    bool active() const { return !!active_; }
    void cancel() {
        auto state=std::move(active_);
        if (!state) return;
        std::lock_guard lock(state->guard);
        state->cancelled=true;
        if (state->dispatcher) PostMessageW(state->dispatcher,dismiss,0,0);
    }
    bool open(HWND owner,uint32_t control,bool multiple,std::string_view accept,bool content=false) {
        return launch(owner,control,content ? Kind::content : Kind::paths,
            [multiple,patterns=filter(accept)](Session& state, HWND w, Result& out) {
                return choose(state,w,multiple,patterns,out);
            });
    }
    bool download(HWND owner,uint32_t control,std::wstring name,std::vector<uint8_t> bytes) {
        return launch(owner,control,Kind::json,
            [name=std::move(name),bytes=std::move(bytes)](Session& state,HWND w,Result&) {
                return save(state,w,name,bytes);
            });
    }
    Result take() {
        auto state=active_;
        if (!state) return {};
        std::lock_guard lock(state->guard);
        if (!state->done) return {};
        active_.reset();
        return std::move(state->result);
    }
};

} // namespace bp::compat::panel
