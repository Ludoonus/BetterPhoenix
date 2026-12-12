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

globalThis.observed = [];
globalThis.emitLocal = event => bus.dispatch(event);

function onPlayer(event) {
    globalThis.observed.push(["DispatcherObserver", event.track?.name ?? null, event.isPlaying]);
}

module.exports = {
    start() {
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
