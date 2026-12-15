// SPDX-License-Identifier: Apache-2.0
// Initialize before importing any plugin modules. The registry exposes local
// capabilities only. No network, Discord account or Spotify token is needed.
import { styleMap, disableStyle } from "./api-Styles";
import { modalComponents } from "./modals";
import { noticeComponents } from "./notices";
import { load as loadReact } from "./betterdiscord";
import { findByProps, findByPropsLazy } from "./webpack";

// src/globals.d.ts declares these build-time booleans. The original
// modules run in a Windows desktop production realm. BetterPhoenix owns
// updates, so Vencord's independent updater stays disabled.
for (const [key, value] of Object.entries({
    IS_DISCORD_DESKTOP: true, IS_UPDATER_DISABLED: true,
    IS_WEB: false, IS_EXTENSION: false, IS_USERSCRIPT: false, IS_VESKTOP: false,
    IS_STANDALONE: false, IS_DEV: false, IS_REPORTER: false, IS_ANTI_CRASH_TEST: false
})) Object.defineProperty(globalThis, key, { value });
globalThis.navigator ??= Object.freeze({ platform: "Win32", userAgent: "BetterPhoenix/Windows" });
// A live worker receives only individual chords approved by the user.
// A settings preview or an offline import has no foreground connection.
const listen = document.addEventListener.bind(document);
document.addEventListener = (type, ...args) => {
    if ((type === "keydown" && typeof globalThis.BetterPhoenixUI?.openUserSettings !== "function") ||
        type === "keyup" || type === "keypress")
        throw Error("No Phoenix keyboard connection. Client-wide shortcuts are unavailable.");
    // A keyboard event cannot supply missing message history. Leave the
    // worker disabled if its listener needs that client connection.
    if (type === "keydown" && globalThis.VencordHost?.usesMessageStore)
        throw Error("No Phoenix message connection. This shortcut needs message history.");
    return listen(type, ...args);
};
const styles = new Map();
const unavailable = feature => () => { throw new Error(feature + " is unavailable in this build"); };
function mediaRequest(_account, _unused, { url, query = {} }) {
    const prefix = "https://api.spotify.com/v1/me/player/";
    if (!url.startsWith(prefix)) throw new Error("Unsupported player route");
    const route = url.slice(prefix.length);
    const value = route === "volume" ? query.volume_percent : route === "seek" ? query.position_ms :
        route === "shuffle" ? Number(query.state) :
        route === "repeat" ? ["off", "context", "track"].indexOf(query.state) : 0;
    return new Promise((resolve, reject) => {
        const queued = globalThis.BetterPhoenixMedia?.request?.(route, value, accepted => {
            if (accepted) resolve({ ok: true, status: 204 });
            else reject(new Error("The player declined " + route));
        });
        if (!queued) reject(new Error("The player does not support " + route));
    });
}
globalThis.VencordNative = {
    quickCss: {
        async openEditor() {
            return globalThis.BetterPhoenixUI.openSettingsPage("quickCss");
        }
    },
    themes: {
        async getThemesList() {
            return BdApi.Themes.getAll().map(({ filename: fileName, name, version, author, description }) =>
                ({ fileName, name, version, author, description }));
        }
    },
    // Repository plugins may look up optional helpers at module scope.
    // Native helpers remain unavailable in the isolated worker.
    pluginHelpers: Object.freeze(Object.create(null)),
    native: {
        openExternal(url) {
            const opened = globalThis.BetterPhoenixUI.open(String(url));
            if (!opened) BdApi.UI.showToast("This link is unavailable.");
            return opened;
        }
    }
};
// Only provider registrations wake lookups. Waiting for a module costs no
// polling or repeated inspection of the native client's window.
class WorkerModules extends Map {
    subscribe(listener) {
        this.listeners ??= new Set();
        if (this.listeners.size >= 256) throw RangeError("Too many pending module searches");
        this.listeners.add(listener);
        return () => this.listeners.delete(listener);
    }
    set(id, value) {
        super.set(id, value);
        if (this.listeners?.size) for (const listener of [...this.listeners]) {
            if (!this.listeners.has(listener)) continue;
            try { listener(); } catch (error) { console.error(error); }
        }
        return this;
    }
}
const syntax = globalThis.BdApi?.Webpack?.getByKeys?.("resolveLang", "getGrammar");
globalThis.VencordHost = {
    loadReact: () => loadReact(false),
    components: new Map([
        ["notices", noticeComponents], ["modals", modalComponents],
        ...(syntax ? [["syntax", syntax]] : [])
    ]),
    modules: new WorkerModules([
        ["device", { getActiveSocketAndDevice: () => ({ socket: {} }) }],
        ["player", { vcSpotifyMarker: true, get: unavailable("Player requests"), post: mediaRequest, put: mediaRequest }]
    ]),
    findByProps, findByPropsLazy,
    isPluginEnabled(name) {
        if (name === "UserSettingsAPI" && this.userSettings) return this.settingsConnected === true;
        if (name === "ServerListAPI" && this.serverList) return BdApi.Webpack.getStore("GuildStore").isReady();
        return globalThis.BdApi.Plugins.isEnabled(name);
    },
    registerStyle(name, source) {
        if (!styleMap.has(name)) styleMap.set(name, { name, source, classNames: {}, dom: null });
        return name;
    },
    enableStyle(css) {
        if (styles.has(css)) return;
        const tag = document.createElement("style");
        tag.textContent = css;
        document.head.appendChild(tag);
        styles.set(css, tag);
    },
    disableStyle(css) {
        const tag = styles.get(css);
        if (tag) { document.head.removeChild(tag); styles.delete(css); }
    },
    clearStyles() {
        for (const name of styleMap.keys()) disableStyle(name);
        styles.clear();
        // Includes tags created directly by a plugin's createAndAppendStyle.
        for (const node of [...document.head.childNodes]) if (node.tagName === "STYLE") node.remove();
    },
    copyWithToast(text, message = "Copied to clipboard") {
        if (!globalThis.BetterPhoenixUI.copy(String(text))) throw Error("Could not copy text");
        BdApi.UI.showToast(message);
    }
};
