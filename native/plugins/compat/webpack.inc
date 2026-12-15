// SPDX-License-Identifier: Apache-2.0
// Only worker-owned exports participate. Keep the dispatcher first so a
// metadata-only BetterDiscord listener can start without loading React.
R"MODULES(
    const moduleWaiters = new Set();
    const webpack = (() => {
        const records = new Map();
        // Source lookups describe the implementations supplied by this worker.
        // Keep factories out of the raw records exposed to add-ons.
        const implementations = new WeakMap();
        function record(id, exports, implementation = exports) {
            if (records.get(id)?.exports !== exports) records.set(id, { id, exports, loaded: true });
            const entry = records.get(id);
            if (typeof implementation === "function") implementations.set(entry, implementation);
            return entry;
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
            if (surfaces) for (const entry of surfaces.modules) yield record(...entry);
        }

        const hasKeys = (obj, keys) => obj != null && keys.every(key => obj[key] !== undefined);
        const Filters = {
            byKeys: (...keys) => obj => hasKeys(obj, keys),
            bySource: (...queries) => {
                const tests = queries.map(q => q instanceof RegExp ? new RegExp(q.source, q.flags) : String(q));
                return (_, record) => {
                    const factory = implementations.get(record);
                    if (!factory) return false;
                    const text = Function.prototype.toString.call(factory);
                    return tests.every(test => {
                        if (typeof test === "string") return text.includes(test);
                        test.lastIndex = 0;
                        return test.test(text);
                    });
                };
            },
            byStrings: (...tokens) => obj => {
                if (typeof obj !== "function") return false;
                const source = String(obj);
                return tokens.every(token => source.includes(token));
            },
            byRegex: (pattern, select = value => value) => {
                const test = new RegExp(pattern.source, pattern.flags);
                return obj => {
                    const fn = select(obj);
                    test.lastIndex = 0;
                    return typeof fn === "function" && test.test(String(fn));
                };
            },
            byPrototypeKeys: (...keys) => obj => hasKeys(obj?.prototype, keys),
            byStoreName: name => obj => stores.entries[name] !== undefined && stores.entries[name] === obj,
            byDisplayName: name => obj => obj?.displayName === name,
            combine: (...filters) => (...args) => filters.every(filter => filter(...args)),
            not: filter => (...args) => !filter(...args)
        };

        // The mapped names are live descriptors: patching the alias must
        // change the export used by the mounted component and vice versa.
        function remap(exports, selectors) {
            const result = Object.create(null);
            const remaining = new Map(Object.entries(selectors));
            const sources = new Map();
            mappedExports.set(result, sources);
            for (const key of Object.keys(exports)) {
                if (!remaining.size) break;
                if (!Object.hasOwn(exports, key)) continue;
                // Optional exports can be throwing getters, just as in matches().
                let value;
                try { value = exports[key]; } catch { continue; }
                for (const [alias, accept] of remaining) {
                    if (!accept(value)) continue;
                    Object.defineProperty(result, alias, {
                        enumerable: true,
                        get: () => exports[key],
                        set: next => { exports[key] = next; }
                    });
                    sources.set(alias, [exports, key]);
                    remaining.delete(alias);
                }
            }
            return result;
        }
        function* matches(filter, options) {
            if (typeof filter !== "function") throw TypeError("Expected a module filter");
            const {searchExports, searchDefault = true, defaultExport = true, raw, withKey, map} = options;
            for (const mod of modules()) {
                const root = mod.exports;
                const test = obj => {
                    try { return filter(obj, mod, mod.id); }
                    catch { return false; }
                };
                if (test(root)) {
                    yield map ? remap(root, map) : raw ? mod : withKey ? [mod, "exports"] : root;
                    continue;
                }
                const keys = searchExports ? Object.keys(root)
                    : searchDefault && Object.hasOwn(root, "default") ? ["default"] : [];
                for (const key of keys) {
                    let value;
                    try { value = root[key]; } catch { continue; }
                    if (value == null || value === root || !test(value)) continue;
                    if (map) yield remap(raw || (!defaultExport && key === "default") ? root : value, map);
                    else if (raw) yield mod;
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
                    if (moduleWaiters.delete(cancel)) reportPending(moduleWaiters.size);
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
                // The filter itself can abort before we install the listener.
                if (signal?.aborted) return cancel();
                if (moduleWaiters.size >= 128) throw RangeError("Too many pending module requests");
                signal?.addEventListener("abort", cancel, { once: true });
                moduleWaiters.add(cancel);
                reportPending(moduleWaiters.size);
                try { unsubscribe = globalThis.VencordHost?.modules?.subscribe?.(search); }
                catch (error) { stop(); throw error; }
                if (!moduleWaiters.has(cancel)) unsubscribe?.();
            });
        }
        function by(filter, all) {
            return (...args) => {
                const last = args.at(-1);
                const options = last && typeof last === "object" && !(last instanceof RegExp) ? args.pop() : {};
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
            getBySource: by(Filters.bySource, false),
            getAllBySource: by(Filters.bySource, true),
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
