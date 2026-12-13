// SPDX-License-Identifier: Apache-2.0
// Runs inside the enabled plugin's worker. Dependencies can only come from
// the staged module graph or the same host adapters used by fixture builds.
import { hostImports } from "betterphoenix:imports";
// Discard resource copies produced by older importers. The worker serves pinned URLs.
delete globalThis.__bpResources;
const [entry, files] = globalThis.__bpSource;
delete globalThis.__bpSource;
const cache = new Map();
function load(key) {
    if (hostImports.has(key)) return hostImports.get(key);
    if (cache.has(key)) return cache.get(key).exports;
    const record = files.get(key);
    if (!record) throw Error("Missing plugin module " + key);
    const [dependencies, init] = record;
    const module = { exports: {} };
    cache.set(key, module);
    init(module, module.exports, specifier => {
        if (!Object.hasOwn(dependencies, specifier)) throw Error("Unsupported require: " + specifier);
        return load(dependencies[specifier]);
    });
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
const plugin = load(entry).default;
if (!plugin || typeof plugin.name !== "string") throw Error("Missing Vencord plugin definition");
// Reuse the original API modules instantiated by this graph. Never evaluate
// another copy of a registry that already owns the plugin's listeners.
const api = globalThis.VencordHost;
api.serverList = cache.get("@api/ServerList.tsx")?.exports;
api.notices = cache.get("@api/Notices.tsx")?.exports;
api.chatButtons = cache.get("@api/ChatButtons.tsx")?.exports;
api.messageEvents = cache.get("@api/MessageEvents.ts")?.exports;
export default plugin;
