// SPDX-License-Identifier: Apache-2.0
import React from "react";

export function areArraysTheSame(a, b) {
    if (a === b) return true;
    if (!Array.isArray(a) || !Array.isArray(b) || a.length !== b.length) return false;
    return a.every((value, index) => value === b[index]);
}

// Standalone folders may omit @utils/react. A complete repository uses
// its own module. Advance from a monotonic origin, including delayed ticks.
export function useTimer({ interval = 1000, deps = [] } = {}) {
    const origin = React.useMemo(() => Math.round(performance.now()), deps);
    const [sample, update] = React.useState(null);
    React.useEffect(() => {
        const id = setInterval(() => {
            update({ origin, elapsed: Math.max(0, Math.round(performance.now()) - origin) });
        }, interval);
        return () => clearInterval(id);
    }, [origin, interval]);
    return sample?.origin === origin ? sample.elapsed : 0;
}
