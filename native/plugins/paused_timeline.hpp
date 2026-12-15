// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace bp::music::detail {
// Windows may accept a seek and keep the same raw timeline for several
// seconds. Compare the raw sample, never its advancing display position.
// A new sample, track, session, duration or playback state wins immediately.
class PlaybackTimeline {
public:
    enum class Phase { stopped, paused, playing };
private:
    Phase phase_{Phase::stopped};
    int64_t stamp_{}, duration_{}, reported_{}, target_{-1};
    uint64_t acceptedAt_{};
public:
    int64_t observe(Phase phase, int64_t stamp, int64_t duration, int64_t reported,
                    uint64_t now=0, int64_t age=0) {
        if (phase==Phase::stopped || duration<=0 || reported<0 || reported>duration) {
            *this={};
            return reported;
        }
        if (phase!=phase_ || stamp!=stamp_ || duration!=duration_ || reported!=reported_) {
            phase_=phase;
            stamp_=stamp;
            duration_=duration;
            reported_=reported;
            target_=-1;
        }
        if (target_>=0) {
            if (phase_==Phase::paused) return target_;
            const auto delta=now>acceptedAt_ ? now-acceptedAt_ : uint64_t{};
            return delta>=static_cast<uint64_t>(duration_-target_)
                ? duration_ : target_+static_cast<int64_t>(delta);
        }
        if (phase!=Phase::playing || age<=0 || age>=duration) return reported;
        return age>=duration-reported ? duration : reported+age;
    }
    void acceptedSeek(int64_t position,uint64_t now=0) {
        if (duration_>0 && position>=0 && position<=duration_) {
            target_=position;
            acceptedAt_=now;
        }
    }
};
} // namespace bp::music::detail
