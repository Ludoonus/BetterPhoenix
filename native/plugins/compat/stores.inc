// SPDX-License-Identifier: Apache-2.0
// Store objects belong to one JS worker. Only a connected native provider
// can deliver real metadata. Local Flux actions stay in the same realm.
R"STORES(
    // Only built-in rounding functions can represent a shared preference.
    // Registering a local choice does not transfer JS code to another worker.
    const relativeClock = (() => {
        const methods = [Math.round, Math.round, Math.floor, Math.ceil, Math.trunc];
        const listeners = new Set();
        let local = 0, inherited = 0;
        const read = () => methods[local || inherited];
        function refresh(before) {
            if (before !== read()) for (const update of [...listeners]) update();
        }
        function relativeTimeRounding(next) {
            if (next === undefined) return read();
            const index = methods.indexOf(next, 1);
            if (index < 1) return false;
            if (index === local) return true;
            const before = read();
            if (!roundingChanged(index)) return false;
            local = index;
            refresh(before);
            return true;
        }
        // The renderer subscribes once, and only when there are visible labels.
        const api = { relativeTimeRounding };
        Object.defineProperty(api, Symbol.for("betterphoenix.watchTimeRounding"), {
            value(update) {
                if (typeof update !== "function") throw new TypeError("Expected a timestamp listener");
                listeners.add(update);
                return () => listeners.delete(update);
            }
        });
        return {
            api: Object.freeze(api),
            receive(index) {
                const before = read();
                inherited = index;
                refresh(before);
            }
        };
    })();

    const stores = (() => {
        const entries = Object.create(null);
        const reducers = new Map();
        const cleanups = [];

        function register(name, type, store, apply, reset) {
            const listeners = new Set();
            Object.defineProperties(store, {
                getName: { value: () => name },
                _dispatcher: { get: () => flux.dispatcher },
                addChangeListener: { value(fn) {
                    if (typeof fn !== "function") throw TypeError("Expected a change listener");
                    if (listeners.size >= 4096 && !listeners.has(fn)) throw RangeError("Too many store listeners");
                    listeners.add(fn);
                }},
                removeChangeListener: { value(fn) { listeners.delete(fn); } },
                addReactChangeListener: { value(fn) {
                    this.addChangeListener(fn);
                    return () => this.removeChangeListener(fn);
                } },
                removeReactChangeListener: { value(fn) { this.removeChangeListener(fn); } }
            });
            entries[name] = store;
            const update = (event, source) => {
                if (!apply(event, source)) return;
                for (const fn of [...listeners]) {
                    try { fn(); }
                    catch (error) { console.error("Store " + name, String(error)); }
                }
            };
            for (const source of Array.isArray(type) ? type : [type]) {
                if (!reducers.has(source)) reducers.set(source, []);
                reducers.get(source).push(event => update(event, source));
            }
            cleanups.push(() => { listeners.clear(); reset(); });
        }

        const locale = () => globalThis.navigator?.language ?? new Intl.NumberFormat().resolvedOptions().locale;
        register("LocaleStore", [], {
            get locale() { return locale(); },
            getLocale: locale
        }, () => false, () => {});

        // The notification invalidates reads. Its payload is never a source
        // of account settings or authority to update them.
        register("UserSettingsProtoStore", "USER_SETTINGS_PROTO_UPDATE", {
            isReady: () => globalThis.VencordHost?.settingsConnected === true
        }, () => true, () => {});


)STORES"
R"STORES(
        // Local voice status is independent of the optional channel snapshot.
        // Give it a per-connection identity for equality checks. A host-local
        // handle is deliberately not a Discord snowflake or a join timestamp.
        const voiceChange=Symbol(),serverChange=Symbol();
        let voiceSession, connectionNumber=0;
        function voice(active) {
            const changed=!!active !== !!voiceSession;
            if (changed) {
                voiceSession=active ? Object.freeze({ channelId: "local:voice/" + (++connectionNumber) }) : null;
                const callbacks = reducers.get(voiceChange);
                for (const update of callbacks) update(voiceSession);
            }
            return { changed, id: voiceSession?.channelId ?? null };
        }
        const resetVoice=()=>{ voiceSession=null; };
        register("SelectedChannelStore", [voiceChange, serverChange], {
            getVoiceChannelId() { return voiceUser()?.channelId ?? voiceSession?.channelId ?? null; },
            getCurrentlySelectedChannelId: () => account?.channel ?? null,
            getChannelId: guild => guild===undefined ? account?.channel ?? null : account?.recent.get(guild)
        }, (changed, source) => source===voiceChange || !changed || changed.has("SelectedChannelStore"), resetVoice);
        const voiceUser = id => account?.voice?.users.get(id ?? account?.current);
        register("VoiceStateStore", [voiceChange, serverChange], {
            getVoiceStateForChannel(channelId, userId) {
                const user = voiceUser(userId);
                if (user && user.channelId === channelId) return user;
                if (voiceSession && channelId === voiceSession.channelId && userId == null)
                    return voiceSession;
            },
            getVoiceStateForUser: voiceUser,
            getVoiceStatesForChannel: id => account?.voice?.channels.get(id) ?? empty,
            getVoiceStates: id => account?.voice?.guilds.get(id) ?? empty
        }, (changed, source) => source===voiceChange || !changed || changed.has("VoiceStateStore"), resetVoice);

        // A draft belongs to one mounted composer. Read it on demand so
    // that store subscribers retain no text after the dialog closes.
    register("DraftStore", "DRAFT_CHANGE", {
        getDraft(channelId, type) {
            const owner = globalThis.BetterPhoenixComposer ?? globalThis.VencordHost?.localDraft;
            return owner?.getDraft?.(channelId, type) ?? stores.draft?.(channelId, type) ?? "";
        }
    }, () => true, () => {});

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
        // A disconnected worker has neither an identity nor cached profiles.
        // Local Flux events never acquire access to the client's account.
        serverStore("AuthenticationStore",{getId:()=>account?.current??null});
        serverStore("UserStore",{
            getCurrentUser:()=>account?.users.get(account.current),
            getUser:id=>account?.users.get(id)
        });
        serverStore("UserProfileStore",{
            getUserProfile:id=>typeof id==="string" && !id.includes(":")
                ? account?.profiles.entries.get(id+":") : undefined,
            getGuildMemberProfile:(id,guild)=>typeof id==="string" && !id.includes(":") &&
                typeof guild==="string" && guild ? account?.profiles.entries.get(id+":"+guild)??null : null
        });
)STORES"
R"STORES(
        const none = Object.freeze([]);
        serverStore("SelectedGuildStore", { getGuildId: () => account?.guild ?? null });
        serverStore("ChannelStore", {
            getChannel: id => account?.byId.get(id),
            hasChannel: id => account?.byId.has(id) ?? false,
            getGuildChannels: () => connected().guildChannels,
            getSortedPrivateChannels: () => connected().privateChannels,
            getDMChannelFromUserId: id => account?.dms.get(id),
            getDMFromUserId: id => account?.dms.get(id)?.id
        });
        // Use only effective permissions included by the provider. Never
        // infer a channel grant from a role, a guild, or a plugin's object.
        const objectId = value => typeof value === "string" ? value : value?.id;
        serverStore("PermissionStore", {
            getChannelPermissions: channel => account?.channelBits.get(objectId(channel)),
            getGuildPermissions: guild => account?.guildBits.get(objectId(guild)),
            can(mask, subject) {
                const id = objectId(subject);
                const value = account?.byId.has(id) ? account.channelBits.get(id) : account?.guildBits.get(id);
                if (value === undefined || (typeof mask !== "bigint" && !Number.isSafeInteger(mask))) return false;
                const bits = BigInt(mask);
                return bits > 0n && (value & bits) === bits;
            }
        });
        serverStore("GuildRoleStore", {
            getRole: (guild, id) => account?.rosters.get(guild)?.roles[id],
            getRoles: guild => connected().rosters.get(guild)?.roles ?? empty,
            getRolesSnapshot: guild => connected().rosters.get(guild)?.roles ?? empty,
            getSortedRoles: guild => connected().rosters.get(guild)?.sorted ?? none
        });
        const member = (guild, id) => account?.rosters.get(guild)?.members[id];
        serverStore("GuildMemberStore", {
            getMember: member,
            getMembers: guild => connected().rosters.get(guild)?.allMembers ?? none,
            getMemberIds: guild => connected().rosters.get(guild)?.memberIds ?? none,
            getNick: (guild, id) => member(guild, id)?.nick,
            getSelfMember: guild => member(guild, account?.current),
            isMember: (guild, id) => !!member(guild, id)
        });
        // Only settings pickers may list unavailable choices. Counts,
        // identity, membership and actions keep their connection requirements.
        function guildChoices(key, unavailable) {
            if (account) return account[key];
            if (stores.unavailableGuildChoices?.()) return unavailable;
            return connected()[key];
        }
        serverStore("SortedGuildStore",{
            getFlattenedGuildIds:()=>guildChoices("directory",null)?.order??none,
            getGuildFolders:()=>guildChoices("directory",null)?.folders??none,
            getGuildFolderById:id=>guildChoices("directory",null)?.byId.get(id)
        });
        serverStore("ExpandedGuildFolderStore",{
            getExpandedFolders:()=>new Set(connected().directory.open),
            isFolderExpanded:id=>connected().directory.open.has(id)
        });
        serverStore("RawGuildEmojiStore",{
            getGuildEmojis:id=>guildChoices("emojiByGuild",null)?.get(id)??empty
        });
        serverStore("GuildStore",{
            getGuildsArray:()=>guildChoices("guildList",none),
            getRoles:id=>connected().rosters.get(id)?.roles??empty,
            isReady:()=>!!account,
            getGuilds:()=>guildChoices("guilds",empty),
            getGuild:id=>guildChoices("guilds",empty)[id],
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
            return type==="CHANNEL_SELECT" && !!changed;
        }

        // These stores describe the local renderer. No Discord account
        // preferences or synced gradient preset IDs are available here.
        const appearanceChange=Symbol();
        let themeState=Object.freeze({theme:"dark"}), background=null;
        const signals=new Set();
        let motionListeners=0;
        class ThemeStore {
            static displayName="ThemeStore";
            get theme() { return themeState.theme; }
            getState() { return themeState; }
        }
        class ClientThemesBackgroundStore {
            static displayName="ClientThemesBackgroundStore";
            getLinearGradient() { return background; }
        }
        register(ThemeStore.displayName, appearanceChange, new ThemeStore(), flags=>flags.palette, ()=>{
            signals.clear();
            if (motionListeners) motionWatch(false);
            motionListeners=0;
            themeState=Object.freeze({theme:"dark"});
        });
        register(ClientThemesBackgroundStore.displayName, appearanceChange,
            new ClientThemesBackgroundStore(), flags=>flags.background, ()=>{background=null;});

        const scheme=()=>themeState.theme==="light" ? "light" : "dark";
        function notifyMedia(changes) {
            for (const notify of [...signals])
                if ((notify.needs&changes) && signals.has(notify)) notify();
        }
        function motionWatch(active) {
            if (typeof watchMotion==="function") watchMotion(active);
        }
        if (typeof window!=="undefined" && typeof window.matchMedia==="function") {
            const nativeMedia=window.matchMedia;
            window.matchMedia=globalThis.matchMedia=query=>{
                const media=String(query), test=compileMediaQuery(media);
                const matches=()=>test.matches(window.innerWidth,window.innerHeight,scheme()==="light",
                    !!(test.needs&mediaMotion) && nativeMedia("(prefers-reduced-motion:reduce)").matches);
                const listeners=new Map();
                let onchange=null, previous;
                function subscribe() {
                    if (!listeners.size && !onchange) {
                        if (signals.delete(notify) && (test.needs&mediaMotion) && --motionListeners===0)
                            motionWatch(false);
                        return;
                    }
                    if (signals.has(notify) || !test.needs) return;
                    if (signals.size>=256) throw RangeError("Too many media queries");
                    previous=matches();
                    signals.add(notify);
                    if ((test.needs&mediaMotion) && ++motionListeners===1) motionWatch(true);
                }
                const list=Object.assign(test.needs&mediaMotion ? nativeMedia(media) : {},{
                    media,
                    addListener(fn) { this.addEventListener("change",fn); },
                    removeListener(fn) { this.removeEventListener("change",fn); },
                    addEventListener(type,fn,options) {
                        if (type!=="change" || listeners.has(fn) ||
                            (typeof fn!=="function" && typeof fn?.handleEvent!=="function")) return;
                        if (listeners.size>=256) throw RangeError("Too many media listeners");
                        listeners.set(fn,!!options?.once);
                        try { subscribe(); }
                        catch (error) { listeners.delete(fn); throw error; }
                    },
                    removeEventListener(type,fn) {
                        if (type==="change") { listeners.delete(fn); subscribe(); }
                    }
                });
                Object.defineProperties(list,{
                    matches:{get:matches,enumerable:true},
                    onchange:{
                        get:()=>onchange,
                        set(fn) {
                            const old=onchange;
                            onchange=typeof fn==="function" ? fn : null;
                            try { subscribe(); }
                            catch (error) { onchange=old; throw error; }
                        },
                        enumerable:true
                    }
                });
                function notify() {
                    const current=matches();
                    if (current===previous) return;
                    previous=current;
                    const event={type:"change",media,matches:current,target:list,currentTarget:list};
                    const call=fn=>{
                        try { typeof fn==="function" ? fn.call(list,event) : fn.handleEvent(event); }
                        catch (e) { console.error("Media query",String(e)); }
                    };
                    for (const [fn,once] of [...listeners]) {
                        if (!listeners.has(fn)) continue;
                        if (once) list.removeListener(fn);
                        call(fn);
                    }
                    if (onchange) call(onchange);
                }
                notify.needs=test.needs;
                return list;
            };
        }
        function appearance(theme,colors,gradient,tokens,overrides) {
            document[Symbol.for("betterphoenix.paletteOverrides")]=overrides ? Object.freeze(overrides) : undefined;
            document[Symbol.for("betterphoenix.palette")]=tokens ? Object.freeze(tokens) : undefined;
            const previous=themeState, oldScheme=scheme();
            const palette=previous.theme!==theme || !!previous.colors!==!!colors ||
                (colors && Object.keys(colors).some(k=>previous.colors?.[k]!==colors[k]));
            const changed=background!==gradient;
            if (palette) themeState=Object.freeze({theme,colors:colors && Object.freeze(colors)});
            background=gradient;
            const root=document.documentElement;
            if (root) {
                const classes = ["platform-win", "visual-refresh", theme === "light" ? "theme-light" : "theme-dark"];
                if (theme === "darker") classes.push("theme-darker");
                if (theme === "midnight") classes.push("theme-midnight", "theme-amoled");
                // Publish the full state in one attribute update. Preserve
                // unrelated classes owned by the plugin across mode changes.
                for (const name of root.classList)
                    if (!/^(?:platform-win|visual-refresh|theme-(?:dark|light|darker|midnight|amoled))$/.test(name))
                        classes.push(name);
                const next=classes.join(" ");
                if (root.className!==next) root.setAttribute("class",next);
            }
            if (palette || changed) {
                for (const notify of reducers.get(appearanceChange))
                    notify({palette,background:changed});
            }
            if (oldScheme!==scheme()) notifyMedia(mediaScheme);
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
            voice, entries: Object.freeze(entries),
            appearance,
            viewport(resized,motion) { notifyMedia((resized ? mediaSize : 0) | (motion ? mediaMotion : 0)); },
            focus(value) { this.dispatch(focusChange, value); },
            dispatch(type, event) {
                const selected = (account || type==="CONNECTION_OPEN") && dispatchList(type,event);
                const reduce = reducers.get(type);
                if (reduce) for (const update of reduce) update(event);
                return !!selected;
            },
            clear() { for (const cleanup of cleanups) cleanup(); }
        };
    })();
)STORES"
