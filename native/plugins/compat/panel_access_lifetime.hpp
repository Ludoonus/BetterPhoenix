// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>

namespace bp::compat::panel {
// Process-wide counts cover only our MSAA providers. Windows can keep
// accessibility service threads alive beyond the last client request.
class AccessLifetime {
    inline static std::atomic<uint64_t> created_{},released_{};
public:
    AccessLifetime() noexcept { created_.fetch_add(1,std::memory_order_relaxed); }
    ~AccessLifetime() { released_.fetch_add(1,std::memory_order_relaxed); }
    AccessLifetime(const AccessLifetime&)=delete;
    AccessLifetime& operator=(const AccessLifetime&)=delete;

    struct Counts { uint64_t created,released; };
    static Counts counts() {
        return {created_.load(std::memory_order_relaxed),released_.load(std::memory_order_relaxed)};
    }
};
} // namespace bp::compat::panel
