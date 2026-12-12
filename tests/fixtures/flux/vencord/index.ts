// SPDX-License-Identifier: Apache-2.0
import { findStore, findStoreLazy, filters, find, findAll, findBulk, findByProps, findByPropsLazy, findLazy, proxyLazyWebpack } from "@webpack";
import { SpotifyStore, FluxDispatcher, React, ReactDOM, useState, useLayoutEffect, ContextMenuApi, Flux, useStateFromStores } from "@webpack/common";
import definePlugin from "@utils/types";

// This observer only needs metadata. A comment mentioning
// findByProps("vcSpotifyMarker") must not grant playback control.
if (findByProps("dispatch", "subscribe") !== FluxDispatcher) throw Error("Duplicate dispatchers");

// This check runs on demand so ordinary media listeners do no UI work.
globalThis.testModules = () => {
    let visits = 0;
    const lazy = findLazy(m => { visits++; return m === FluxDispatcher; });
    const library = findByPropsLazy("createElement", "useRef");
    const missing = findByPropsLazy("unavailable-module");
    if (visits || lazy.subscribe !== FluxDispatcher.subscribe || visits !== 1 ||
        !("dispatch" in lazy) || !Object.keys(lazy).includes("wait") || visits !== 1)
        return "lazy";
    if (library.createElement !== React.createElement ||
        findByProps("closeContextMenu") !== ContextMenuApi ||
        findByProps("unavailable-module") !== null) return "properties";
    try { void missing.any; return "missing"; } catch {}
    const state = { position: 0, seek(ms) { this.position = ms; } };
    const store = proxyLazyWebpack(() => state);
    store.seek(12000);
    if (state.position !== 12000 || store.position !== 12000) return "write-through";
    const component = m => m === React.Component;
    const [bus, dom, absent] = findBulk(filters.byProps("subscribe", "dispatch"),
        filters.byProps("createRoot", "flushSync"), filters.byProps("unavailable-module"));
    if (bus !== FluxDispatcher || dom !== ReactDOM || absent !== undefined ||
        find(component, {topLevelOnly:true}) !== null || find(component) !== React.Component ||
        findAll(filters.byProps("subscribe", "dispatch")).length !== 1) return "bulk";
    const create = findLazy(m => m === React.createElement);
    const Component = proxyLazyWebpack(() => React.Component);
    if (!(new Component({}) instanceof React.Component)) return "construct";
    const container = document.createElement("div");
    const root = dom.createRoot(container);
    let disposed = false;
    function Badge() {
        const [label] = useState("Ready");
        useLayoutEffect(() => () => { disposed = true; }, []);
        return create("span", null, label);
    }
    let text;
    try {
        root.render(create(Badge, null));
        text = container.childNodes[0]?.textContent;
    } finally { root.unmount(); }
    if (text !== "Ready" || !disposed || container.childNodes.length) return "hooks";
    return "ok";
};

globalThis.testStores = () => {
    const makeStore = () => Object.assign(new Flux.Store(FluxDispatcher, {}), { count: 2 });
    const left = makeStore(), right = makeStore();
    let renders = 0;
    const node = document.createElement("div");
    const root = ReactDOM.createRoot(node);
    function Total({ store, factor }) {
        renders++;
        const result = useStateFromStores([store, store], () => ({ total: store.count * factor }), [store, factor], true);
        return React.createElement("span", null, String(result.total));
    }
    const draw = (store, factor) => root.render(React.createElement(Total, { store, factor }));
    const update = (store, count) => ReactDOM.flushSync(() => { store.count = count; store.emitChange(); });
    try {
        draw(left, 3);
        if (left.listeners.size !== 1 || node.firstChild.textContent !== "6") return "attach";
        update(left, 2);
        if (renders !== 1) return "equal";
        update(left, 4);
        if (renders !== 2 || node.firstChild.textContent !== "12") return "single update";
        draw(left, 4);
        if (node.firstChild.textContent !== "16") return "dependency";
        draw(right, 4);
        if (left.listeners.size || right.listeners.size !== 1 || node.firstChild.textContent !== "8") return "swap";
        update(left, 5);
        if (renders !== 4) return "retired";
    } finally { root.unmount(); }
    update(right, 5);
    return renders === 4 && !right.listeners.size ? "ok" : "unmount";
};

const lazyStore = findStoreLazy("SpotifyStore");
if (findStore("SpotifyStore") !== SpotifyStore || lazyStore.getName() !== "SpotifyStore" ||
    find(filters.byStoreName("SpotifyStore")) !== SpotifyStore || findStore("Missing") !== null)
    throw Error("Missing named store");
globalThis.mediaStore = SpotifyStore;
globalThis.mediaChanges = [];
const changed = () => globalThis.mediaChanges.push(lazyStore.getTrack());
globalThis.observed = [];
globalThis.emitLocal = event => FluxDispatcher.dispatch(event);

export default definePlugin({
    name: "FluxObserver",
    start() { SpotifyStore.addChangeListener(changed); },
    flux: {
        SPOTIFY_PLAYER_STATE(event) {
            globalThis.observed.push([this.name, event.track?.name ?? null, event.isPlaying]);
        },
        LOCAL_TEST({ value }) {
            globalThis.observed.push([this.name, value, FluxDispatcher.isDispatching()]);
            FluxDispatcher.dispatch({ type: "FOLLOW_UP", value: value + 1 });
            FluxDispatcher.wait(() => globalThis.observed.push(["wait", FluxDispatcher.isDispatching()]));
        },
        FOLLOW_UP({ value }) { globalThis.observed.push(["follow", value]); },
        THROW_SYNC() { throw Error("sync fixture error"); },
        async THROW_ASYNC() { throw Error("async fixture error"); }
    },
    stop() {
        SpotifyStore.removeChangeListener(changed);
        if (globalThis.failStop) throw Error("stop fixture error");
    }
});
