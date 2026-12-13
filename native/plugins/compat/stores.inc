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

        // The notification invalidates reads. Its payload is never a source
        // of account settings or authority to update them.
        register("UserSettingsProtoStore", "USER_SETTINGS_PROTO_UPDATE", {
            isReady: () => globalThis.VencordHost?.settingsConnected === true
        }, () => true, () => {});

        const serverChange=Symbol();
        let account;
        function serverStore(name, store) {
            register(name,serverChange,store,changes=>!changes || changes.has(name),()=>{account=undefined;});
        }
        function connected() {
            if (!account) throw Error("No Phoenix server list connection.");
            return account;
        }
        const empty=Object.freeze(Object.create(null));
        const noChannels=Object.freeze({SELECTABLE:Object.freeze([]),VOCAL:Object.freeze([])});
        serverStore("GuildStore",{
            isReady:()=>!!account,
            getGuilds:()=>connected().guilds,
            getGuild:id=>connected().guilds[id],
            getGuildCount:()=>connected().count
        });
        serverStore("RelationshipStore",{
            getFriendIDs:()=>connected().friends,
            isFriend:id=>connected().types.get(id)===1,
            getRelationshipType:id=>connected().types.get(id)??0
        });
        serverStore("PresenceStore",{getStatus:id=>connected().presence.get(id)??"offline"});
        serverStore("UserGuildJoinRequestStore",{computeGuildIds:()=>connected().requests});
        serverStore("GuildChannelStore",{getChannels:id=>connected().channels.get(id)??noChannels});
        serverStore("ActiveJoinedThreadsStore",{getActiveJoinedThreadsForGuild:id=>connected().threads.get(id)??empty});
        serverStore("ReadStateStore",{
            lastMessageId:id=>connected().last.get(id),
            hasUnread(id) {
                const {last,read}=connected();
                return last.has(id) && read.has(id) && BigInt(last.get(id))>BigInt(read.get(id));
            }
        });

        let serverActions;
        function dispatchList(type,event) {
            let changed=null;
            if (type==="CONNECTION_OPEN") {
                try {
                    serverActions??=loadServerList();
                    account=serverActions.snapshotList(event);
                } catch (error) {
                    // A replacement may belong to another account. Never
                    // show stale rows when the new snapshot is malformed.
                    if (account) {
                        account=undefined;
                        for (const notify of reducers.get(serverChange)) notify(null);
                    }
                    throw error;
                }
            } else if (type==="LOGOUT" || type==="CONNECTION_CLOSED") {
                account=undefined;
            } else {
                changed=serverActions.reduce(account,type,event);
                if (!changed) return;
            }
            for (const notify of reducers.get(serverChange)) notify(changed);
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
                if (account || type==="CONNECTION_OPEN") dispatchList(type,event);
                const reduce = reducers.get(type);
                if (reduce) for (const update of reduce) update(event);
            },
            clear() { for (const cleanup of cleanups) cleanup(); }
        };
    })();
)STORES"
