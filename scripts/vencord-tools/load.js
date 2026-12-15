// SPDX-License-Identifier: Apache-2.0
// Runs inside the enabled plugin's worker. Dependencies can only come from
// the staged module graph or the same host adapters used by fixture builds.
import { hostImports } from "betterphoenix:imports";
import { moduleRegistry, registerSource } from "../../native/plugins/compat/vencord/plugin-registry";
// Discard resource copies produced by older importers. The worker serves pinned URLs.
delete globalThis.__bpResources;
const [entry, files, entryFolder, regexps, usesDraftStore, usesMessageStore, readsSelection] = globalThis.__bpSource;
const sourceName = globalThis.__bpSourceName;
delete globalThis.__bpSourceName;
const settingViews = globalThis.__bpSettingViews;
delete globalThis.__bpSettingViews;
hostImports.set("~plugins", moduleRegistry);
// Ordinary BetterDiscord workers retain their unsupported Vencord getter.
// Install the actual namespace here without invoking that getter first.
Object.defineProperty(globalThis, "Vencord", {
    value: Object.freeze({
        Plugins: hostImports.get("@api/PluginManager"),
        get Webpack() { return hostImports.get("@webpack"); }
    }), configurable: true
});
delete globalThis.__bpSource;
const cache = new Map();
const scopes = new Map();
function settingsFor(folder) {
    if (!scopes.has(folder)) {
        const base = hostImports.get("@api/Settings");
        const name = folder ? BP_PLUGIN_IDS[folder] : sourceName ?? BP_PLUGIN_IDS[entryFolder];
        const { bind, ...local } = base.sourceSettings(folder, name);
        scopes.set(folder, { bind, api: { ...base, ...local } });
    }
    return scopes.get(folder);
}
function load(key) {
    if (hostImports.has(key)) return hostImports.get(key);
    if (cache.has(key)) return cache.get(key).exports;
    const record = files.get(key);
    // Full repositories always contain the original module record. A bare
    // ID here is an identity-only import, including older saved graphs.
    if (!record && key.startsWith("@plugins/") && Object.hasOwn(BP_PLUGIN_IDS, key.slice(9))) {
        const metadata = Object.freeze({ name: BP_PLUGIN_IDS[key.slice(9)] });
        const exports = Object.freeze({ __esModule: true, default: metadata });
        cache.set(key, { exports });
        return exports;
    }
    if (!record) throw Error("Missing plugin module " + key);
    const [dependencies, init] = record;
    // Public API modules can import their registration service while that
    // service consumes public enums during initialization. Enter a direct
    // cycle from the service side so the public bindings exist in time.
    if (key.startsWith("@api/")) {
        for (const target of Object.values(dependencies)) {
            if (!target.startsWith("@plugins/_api/") || cache.has(target)) continue;
            const service = files.get(target);
            if (!service || !Object.values(service[0]).includes(key)) continue;
            load(target);
            if (cache.has(key)) return cache.get(key).exports;
        }
    }
    const module = { exports: {} };
    cache.set(key, module);
    const folder = key.startsWith("@plugins/") ? key.split("/", 2)[1] : "";
    init(module, module.exports, specifier => {
        if (!Object.hasOwn(dependencies, specifier)) throw Error("Unsupported require: " + specifier);
        const target = dependencies[specifier];
        if (target === "@api/Settings") return settingsFor(folder).api;
        return load(target);
    });
    // Loading a sibling exposes its exports only. Startup, patches and
    // registrations are driven solely by the selected entry in mount.js.
    if ((key === entry || (folder && /^@plugins\/[^/]+\/index\.[jt]sx?$/.test(key))) &&
        typeof module.exports?.default?.name === "string") {
        scopes.get(folder)?.bind(module.exports.default);
        registerSource(module.exports.default, key === entry ? entryFolder : folder);
    }
    // Keep the original Core components and re-exports. The tabs that
    // manage local files need the profile owner's native window.
    if (key === "@components/settings/tabs/index.ts" || key === "@components/settings/index.ts")
        module.exports = desktopSettings(module.exports);
    // Custom pages are registered on the original Settings module, including
    // when it is imported directly from a repository workspace.
    if (/^@plugins\/_core\/settings(?:\/index)?\.[jt]sx?$/.test(key))
        globalThis.VencordHost.settingsSource = module.exports.default;
    // Installed modules store the original CSS. Key by module path so two
    // files with identical contents can be enabled independently.
    if (key.endsWith(".css?managed"))
        module.exports = globalThis.VencordHost.registerStyle(key, module.exports);
    return module.exports;
}
function desktopSettings(tabs) {
    const properties = Object.getOwnPropertyDescriptors(tabs);
    if (properties.openSettingsTabModal) {
        properties.openSettingsTabModal = { enumerable: true, value(tab, ...args) {
            if (tab && tab === tabs.ThemesTab) return globalThis.BetterPhoenixUI.openSettingsPage("themes");
            if (tab && tab === tabs.PluginsTab) return globalThis.BetterPhoenixUI.openSettingsPage("plugins");
            return tabs.openSettingsTabModal(tab, ...args);
        } };
    }
    if (properties.openPluginModal) {
        properties.openPluginModal = { enumerable: true, value(plugin) {
            if (!plugin?.name || !globalThis.BetterPhoenixUI.openSettingsPage("plugin", plugin.name))
                globalThis.BdApi.UI.showToast("Open this plugin in BetterPhoenix to change its settings.");
        } };
    }
    return Object.create(Object.getPrototypeOf(tabs), properties);
}
// Shared UI styles are the base layer even when the plugin imports its
// own stylesheet first. Managed sheets stay under plugin control. A later
// require reuses the cached module and never inserts a second style node.
function prepareComponents(group) {
    for (const key of group.keys()) {
        if (key.startsWith("@components/") && key.endsWith(".css")) load(key);
    }
    // Upstream initStyles builds utilities as well as loading ordinary CSS.
    // Each group contributes styles only once, whenever it becomes active.
    for (const [key, exportName] of [
        ["@components/Text.tsx", "generateTextCss"],
        ["@components/margins.ts", "generateMarginCss"]
    ]) {
        if (!group.has(key)) continue;
        const generate = load(key)[exportName];
        if (typeof generate === "function") globalThis.VencordHost.enableStyle(generate());
    }
}
// Add only the missing data exports. Preserve getters and module identity
// for every import from the same graph, including circular imports.
function extend(key, additions) {
    const base = hostImports.get(key);
    if (!base) return;
    const facade = Object.create(Object.getPrototypeOf(base), Object.getOwnPropertyDescriptors(base));
    for (const [name, get] of additions) {
        if (!Object.hasOwn(facade, name)) Object.defineProperty(facade, name, { enumerable: true, get });
    }
    hostImports.set(key, facade);
}
// Resolve the same common exports for direct, global and lazy consumers.
extend("@webpack", [["Common", () => hostImports.get("@webpack/common")]]);
if (regexps?.length) extend("@webpack", regexps.map(([key, source, flags]) => {
    const value = new RegExp(source, flags);
    return [key, () => value];
}));
const enumIndex = "@vencord/discord-types/enums/index.ts";
if (files.has(enumIndex)) extend("@webpack/common", [
    ["Constants", () => load(enumIndex)],
    ["DraftType", () => load(enumIndex).DraftType]
]);
if (files.has("@utils/lazy.ts")) globalThis.VencordHost.lazy = load("@utils/lazy.ts");
globalThis.VencordHost.usesMessageStore = usesMessageStore === true;
globalThis.VencordHost.readsSelection = readsSelection === true;
prepareComponents(files);
const plugin = load(entry).default;
if (!plugin || typeof plugin.name !== "string") throw Error("Missing Vencord plugin definition");
// Reuse the original API modules instantiated by this graph. Never evaluate
// another copy of a registry that already owns the plugin's listeners.
const api = globalThis.VencordHost;
api.installSettingViews = build => {
    if (api.settingViews || typeof build !== "function") return;
    let registry;
    api.settingViews = () => {
        if (!registry) {
            const [index, style, views] = build();
            // Older imports may already own some modules. Leave their
            // objects, styles and registries intact.
            for (const [key, record] of views) {
                if (files.has(key)) views.delete(key);
                else files.set(key, record);
            }
            prepareComponents(views);
            load(style);
            registry = load(index).OptionComponentMap;
            if (!registry) throw Error("This Vencord checkout has no option components.");
        }
        return registry;
    };
};
api.installSettingViews(settingViews);
api.userSettings = cache.get("@api/UserSettings.ts")?.exports;
api.serverList = cache.get("@api/ServerList.tsx")?.exports;
api.notices = cache.get("@api/Notices.tsx")?.exports;
function declaredApi(key, declared) {
    return declared && files.has(key) ? load(key) : cache.get(key)?.exports;
}
api.usesDraftStore = usesDraftStore === true;
api.chatButtons = declaredApi("@api/ChatButtons.tsx", plugin.chatBarButton);
api.messageEvents = declaredApi("@api/MessageEvents.ts", plugin.onBeforeMessageSend || plugin.onBeforeMessageEdit);
export default plugin;
