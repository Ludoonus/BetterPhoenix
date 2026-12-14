// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace bp::uia {
// An automation service can come up before its walker and cache are ready.
// Use the observer's existing worker and shutdown signal. Resizes and timer
// notifications must not turn an unavailable service into a tight loop.
template<class Connect>
bool startReader(std::mutex& mutex,std::condition_variable& wake,const bool& stopping,Connect connect) {
    using namespace std::chrono_literals;
    auto delay=64ms;
    std::unique_lock guard(mutex);
    while (!stopping) {
        guard.unlock();
        const bool ready=connect();
        guard.lock();
        if (ready) return !stopping;
        if (wake.wait_for(guard,delay,[&]{ return stopping; })) return false;
        if (delay<4096ms) delay*=2;
    }
    return false;
}
} // namespace bp::uia
