// SPDX-License-Identifier: Apache-2.0
R"JS(
    // Each realm owns its listeners. Values cross the boundary only after
    // serialization succeeds. A failed send must not detach the source.
    function sendClone(send, data, options) {
        const transfers = Array.isArray(options) ? options : options?.transfer ?? [];
        if (!Array.isArray(transfers) || new Set(transfers).size !== transfers.length ||
            transfers.some(buffer => !(buffer instanceof ArrayBuffer) || buffer.detached))
            throw Object.assign(new Error("Invalid transfer list"), { name: "DataCloneError" });
        try { send(data); }
        catch (e) {
            if (e instanceof RangeError) throw e;
            throw Object.assign(new Error("This value cannot be sent to a worker"), { name: "DataCloneError" });
        }
        for (const buffer of transfers) detach(buffer);
    }

    function structuredClone(value, options) {
        if (!arguments.length) throw TypeError("A value is required");
        let copy;
        sendClone(data => { copy = copyData(data); }, value, options);
        return copy;
    }

    function events(target, abortOnly = false) {
        const listeners = new Map();
        if (!abortOnly) target.onmessage = target.onmessageerror = target.onerror = null;
        target.addEventListener = (type, fn, options) => {
            if (!fn || options?.signal?.aborted || (abortOnly && type !== "abort")) return;
            let group = listeners.get(type);
            if (!group) listeners.set(type, group = new Map());
            if (group.has(fn)) return;
            const signal = options?.signal;
            const cancel = signal && (() => target.removeEventListener(type, fn));
            signal?.addEventListener("abort", cancel, { once: true });
            group.set(fn, { once: !!options?.once, signal, cancel });
        };
        target.removeEventListener = (type, fn) => {
            const group = listeners.get(type), row = group?.get(fn);
            if (!row) return;
            group.delete(fn);
            row.signal?.removeEventListener("abort", row.cancel);
            if (!group.size) listeners.delete(type);
        };
        return (type, value) => {
            const event = { type, target, currentTarget: target, defaultPrevented: false,
                preventDefault() { this.defaultPrevented = true; } };
            if (type === "error") {
                event.message = String(value);
                event.error = Error(event.message);
            } else event.data = value;
            const handler = target["on" + type], group = listeners.get(type);
            const call = fn => {
                try {
                    if (typeof fn === "function") fn.call(target, event);
                    else fn.handleEvent(event);
                } catch (error) {
                    if (!abortOnly) throw error;
                    console.error(error);
                }
            };
            const pending = group ? [...group] : [];
            if (typeof handler === "function") call(handler);
            for (const [fn, row] of pending) {
                if (group.get(fn) !== row) continue;
                if (row.once) target.removeEventListener(type, fn);
                call(fn);
            }
            if (type === "error" && !event.defaultPrevented && !handler && !group?.size)
                console.error(event.message);
        };
    }

    // A controller and its signal are distinct, per-construction objects.
    // The lazy API is shared by the main plugin realm and dedicated workers.
    const signalState = new WeakMap();
    const signalKey = {};
    function abortSignal(signal, reason) {
        const state = signalState.get(signal);
        if (state.aborted) return;
        const cause = reason === undefined
            ? Object.assign(Error("The operation was aborted."), { name: "AbortError" }) : reason;
        // Mark dependents before running any listeners. A callback can abort
        // another source synchronously, but cannot replace the first reason.
        const queue = new Set([state]);
        for (const item of queue) {
            item.aborted = true;
            item.reason = cause;
            if (item.sources) for (const source of item.sources) source.dependents?.delete(item);
            if (item.dependents) for (const next of item.dependents) queue.add(next);
            item.sources = item.dependents = undefined;
        }
        for (const item of queue) item.emit("abort");
    }
    class AbortSignal {
        constructor(key) {
            if (key !== signalKey) throw TypeError("Use AbortController");
            this.onabort = null;
            signalState.set(this, { aborted: false, emit: events(this, true) });
        }
        get aborted() { return signalState.get(this).aborted; }
        get reason() { return signalState.get(this).reason; }
        throwIfAborted() { if (this.aborted) throw this.reason; }
        static abort(reason) {
            const signal = new AbortSignal(signalKey);
            abortSignal(signal, reason);
            return signal;
        }
        static any(signals) {
            const inputs = new Set();
            let first;
            for (const signal of signals) {
                const source = signalState.get(signal);
                if (!source) throw TypeError("Expected an AbortSignal");
                if (source.aborted) first ??= source;
                inputs.add(source);
            }
            if (first) return AbortSignal.abort(first.reason);
            const signal = new AbortSignal(signalKey);
            const state = signalState.get(signal);
            state.sources = inputs;
            for (const source of inputs) (source.dependents ??= new Set()).add(state);
            return signal;
        }
        static timeout(ms) {
            if (!Number.isSafeInteger(ms) || ms < 0 || ms > 0x7fffffff) throw RangeError("Invalid timeout");
            const signal = new AbortSignal(signalKey);
            setTimeout(() => abortSignal(signal, Object.assign(Error("Timed out."), { name: "TimeoutError" })), ms);
            return signal;
        }
    }
    class AbortController {
        constructor() {
            Object.defineProperty(this, "signal", { value: new AbortSignal(signalKey), enumerable: true });
        }
        abort(reason) { abortSignal(this.signal, reason); }
    }
)JS"
