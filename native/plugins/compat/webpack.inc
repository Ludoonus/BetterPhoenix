// SPDX-License-Identifier: Apache-2.0
// Only worker-owned exports participate. Keep the dispatcher first so a
// metadata-only BetterDiscord listener can start without loading React.
R"MODULES(
    const webpack = (() => {
        const records = new Map();
        function record(id, exports) {
            if (!records.has(id)) records.set(id, { id, exports, loaded: true });
            return records.get(id);
        }
        function* modules() {
            yield record("dispatcher", flux.dispatcher);
            for (const [name, store] of Object.entries(stores.entries))
                yield record("store:" + name, store);
            const extra = globalThis.VencordHost?.modules;
            if (extra) for (const [id, value] of extra) yield record(id, value);
            yield record("react", react().React);
            yield record("react-dom", react().ReactDOM);
        }

        const hasKeys = (obj, keys) => obj != null && keys.every(key => obj[key] !== undefined);
        const Filters = {
            byKeys: (...keys) => obj => hasKeys(obj, keys),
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
        function by(filter, all) {
            return (...args) => {
                const options = typeof args.at(-1) === "object" ? args.pop() : {};
                return getModule(filter(...args), all ? {...options, first:false} : options);
            };
        }
        const query = options => getModule(options.filter, options);
        return {
            Filters, getModule, Stores: stores.entries,
            getStore: name => stores.entries[name],
            getModules: (filter, options) => getModule(filter, {...options, first:false}),
            getByKeys: by(Filters.byKeys, false),
            getAllByKeys: by(Filters.byKeys, true),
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
