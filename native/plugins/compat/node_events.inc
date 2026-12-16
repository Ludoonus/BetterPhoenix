// SPDX-License-Identifier: Apache-2.0
// In-memory events for CommonJS add-ons. No Node runtime, filesystem,
// process, native modules or cross-plugin event bus.
R"EVENTS(
    function eventsModule() {
        const states = new WeakMap();
        const monitor = Symbol("events.errorMonitor");
        const rejection = Symbol.for("nodejs.rejection");
        function state(owner) {
            if (!states.has(owner)) states.set(owner, { groups: new Map() });
            return states.get(owner);
        }
        function listener(fn) {
            if (typeof fn !== "function") throw TypeError("Expected an event listener");
        }
        function limit(n) {
            if (typeof n !== "number" || !(n >= 0)) throw RangeError("Invalid listener limit");
            return n;
        }
        function EventEmitter(options) {
            state(this).capture = !!(options?.captureRejections ?? EventEmitter.captureRejections);
        }
        function add(owner, key, fn, prepend, once) {
            listener(fn);
            const { groups } = state(owner);
            if (groups.has("newListener")) owner.emit("newListener", key, fn.listener ?? fn);
            const group = groups.get(key) ?? [];
            let called = false;
            function single(...args) {
                if (called) return;
                called = true;
                owner.removeListener(key, single);
                return Reflect.apply(fn, owner, args);
            }
            if (once) single.listener = fn;
            group[prepend ? "unshift" : "push"](once ? single : fn);
            groups.set(key, group);
            return owner;
        }
        const api = EventEmitter.prototype;
        api.on = api.addListener = function(key, fn) { return add(this, key, fn, false, false); };
        api.once = function(key, fn) { return add(this, key, fn, false, true); };
        api.prependListener = function(key, fn) { return add(this, key, fn, true, false); };
        api.prependOnceListener = function(key, fn) { return add(this, key, fn, true, true); };
        api.emit = function(key, ...args) {
            const { groups, capture } = state(this);
            if (key === "error" && groups.has(monitor)) this.emit(monitor, ...args);
            const group = groups.get(key);
            if (!group?.length) {
                if (key === "error")
                    throw args[0] instanceof Error ? args[0] : Error("Unhandled error: " + String(args[0]));
                return false;
            }
            for (const fn of group.slice()) {
                const result = Reflect.apply(fn, this, args);
                if (capture && key !== "error" && typeof result?.then === "function") {
                    Promise.resolve(result).catch(error => {
                        if (typeof this[rejection] === "function") this[rejection](error, key, ...args);
                        else this.emit("error", error);
                    });
                }
            }
            return true;
        };
        api.off = api.removeListener = function(key, fn) {
            listener(fn);
            const { groups } = state(this);
            const group = groups.get(key);
            if (group) for (let i = group.length - 1; i >= 0; --i) {
                const current = group[i];
                if (current !== fn && current.listener !== fn) continue;
                group.splice(i, 1);
                if (!group.length) groups.delete(key);
                if (groups.has("removeListener")) this.emit("removeListener", key, group.length ? fn : current.listener ?? current);
                break;
            }
            return this;
        };
        api.removeAllListeners = function(key) {
            const { groups } = state(this);
            if (!groups.has("removeListener")) {
                if (arguments.length) groups.delete(key);
                else groups.clear();
            } else if (arguments.length) {
                for (const fn of this.rawListeners(key).reverse()) this.removeListener(key, fn);
            } else {
                for (const name of this.eventNames()) if (name !== "removeListener") this.removeAllListeners(name);
                this.removeAllListeners("removeListener");
                groups.clear();
            }
            return this;
        };
        api.rawListeners = function(key) { return state(this).groups.get(key)?.slice() ?? []; };
        api.listeners = function(key) { return this.rawListeners(key).map(fn => fn.listener ?? fn); };
        api.eventNames = function() { return [...state(this).groups.keys()]; };
        api.listenerCount = function(key, fn) {
            const group = state(this).groups.get(key);
            if (!group || fn === undefined) return group?.length ?? 0;
            return group.filter(item => item === fn || item.listener === fn).length;
        };
        api.setMaxListeners = function(n) { state(this).max = limit(n); return this; };
        api.getMaxListeners = function() { return state(this).max ?? EventEmitter.defaultMaxListeners; };
        let max = 10;
        Object.defineProperty(EventEmitter, "defaultMaxListeners", {
            get: () => max, set: n => { max = limit(n); }, enumerable: true
        });
        Object.assign(EventEmitter, {
            EventEmitter, captureRejections: false, captureRejectionSymbol: rejection, errorMonitor: monitor,
            listenerCount: (target, key) => target.listenerCount(key),
            getEventListeners: (target, key) => target.listeners(key),
            getMaxListeners: target => target.getMaxListeners(),
            setMaxListeners(n, ...targets) {
                if (!targets.length) EventEmitter.defaultMaxListeners = n;
                for (const target of targets) target.setMaxListeners(n);
            },
            once(target, key, { signal } = {}) {
                return new Promise((resolve, reject) => {
                    const emitter = typeof target.on === "function";
                    function clear() {
                        if (emitter) {
                            target.removeListener(key, done);
                            if (key !== "error") target.removeListener("error", fail);
                        } else target.removeEventListener(key, done);
                        signal?.removeEventListener("abort", abort);
                    }
                    function done(...args) { clear(); resolve(args); }
                    function fail(error) { clear(); reject(error); }
                    function abort() {
                        const error = Object.assign(Error("The operation was aborted"),
                            { name: "AbortError", code: "ABORT_ERR", cause: signal.reason });
                        fail(error);
                    }
                    if (signal?.aborted) return abort();
                    if (emitter) {
                        target.on(key, done);
                        if (key !== "error") target.on("error", fail);
                    } else target.addEventListener(key, done);
                    signal?.addEventListener("abort", abort, { once: true });
                    if (signal?.aborted) abort();
                });
            }
        });
        return EventEmitter;
    }
)EVENTS"
