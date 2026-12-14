// SPDX-License-Identifier: Apache-2.0
// Each plugin reads a snapshot of BetterPhoenix's own manager launch.
// No server traces, account data or Discord startup times are inferred.
export function applicationTiming(read) {
    let launch;
    const marks = [];
    function snapshot() {
        if (launch) return launch;
        const rows = read();
        if (!Array.isArray(rows) || !rows.length || rows.length > 64) return;
        let previous = 0;
        const entries = [];
        for (const { timestamp, log } of rows) {
            if (typeof log !== "string" || !log || !Number.isFinite(timestamp) ||
                timestamp <= 0 || timestamp < previous) return;
            entries.push(Object.freeze({ emoji: "", prefix: "BetterPhoenix · ", log, timestamp,
                delta: previous ? timestamp - previous : 0 }));
            previous = timestamp;
        }
        launch = Object.freeze(entries);
        return launch;
    }
    function markAt(log, timestamp = Date.now(), delta) {
        if (typeof log !== "string" || !log || log.length > 256 || !Number.isFinite(timestamp) ||
            timestamp <= 0 || (delta !== undefined && !Number.isFinite(delta)))
            throw TypeError("Invalid timing mark");
        if (marks.length >= 64) throw RangeError("Plugin timing mark limit exceeded");
        const row = Object.freeze({ log, timestamp, delta, prefix: "Plugin · ", emoji: "" });
        marks.push(row);
        return row;
    }
    return Object.freeze({
        prefix: "BetterPhoenix", isTracing_: false,
        get logs() {
            const rows = snapshot();
            return rows && (marks.length ? rows.concat(marks) : rows);
        },
        get endTime_() { return snapshot()?.at(-1).timestamp; },
        get logGroups() {
            const rows = snapshot();
            return rows ? [{ index: 0, timestamp: rows[0].timestamp, logs: rows, nativeLogs: rows }] : [];
        },
        markAt,
        markWithDelta(log, delta) { return markAt(log, Date.now(), delta); },
        markAndLog(log) {
            const row = markAt(log);
            console.log(log);
            return row;
        }
    });
}
