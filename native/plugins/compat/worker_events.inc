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

    function events(target) {
        const listeners = new Map();
        target.onmessage = target.onmessageerror = target.onerror = null;
        target.addEventListener = (type, fn, options) => {
            if (!fn || options?.signal?.aborted) return;
            let group = listeners.get(type);
            if (!group) listeners.set(type, group = new Map());
            if (group.has(fn)) return;
            group.set(fn, !!options?.once);
            options?.signal?.addEventListener("abort", () => group.delete(fn), { once: true });
        };
        target.removeEventListener = (type, fn) => { listeners.get(type)?.delete(fn); };
        return (type, value) => {
            const event = { type, target, currentTarget: target, defaultPrevented: false,
                preventDefault() { this.defaultPrevented = true; } };
            if (type === "error") {
                event.message = String(value);
                event.error = Error(event.message);
            } else event.data = value;
            const handler = target["on" + type], group = listeners.get(type);
            if (typeof handler === "function") handler.call(target, event);
            if (group) for (const [fn, once] of [...group]) {
                if (!group.has(fn)) continue;
                if (once) group.delete(fn);
                if (typeof fn === "function") fn.call(target, event);
                else fn.handleEvent(event);
            }
            if (type === "error" && !event.defaultPrevented && !handler && !group?.size)
                console.error(event.message);
        };
    }
)JS"
