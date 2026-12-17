// SPDX-License-Identifier: Apache-2.0
// Only worker-owned exports participate. Keep the dispatcher first so a
// metadata-only BetterDiscord listener can start without loading React.
R"MODULES(
    const moduleWaiters = new Set();
    let menuWaiters = 0;
    const updatePending = () => reportPending(Math.min(128, moduleWaiters.size + menuWaiters));
    // Focus belongs to a single add-on. A layer may consume an already
    // registered shortcut, but cannot register keys or see another worker.
    const focusLayers = (() => {
        let top;
        const entries = new Map();
        function remove(id) {
            if (!entries.delete(id)) return false;
            if (top?.id === id) top = Array.from(entries.values()).pop();
            return true;
        }
        function add(id, handler) {
            if (typeof id !== "string" || !id || id.length > 128 || typeof handler !== "function")
                throw TypeError("Expected a focus layer name and handler");
            if (entries.size >= 32 && !entries.has(id)) throw RangeError("Too many focus layers");
            const entry = {id, handler};
            entries.delete(id);
            entries.set(id, entry);
            top = entry;
            return () => entries.get(id) === entry && remove(id);
        }
        const api = {
            add, remove,
            get locks() { return Array.from(entries.keys()); },
            toggleLayer(id, handler) {
                if (remove(id)) return false;
                add(id, handler);
                return true;
            }
        };
        return {
            api,
            handle(event) {
                if (!top) return false;
                top.handler(event);
                return true;
            },
            clear() { entries.clear(); top = undefined; }
        };
    })();
    const webpack = (() => {
        const records = new Map();
        // Source lookups describe the implementations supplied by this worker.
        // Keep factories out of the raw records exposed to add-ons.
        const moduleSources = new WeakMap();
        const components = new WeakSet();
        // Bundlers rename the props parameter. A query made entirely of
        // member reads can follow that binding across minification, but
        // only on a real, registered implementation. Keep other strings,
        // regular expressions and arbitrary plugin functions literal.
        function propQuery(tokens) {
            if (tokens.length < 2 || tokens.length > 32) return;
            let binding;
            const fields = new Set();
            for (const token of tokens) {
                if (typeof token !== "string" || token.length > 128) return;
                const member = /^([A-Za-z_$][\w$]*)\.([A-Za-z_$][\w$]*)$/.exec(token);
                if (!member || (binding && binding !== member[1])) return;
                binding = member[1];
                fields.add(member[2]);
            }
            if (fields.size < 2) return;
            return (fn, source) => {
                if (!components.has(fn)) return false;
                const parameter = /^(?:function(?:\s+[\w$]+)?\s*)?\(?\s*([A-Za-z_$][\w$]*)\s*(?:\)|=>)/.exec(source)?.[1];
                if (!parameter) return false;
                const members = new Set();
                for (const read of source.matchAll(/(?:^|[^\w$.])([A-Za-z_$][\w$]*)\.([A-Za-z_$][\w$]*)/g))
                    if (read[1] === parameter) members.add(read[2]);
                for (const field of fields) if (!members.has(field)) return false;
                return true;
            };
        }
        // Just the module's own, published component definitions. Capture
        // functions when the provider registers so later patches keep their
        // original lookup identity. Do not traverse props or run getters.
        function definitions(owner, implementation) {
            if (!owner.declarations && typeof implementation !== "function" || moduleSources.has(owner)) return;
            const declared = new Set();
            const data = (object, key) => Object.getOwnPropertyDescriptor(object, key)?.value;
            const add = (value, depth = 0) => {
                if (typeof value === "function") declared.add(value);
                else if (value && typeof value === "object" && depth < 3) {
                    const kind = data(value, "$$typeof");
                    if (kind === Symbol.for("react.memo")) add(data(value, "type"), depth + 1);
                    if (kind === Symbol.for("react.forward_ref")) add(data(value, "render"), depth + 1);
                }
            };
            if (typeof implementation === "function") add(implementation);
            const bindings = owner.declarations;
            if (bindings) for (const key of Object.keys(bindings)) add(data(bindings, key));
            if (bindings) for (const fn of declared) components.add(fn);
            moduleSources.set(owner, { declared });
        }
        function moduleSource(owner) {
            const entry = moduleSources.get(owner);
            if (!entry?.declared?.size && !entry?.text) return;
            if (!entry.text) {
                entry.text = Array.from(entry.declared, fn => Function.prototype.toString.call(fn)).join("\n");
                entry.declared = undefined;
            }
            return entry.text;
        }
        function record(id, exports, implementation = exports, declarations) {
            if (records.get(id)?.exports !== exports) {
                const mod = { id, exports, loaded: true };
                if (declarations) mod.declarations = declarations;
                records.set(id, mod);
            }
            const entry = records.get(id);
            definitions(entry, implementation);
            return entry;
        }
        let highlighter;
        const codeTools=()=>highlighter??=loadSyntax();
        const syntax=Object.freeze({
            resolveLang: id => codeTools().resolveLang(id),
            getGrammar: async id => codeTools().getGrammar(id)
        });
)MODULES"
#include "public_values.inc"
#include "external_store.inc"
#include "node_util.inc"
R"MODULES(
        function* modules() {
            yield record("dispatcher", flux.dispatcher);
            yield record("focus-layers", focusLayers.api);
            if (flux.api) yield record("flux", flux.api);
            yield record("external-store", stateTools ??= externalStoreModule(), externalStoreModule);
            yield record("syntax", syntax);
            yield record("util", utilities ??= utilityModule(), utilityModule);
            yield record("relative-time", relativeClock.api);
            yield record("snowflakes", snowflakes);
            yield record("usernames", usernames);
            yield record("icon-utils", iconUtils);
            yield record("channel-types", channelTypes);
            yield record("permission-bits", permissionBits);
            for (const [name, store] of Object.entries(stores.entries))
                yield record("store:" + name, store);
            const extra = globalThis.VencordHost?.modules;
            if (extra) for (const [id, value] of extra) yield record(id, value);
            yield record("react", react().React);
            yield record("react-dom", react().ReactDOM);
            const surfaces = react().surfaces;
            // Native component modules name their actual bindings in their
            // export table. Use that same object for lookup and patch identity.
            if (surfaces) for (const [id, bindings, implementation] of surfaces.modules)
                yield record(id, bindings, implementation, bindings);
        }

        const hasKeys = (obj, keys) => obj != null && keys.every(key => obj[key] !== undefined);
        const Filters = {
            byKeys: (...keys) => obj => hasKeys(obj, keys),
            bySource: (...queries) => {
                const tests = queries.map(q => q instanceof RegExp ? new RegExp(q.source, q.flags) : String(q));
                return (_, record) => {
                    const text = moduleSource(record);
                    if (!text) return false;
                    return tests.every(test => {
                        if (typeof test === "string") return text.includes(test);
                        test.lastIndex = 0;
                        return test.test(text);
                    });
                };
            },
            byStrings: (...tokens) => {
                const props = propQuery(tokens);
                return obj => {
                    if (typeof obj !== "function") return false;
                    const source = components.has(obj) ? Function.prototype.toString.call(obj) : String(obj);
                    return tokens.every(token => source.includes(token)) || !!props?.(obj, source);
                };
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
        function remap(primary, selectors, fallback) {
            const result = Object.create(null);
            const remaining = new Map(Object.entries(selectors));
            const sources = new Map();
            mappedExports.set(result, sources);
            function visit(exports) {
                if (exports == null) return;
                for (const key of Object.keys(exports)) {
                    if (!remaining.size) break;
                    if (!Object.hasOwn(exports, key)) continue;
                    let value;
                    try { value = exports[key]; } catch { continue; }
                    for (const [alias, accept] of remaining) {
                        try { if (!accept(value)) continue; }
                        catch { continue; }
                        Object.defineProperty(result, alias, {
                            enumerable: true,
                            get: () => exports[key],
                            set: next => { exports[key] = next; }
                        });
                        sources.set(alias, [exports, key]);
                        remaining.delete(alias);
                    }
                }
            }
            visit(primary);
            if (remaining.size && fallback !== primary) visit(fallback);
            return result;
        }
        function declaration(mod, filter, withKey) {
            // Only component providers publish named bindings. Never treat
            // a client factory, store or dispatcher as inspectable source.
            const bindings = mod.declarations;
            if (!bindings) return;
            for (const name of Object.keys(bindings)) {
                try {
                    const value = bindings[name];
                    if (filter(value)) return withKey ? [bindings, name] : value;
                } catch { /* optional bindings may have throwing getters */ }
            }
        }
        function mapping(mod, value, options) {
            if (!options.mapDeclarations) return remap(value, options.map);
            if (!options.mapExports) return remap(mod.declarations, options.map);
            return remap(value, options.map, mod.declarations);
        }
        function* matches(filter, options, source = modules()) {
            if (typeof filter !== "function") throw TypeError("Expected a module filter");
            const {searchExports, searchDefault = true, defaultExport = true, raw, withKey, map, declarationFilter} = options;
            for (const mod of source) {
                if ((declarationFilter || (map && options.mapDeclarations && !options.mapExports)) &&
                    !mod.declarations) continue;
                const root = mod.exports;
                const test = obj => {
                    try { return filter(obj, mod, mod.id); }
                    catch { return false; }
                };
                if (test(root)) {
                    if (declarationFilter) {
                        const binding = declaration(mod, declarationFilter, withKey);
                        if (binding !== undefined) yield binding;
                    } else yield map ? mapping(mod, root, options) : raw ? mod : withKey ? [mod, "exports"] : root;
                    continue;
                }
                const keys = searchExports ? Object.keys(root)
                    : searchDefault && Object.hasOwn(root, "default") ? ["default"] : [];
                for (const key of keys) {
                    let value;
                    try { value = root[key]; } catch { continue; }
                    if (value == null || value === root || !test(value)) continue;
                    if (declarationFilter) {
                        const binding = declaration(mod, declarationFilter, withKey);
                        if (binding !== undefined) yield binding;
                        break;
                    }
                    if (map) yield mapping(mod, raw || (!defaultExport && key === "default") ? root : value, options);
                    else if (raw) yield mod;
                    else if (!defaultExport && key === "default") yield withKey ? [mod, "exports"] : root;
                    else yield withKey ? [root, key] : value;
                }
            }
        }
)MODULES"
R"MODULES(
        function getModule(filter, options = {}) {
            if (options.firstId != null && options.first !== false) {
                const mod = getById(options.firstId, {raw:true});
                if (mod) {
                    const selected = matches(filter, options, [mod]).next();
                    if (!selected.done) return selected.value;
                }
            }
            const results = matches(filter, options);
            if (options.first === false) {
                const all = Array.from(results);
                if (!all.length && options.fatal) throw Error("No matching module in this plugin worker");
                return all;
            }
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
                    if (moduleWaiters.delete(cancel)) updatePending();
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
                updatePending();
                try { unsubscribe = globalThis.VencordHost?.modules?.subscribe?.(search); }
                catch (error) { stop(); throw error; }
                if (!moduleWaiters.has(cancel)) unsubscribe?.();
            });
        }
        function getById(id, { raw, fatal } = {}) {
            const key = String(id);
            // Iterate live providers. The identity cache can still contain a
            // module that a provider has already retired.
            for (const mod of modules()) {
                if (String(mod.id) === key) return raw ? mod : mod.exports;
            }
            if (fatal) throw Error("Module " + key + " is unavailable in this plugin worker");
        }
        // Keep enumeration lazy. A plugin asking only for the dispatcher
        // should not initialize the React tree or any optional surfaces.
        const catalogue = new Proxy(Object.create(null), {
            get: (_, id) => typeof id === "string" ? getById(id, {raw:true}) : undefined,
            has: (_, id) => typeof id === "string" && !!getById(id, {raw:true}),
            ownKeys: () => [...new Set(Array.from(modules(), mod => String(mod.id)))],
            getOwnPropertyDescriptor(_, id) {
                if (typeof id !== "string") return;
                const value = getById(id, {raw:true});
                if (value) return { value, configurable: true, enumerable: true };
            },
            set: () => false, deleteProperty: () => false, defineProperty: () => false,
            preventExtensions: () => false, setPrototypeOf: () => false
        });
        function getMangled(filter, mapping, options = {}) {
            if (options.mapDeclarations) {
                const test = typeof filter === "number" ? (_, mod) => String(mod.id) === String(filter) :
                    typeof filter === "function" ? filter :
                    Filters.bySource(...(Array.isArray(filter) ? filter : [filter]));
                return getModule(test, {...options, first:true, withKey:false, raw:true, map:mapping}) ?? {};
            }
            let target;
            if (typeof filter === "number") {
                target = getById(filter, {fatal: options.fatal});
            } else {
                const test = typeof filter === "function" ? filter :
                    Filters.bySource(...(Array.isArray(filter) ? filter : [filter]));
                const hit = getModule(test, {...options, first:true, withKey:false, map:undefined});
                target = options.raw ? hit?.exports : hit;
            }
            return target == null ? {} : remap(target, mapping);
        }
        function getProxy(filter, options = {}) {
            return utils.cache.proxy(() => getModule(filter, {...options, fatal:true}), options.typeofIsObject);
        }
        function getMangledProxy(filter, mapping, options = {}) {
            return utils.cache.proxy(() => getMangled(filter, mapping, {...options, fatal:true}), true);
        }
        function by(filter, all) {
            return (...args) => {
                const last = args.at(-1);
                const options = last && typeof last === "object" && !(last instanceof RegExp) ? args.pop() : {};
                return getModule(filter(...args), all ? {...options, first:false} : options);
            };
        }
        // Resolve a bundle of requests in one traversal. Several plugins
        // destructure the returned arrays even when no provider is available.
        // A failed lookup must not manufacture a Discord module.
        function getBulk(...queries) {
            const output = new Array(queries.length);
            const waiting = new Set();
            for (let i = 0; i < queries.length; i++) {
                const q = queries[i];
                if (typeof q?.filter !== "function") throw TypeError("Expected a module filter");
                if (q.all || q.first === false) output[i] = [];
                else if (q.firstId != null) {
                    const preferred = getById(q.firstId, {raw:true});
                    if (preferred) {
                        const hit = matches(q.filter, q, [preferred]).next();
                        if (!hit.done) { output[i] = hit.value; continue; }
                    }
                }
                waiting.add(i);
            }
            if (!waiting.size) return output;
            for (const mod of modules()) {
                for (const i of waiting) {
                    const q = queries[i];
                    for (const value of matches(q.filter, q, [mod])) {
                        if (q.all || q.first === false) {
                            output[i].push(value);
                            // all collects matching modules. first:false also
                            // supports callers enumerating individual exports.
                            if (q.all) break;
                        } else {
                            output[i] = value;
                            waiting.delete(i);
                            break;
                        }
                    }
                }
                if (!waiting.size) break;
            }
            for (const i of waiting) {
                const q = queries[i];
                if (output[i]?.length) continue;
                if (q.fatal) throw Error("No matching module in this plugin worker");
                if (q.map && !q.all && q.first !== false) output[i] = {};
            }
            return output;
        }
        function getBulkKeyed(queries) {
            const keys = Object.keys(queries);
            const values = getBulk(...keys.map(key => queries[key]));
            return Object.fromEntries(keys.map((key, i) => [key, values[i]]));
        }
        function getWithKey(filter, { target, ...options } = {}) {
            if (typeof filter !== "function") throw TypeError("Expected a module filter");
            if (target == null)
                return getModule(filter, {searchExports:true, ...options, withKey:true}) ?? [undefined, undefined];
            return [target, Object.keys(target).find(key => {
                try { return filter(target[key]); } catch { return false; }
            })];
        }
        return {
            Filters, getModule, waitForModule, Stores: stores.entries,
            getById, getMangled, getProxy, getMangledProxy, modules: catalogue,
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
            getWithKey, getBulk, getBulkKeyed
        };
    })();
)MODULES"
