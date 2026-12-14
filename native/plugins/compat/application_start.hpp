// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <type_traits>

namespace bp::startup {
// Fixed milestones from the BetterPhoenix manager only. A completed trace
// travels in the existing settings request, never on the frame/idle path.
enum class Phase : size_t { entry, platform, workspace, theme, discovery, launch, controls, update, count };
inline constexpr std::array names{
    "Application entry", "Windows runtime", "Profile opened", "Theme loaded",
    "Plugins discovered", "Plugin launch requests", "Controls created", "First window update"
};
constexpr size_t phases=static_cast<size_t>(Phase::count);
static_assert(names.size()==phases);
struct Snapshot {
    std::array<std::int64_t,phases> micros;
    bool complete() const {
        if (micros.front()<=0 || micros.back()>9007199254740991LL) return false;
        for (size_t n=1;n<phases;++n) if (micros[n]<micros[n-1]) return false;
        return true;
    }
};
static_assert(std::is_trivially_copyable_v<Snapshot>);
inline Snapshot trace{};
inline std::chrono::steady_clock::time_point origin{};

// The UI thread records these once. The wall clock gives an absolute time
// for display. Subsequent intervals use the same monotonic clock.
inline void begin() {
    using namespace std::chrono;
    origin=steady_clock::now();
    trace={};
    trace.micros.front()=duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
}
inline void mark(Phase phase) {
    using namespace std::chrono;
    const auto index=static_cast<size_t>(phase);
    if (!index || index>=phases || !trace.micros[index-1] || trace.micros[index]) return;
    trace.micros[index]=trace.micros.front()+duration_cast<microseconds>(steady_clock::now()-origin).count();
}
} // namespace bp::startup
