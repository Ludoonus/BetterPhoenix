// SPDX-License-Identifier: Apache-2.0
// The same registry backs both plugin APIs. Vencord also checks one level
// of named exports by default and returns null for a missing module.
const registry = globalThis.BdApi.Webpack;
export const filters = {
    byProps: registry.Filters.byKeys,
    byCode: (...tokens) => value => {
        if (typeof value !== "function") return false;
        const source = Function.prototype.toString.call(value);
        return tokens.every(token => typeof token === "string" ? source.includes(token) : token.test(source));
    },
    componentByCode: (...tokens) => {
        const matches = filters.byCode(...tokens);
        return value => matches(value?.render || value?.type || value);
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
    published.set(id, record);
    return () => { if (published.get(id) === record) published.delete(id); };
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

export function proxyLazyWebpack(factory) {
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

export function findCssClassesLazy(...props) {
    return proxyLazyWebpack(() => find(value =>
        props.every(key => typeof value?.[key] === "string")));
}

export function findByPropsLazy(...props) {
    return findLazy(filters.byProps(...props));
}
