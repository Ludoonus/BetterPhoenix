// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "plugin_client.hpp"
#include <winrt/base.h>

namespace bp::plugin_client {
// One explicit Connect action, scoped to the current Client page. Neither
// hiding the window nor reusing its PID is evidence of a clean process exit.
class QuitWait {
public:
    enum class Result { idle, waiting, ready, changed, expired, failed };
    static constexpr ULONGLONG durationMs = 120000;

    bool pending() const { return !!process_; }
    void cancel() { process_.close(); }

    bool begin(const Choice& choice, const fs::path& selected, ULONGLONG now) {
        const auto& target = choice.target;
        if (pending() || choice.ambiguous || !target.current() ||
            !samePath(selected, target.executable)) return false;
        winrt::handle process{OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, target.pid)};
        if (!process) return false;
        FILETIME created{}, exit{}, kernel{}, user{};
        wchar_t path[4096]{};
        DWORD length = static_cast<DWORD>(std::size(path));
        if (!GetProcessTimes(process.get(), &created, &exit, &kernel, &user) ||
            ((std::uint64_t(created.dwHighDateTime) << 32) | created.dwLowDateTime) != target.created ||
            !QueryFullProcessImageNameW(process.get(), 0, path, &length) ||
            !samePath(path, selected) || WaitForSingleObject(process.get(), 0) != WAIT_TIMEOUT) return false;
        selected_ = selected;
        pid_ = target.pid;
        created_ = target.created;
        started_ = now;
        process_ = std::move(process);
        return true;
    }

    Result poll(const Choice& choice, const fs::path& selected, ULONGLONG now) {
        if (!pending()) return Result::idle;
        Result result = Result::changed;
        const auto& current = choice.target;
        if (now - started_ >= durationMs) result = Result::expired;
        else if (samePath(selected_, selected) && !choice.ambiguous &&
                 (!current.handle || (current.pid == pid_ && current.created == created_ &&
                                      samePath(current.executable, selected_)))) {
            const auto state = WaitForSingleObject(process_.get(), 0);
            if (state == WAIT_TIMEOUT) return Result::waiting;
            DWORD code{};
            result = state == WAIT_OBJECT_0 && GetExitCodeProcess(process_.get(), &code) && !code
                ? Result::ready : Result::failed;
        }
        cancel();
        return result;
    }
private:
    winrt::handle process_;
    fs::path selected_;
    DWORD pid_{};
    std::uint64_t created_{};
    ULONGLONG started_{};
};
} // namespace bp::plugin_client
