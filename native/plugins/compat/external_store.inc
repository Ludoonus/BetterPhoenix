// SPDX-License-Identifier: Apache-2.0
// A worker-local external store. No account state, subscriptions or React
// objects cross the worker boundary. Only using a hook loads the renderer.
R"STORES(
        function externalStoreModule() {
            function createStore(initialize) {
                if (initialize === undefined) return createStore;
                if (typeof initialize !== "function") throw TypeError("Expected a state initializer");
                let state;
                const listeners = new Set();
                function setState(update, replace) {
                    const next = typeof update === "function" ? update(state) : update;
                    if (Object.is(next, state)) return;
                    const previous = state;
                    state = (replace ?? (next === null || typeof next !== "object"))
                        ? next : { ...state, ...next };
                    for (const notify of listeners) notify(state, previous);
                }
                function subscribe(fn) {
                    if (typeof fn !== "function") throw TypeError("Expected a store listener");
                    if (!listeners.has(fn) && listeners.size >= 4096) throw RangeError("Store listener limit");
                    listeners.add(fn);
                    return () => listeners.delete(fn);
                }
                const api = {
                    getState: () => state, setState, subscribe,
                    getInitialState: () => initial, destroy: () => listeners.clear()
                };
                const initial = initialize(setState, api.getState, api);
                state = initial;
                return api;
            }

            function useSyncExternalStoreWithSelector(subscribe, snapshot, initial, selector, equal) {
                const { useRef, useMemo, useSyncExternalStore, useLayoutEffect } = react().React;
                const previous = useRef();
                const read = useMemo(() => {
                    let cached, value, ready = false;
                    return current => {
                        if (ready && Object.is(cached, current)) return value;
                        const next = selector(current);
                        const prior = ready ? value : previous.current?.value;
                        if (!(ready || previous.current) || !equal(prior, next)) value = next;
                        else value = prior;
                        ready = true;
                        cached = current;
                        return value;
                    };
                }, [snapshot, initial, selector, equal]);
                const selected = useSyncExternalStore(subscribe, () => read(snapshot()),
                    initial ? () => read(initial()) : undefined);
                useLayoutEffect(() => { previous.current = { value: selected }; }, [selected]);
                return selected;
            }
            const identity = value => value;
            function useStore(api, selector = identity, equalityFn = Object.is) {
                const value = useSyncExternalStoreWithSelector(api.subscribe, api.getState,
                    api.getInitialState, selector, equalityFn);
                react().React.useDebugValue(value);
                return value;
            }
            function create(initialize) {
                if (initialize === undefined) return create;
                const api = createStore(initialize);
                const bound = (selector, equal) => useStore(api, selector, equal);
                return Object.assign(bound, api);
            }
            function subscribeWithSelector(initialize) {
                return (set, get, api) => {
                    const subscribe = api.subscribe;
                    api.subscribe = (select, listener, options = {}) => {
                        if (listener === undefined) return subscribe(select);
                        const equal = options.equalityFn ?? Object.is;
                        let current = select(api.getState());
                        if (options.fireImmediately) listener(current, current);
                        return subscribe(state => {
                            const next = select(state);
                            if (equal(current, next)) return;
                            const previous = current;
                            current = next;
                            listener(current, previous);
                        });
                    };
                    return initialize(set, get, api);
                };
            }
            return { create, useStore, createStore, subscribeWithSelector, useSyncExternalStoreWithSelector };
        }
        let stateTools;
)STORES"
