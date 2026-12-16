// SPDX-License-Identifier: Apache-2.0
// This closure is shared by the worker's plugin APIs. There is no global
// application event bus or cross-worker sharing of JavaScript objects.
R"FLUX(
    const flux = (() => {
        const listeners = new Map();
        const queue = [];
        let count = 0, draining = false, dispatching = false, routeChanged;
        function report(type, error) {
            try { console.error("Flux " + type, String(error)); } catch {}
        }
        function call(type, fn, event) {
            try {
                const result = fn(event);
                if (result instanceof Promise) result.catch(error => report(type, error));
            } catch (error) { report(type, error); }
        }
        // Snapshot registration order. A callback can request its dependencies
        // first, and a nested action starts a fresh pass after this one.
        const registered = new Map();
        let serial = 0, pending;
        function dispatchRegistered(type, event, snapshot) {
            const active = new Set(), done = new Set();
            pending = id => {
                if (done.has(id)) return;
                if (active.has(id)) throw Error("Circular Flux dependency");
                const fn = snapshot?.get(id);
                if (!fn) throw Error("Unknown Flux token");
                if (active.size >= 128) throw RangeError("Flux dependency depth");
                active.add(id);
                try { call(type, fn, event); }
                finally { active.delete(id); done.add(id); }
            };
            try { if (snapshot) for (const id of snapshot.keys()) pending(id); }
            finally { pending = undefined; }
        }
        function emit(event) {
            if (globalThis.VencordHost?.dispatch) globalThis.VencordHost.dispatch(event);
            else if (renderer) renderer.ReactDOM.flushSync(() => dispatcher.dispatch(event));
            else dispatcher.dispatch(event);
        }
        function enqueue(item) {
            // Keep secondary dispatches behind the current listener snapshot.
            // Bound the whole drain, including a handler that enqueues itself.
            if (queue.length >= 1024) throw RangeError("Too many nested Flux actions");
            queue.push(item);
            if (draining) return;
            draining = true;
            try {
                for (let i = 0; i < queue.length; i++) {
                    const {type, event, after} = queue[i];
                    if (after) { call("wait", after); continue; }
                    if (dispatcher._interceptors.length) {
                        let cancelled = false;
                        for (const fn of dispatcher._interceptors.slice(0, 1024)) {
                            try { if (fn(event) === true) { cancelled = true; break; } }
                            catch (error) { report(type, error); }
                        }
                        if (cancelled) continue;
                    }
                    const callbacks = registered.size ? new Map(registered) : null;
                    const group = listeners.get(type);
                    const targets = group ? [...group] : [];
                    dispatching = true;
                    try {
                        // The store is current when the first plugin handler runs.
                        let selected = false;
                        try { selected = stores.dispatch(type, event); }
                        catch (error) { report(type, error); }
                        if (callbacks) dispatchRegistered(type, event, callbacks);
                        for (const fn of targets) call(type, fn, event);
                        // The reducer rejects stale, unknown and duplicate routes.
                        // Deliver only after the store and all Flux subscribers agree.
                        if (selected && routeChanged) call("onSwitch", routeChanged);
                    } finally { dispatching = false; }
                }
            } finally {
                queue.length = 0;
                draining = false;
            }
        }
        const dispatcher = {
            _interceptors: [],
            addInterceptor(fn) {
                if (typeof fn !== "function") throw TypeError("Expected a Flux interceptor");
                if (this._interceptors.length >= 1024) throw RangeError("Too many interceptors");
                this._interceptors.push(fn);
                return () => {
                    const i = this._interceptors.indexOf(fn);
                    if (i >= 0) this._interceptors.splice(i, 1);
                };
            },
            _dispatch(event) { return dispatcher.dispatch(event); },
            register(callback) {
                if (typeof callback !== "function") throw TypeError("Expected a dispatch callback");
                if (registered.size >= 4096) throw RangeError("Too many Flux callbacks");
                const id = "ID_" + (++serial);
                registered.set(id, callback);
                return id;
            },
            unregister(id) {
                if (!registered.delete(id)) throw Error("Unknown Flux token");
            },
            waitFor(ids) {
                if (!pending || !Array.isArray(ids)) throw Error("Use waitFor during dispatch");
                for (const id of ids) pending(id);
            },
            subscribe(type, fn) {
                if (typeof type !== "string" || !type || typeof fn !== "function")
                    throw TypeError("Expected an event name and callback");
                let group = listeners.get(type);
                if (group?.has(fn)) return;
                if (count >= 4096) throw RangeError("Too many Flux subscriptions");
                if (!group) listeners.set(type, group = new Set());
                group.add(fn);
                count++;
            },
            unsubscribe(type, fn) {
                const group = listeners.get(type);
                if (!group?.delete(fn)) return;
                if (!group.size) listeners.delete(type);
                count--;
            },
            isDispatching() { return dispatching; },
            wait(fn) {
                if (typeof fn !== "function") throw TypeError("Expected a callback");
                enqueue({after: fn});
            },
            dispatch(event) {
                const type = event?.type ?? event?.eventType;
                if (typeof type !== "string" || !type) throw TypeError("Missing Flux event type");
                enqueue({type, event});
                return Promise.resolve();
            }
        };
        // Per-worker store constructors share the same dispatcher and tokens
        // as the built-in stores. A store can defer a notification by returning
        // false, or emit it explicitly without causing a second update.
        class Store {
            listeners = new Set();
            #token;
            #revision = 0;
            constructor(bus = dispatcher, handlers = {}) {
                this._dispatcher = bus;
                const actions = new Map(Object.entries(handlers));
                for (const fn of actions.values()) if (typeof fn !== "function")
                    throw TypeError("Expected a Flux action handler");
                this.#token = bus.register(event => {
                    const fn = actions.get(event.type ?? event.eventType);
                    if (!fn) return;
                    const revision = this.#revision;
                    if (fn.call(this, event) !== false && this.#revision === revision) this.emitChange();
                });
            }
            initialize() {}
            getName() { return this.constructor.displayName ?? this.constructor.name; }
            getDispatchToken() { return this.#token; }
            addChangeListener(fn) {
                if (typeof fn !== "function") throw TypeError("Expected a change listener");
                if (this.listeners.size >= 4096 && !this.listeners.has(fn)) throw RangeError("Too many store listeners");
                this.listeners.add(fn);
                return () => this.removeChangeListener(fn);
            }
            removeChangeListener(fn) { this.listeners.delete(fn); }
            addReactChangeListener(fn) { return this.addChangeListener(fn); }
            removeReactChangeListener(fn) { this.removeChangeListener(fn); }
            emitChange() {
                ++this.#revision;
                for (const fn of [...this.listeners]) call(this.getName(), fn);
            }
            destroy() {
                this.listeners.clear();
                if (this.#token !== undefined) {
                    this._dispatcher.unregister(this.#token);
                    this.#token = undefined;
                }
            }
        }
        function connectStores(sources, select) {
            const list = Array.from(sources);
            return Component => function Connected(props) {
                const api = react();
                const state = api.hooks.useStateFromStores(list, () => select(props), [props]);
                return api.React.createElement(Component, {...props, ...state});
            };
        }
        return {
            dispatcher, api: { Store, connectStores },
            navigation(plugin) {
                routeChanged = typeof plugin?.onSwitch === "function" ? () => plugin.onSwitch() : undefined;
                return !!routeChanged;
            },
            route() { if (routeChanged) call("onSwitch", routeChanged); },
            clear() {
                routeChanged = undefined;
                dispatcher._interceptors = [];
                stores.clear(); listeners.clear(); registered.clear(); queue.length = 0; count = 0;
            },
            voice(active) {
                const current=stores.voice(active);
                if (current.changed) emit({
                    type:"RTC_CONNECTION_STATE",
                    state:active ? "RTC_CONNECTED" : "RTC_DISCONNECTED"
                });
                return current.id;
            },
            media(state) {
                const event = {
                    type: "SPOTIFY_PLAYER_STATE",
                    track: state.active ? {
                        id: "", name: state.title, duration: state.duration, isLocal: true,
                        artists: state.artist ? [{name: state.artist, id: ""}] : [],
                        album: {id: "", name: state.album, image: state.cover ?
                            {url: "betterphoenix:media/cover", width: 80, height: 80} : null}
                    } : null,
                    device: state.active ? {is_active: true} : null,
                    position: state.position, isPlaying: state.playing, shuffle: state.shuffle,
                    volumePercent: state.volume, actual_repeat: state.repeat
                };
                // Flush UI changes only when the plugin loaded a renderer.
                emit(event);
            }
        };
    })();
)FLUX"
