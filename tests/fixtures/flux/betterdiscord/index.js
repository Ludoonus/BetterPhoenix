/**
 * @name DispatcherObserver
 * @version 1.0.0
 * @author BetterPhoenix
 * @license Apache-2.0
 */
const { Webpack } = new BdApi("DispatcherObserver");
const bus = Webpack.getModule(Webpack.Filters.byKeys("dispatch", "subscribe"));
if (bus !== BdApi.Webpack.getByKeys("wait", "unsubscribe")) throw Error("Dispatcher identity");

globalThis.testModules = () => {
    const { Filters, getBulk, getBulkKeyed, getWithKey, getByPrototypeKeys } = Webpack;
    const dispatcher = Filters.combine(Filters.byKeys("dispatch"), Filters.not(Filters.byKeys("useRef")));
    const [owner, key] = getWithKey(m => m === bus.subscribe, {searchExports:true});
    if (owner !== bus || key !== "subscribe") return "owner";
    const original = bus.subscribe;
    const events = [];
    const undo = BdApi.Patcher.before("DispatcherObserver", owner, key, (self, args) => {
        if (self === bus) events.push(args[0]);
    });
    const handler = () => {};
    try { bus.subscribe("PATCH_TEST", handler); }
    finally { undo(); bus.unsubscribe("PATCH_TEST", handler); }
    if (bus.subscribe !== original || events.join() !== "PATCH_TEST") return "patch";
    const [raw, libraries, missing] = getBulk({filter:dispatcher, raw:true},
        {filter:Filters.byKeys("useState"), first:false}, {filter:Filters.byKeys("unavailable-module")});
    const keyed = getBulkKeyed({react:{filter:Filters.byKeys("createElement")},
        event:{filter:(value, record, id) => record === raw && id === raw.id && value === bus}});
    if (raw.exports !== bus || keyed.event !== bus || missing !== undefined ||
        libraries.length !== 1 || libraries[0] !== keyed.react || keyed.react !== BdApi.React ||
        Webpack.getModules(dispatcher).length !== 1 ||
        Webpack.getAllByKeys("dispatch", "subscribe")[0] !== bus) return "bulk";
    if (getByPrototypeKeys("setState", "forceUpdate", {searchExports:true}) !== BdApi.React.Component ||
        Webpack.getModule(m => m === original) !== undefined ||
        Webpack.getModule(() => { throw Error("bad filter"); }) !== undefined) return "filters";
    try { Webpack.getByKeys("unavailable-module", {fatal:true}); return "fatal"; } catch {}
    return "ok";
};

globalThis.testStores = () => {
    const { React, ReactDOM, Hooks, Data } = new BdApi("DispatcherObserver");
    const node = document.createElement("div");
    const root = ReactDOM.createRoot(node);
    const listeners = new Set();
    const store = {
        count: 0,
        addChangeListener: listener => listeners.add(listener),
        removeChangeListener: listener => listeners.delete(listener)
    };
    let refresh, renders = 0;
    function Label({ field }) {
        renders++;
        const [version, update] = Hooks.useForceUpdate();
        refresh = update;
        const own = Hooks.useData(field);
        const other = BdApi.Hooks.useData("Other", field);
        const count = Hooks.useStateFromStores(store, () => store.count);
        return React.createElement("span", null, [own?.n, other?.n, version, count].join("/"));
    }
    const change = ReactDOM.flushSync;
    const draw = field => root.render(React.createElement(Label, { field }));
    const text = () => node.firstChild.textContent;
    try {
        draw("value");
        if (listeners.size !== 1 || text() !== "//0/0") return "initial";
        change(() => Data.save("value", { n: 7 }));
        change(() => BdApi.saveData("Other", "value", { n: 9 }));
        if (text() !== "7/9/0/0" || renders !== 3) return "save " + text() + " " + renders;
        change(() => Data.save("value", { n: 7 }));
        change(() => Data.save("other", { n: 3 }));
        try { Data.save("value", "x".repeat(1024 * 1024)); return "quota"; } catch {}
        if (renders !== 3 || Data.load("value").n !== 7) return "rejected write";
        change(() => refresh());
        change(() => { store.count++; for (const listener of listeners) listener(); });
        if (text() !== "7/9/1/1" || renders !== 5) return "refresh";
        draw("other");
        change(() => BdApi.Data.delete("DispatcherObserver", "value"));
        if (text() !== "3//1/1" || renders !== 6) return "key switch";
        change(() => Data.delete("other"));
        if (text() !== "//1/1" || renders !== 7) return "delete";
    } finally {
        root.unmount();
        BdApi.Data.delete("Other", "value");
    }
    return listeners.size === 0 && renders === 7 ? "ok" : "leak";
};

globalThis.mediaStore = Webpack.Stores.SpotifyStore;
if (mediaStore !== Webpack.getStore("SpotifyStore") || mediaStore !==
    Webpack.getModule(Webpack.Filters.byStoreName("SpotifyStore")) ||
    Webpack.getStore("__proto__") !== undefined || Webpack.getStore("Missing") !== undefined)
    throw Error("Store identity");
globalThis.mediaChanges = [];
globalThis.observed = [];
globalThis.emitLocal = event => bus.dispatch(event);

function onPlayer(event) {
    globalThis.observed.push(["DispatcherObserver", event.track?.name ?? null, event.isPlaying]);
}

module.exports = {
    start() {
        // Leave this listener installed to exercise worker cleanup.
        mediaStore.addChangeListener(() => mediaChanges.push(mediaStore.getTrack()));
        bus.subscribe("SPOTIFY_PLAYER_STATE", onPlayer);
        bus.subscribe("SPOTIFY_PLAYER_STATE", onPlayer);
        const once = () => {
            bus.unsubscribe("LOCAL_TEST", once);
            bus.subscribe("LOCAL_TEST", () => globalThis.observed.push("later"));
            globalThis.observed.push("first");
        };
        bus.subscribe("LOCAL_TEST", once);
        bus.subscribe("LOCAL_TEST", () => globalThis.observed.push("second"));
    },
    stop() {
        bus.unsubscribe("SPOTIFY_PLAYER_STATE", onPlayer);
        // Deliberately leave the LOCAL_TEST listeners for host cleanup.
    }
};
