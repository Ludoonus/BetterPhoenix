// SPDX-License-Identifier: Apache-2.0
// The entry and explicit imports are real objects in this worker. Listing
// another installed plugin may read its metadata but never evaluate its code.
import { peerSettings } from "./shared-controls";
const local = new Map();
const records = new WeakMap();
let folders, excluded;

function catalog() {
    if (folders) return folders;
    folders = new Map();
    excluded = Object.create(null);
    for (const [folder, name] of Object.entries(BP_PLUGIN_IDS)) {
        folders.set(name, folder);
        const target = /\.(web|browser|dev|vesktop)$/.exec(folder)?.[1];
        if (target) excluded[name] = target;
    }
    Object.freeze(excluded);
    return folders;
}

export function registerSource(plugin, folder) {
    // Entries can import other entries, including through a cycle. Only
    // register a definition after the original module has finished loading.
    const name = plugin.name;
    if (local.has(name) && local.get(name).plugin !== plugin)
        throw Error("Ambiguous plugin definition: " + name);
    local.set(name, { plugin, folder });
}

function peer(row) {
    if (!row?.filename?.endsWith(".vencord.js")) return;
    if (!records.has(row)) {
        const plugin = Object.freeze({
            name: row.id, description: row.description,
            get settings() { return peerSettings(row); }
        });
        records.set(row, { plugin });
    }
    return records.get(row);
}

function lookup(key) {
    if (typeof key !== "string") return;
    const record = local.get(key);
    if (record) return record;
    const row = globalThis.BdApi.Plugins.get(key);
    if (row?.id === key) return peer(row);
}

function read(record, metadata) {
    if (!record || !metadata) return record?.plugin;
    if (!record.meta) {
        const known = catalog().get(record.plugin.name);
        record.meta = Object.freeze({
            folderName: record.folder || known,
            userPlugin: !known || !!record.folder && record.folder !== known
        });
    }
    return record.meta;
}

function view(metadata) {
    return new Proxy(Object.create(null), {
        get(_target, key) { return read(lookup(key), metadata); },
        has(_target, key) { return !!lookup(key); },
        ownKeys() {
            const keys = new Set(local.keys());
            for (const row of globalThis.BdApi.Plugins.getAll())
                if (peer(row)) keys.add(row.id);
            return [...keys];
        },
        getOwnPropertyDescriptor(_target, key) {
            const record = lookup(key);
            if (record) return { value: read(record, metadata), enumerable: true, configurable: true };
        },
        set: () => false, defineProperty: () => false, deleteProperty: () => false,
        setPrototypeOf: () => false, preventExtensions: () => false
    });
}
export const plugins = view(false);
export const pluginMeta = view(true);
export const moduleRegistry = Object.freeze({
    __esModule: true,
    default: plugins,
    PluginMeta: pluginMeta,
    get ExcludedPlugins() { catalog(); return excluded; }
});
