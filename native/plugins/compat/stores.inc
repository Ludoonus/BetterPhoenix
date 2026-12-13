// SPDX-License-Identifier: Apache-2.0
// Store objects belong to one JS worker. Only a connected native provider
// can deliver real metadata. Local Flux actions stay in the same realm.
R"STORES(
    const stores = (() => {
        const entries = Object.create(null);
        const reducers = new Map();
        const cleanups = [];

        function register(name, type, store, apply, reset) {
            const listeners = new Set();
            Object.defineProperties(store, {
                getName: { value: () => name },
                addChangeListener: { value(fn) {
                    if (typeof fn !== "function") throw TypeError("Expected a change listener");
                    if (listeners.size >= 4096 && !listeners.has(fn)) throw RangeError("Too many store listeners");
                    listeners.add(fn);
                }},
                removeChangeListener: { value(fn) { listeners.delete(fn); } }
            });
            entries[name] = store;
            if (!reducers.has(type)) reducers.set(type, []);
            reducers.get(type).push(event => {
                if (!apply(event)) return;
                for (const fn of [...listeners]) {
                    try { fn(); }
                    catch (error) { console.error("Store " + name, String(error)); }
                }
            });
            cleanups.push(() => { listeners.clear(); reset(); });
        }

        let focused = false;
        const focusChange = Symbol();
        class WindowStore {
            static displayName = "WindowStore";
            isFocused() { return focused; }
        }
        register(WindowStore.displayName, focusChange, new WindowStore(), next => {
            if (next === focused) return false;
            focused = next;
            return true;
        }, () => { focused = false; });
        document.hasFocus = () => focused;

        // Keep track identity stable across timeline ticks. A local track
        // has no canonical id. Never manufacture one from the title.
        let track = null, signature, playing = false;
        class SpotifyStore {
            static displayName = "SpotifyStore";
            getTrack() { return track; }
        }
        function snapshot(input) {
            const album = input.album ?? {};
            const artists = (input.artists ?? []).map(artist => Object.freeze({
                id: artist.id || null, name: artist.name,
                ...(artist.external_urls?.spotify ? {
                    external_urls: Object.freeze({spotify: artist.external_urls.spotify})
                } : {})
            }));
            return Object.freeze({
                id: input.id || null, name: input.name, duration: input.duration,
                isLocal: !!input.isLocal, type: input.type,
                artists: Object.freeze(artists),
                album: Object.freeze({
                    id: album.id || null, name: album.name, type: album.type,
                    image: album.image ? Object.freeze({...album.image}) : null
                })
            });
        }
        register(SpotifyStore.displayName, "SPOTIFY_PLAYER_STATE", new SpotifyStore(), event => {
            const next = event.track ?? null;
            const key = next && JSON.stringify(next);
            const active = !!event.isPlaying;
            if (signature === key && playing === active) return false;
            if (signature !== key) track = next ? snapshot(next) : null;
            signature = key;
            playing = active;
            return true;
        }, () => { track = null; signature = undefined; playing = false; });

        return {
            entries: Object.freeze(entries),
            focus(value) { this.dispatch(focusChange, value); },
            dispatch(type, event) {
                const reduce = reducers.get(type);
                if (reduce) for (const update of reduce) update(event);
            },
            clear() { for (const cleanup of cleanups) cleanup(); }
        };
    })();
)STORES"
