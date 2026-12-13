// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <shobjidl.h>
#include <wrl/client.h>
#include <mutex>
#include <thread>
#include "panel_paint.hpp"

namespace bp::compat::panel {

// IFileDialog::Show runs a modal message loop. Keep it on its own STA so a
// user can spend time choosing a file without stalling the worker heartbeat.
// The picker owns no JS handles and never opens the selected files.
class FilePicker {
public:
    struct Result {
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
        bool cancelled{}, done{};
        Result result;
    };
    std::shared_ptr<Session> active_;
    static constexpr UINT dismiss=WM_APP+52;
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR ctx) {
        if (msg==dismiss) {
            reinterpret_cast<IFileOpenDialog*>(ctx)->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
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
        if (FAILED(picker->SetTitle(L"BetterPhoenix — Share selected file paths with this plugin")) ||
            FAILED(picker->SetOkButtonLabel(L"Share paths"))) return false;

        // Close() is always called on the dialog's own apartment. Subclass
        // a message-only window so cancellation also works inside Show().
        const auto gate=CreateWindowExW(0,L"STATIC",nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!gate) return false;
        const bool ready=SetWindowSubclass(gate,dispatch,1,reinterpret_cast<DWORD_PTR>(picker.Get()))!=FALSE;
        bool show=false;
        {
            std::lock_guard lock(state.guard);
            if (ready && !state.cancelled) {
                state.dispatcher=gate;
                show=true;
            }
        }
        const auto status=show && IsWindowVisible(owner) ? picker->Show(owner) : E_ABORT;
        {
            std::lock_guard lock(state.guard);
            state.dispatcher=nullptr;
        }
        RemoveWindowSubclass(gate,dispatch,1);
        DestroyWindow(gate);
        return status==HRESULT_FROM_WIN32(ERROR_CANCELLED) || (status==S_OK && read(picker.Get(),out,multiple));
    }
public:
    ~FilePicker() { cancel(); }
    bool active() const { return !!active_; }
    void cancel() {
        auto state=std::move(active_);
        if (!state) return;
        std::lock_guard lock(state->guard);
        state->cancelled=true;
        if (state->dispatcher) PostMessageW(state->dispatcher,dismiss,0,0);
    }
    void open(HWND owner,uint32_t control,bool multiple,std::string_view accept) {
        if (active_ || !control || !IsWindowVisible(owner)) return;
        auto state=std::make_shared<Session>();
        active_=state;
        try {
            std::thread([state,owner,control,multiple,patterns=filter(accept)] {
                Result out;
                out.control=control;
                out.failed=true;
                if (SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE))) {
                    try { out.failed=!choose(*state,owner,multiple,patterns,out); }
                    catch (...) { out.failed=true; }
                    CoUninitialize();
                }
                std::lock_guard lock(state->guard);
                state->result=std::move(out);
                state->done=true;
            }).detach();
        } catch (...) {
            state->result.control=control;
            state->result.failed=true;
            state->done=true;
        }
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
