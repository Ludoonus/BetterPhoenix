// SPDX-License-Identifier: Apache-2.0
// The same registry backs both plugin APIs. Vencord also checks one level
// of named exports by default and returns null for a missing module.
import { ComponentUnavailable, LazyComponent } from "./utils-lazyReact";

const registry = globalThis.BdApi.Webpack;
// Framework imports are registered synchronously before the first source module.
export const onceReady = Promise.resolve();
export const filters = {
    byProps: registry.Filters.byKeys,
    byClassNames: (...props) => value => value != null && typeof value === "object" &&
        props.every(name => typeof value[name] === "string"),
    byCode: (...tokens) => value => {
        if (typeof value !== "function") return false;
        const source = Function.prototype.toString.call(value);
        return tokens.every(token => {
            if (typeof token === "string") return source.includes(token);
            if (!(token instanceof RegExp)) return false;
            // Repeated lookups must not consume a plugin’s global or sticky regex.
            return new RegExp(token.source, token.flags).test(source);
        });
    },
    componentByCode: (...tokens) => {
        const matches = filters.byCode(...tokens);
        return value => {
            // React.memo and forwardRef can be nested. Do not traverse arbitrary object graphs.
            for (let depth = 0; value && depth < 16; depth++) {
                if (matches(value)) return true;
                if (!value.$$typeof) break;
                value = value.type ?? value.render;
            }
            return false;
        };
    },
    byStoreName: registry.Filters.byStoreName
};

// The native registry has stable export names instead of minified keys.
// Only resolve a complete named interface from one registered module.
export function mapMangledModuleLazy(_search, mapping) {
    const names = Object.keys(mapping);
    if (!names.length) throw TypeError("Expected named module exports");
    return proxyLazyWebpack(() => {
        for (const candidate of globalThis.VencordHost.components.values()) {
            if (names.every(name => Object.hasOwn(candidate, name)))
                return Object.fromEntries(names.map(name => [name, candidate[name]]));
        }
        throw Error("Unavailable native exports: " + names.join(", "));
    });
}

// A provider can publish exact lookup strings alongside a worker-local
// module. Only those descriptors are searchable. IDs never address files.
const published = new Map();
export function publishModule(id, exports, signatures) {
    if (published.has(id)) throw Error("Duplicate worker module");
    const record = { exports, signatures: new Set(signatures) };
    const modules = globalThis.VencordHost.modules;
    if (modules.has(id)) throw Error("Duplicate worker module");
    published.set(id, record);
    modules.set(id, exports);
    return () => {
        if (published.get(id) !== record) return;
        published.delete(id);
        if (modules.get(id) === exports) modules.delete(id);
    };
}
export function findModuleId(...tokens) {
    if (!tokens.length || !tokens.every(t => typeof t === "string" && t)) return;
    for (const [id, record] of published)
        if (tokens.every(t => record.signatures.has(t))) return id;
}
export function wreq(id) {
    const record = published.get(id);
    if (!record) throw Error("Unknown worker module");
    return record.exports;
}

// Phoenix has no webpack chunk runtime. A native provider may already
// expose the requested interface. Vencord's production result for an absent
// factory is false. A custom chunk matcher requires a real factory body.
export async function extractAndLoadChunks(code, matcher) {
    if (!Array.isArray(code) || !code.length || matcher !== undefined) return false;
    for (const { signatures } of published.values()) {
        if (code.every(token => typeof token === "string" ? signatures.has(token) :
            token instanceof RegExp && Array.from(signatures).some(signature =>
                new RegExp(token.source, token.flags).test(signature)))) return true;
    }
    return false;
}

export function extractAndLoadChunksLazy(code, matcher) {
    const load = () => extractAndLoadChunks(code, matcher);
    const lazy = globalThis.VencordHost.lazy;
    if (lazy?.makeLazy) return lazy.makeLazy(load);
    let pending;
    return () => pending ??= load();
}

export function findStore(name) {
    return registry.getStore(name) ?? null;
}

export function findStoreLazy(name) {
    return proxyLazyWebpack(() => findStore(name));
}

export function find(filter, { topLevelOnly = false } = {}) {
    return registry.getModule(filter, { searchExports: !topLevelOnly, searchDefault: false }) ?? null;
}

export function findAll(filter, { topLevelOnly = false } = {}) {
    return registry.getModules(filter, { searchExports: !topLevelOnly, searchDefault: false });
}

export function findBulk(...queries) {
    if (!queries.length) throw TypeError("Expected module filters");
    return queries.length === 1 ? find(queries[0]) : queries.map(query => find(query) ?? undefined);
}

export function findByProps(...props) {
    return find(filters.byProps(...props));
}

export function proxyLazyWebpack(factory, attempts) {
    const lazy = globalThis.VencordHost.lazy;
    if (lazy?.proxyLazy) return lazy.proxyLazy(factory, attempts);
    let value;
    function resolve() {
        if (value == null) value = factory();
        if (value == null) throw Error("Requested module is unavailable in this plugin worker");
        return value;
    }
    // A bound function is callable and constructible, with no fixed own
    // prototype property. Reflection can therefore follow the actual export.
    const target = (function () {}).bind(null);
    return new Proxy(target, {
        get: (_, prop) => Reflect.get(resolve(), prop),
        set: (_, prop, next) => Reflect.set(resolve(), prop, next),
        has: (_, prop) => Reflect.has(resolve(), prop),
        ownKeys: () => Reflect.ownKeys(resolve()),
        getOwnPropertyDescriptor(_, prop) {
            const descriptor = Reflect.getOwnPropertyDescriptor(resolve(), prop);
            return descriptor && { ...descriptor, configurable: true };
        },
        apply: (_, receiver, args) => Reflect.apply(resolve(), receiver, args),
        construct: (_, args) => Reflect.construct(resolve(), args)
    });
}

export function findLazy(filter) {
    return proxyLazyWebpack(() => find(filter));
}

export function waitFor(filter, callback) {
    if (typeof filter === "string") filter = filters.byProps(filter);
    else if (Array.isArray(filter)) filter = filters.byProps(...filter);
    if (typeof filter !== "function" || typeof callback !== "function")
        throw TypeError("Expected a module filter and callback");
    let remove;
    function search() {
        let id;
        const value = find((item, mod, moduleId) => {
            if (!filter(item, mod, moduleId)) return false;
            id = moduleId;
            return true;
        });
        if (value == null) return false;
        remove?.();
        callback(value, id);
        return true;
    }
    if (!search()) remove = globalThis.VencordHost.modules.subscribe(search);
}

export function findByCode(...tokens) {
    return find(filters.byCode(...tokens));
}

export function findByCodeLazy(...tokens) {
    return findLazy(filters.byCode(...tokens));
}

export function findComponentByCode(...tokens) {
    return find(filters.componentByCode(...tokens));
}

export function findComponentLazy(filter) {
    return LazyComponent(() => {
        const component = find(filter);
        if (!component) throw new ComponentUnavailable("The requested component is unavailable in this plugin worker.");
        return component;
    });
}

export function findComponentByCodeLazy(...tokens) {
    return findComponentLazy(filters.componentByCode(...tokens));
}

export function findExportedComponentLazy(...names) {
    return LazyComponent(() => {
        const component = findByProps(...names)?.[names[0]];
        if (!component) throw new ComponentUnavailable("Unavailable component export: " + names[0]);
        return component;
    });
}

export function findCssClasses(...props) {
    return find(filters.byClassNames(...props), { topLevelOnly: true }) ?? {};
}

export function findCssClassesLazy(...props) {
    return proxyLazyWebpack(() => findCssClasses(...props));
}

export function findByPropsLazy(...props) {
    return findLazy(filters.byProps(...props));
}
