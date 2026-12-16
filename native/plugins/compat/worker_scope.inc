// SPDX-License-Identifier: Apache-2.0
R"JS(
((send, shutdown, detach, decodeBytes, name, copyData) => {
)JS"
#include "web_text.inc"
#include "worker_events.inc"
R"JS(
    const timers = new Map();
    let index = 0;
    function schedule(fn, delay, repeat, args) {
        if (typeof fn !== "function") throw TypeError("Expected a timer callback");
        if (timers.size >= 256) throw RangeError("Too many pending worker timers");
        delay = Math.max(1, Number(delay) | 0);
        timers.set(++index, { fn, args, due: Date.now() + delay, period: repeat ? delay : 0 });
        return index;
    }
    const cancel = id => { timers.delete(id); };
    Object.assign(globalThis, {
        name, self: globalThis, TextEncoder, TextDecoder, AbortController, AbortSignal, structuredClone,
        close: shutdown,
        postMessage(data, options) { sendClone(send, data, options); },
        queueMicrotask(fn) { Promise.resolve().then(fn); },
        setTimeout: (fn, delay, ...args) => schedule(fn, delay, false, args),
        setInterval: (fn, delay, ...args) => schedule(fn, delay, true, args),
        clearInterval: cancel, clearTimeout: cancel
    });
    const deliver = events(globalThis);
    return (action, data) => {
        if (action === "message") return deliver("message", data);
        const now = Date.now();
        if (action === "timer") {
            for (const [id, task] of [...timers]) {
                if (!timers.has(id) || task.due > now) continue;
                if (task.period) task.due = now + task.period;
                else timers.delete(id);
                task.fn.apply(globalThis, task.args);
            }
            return;
        }
        let delay = Infinity;
        for (const task of timers.values()) delay = Math.min(delay, task.due - now);
        return delay === Infinity ? -1 : Math.max(0, Math.min(0x7fffffff, delay));
    };
})
)JS"
