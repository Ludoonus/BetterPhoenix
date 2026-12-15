// SPDX-License-Identifier: Apache-2.0
import "./bootstrap";
import { clearModals } from "./modals";
import { connectNotices } from "./notices";
import { connectServerList } from "./server-list";
import { connectUserSettings } from "./user-settings";
import { canOpenDraft, connectComposer } from "./composer";
import { editorInsertion } from "./editor-insertion";
import { registerCommand, clearCommands } from "./api-Commands";
import { installMenus, registerMenus, clearPatches } from "./menu";
import { editor } from "./api-Settings";
import { openPluginSettings } from "./plugin-settings";
import { registeredPages } from "./settings-pages";
import { React, FluxDispatcher, GuildStore } from "@webpack/common";
import { commit, mount } from "./renderer";
import plugin from "betterphoenix:entry";

const host = globalThis.VencordHost;
installMenus(host);
// A native surface takes the place of a known Discord component. Resolve
// the wrapper and original-component prop from the plugin's declaration.
const surfaces = new Map([
    ["#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}", "accountPanel"]
]);
function declaredMounts(plugin) {
    const mounts = new Map();
    for (const patch of plugin.patches ?? []) {
        const slot = surfaces.get(patch.find);
        if (!slot || patch.predicate?.() === false) continue;
        for (const replacement of [patch.replacement].flat()) {
            if (typeof replacement?.replace !== "string" || replacement.predicate?.() === false) continue;
            const wrapper = /^\$self\.([$\w]+)\s*,\s*\{\s*([$\w]+)\s*:\s*\$1\s*,\s*$/.exec(replacement.replace);
            if (!wrapper || !(replacement.match instanceof RegExp))
                throw Error("Unsupported component wrapper for " + slot);
            const [, method, prop] = wrapper;
            if (!Object.hasOwn(plugin, method) || typeof plugin[method] !== "function" || mounts.has(slot))
                throw Error("Missing or ambiguous component for " + slot);
            mounts.set(slot, { component: plugin[method], prop });
        }
    }
    return mounts;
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
const originalSlot = () => null;
host.name = plugin.name;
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
            // A declared before-send/edit callback is independent of display patches.
            // Expose that action only in an explicit local draft with a scope warning.
            const missingMount = !!(plugin.patches?.length && !plugin.start && !mounts.size && !editorComponent);
            if (missingMount && (!(plugin.onBeforeMessageSend || plugin.onBeforeMessageEdit) ||
                !canOpenDraft(plugin, host, editorComponent)))
                throw new Error("No supported native mount for the requested webpack patches");
            const handlers = Object.entries(plugin.flux ?? {});
            for (const [type, handler] of handlers)
                if (!type || typeof handler !== "function") throw TypeError("Invalid Flux handler for " + type);
            for (const command of plugin.commands ?? []) registerCommand(command, plugin.name);
            registerMenus(plugin.contextMenus, disposers);
            connectNotices(host.notices, FluxDispatcher, disposers);
            connectComposer(plugin, host, disposers, editorComponent, missingMount);
            const pending = plugin.start?.();
            started = true;
            if (pending && typeof pending.then === "function") await pending;
            if (host.serverList) connectServerList(host.serverList, plugin.settings, disposers);
            for (const [type, handler] of handlers) {
                const listener = handler.bind(plugin);
                FluxDispatcher.subscribe(type, listener);
                disposers.push(() => FluxDispatcher.unsubscribe(type, listener));
            }
            for (const [slot, { component, prop }] of mounts) {
                const dispose = mount(React.createElement(component, { [prop]: originalSlot }));
                disposers.push(dispose);
                document.body.childNodes.at(-1).slot = slot;
            }
        } catch (error) {
            try { await teardown(started); }
            catch (cleanupError) { console.error("Failed to clean up plugin", cleanupError); }
            throw error;
        }
    },
    stop() { return teardown(true); }
};
