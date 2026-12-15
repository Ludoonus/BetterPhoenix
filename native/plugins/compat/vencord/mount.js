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
import { mountVoiceSurface } from "./native-surfaces";
import plugin from "betterphoenix:entry";

const host = globalThis.VencordHost;
installMenus(host);
// Read a declarative append to the original children list. A declaration
// can select ordinary properties from this component's public props. No
// replacement text, method calls or computed properties are evaluated.
const identifier = /^[A-Za-z_$][\w$]*$/;
function property(value) {
    if (!identifier.test(value) || ["__proto__", "prototype", "constructor", "key", "ref"].includes(value))
        throw Error("Invalid component projection");
    return value;
}
function childInsertion(text) {
    const insertion = /^\$1\s*\[\s*\$2\s*,\s*\$self\.([\w$]+)\(\s*\{([^{}]*)\}\s*\)\s*\]$/.exec(text);
    if (!insertion) return null;
    const paths = new Map();
    const fields = insertion[2].trim().replace(/,$/, "").split(",");
    if (fields.length > 16) throw Error("Too many component props");
    for (const field of fields) {
        if (!field && fields.length === 1) break;
        const pair = field.split(":");
        if (pair.length !== 2) throw Error("Unsupported component expression");
        const key = property(pair[0].trim());
        const path = pair[1].trim().split(/\??\./).map(property);
        if (paths.has(key) || path.length < 3 || path.length > 8 ||
            path[0] !== "this" || path[1] !== "props")
            throw Error("Unsupported component projection");
        paths.set(key, path.slice(2));
    }
    return {
        method: property(insertion[1]),
        project(props) {
            const result = Object.create(null);
            for (const [key, path] of paths) {
                let value = props;
                for (const part of path)
                    value = value != null && Object.hasOwn(value, part) ? value[part] : undefined;
                result[key] = value;
            }
            return result;
        }
    };
}
function componentWrapper(text) {
    const wrapper = /^\$self\.([$\w]+)\s*,\s*\{\s*([$\w]+)\s*:\s*\$1\s*,\s*$/.exec(text);
    if (!wrapper) return null;
    const prop = property(wrapper[2]);
    return { method: property(wrapper[1]), project: () => ({ [prop]: originalSlot }) };
}
const surfaces = new Map([
    ["#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}", ["accountPanel", componentWrapper]],
    ['"RTCConnectionMenu"', ["voiceStatus", childInsertion]]
]);
function declaredMounts(plugin) {
    const mounts = new Map();
    for (const patch of plugin.patches ?? []) {
        const surface = surfaces.get(patch.find);
        if (!surface || patch.predicate?.() === false) continue;
        const [slot, parse] = surface;
        for (const replacement of [patch.replacement].flat()) {
            if (replacement?.predicate?.() === false) continue;
            if (typeof replacement?.replace !== "string" || !(replacement.match instanceof RegExp))
                throw Error("Unsupported component declaration for " + slot);
            const child = parse(replacement.replace);
            if (!child && parse === componentWrapper)
                throw Error("Unsupported component wrapper for " + slot);
            if (!child || !Object.hasOwn(plugin, child.method) ||
                typeof plugin[child.method] !== "function" || mounts.size)
                throw Error("Missing, unsupported or ambiguous component for " + slot);
            mounts.set(slot, { component: plugin[child.method], project: child.project });
        }
    }
    return mounts;
}
function mountSurface(slot, { component, project }) {
    if (slot === "accountPanel") {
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
