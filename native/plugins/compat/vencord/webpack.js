// SPDX-License-Identifier: Apache-2.0
// The same registry backs both plugin APIs. Vencord also checks one level
// of named exports by default and returns null for a missing module.
const registry = globalThis.BdApi.Webpack;
export const filters = {
    byProps: registry.Filters.byKeys,
    byStoreName: registry.Filters.byStoreName
};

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
