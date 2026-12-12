// SPDX-License-Identifier: Apache-2.0
// Both API surfaces use the same reconciler as the mounted plugin.
import React from "react";

function shallow(a, b) {
    if (Object.is(a, b)) return true;
    if (!a || !b || typeof a !== "object" || typeof b !== "object") return false;
    if (Object.getPrototypeOf(a) !== Object.getPrototypeOf(b)) return false;
    if (a instanceof Date) return a.getTime() === b.getTime();
    if (a instanceof Map || a instanceof Set) {
        if (a.size !== b.size) return false;
        for (const k of a.keys())
            if (!b.has(k) || (a instanceof Map && !Object.is(a.get(k), b.get(k)))) return false;
        return true;
    }
    if (Array.isArray(a) && a.length !== b.length) return false;
    const keys = Object.keys(a);
    return keys.length === Object.keys(b).length &&
        keys.every(key => Object.hasOwn(b, key) && Object.is(a[key], b[key]));
}

export function useForceUpdate() {
    return React.useReducer(n => n + 1, 0);
}

function sameList(a, b) {
    return a === b || (a != null && b != null && a.length === b.length &&
        a.every((value, i) => Object.is(value, b[i])));
}

export function useStateFromStores(stores, select, dependencies, compare = Object.is) {
    const [, refresh] = useForceUpdate();
    const state = React.useRef();
    const list = Array.isArray(stores) ? stores : [stores];
    const equal = compare === true ? shallow : compare;
    const previous = state.current;
    const changed = !previous || !sameList(previous.list, list);
    if (changed) {
        state.current = { list: list.slice(), select, equal, dependencies, value: select() };
    } else {
        previous.equal = equal;
        if (dependencies == null || !sameList(previous.dependencies, dependencies)) {
            previous.select = select;
            previous.dependencies = dependencies;
            const value = select();
            if (!equal(previous.value, value)) previous.value = value;
        }
    }

    // Keep subscriptions stable across renders, even for a new array literal.
    // Install before layout effects can emit the first change.
    const current = state.current;
    React.useInsertionEffect(() => {
        const attached = [];
        function update() {
            if (state.current !== current) return;
            const next = current.select();
            if (current.equal(current.value, next)) return;
            current.value = next;
            refresh();
        }
        function detach() {
            for (const store of attached) store.removeChangeListener(update);
        }
        try {
            for (const store of new Set(current.list)) {
                if (typeof store?.removeChangeListener !== "function")
                    throw TypeError("Expected a subscribable store");
                store.addChangeListener(update);
                attached.push(store);
            }
        } catch (error) {
            detach();
            throw error;
        }
        return detach;
    }, [current]);
    return current.value;
}

// Subscribe to the serialized value. Parsing on every snapshot read would
// give objects a new identity and cause endless external-store updates.
export function useData(key, read, watch) {
    const subscribe = React.useCallback(listener => watch(key, listener), [key, watch]);
    const snapshot = React.useCallback(() => read(key), [key, read]);
    const raw = React.useSyncExternalStore(subscribe, snapshot);
    return React.useMemo(() => raw === undefined ? undefined : JSON.parse(raw), [raw]);
}
