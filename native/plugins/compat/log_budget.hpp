// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <chrono>

namespace bp::compat {
// Account before converting arbitrary JS values to strings. Keep warnings
// and errors available even when a plugin logs on every render.
class LogBudget {
public:
    using Clock = std::chrono::steady_clock;
    enum class Group { message, warning, error };
    enum class Decision { record, notice, omit };

    Decision take(Group group, Clock::time_point now) {
        if (now >= reset_) {
            reset_ = now + std::chrono::seconds(1);
            messages_ = warnings_ = errors_ = 0;
        }
        if (group == Group::warning) return admit(warnings_, 32);
        if (group == Group::error) return admit(errors_, 32);
        return admit(messages_, 512);
    }

private:
    static Decision admit(unsigned& used, unsigned limit) {
        if (used > limit) return Decision::omit;
        return used++ == limit ? Decision::notice : Decision::record;
    }
    Clock::time_point reset_ = Clock::time_point::min();
    unsigned messages_ = 0, warnings_ = 0, errors_ = 0;
};
}
