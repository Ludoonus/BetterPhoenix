// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "log_budget.hpp"

namespace bp::test {
inline bool betterDiscordLog(HWND client, const fs::path& workspace) {
    using Budget = compat::LogBudget;
    using Group = Budget::Group;
    using Decision = Budget::Decision;
    const auto first = Budget::Clock::time_point{};
    for (auto group : {Group::message, Group::warning, Group::error}) {
        Budget budget, other;
        const int limit = group == Group::message ? 512 : 32;
        for (int i=0; i<limit; ++i)
            if (budget.take(group, first) != Decision::record) return false;
        if (budget.take(group, first) != Decision::notice ||
            budget.take(group, first + std::chrono::milliseconds(999)) != Decision::omit ||
            other.take(group, first) != Decision::record ||
            budget.take(group, first + std::chrono::seconds(1)) != Decision::record) return false;
    }

    const auto source = workspace / L"LogBurst.plugin.js";
    std::ofstream(source) << R"JS(
        /** @name LogBurst */
        module.exports = { start() {}, stop() {} };
    )JS";
    compat::JsCompatRuntime runtime(client, {}, source);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return false;
    // Each group shares a budget across global and bound entry points.
    // A suppressed call must not invoke even the first object conversion.
    if (runtime.debugRun(R"JS((() => {
        const log = new BdApi("Burst").Logger;
        let conversions = 0;
        const item = { toString() { ++conversions; return "item"; } };
        // Allow a complete 256-entry viewer rollover before the cap.
        for (let i = 0; i < 384; ++i) console.log(i);
        for (let i = 0; i < 127; ++i) log.debug(item);
        BdApi.Logger.info("Global", item);
        for (let i = 0; i < 1024; ++i) console.log(item);
        log.warn("independent");
        for (let i = 0; i < 64; ++i) console.warn(item);
        BdApi.Logger.error("Global", "still visible");
        for (let i = 0; i < 64; ++i) log.error(item);
        return conversions;
    })())JS") != "190") return false;

    const auto& entries = runtime.pluginLog();
    const auto count = [&](const char* text) {
        return std::count_if(entries.begin(), entries.end(), [&](const auto& s){ return s.starts_with(text); });
    };
    if (count("debug: [Burst] item") != 127 || count("info: [Global] item") != 1 ||
        count("warn: [Burst] independent") != 1 || count("error: [Global] still visible") != 1 ||
        count("log: [BetterPhoenix] Rate limit") != 1 ||
        count("warn: [BetterPhoenix] Rate limit") != 1 ||
        count("error: [BetterPhoenix] Rate limit") != 1) return false;
    runtime.stop();
    std::puts("PASS BetterDiscord logger burst limits, severity isolation, recovery and skipped conversions");
    return true;
}
}
