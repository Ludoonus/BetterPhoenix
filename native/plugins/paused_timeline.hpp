// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace bp::music::detail {
// Some Windows players accept a paused seek but keep publishing the old
// timeline until playback resumes. Only bridge an unchanged paused sample.
// The next real sample, session change or track change wins immediately.
class PausedTimeline {
    int64_t stamp_{}, duration_{}, reported_{}, shown_{};
public:
    int64_t observe(bool paused, int64_t stamp, int64_t duration, int64_t reported) {
        if (!paused || duration<=0) {
            *this = {};
            return reported;
        }
        if (stamp!=stamp_ || duration!=duration_ || reported!=reported_) {
            stamp_ = stamp;
            duration_ = duration;
            shown_ = reported_ = reported;
        }
        return shown_;
    }

    void acceptedSeek(int64_t position) {
        if (duration_>0 && position>=0 && position<=duration_) shown_ = position;
    }
};
} // namespace bp::music::detail
