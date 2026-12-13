// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <windows.h>
#include <shellapi.h>
#include <windowsx.h>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

namespace bp::desktop {
inline constexpr wchar_t windowClass[] = L"BetterPhoenix.Desktop";
inline constexpr UINT trayEvent = WM_APP + 4;
inline constexpr UINT reopen = WM_APP + 5;
inline constexpr UINT quitCommand = 0x1d00;

// Acquire ownership before constructing App. Starting the plugin host twice
// would duplicate panels and let two writers race over the same settings.
class Session {
    std::wstring key_;
    std::unique_ptr<void, decltype(&CloseHandle)> mutex_{nullptr, CloseHandle};
    bool owner_ = false;
public:
    explicit Session(const std::filesystem::path& physical) {
        // physical is the normalized, resolved directory from Windows. Keep
        // the property name bounded even for paths longer than MAX_PATH.
        unsigned long long hash = 14695981039346656037ull;
        for (const auto c : physical.native()) hash = (hash ^ c) * 1099511628211ull;
        key_ = L"BetterPhoenix.Profile." + std::to_wstring(hash);
        mutex_.reset(CreateMutexW(nullptr, FALSE, (L"Local\\" + key_).c_str()));
        if (!mutex_) throw std::runtime_error("Cannot open the BetterPhoenix workspace lock.");
    }
    ~Session() {
        if (owner_) ReleaseMutex(mutex_.get());
    }

    bool acquire(bool hasRequest) {
        const auto deadline = GetTickCount64() + 8000;
        for (;;) {
            const auto result = WaitForSingleObject(mutex_.get(), 40);
            if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED) return owner_ = true;
            if (result != WAIT_TIMEOUT || GetTickCount64() >= deadline)
                throw std::runtime_error("BetterPhoenix is still starting or closing. Try opening it again in a moment.");
            HWND window = nullptr;
            while ((window = FindWindowExW(nullptr, window, windowClass, nullptr)) != nullptr) {
                if (!GetPropW(window, key_.c_str())) continue;
                DWORD pid{};
                GetWindowThreadProcessId(window, &pid);
                if (pid) AllowSetForegroundWindow(pid);
                if (PostMessageW(window, reopen, hasRequest, 0)) return false;
            }
        }
    }
    void attach(HWND window) const {
        if (!SetPropW(window, key_.c_str(), reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1))))
            throw std::runtime_error("Cannot register the BetterPhoenix workspace.");
    }
    void detach(HWND window) const { RemovePropW(window, key_.c_str()); }
};

// The editor and plugins share the same message loop while the editor is
// hidden. No helper process, background UI timer or new window is needed.
class Tray {
    NOTIFYICONDATAW item_{};
    const UINT taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    bool visible_ = false;
public:
    ~Tray() { remove(); }
    bool restarted(UINT message) const { return visible_ && taskbarCreated_ && message == taskbarCreated_; }
    bool add(HWND window, HICON icon) {
        visible_ = false;
        if (!taskbarCreated_ || !icon) return false;
        item_.cbSize = sizeof(item_);
        item_.hWnd = window;
        item_.uID = 1;
        item_.hIcon = icon;
        item_.uCallbackMessage = trayEvent;
        item_.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP;
        wcscpy_s(item_.szTip, L"BetterPhoenix - Open settings or right-click to quit");
        if (!Shell_NotifyIconW(NIM_ADD, &item_)) return false;
        visible_ = true;
        item_.uVersion = NOTIFYICON_VERSION_4;
        if (!Shell_NotifyIconW(NIM_SETVERSION, &item_)) remove();
        return visible_;
    }
    void remove() {
        if (visible_) Shell_NotifyIconW(NIM_DELETE, &item_);
        visible_ = false;
    }
    void event(HWND window, WPARAM position, LPARAM notification) const {
        if (!visible_ || HIWORD(notification) != item_.uID) return;
        switch (LOWORD(notification)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
            PostMessageW(window, reopen, 0, 0);
            break;
        case WM_CONTEXTMENU: {
            const auto menu = CreatePopupMenu();
            if (!menu) { PostMessageW(window, reopen, 0, 0); break; }
            AppendMenuW(menu, MF_STRING, 1, L"&Open BetterPhoenix");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, quitCommand, L"&Quit BetterPhoenix");
            SetMenuDefaultItem(menu, 1, FALSE);
            POINT pt{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
            if (pt.x == -1 && pt.y == -1) GetCursorPos(&pt);
            SetForegroundWindow(window);
            const auto command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                pt.x, pt.y, 0, window, nullptr);
            DestroyMenu(menu);
            PostMessageW(window, WM_NULL, 0, 0);
            if (command == 1) PostMessageW(window, reopen, 0, 0);
            if (command == quitCommand) PostMessageW(window, WM_CLOSE, 0, 0);
            break;
        }
        }
    }
};
} // namespace bp::desktop
