// SPDX-License-Identifier: Apache-2.0
import "./bootstrap";
import { clearModals } from "./modals";
import { connectNotices } from "./notices";
import { connectServerList } from "./server-list";
import { connectUserSettings } from "./user-settings";
import { canOpenDraft, connectComposer } from "./composer";
import { editorInsertion } from "./editor-insertion";
import { registerCommand, clearCommands } from "./api-Commands";
import { availableDraftMenus, installMenus, registerMenus, clearPatches } from "./menu";
import { editor, shareSettings, updateCatalog } from "./api-Settings";
import { openPluginSettings } from "./plugin-settings";
import { registeredPages } from "./settings-pages";
import { React, FluxDispatcher, GuildStore } from "@webpack/common";
import { commit, mount } from "./renderer";
import { mountVoiceSurface } from "./native-surfaces";
import { declaredMounts } from "./component-declarations";
import plugin from "betterphoenix:entry";

const host = globalThis.VencordHost;
installMenus(host);
function mountSurface(slot, { component, project }) {
    if (slot === "accountPanel" || slot === "titlebarTrailing") {
        const dispose = mount(React.createElement(component, project({})));
        document.body.childNodes.at(-1).slot = slot;
        return dispose;
    }
    return mountVoiceSurface(props => React.createElement(component, project(props)));
}
const disposers = [];
async function teardown(started) {
    let failure;
    function attempt(fn) {
        try { fn(); } catch (error) { failure ??= error; }
    }
    attempt(() => host.clearMenus());
    if (started) {
        try { await plugin.stop?.(); }
        catch (error) { failure ??= error; }
    }
    for (const dispose of disposers.splice(0).reverse()) attempt(dispose);
    attempt(clearModals);
    attempt(clearPatches);
    attempt(clearCommands);
    attempt(() => host.clearStyles());
    if (failure) throw failure;
}
host.name = plugin.name;
host.refreshControls = () => commit(updateCatalog);
if (plugin.settings) plugin.settings.pluginName = plugin.name;
host.patches = plugin.patches || [];
host.dispatch = event => commit(() => FluxDispatcher.dispatch(event));
host.event = (node, prop, value) => {
    if (typeof node?.props?.[prop] !== "function") return false;
    try { commit(() => node.props[prop](value)); }
    finally { host.flushMenu(); }
    return true;
};
globalThis.module.exports = {
    get editSettings() {
        return editor(plugin, commit, openPluginSettings, registeredPages(host.settingsSource));
    },
    async start() {
        // Vencord defers same-turn property access for destructured imports.
        // Give the original lazy module its zero-delay turn before components
        // read nullable store fields. No polling or frame timer is needed.
        if (host.lazy) await new Promise(resolve => setTimeout(resolve, 0));
        if (plugin.onMessageClick)
            throw Error("No Phoenix message connection. Message clicks are unavailable.");
        if (host.serverList && !GuildStore.isReady())
            throw Error("No Phoenix server list connection. Server list extensions are unavailable.");
        let started = false;
        try {
            if (host.userSettings) disposers.push(connectUserSettings(host, globalThis.BetterPhoenixUserSettings));
            for (const id of plugin.dependencies ?? []) {
                if (!host.isPluginEnabled(id))
                    throw Error("Enable " + id + " first or import this plugin again to resolve dependencies.");
            }
            const mounts = declaredMounts(plugin);
            const editorComponent = editorInsertion(plugin);
            // A draft can expose independent actions even if a display patch
            // has no native surface. Never substitute it for a live provider.
            const unmatched = !!(plugin.patches?.length && !mounts.size && !editorComponent);
            const missingMount = unmatched && !plugin.start;
            const menuPlan = missingMount && (plugin.commands?.length || plugin.chatBarButton ||
                Object.keys(plugin.flux ?? {}).length) ? undefined : availableDraftMenus(plugin.contextMenus, missingMount);
            if (missingMount && !menuPlan && (!(plugin.onBeforeMessageSend || plugin.onBeforeMessageEdit) ||
                !canOpenDraft(plugin, host, editorComponent)))
                throw new Error("No supported native mount for the requested webpack patches");
            const handlers = Object.entries(plugin.flux ?? {});
            for (const [type, handler] of handlers)
                if (!type || typeof handler !== "function") throw TypeError("Invalid Flux handler for " + type);
            for (const command of plugin.commands ?? []) registerCommand(command, plugin.name);
            registerMenus(menuPlan?.menus ?? plugin.contextMenus, disposers);
            connectNotices(host.notices, FluxDispatcher, disposers);
            connectComposer(plugin, host, disposers, editorComponent, !!(unmatched || menuPlan?.partial));
            const pending = plugin.start?.();
            started = true;
            if (pending && typeof pending.then === "function") await pending;
            const unsubscribe = shareSettings(plugin.settings);
            if (unsubscribe) disposers.push(unsubscribe);
            if (host.serverList) connectServerList(host.serverList, plugin.settings, disposers);
            for (const [type, handler] of handlers) {
                const listener = handler.bind(plugin);
                FluxDispatcher.subscribe(type, listener);
                disposers.push(() => FluxDispatcher.unsubscribe(type, listener));
            }
            for (const [slot, definition] of mounts)
                disposers.push(mountSurface(slot, definition));
        } catch (error) {
            try { await teardown(started); }
            catch (cleanupError) { console.error("Failed to clean up plugin", cleanupError); }
            throw error;
        }
    },
    stop() { return teardown(true); }
};
