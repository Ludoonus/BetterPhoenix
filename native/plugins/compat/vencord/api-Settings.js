// SPDX-License-Identifier: Apache-2.0
import { useSyncExternalStore } from "react";
import { peerSettings, publishControls, resolveControl } from "./shared-controls";
import { OptionType as T } from "./utils-types";

// Lazily allocate host preferences in a separate namespace from plugin options.
let notifications;
function notificationSettings() {
    return notifications ??= createSettings({
        timeout: { type: T.NUMBER, default: 5000, min: 0 },
        position: { type: T.SELECT, options: [{value:"bottom-right",default:true},{value:"top-right"}] },
        useNative: { type: T.STRING, default: "not-focused" },
        logLimit: { type: T.NUMBER, default: 50, min: 0, max: 200 }
    }, {}, "vencord.notifications.v1");
}

export const Settings = Object.freeze({
    get notifications() { return notificationSettings().store; },
    get useQuickCss() { return globalThis.BetterPhoenixUI?.quickCss?.() ?? true; },
    set useQuickCss(enabled) {
        if (typeof enabled !== "boolean") throw TypeError("Expected a Quick CSS switch");
        if (!globalThis.BetterPhoenixUI?.quickCss?.(enabled))
            throw Error("Change Quick CSS from a connected plugin control");
    },
    get enabledThemes() {
        const themes = globalThis.BdApi.Themes;
        return themes.getAll().filter(row => themes.isEnabled(row.filename)).map(row => row.filename);
    },
    set enabledThemes(names) {
        const themes = globalThis.BdApi.Themes;
        if (!Array.isArray(names) || names.length > 32 || names.some(name =>
            typeof name !== "string" || themes.get(name)?.filename !== name))
            throw TypeError("Expected installed theme filenames");
        const enabled = new Set(names);
        for (const { filename } of themes.getAll()) {
            if (enabled.has(filename) === themes.isEnabled(filename)) continue;
            if (enabled.has(filename)) themes.enable(filename);
            else themes.disable(filename);
        }
    }
});

export function useSettings(paths) {
    if (paths?.length && paths.every(key => key === "notifications" || key.startsWith("notifications."))) {
        notificationSettings().use();
        return Settings;
    }
    const settings = (globalThis.BetterPhoenixComposer ?? globalThis.VencordHost?.localDraft)?.settings;
    if (!settings) throw Error("Connected composer settings are unavailable");
    return settings;
}

const kinds = new Map([[T.BOOLEAN, "toggle"], [T.STRING, "text"], [T.NUMBER, "number"],
    [T.BIGINT, "bigint"], [T.SELECT, "select"], [T.SLIDER, "number"]]);

function initial(d) {
    return d.type === T.SELECT ? d.options.find(o => o.default)?.value : d.default;
}

function validType(d, value) {
    switch (d.type) {
        case T.STRING: return typeof value === "string";
        case T.BOOLEAN: return typeof value === "boolean";
        case T.SELECT: return d.options.some(o => Object.is(o.value, value));
        case T.BIGINT: if (typeof value !== "bigint") return false; break;
        case T.NUMBER: if (!Number.isFinite(value)) return false; break;
        case T.SLIDER:
            return Number.isFinite(value) && value >= Math.min(...d.markers) && value <= Math.max(...d.markers)
                && (!d.stickToMarkers || d.markers.includes(value));
        default: return true;
    }
    return !(value < d.min || value > d.max);
}

function decode(d, input) {
    if (typeof input !== "string") return;
    switch (d.type) {
        case T.BOOLEAN: return input === "true" ? true : input === "false" ? false : undefined;
        case T.STRING: return input;
        case T.SELECT: return /^\d+$/.test(input) ? d.options[Number(input)]?.value : undefined;
        case T.BIGINT: return /^-?\d+$/.test(input) ? BigInt(input) : undefined;
        case T.NUMBER: case T.SLIDER: return input.trim() ? Number(input) : undefined;
    }
}

// Each store owns its wrappers. Keep the plain tree free of proxies, including
// when splice moves an element or the plugin assigns a value read from store.
const mutators = new Set(["copyWithin", "fill", "pop", "push", "reverse", "shift", "sort", "splice", "unshift"]);
function container(value) {
    if (!value || typeof value !== "object") return false;
    const proto = Object.getPrototypeOf(value);
    return Array.isArray(value) || proto === Object.prototype || proto === null;
}

function cloneDefault(value) {
    if (!container(value)) return value;
    if (Array.isArray(value)) return value.map(cloneDefault);
    return Object.fromEntries(Object.entries(value).map(([key, item]) => [key, cloneDefault(item)]));
}

function observableStore(data, changed) {
    const raw = new WeakMap();
    const roots = new Map();
    function observe(target, owner) {
        if (owner?.views.has(target)) return owner.views.get(target);
        let batching = false, dirty = false;
        function mutate(key, value, remove) {
            const had = Object.hasOwn(target, key);
            const old = target[key];
            value = raw.get(value) ?? value;
            if (remove ? !had : had && Object.is(old, value)) return true;
            const array = Array.isArray(target);
            const length = array && target.length;
            const tail = !batching && array && key === "length" && value < length ? target.slice(value) : null;
            // An object received from JSON may have a key named "__proto__".
            // New keys are always own data properties.
            const ok = remove ? Reflect.deleteProperty(target, key)
                : had ? Reflect.set(target, key, value)
                : Reflect.defineProperty(target, key, { value, writable: true, enumerable: true, configurable: true });
            if (!ok || (owner && data[owner.key] !== owner.root)) return ok;
            if (batching) { dirty = true; return true; }
            try {
                changed(owner ? owner.key : key);
            } catch (error) {
                if (had) target[key] = old;
                else delete target[key];
                if (array) target.length = length;
                if (tail) for (const i of Object.keys(tail)) target[length - tail.length + Number(i)] = tail[i];
                throw error;
            }
            if (!owner) roots.delete(key);
            return true;
        }
        const proxy = new Proxy(target, {
            get(_, key, receiver) {
                const value = Reflect.get(target, key, receiver);
                // One push or splice can issue many writes. Persist only the
                // final array and never expose an intermediate hole to React.
                if (owner && Array.isArray(target) && mutators.has(key) && value === Array.prototype[key]) {
                    return function (...args) {
                        if (this !== proxy || batching) return Reflect.apply(value, this, args);
                        const before = target.slice();
                        batching = true;
                        dirty = false;
                        try {
                            const result = Reflect.apply(value, proxy, args);
                            batching = false;
                            if (dirty) changed(owner.key);
                            return result;
                        } catch (error) {
                            target.length = 0;
                            target.length = before.length;
                            Object.assign(target, before);
                            throw error;
                        } finally { batching = false; }
                    };
                }
                if (!Object.hasOwn(target, key) || !container(value)) return value;
                let scope = owner || roots.get(key);
                if (!owner && scope?.root !== value) {
                    scope = { key, root: value, views: new WeakMap() };
                    roots.set(key, scope);
                }
                return observe(value, scope);
            },
            set(_, key, value) { return mutate(key, value, false); },
            deleteProperty(_, key) { return mutate(key, undefined, true); }
        });
        raw.set(proxy, target);
        owner?.views.set(target, proxy);
        return proxy;
    }
    return observe(data);
}

export function definePluginSettings(def, checks = {}) {
    return createSettings(def, checks, "vencord.settings.v1");
}

// A source import can evaluate settings declarations from several plugins
// in one worker. Imported copies never read another installed worker's data.
const syncPlain = new WeakMap();
// Settings menus render in a different worker from most of their controls.
// Subscribe only for as long as a mounted component reads the shared view.
const sharedListeners = new Set();
let snapshot = 0;
function listenToCatalog(listener) {
    sharedListeners.add(listener);
    if (sharedListeners.size === 1) globalThis.BetterPhoenixUI?.watchControls?.(true);
    return () => {
        if (sharedListeners.delete(listener) && !sharedListeners.size)
            globalThis.BetterPhoenixUI?.watchControls?.(false);
    };
}
export function updateCatalog() {
    snapshot++;
    for (const listener of [...sharedListeners]) listener();
}

const observers = new WeakMap();
export function shareSettings(settings) {
    return publishControls(settings, observers.get(settings));
}
export function sourceSettings(folder, sourceName) {
    const key = folder ? "vencord.import." + folder + ".v1" : "vencord.settings.v1";
    const pending = [];
    let owner;
    // Bind the active import's own data before top-level migrations. A
    // sibling import receives a separate namespace, including during load.
    const plain = Object.create(null), reactive = Object.create(null);
    const PlainSettings = Object.freeze({ plugins: plain });
    const registry = new Proxy(reactive, {
        get(target, key) {
            if (typeof key !== "string" || Object.hasOwn(target, key)) return target[key];
            if (globalThis.BetterPhoenixUI?.readControls)
                return peerSettings(globalThis.BdApi.Plugins.get(key))?.store;
        }
    });
    const localSettings = Object.freeze(Object.create(Settings, {
        plugins: { value: registry, enumerable: true }
    }));
    let current;
    function expose(name, settings) {
        if (current && current.name !== name) {
            delete plain[current.name];
            delete reactive[current.name];
        }
        if (!name || !settings?.plain || !settings?.store) return;
        current = { name, settings };
        plain[name] = settings.plain;
        reactive[name] = settings.store;
    }
    const SettingsStore = Object.freeze({
        plain: PlainSettings,
        markAsChanged() {
            if (!current) return;
            const { name, settings } = current;
            const next = plain[name];
            if (!next || typeof next !== "object" || Array.isArray(next)) return;
            if (next !== settings.plain) {
                for (const key of Object.keys(settings.plain)) delete settings.plain[key];
                Object.assign(settings.plain, next);
                for (const [key, d] of Object.entries(settings.def))
                    settings.plain[key] = settingValue(d, settings.plain[key]);
                plain[name] = settings.plain;
            }
            syncPlain.get(settings)?.();
        }
    });
    // The local namespace follows the import, independent of display name.
    // Resolve old names only inside this worker for chained key migrations.
    const renamed = new Map();
    function migratePluginSettings(name, ...previous) {
        if (typeof name !== "string") return;
        for (const old of previous) if (typeof old === "string" && old !== name) renamed.set(old, name);
    }
    function migratePluginSetting(name, from, to) {
        if (!owner) {
            pending.push([name, from, to]);
            return;
        }
        for (let n = 0; name !== owner.name && n < renamed.size && renamed.has(name); n++) name = renamed.get(name);
        if (name !== owner.name || typeof from !== "string" || typeof to !== "string") return;
        let saved;
        try { saved = JSON.parse(localStorage.getItem(key)); } catch { return; }
        if (!saved || typeof saved !== "object" || Array.isArray(saved) ||
            !Object.hasOwn(saved, from) || Object.hasOwn(saved, to)) return;
        const next = { ...saved, [to]: saved[from] };
        delete next[from];
        localStorage.setItem(key, JSON.stringify(next));
        const settings = owner.settings;
        if (settings?.plain) {
            delete settings.plain[from];
            const d = settings.def[to];
            settings.plain[to] = d ? settingValue(d, next[to]) : next[to];
        }
    }
    return {
        PlainSettings, Settings: localSettings, SettingsStore,
        useSettings(paths) {
            if (!paths?.length || paths.every(path => path === "enabledThemes" || path === "useQuickCss")) {
                useSyncExternalStore(listenToCatalog, () => snapshot);
                return localSettings;
            }
            if (current && paths?.length && paths.every(path =>
                path === "plugins." + current.name || path.startsWith("plugins." + current.name + "."))) {
                current.settings.use();
                return localSettings;
            }
            return useSettings(paths);
        },
        definePluginSettings(def, checks = {}) {
            const settings = createSettings(def, checks, key);
            if (!owner) expose(sourceName, settings);
            return settings;
        },
        migratePluginSetting, migratePluginSettings,
        // The literal plugin name is available after module evaluation.
        // Resolve top-level migrations before the first lifecycle callback.
        bind(plugin) {
            if (owner) return;
            owner = plugin;
            if (plugin.settings) {
                plugin.settings.pluginName = plugin.name;
                expose(plugin.name, plugin.settings);
            }
            for (const args of pending.splice(0)) migratePluginSetting(...args);
        }
    };
}

function settingValue(d, value) {
    if (d.type === T.BIGINT && typeof value === "string" && /^-?\d+$/.test(value)) value = BigInt(value);
    return value !== undefined && validType(d, value) ? value : cloneDefault(initial(d));
}

function createSettings(def, checks, storageKey) {
    const data = Object.create(null);
    const listeners = new Set();
    const revisions = new Map();
    let version = 0;
    let saved = {};
    try { saved = JSON.parse(localStorage.getItem(storageKey)) || {}; } catch {}
    for (const [key, d] of Object.entries(def)) {
        if (Object.hasOwn(checks, key)) Object.assign(d, checks[key]);
        data[key] = settingValue(d, Object.hasOwn(saved, key) ? saved[key] : undefined);
    }
    for (const [key, value] of Object.entries(saved)) if (!Object.hasOwn(def, key)) data[key] = value;

    const subscribe = fn => { listeners.add(fn); return () => listeners.delete(fn); };
    function persist() {
        localStorage.setItem(storageKey, JSON.stringify(data, (_, v) => typeof v === "bigint" ? String(v) : v));
    }
    const store = observableStore(data, key => {
        const callback = Object.hasOwn(def, key) && def[key].onChange;
        const previous = callback && localStorage.getItem(storageKey);
        persist();
        try {
            if (callback) callback.call(settings, data[key]);
        } catch (error) {
            if (previous === null) localStorage.removeItem(storageKey);
            else localStorage.setItem(storageKey, previous);
            throw error;
        }
        revisions.set(key, ++version);
        for (const listener of listeners) listener();
    });
    const settings = {
        store, plain: data, def, descriptors: def, pluginName: "",
        withPrivateSettings() { return this; },
        set(key, value) { store[key] = value; },
        use(keys) {
            useSyncExternalStore(subscribe, () => keys
                ? keys.map(k => revisions.get(k.split(".")[0]) || 0).join(",") : version);
            return store;
        }
    };
    observers.set(settings, subscribe);
    syncPlain.set(settings, () => {
        persist();
        ++version;
        for (const key of Object.keys(data)) revisions.set(key, version);
        for (const listener of listeners) listener();
    });
    return settings;
}

// Only the worker sees plugin functions. The manager exchanges strings and
// selected indices. It never evaluates source or infers behavior from a key.
export function editor(plugin, commit, openDialog, pages = []) {
    const { settings, settingsAboutComponent } = plugin;
    const def = settings?.def ?? {};
    if (!Object.keys(def).length && !settingsAboutComponent && !pages.length) return;
    const flag = value => Boolean(typeof value === "function" ? value.call(settings) : value);
    const visible = d => d.target !== "WEB" && !flag(d.hidden) && d.type !== T.CUSTOM;
    function field(key) {
        const d = Object.hasOwn(def, key) && def[key];
        if (!d || !visible(d) || flag(d.disabled)) throw Error("This setting is unavailable.");
        return d;
    }
    function write(key, value) {
        const d = field(key);
        // The original editor already ran isValid. Never repeat that callback.
        if (!validType(d, value)) throw Error("Choose a valid value.");
        settings.store[key] = value;
    }
    return (request, controls) => {
        const store = settings?.store;
        const remote = typeof request === "string" && request.startsWith("control:");
        let error = "", restart = false;
        if (request === "dialog") {
            try {
                if (controls) globalThis.VencordHost.installSettingViews(controls);
                openDialog(plugin, visible, write, pages);
                return JSON.stringify({ rows: [], error, restart, dialog: true });
            } catch (e) { error = String(e.message || e).slice(0, 240); }
        } else if (request) {
            try {
                const { key, input } = remote ? resolveControl(settings, request) : JSON.parse(request);
                const d = field(key);
                if (!kinds.has(d.type)) throw Error("This setting is unavailable.");
                const value = decode(d, input);
                if (value === undefined || !validType(d, value)) throw Error("Choose a valid value.");
                const accepted = d.isValid ? d.isValid.call(settings, value) : true;
                if (accepted !== true) throw Error(typeof accepted === "string" ? accepted : "Invalid value.");
                commit(() => { store[key] = value; });
                restart = !!d.restartNeeded;
            } catch (e) { error = String(e.message || e).slice(0, 240); }
        }
        if (remote) return error ? "rejected" : "ok";
        const rows = [];
        let canOpen = !!settingsAboutComponent || !!pages.length;
        for (const [key, d] of Object.entries(def)) {
            if (!visible(d)) continue;
            if (globalThis.VencordHost.settingViews || (d.type === T.COMPONENT && typeof d.component === "function")) canOpen = true;
            const description = d.description || "";
            const acronyms = description.match(/\b[A-Z]{2,}s?\b/g) || [];
            const title = d.displayName || key.replace(/([a-z\d])([A-Z])/g, "$1 $2")
                .replace(/[_-]+/g, " ").replace(/^./, s => s.toUpperCase())
                .replace(/\b[A-Za-z]+\b/g, word =>
                    acronyms.find(term => term.toLowerCase() === word.toLowerCase()) || word);
            const select = d.type === T.SELECT;
            const value = select ? d.options.findIndex(o => Object.is(o.value, store[key])) : store[key];
            rows.push({ key, title, description, kind: kinds.get(d.type) || (d.type === T.COMPONENT ? "component" : "unsupported"),
                disabled: flag(d.disabled), value: String(value ?? ""),
                choices: select ? d.options.map(o => o.label) : [] });
        }
        const needsSource = !globalThis.VencordHost.settingViews && rows.some(row => row.kind !== "unsupported" && row.kind !== "component");
        return JSON.stringify({ rows, error, restart, canOpen: canOpen || needsSource, needsSource });
    };
}
