// SPDX-License-Identifier: Apache-2.0
// Only worker-owned exports participate. Keep the dispatcher first so a
// metadata-only BetterDiscord listener can start without loading React.
R"MODULES(
    const moduleWaiters = new Set();
    const webpack = (() => {
        const records = new Map();
        function record(id, exports) {
            if (records.get(id)?.exports !== exports) records.set(id, { id, exports, loaded: true });
            return records.get(id);
        }
        let highlighter;
        const codeTools=()=>highlighter??=loadSyntax();
        const syntax=Object.freeze({
            resolveLang: id => codeTools().resolveLang(id),
            getGrammar: async id => codeTools().getGrammar(id)
        });
        function* modules() {
            yield record("dispatcher", flux.dispatcher);
            yield record("syntax", syntax);
            yield record("relative-time", relativeClock.api);
            for (const [name, store] of Object.entries(stores.entries))
                yield record("store:" + name, store);
            const extra = globalThis.VencordHost?.modules;
            if (extra) for (const [id, value] of extra) yield record(id, value);
            yield record("react", react().React);
            yield record("react-dom", react().ReactDOM);
            const surfaces = react().surfaces;
            if (surfaces) for (const [id, value] of surfaces.modules) yield record(id, value);
        }

        const hasKeys = (obj, keys) => obj != null && keys.every(key => obj[key] !== undefined);
        const Filters = {
            byKeys: (...keys) => obj => hasKeys(obj, keys),
            byStrings: (...tokens) => obj => {
                if (typeof obj !== "function") return false;
                const source = Function.prototype.toString.call(obj);
                return tokens.every(token => source.includes(token));
            },
            byRegex: (pattern, select = value => value) => {
                const test = new RegExp(pattern.source, pattern.flags);
                return obj => {
                    const fn = select(obj);
                    test.lastIndex = 0;
                    return typeof fn === "function" && test.test(Function.prototype.toString.call(fn));
                };
            },
            byPrototypeKeys: (...keys) => obj => hasKeys(obj?.prototype, keys),
            byStoreName: name => obj => stores.entries[name] !== undefined && stores.entries[name] === obj,
            byDisplayName: name => obj => obj?.displayName === name,
            combine: (...filters) => (...args) => filters.every(filter => filter(...args)),
            not: filter => (...args) => !filter(...args)
        };

        function* matches(filter, options) {
            if (typeof filter !== "function") throw TypeError("Expected a module filter");
            const {searchExports, searchDefault = true, defaultExport = true, raw, withKey} = options;
            for (const mod of modules()) {
                const root = mod.exports;
                const test = obj => {
                    try { return filter(obj, mod, mod.id); }
                    catch { return false; }
                };
                if (test(root)) yield raw ? mod : withKey ? [mod, "exports"] : root;
                const keys = searchExports ? Object.keys(root)
                    : searchDefault && Object.hasOwn(root, "default") ? ["default"] : [];
                for (const key of keys) {
                    let value;
                    try { value = root[key]; } catch { continue; }
                    if (value == null || value === root || !test(value)) continue;
                    if (raw) yield mod;
                    else if (!defaultExport && key === "default") yield withKey ? [mod, "exports"] : root;
                    else yield withKey ? [root, key] : value;
                }
            }
        }
        function getModule(filter, options = {}) {
            const results = matches(filter, options);
            if (options.first === false) return Array.from(results);
            const hit = results.next();
            if (hit.done && options.fatal) throw Error("No matching module in this plugin worker");
            return hit.value;
        }
        function waitForModule(filter, options = {}) {
            const { signal, fatal } = options;
            return new Promise((resolve, reject) => {
                const query = { ...options, first: true, fatal: false };
                let unsubscribe;
                function stop() {
                    moduleWaiters.delete(cancel);
                    signal?.removeEventListener("abort", cancel);
                    unsubscribe?.();
                }
                function cancel() {
                    stop();
                    if (fatal) reject(Error("Module lookup cancelled in the plugin worker"));
                    else resolve(undefined);
                }
                function search() {
                    const result = getModule(filter, query);
                    if (result === undefined) return false;
                    stop();
                    resolve(result);
                    return true;
                }
                if (signal?.aborted) return cancel();
                if (search()) return;
                if (moduleWaiters.size >= 128) throw RangeError("Too many pending module requests");
                signal?.addEventListener("abort", cancel, { once: true });
                moduleWaiters.add(cancel);
                unsubscribe = globalThis.VencordHost?.modules?.subscribe?.(search);
            });
        }
        function by(filter, all) {
            return (...args) => {
                const options = typeof args.at(-1) === "object" ? args.pop() : {};
                return getModule(filter(...args), all ? {...options, first:false} : options);
            };
        }
        const query = options => getModule(options.filter, options);
        return {
            Filters, getModule, waitForModule, Stores: stores.entries,
            getStore: name => stores.entries[name],
            getModules: (filter, options) => getModule(filter, {...options, first:false}),
            getByKeys: by(Filters.byKeys, false),
            getAllByKeys: by(Filters.byKeys, true),
            getByStrings: by(Filters.byStrings, false),
            getAllByStrings: by(Filters.byStrings, true),
            getByRegex: (regex, options) => getModule(Filters.byRegex(regex), options),
            getAllByRegex: (regex, options) => getModule(Filters.byRegex(regex), {...options, first:false}),
            getByPrototypeKeys: by(Filters.byPrototypeKeys, false),
            getAllByPrototypeKeys: by(Filters.byPrototypeKeys, true),
            getWithKey: (filter, options) =>
                getModule(filter, {searchExports:true, ...options, withKey:true}) ?? [undefined, undefined],
            getBulk: (...queries) => queries.map(query),
            getBulkKeyed: queries => Object.fromEntries(
                Object.entries(queries).map(([key, options]) => [key, query(options)]))
        };
    })();
)MODULES"
