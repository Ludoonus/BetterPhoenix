// SPDX-License-Identifier: Apache-2.0
// Runs inside the enabled plugin's worker. Dependencies can only come from
// the staged module graph or the same host adapters used by fixture builds.
import { hostImports } from "betterphoenix:imports";
import { moduleRegistry, registerSource } from "../../native/plugins/compat/vencord/plugin-registry";
// Discard resource copies produced by older importers. The worker serves pinned URLs.
delete globalThis.__bpResources;
const [entry, files, entryFolder] = globalThis.__bpSource;
hostImports.set("~plugins", moduleRegistry);
// Ordinary BetterDiscord workers retain their unsupported Vencord getter.
// Install the actual namespace here without invoking that getter first.
Object.defineProperty(globalThis, "Vencord", {
    value: Object.freeze({ Plugins: hostImports.get("@api/PluginManager") }), configurable: true
});
delete globalThis.__bpSource;
const cache = new Map();
const scopes = new Map();
function settingsFor(folder) {
    if (!scopes.has(folder)) {
        const base = hostImports.get("@api/Settings");
        const { bind, ...local } = base.sourceSettings(folder);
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
    // Installed modules store the original CSS. Key by module path so two
    // files with identical contents can be enabled independently.
    if (key.endsWith(".css?managed"))
        module.exports = globalThis.VencordHost.registerStyle(key, module.exports);
    return module.exports;
}
// Shared UI styles are the base layer even when the plugin imports its
// own stylesheet first. Managed sheets stay under plugin control. A later
// require reuses the cached module and never inserts a second style node.
for (const key of files.keys()) {
    if (key.startsWith("@components/") && key.endsWith(".css")) load(key);
}
// Upstream initStyles builds utilities as well as loading ordinary CSS.
// Only initialize components supplied by this graph. Pass their own output
// through the normal style registry before plugin rules are evaluated.
for (const [key, exportName] of [
    ["@components/Text.tsx", "generateTextCss"],
    ["@components/margins.ts", "generateMarginCss"]
]) {
    if (!files.has(key)) continue;
    const generate = load(key)[exportName];
    if (typeof generate === "function") globalThis.VencordHost.enableStyle(generate());
}
const plugin = load(entry).default;
if (!plugin || typeof plugin.name !== "string") throw Error("Missing Vencord plugin definition");
// Reuse the original API modules instantiated by this graph. Never evaluate
// another copy of a registry that already owns the plugin's listeners.
const api = globalThis.VencordHost;
api.userSettings = cache.get("@api/UserSettings.ts")?.exports;
api.serverList = cache.get("@api/ServerList.tsx")?.exports;
api.notices = cache.get("@api/Notices.tsx")?.exports;
api.chatButtons = cache.get("@api/ChatButtons.tsx")?.exports;
api.messageEvents = cache.get("@api/MessageEvents.ts")?.exports;
export default plugin;
