// SPDX-License-Identifier: Apache-2.0
R"JS(
    // Utilities operate on the caller's own values. No renderer or store
    // needs to be initialized for a plugin to prepare its configuration.
    const utils = (() => {
        // Plugins own their state. Subclasses decide when initialization is
        // appropriate and may share the unsubscribe function between views.
        class Store {
            #changes = new Set();
            initialize() {}
            addChangeListener(fn) {
                this.#changes.add(fn);
                return () => this.removeChangeListener(fn);
            }
            removeChangeListener(fn) { this.#changes.delete(fn); }
            emitChange() { this.#changes.forEach(fn => fn()); }
        }

        function cache(factory) {
            const empty = Symbol();
            let item = empty, reads = 0, max = Infinity;
            function clear() { reads = 0; item = empty; }
            function read() {
                // The read that crosses the threshold starts a fresh entry.
                if (++reads > max) clear();
                if (item === empty) item = factory();
                return item;
            }
            read.hasValue = () => item !== empty;
            read.reset = clear;
            Object.defineProperties(read, {
                CALL_LIMIT: {
                    enumerable: true, configurable: true, get: () => max,
                    set(next) {
                        if (next !== Infinity && (!Number.isInteger(next) || next < 1))
                            throw Error("Expected a positive integer call limit");
                        max = next;
                        clear();
                    }
                },
                get: {enumerable: true, configurable: true, get: read}
            });
            return read;
        }

        // Resolve only on first use. Forward method receivers and construction
        // as well as ordinary reads so a lazy reference can be passed to React.
        cache.proxy = (factory, asObject = false, max = Infinity) => {
            const entry = cache(factory);
            entry.CALL_LIMIT = max;
            const marker = Symbol.for("betterdiscord.cache.proxy");
            const origin = asObject ? {} : function() {};
            origin[marker] = entry;
            function resolve() {
                const existing = entry.hasValue();
                const value = entry();
                if (!existing || value instanceof Object) return value;
                entry.reset();
                return entry();
            }
            return new Proxy(origin, {
                get(_, key, receiver) {
                    if (key === marker) return entry;
                    const value = resolve();
                    if (key === "prototype") return value.prototype ?? Function.prototype;
                    return Reflect.get(value, key, receiver);
                },
                ownKeys() {
                    const names = Reflect.ownKeys(resolve());
                    if (!asObject && names.indexOf("prototype") < 0) names.push("prototype");
                    return names;
                },
                apply: (_, receiver, args) => Reflect.apply(resolve(), receiver, args),
                construct: (_, args, ctor) => Reflect.construct(resolve(), args, ctor),
                set: (_, key, value, receiver) => Reflect.set(resolve(), key, value, receiver),
                defineProperty: (_, key, desc) => Reflect.defineProperty(resolve(), key, desc),
                getOwnPropertyDescriptor: (_, key) => Reflect.getOwnPropertyDescriptor(resolve(), key),
                deleteProperty: (_, key) => Reflect.deleteProperty(resolve(), key),
                has: (_, key) => Reflect.has(resolve(), key),
                getPrototypeOf: () => Reflect.getPrototypeOf(resolve()),
                setPrototypeOf: (_, proto) => Reflect.setPrototypeOf(resolve(), proto),
                isExtensible: () => Reflect.isExtensible(resolve()),
                preventExtensions: () => Reflect.preventExtensions(resolve())
            });
        };
        Object.freeze(cache);

        function findInTree(root, filter, {walkable, ignore = []} = {}) {
            const path = new Set();
            function visit(value) {
                if (typeof filter === "string") {
                    if (value != null && Object.hasOwn(value, filter)) return value[filter];
                } else if (filter(value)) return value;
                if (!value || typeof value !== "object" || path.has(value)) return;
                path.add(value);
                try {
                    if (Array.isArray(value)) {
                        for (const child of value) {
                            const match = visit(child);
                            if (match !== undefined) return match;
                        }
                    } else {
                        for (const key of walkable ?? Object.keys(value)) {
                            if (ignore.includes(key)) continue;
                            const child = value[key];
                            if (child === undefined) continue;
                            const match = visit(child);
                            if (match !== undefined) return match;
                        }
                    }
                } finally { path.delete(value); }
            }
            return visit(root);
        }
        function className(...args) {
            const names = [];
            function append(value) {
                if (!value) return;
                if (typeof value === "string" || typeof value === "number") names.push(value);
                else if (Array.isArray(value)) value.forEach(append);
                else if (typeof value === "object") {
                    for (const key in value) if (value[key]) names.push(key);
                }
            }
            args.forEach(append);
            return names.join(" ");
        }
        function mapObject(source, filters) {
            const aliases = Object.create(null);
            const keys = Object.keys(source);
            const pending = new Set(Object.keys(filters));
            for (const key of keys) {
                for (const alias of pending) {
                    if (!filters[alias](source[key])) continue;
                    Object.defineProperty(aliases, alias, {
                        enumerable: true,
                        get: () => source[key],
                        set: value => { source[key] = value; }
                    });
                    pending.delete(alias);
                }
                if (!pending.size) break;
            }
            for (const key of pending)
                Object.defineProperty(aliases, key, { enumerable: true, value: undefined });
            return aliases;
        }
        function extend(target, ...sources) {
            if (!sources.length) throw Error("Expected an object to merge");
            const record = v => v !== null && typeof v === "object" && !Array.isArray(v);
            function copy(previous, value) {
                if (Array.isArray(value)) return value.map(item => copy(undefined, item));
                if (!record(value)) return value;
                return extend(record(previous) ? previous : {}, value);
            }
            for (const source of sources) {
                if (!record(source)) continue;
                for (const key of Object.keys(source)) {
                    if (key === "__proto__") continue;
                    const value = source[key];
                    if (value !== target)
                        target[key] = copy(Object.hasOwn(target, key) ? target[key] : undefined, value);
                }
            }
            return target;
        }
        // BetterDiscord reports the remote version relative to the installed one.
        function semverCompare(current, remote) {
            function parse(value) {
                const match = /^(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?(?:\+([0-9A-Za-z.-]+))?$/.exec(value);
                if (!match) return;
                const core = match.slice(1, 4);
                const pre = match[4]?.split(".") ?? [];
                const build = match[5]?.split(".") ?? [];
                if ([...core, ...pre].some(part => !part || /^0\d+$/.test(part)) || build.includes("")) return;
                return {core, pre};
            }
            function order(a, b) {
                for (let i = 0; i < Math.min(a.length, b.length); ++i) {
                    if (a[i] === b[i]) continue;
                    const x = /^\d+$/.test(a[i]), y = /^\d+$/.test(b[i]);
                    if (x !== y) return x ? -1 : 1;
                    if (x && a[i].length !== b[i].length) return Math.sign(a[i].length - b[i].length);
                    return a[i] < b[i] ? -1 : 1;
                }
                return Math.sign(a.length - b.length);
            }
            const a = parse(remote), b = parse(current);
            if (!a || !b) return 0;
            return order(a.core, b.core) || Number(!a.pre.length) - Number(!b.pre.length) || order(a.pre, b.pre);
        }
        return Object.freeze({
            Store, cache, className, findInTree, mapObject, extend, semverCompare,
            getNestedValue(value, path) {
                if (path) for (const part of path.split(".")) value = value && value[part];
                return value;
            },
            escapeHTML(value) {
                return String(value).replaceAll("&", "&amp;").replaceAll("<", "&lt;")
                    .replaceAll(">", "&gt;").replaceAll("\u00a0", "&nbsp;");
            },
            debounce(fn, delay) {
                let timer;
                return (...args) => {
                    clearTimeout(timer);
                    timer = setTimeout(() => fn(...args), delay);
                };
            }
        });
    })();
)JS"
