// SPDX-License-Identifier: Apache-2.0
import { filters, find, findAll, findBulk, findByProps, findByPropsLazy, findLazy, proxyLazyWebpack } from "@webpack";
import { FluxDispatcher, React, ReactDOM, useState, useLayoutEffect, ContextMenuApi } from "@webpack/common";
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

globalThis.observed = [];
globalThis.emitLocal = event => FluxDispatcher.dispatch(event);

export default definePlugin({
    name: "FluxObserver",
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
        if (globalThis.failStop) throw Error("stop fixture error");
    }
});
