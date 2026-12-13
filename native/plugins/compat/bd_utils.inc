// SPDX-License-Identifier: Apache-2.0
R"JS(
    // Utilities operate on the caller's own values. No renderer or store
    // needs to be initialized for a plugin to prepare its configuration.
    const utils = (() => {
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
            className, findInTree, mapObject, extend, semverCompare,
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
