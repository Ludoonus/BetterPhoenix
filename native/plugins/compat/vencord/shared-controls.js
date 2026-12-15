// SPDX-License-Identifier: Apache-2.0
import { OptionType as T } from "./utils-types.js";

// These controls have a bounded, public set of choices. A text box, a
// custom component and a plugin's private storage have no such contract.
const controlKey = key => typeof key === "string" && /^[a-zA-Z0-9_-]{1,96}$/.test(key) &&
    !["__proto__", "constructor", "prototype"].includes(key);
const primitive = x => typeof x === "boolean" || Number.isFinite(x) ||
    typeof x === "string" && x.length <= 96;
function describe(settings, key) {
    if (!controlKey(key) || !Object.hasOwn(settings.def, key)) return;
    const d = settings.def[key];
    const flag = v => typeof v === "function" ? v.call(settings) : v;
    if (![T.BOOLEAN, T.SELECT, T.SLIDER].includes(d.type) || d.target === "WEB" || d.private || flag(d.hidden)) return;
    const value = settings.store[key];
    const field = { type: d.type, disabled: !!flag(d.disabled), restartNeeded: !!d.restartNeeded };
    if (d.type === T.BOOLEAN) {
        if (typeof value !== "boolean") return;
    } else if (d.type === T.SELECT) {
        if (!Array.isArray(d.options) || d.options.length > 32 ||
            !d.options.every(o => typeof o.label === "string" && o.label.length <= 96 && primitive(o.value)) ||
            !d.options.some(o => Object.is(o.value, value))) return;
        field.options = d.options.map(o => ({ label: o.label, value: o.value }));
    } else {
        if (d.stickToMarkers || d.componentProps || !Number.isFinite(value) || !Array.isArray(d.markers) ||
            d.markers.length < 2 || d.markers.length > 64 || !d.markers.every(Number.isFinite)) return;
        if (value < Math.min(...d.markers) || value > Math.max(...d.markers)) return;
        field.markers = d.markers.slice();
    }
    return { key, field, value };
}

export function publishControls(settings, subscribe) {
    const ui = globalThis.BetterPhoenixUI;
    if (!ui?.shareControls || !settings || !subscribe) return;
    let last = "";
    function send() {
        const rows = [];
        let bytes = 2;
        for (const key of Object.keys(settings.def)) {
            if (rows.length === 32) break;
            try {
                const control = describe(settings, key);
                if (!control) continue;
                const record = JSON.stringify(control);
                const size = encodeURIComponent(record).replace(/%../g, ".").length + 1;
                if (bytes + size <= 8192) {
                    rows.push(record);
                    bytes += size;
                }
            } catch { /* An optional setting can require a service unavailable here. */ }
        }
        const json = rows.length ? "[" + rows.join(",") + "]" : "";
        if (last !== json && ui.shareControls(json)) last = json;
    }
    send();
    return subscribe(send);
}

// The owner validates the currently visible control again, including the
// current option list. The bridge sends a choice index, never a command.
export function resolveControl(settings, request) {
    const match = /^control:([a-zA-Z0-9_-]{1,96}):([-+.eE0-9]{1,48})$/.exec(request);
    if (!match) return;
    const key = match[1], input = Number(match[2]);
    const control = describe(settings, key);
    if (!control || control.field.disabled || !Number.isFinite(input)) return;
    const d = control.field;
    if (d.type === T.BOOLEAN && input !== 0 && input !== 1) return;
    if (d.type === T.SELECT && (!Number.isInteger(input) || input < 0 || input >= d.options.length)) return;
    if (d.type === T.SLIDER && (input < Math.min(...d.markers) || input > Math.max(...d.markers))) return;
    return { key, input: d.type === T.BOOLEAN ? String(!!input) : String(input) };
}

const peers = new WeakMap();
export function peerSettings(row) {
    const ui = globalThis.BetterPhoenixUI;
    if (!row || !ui?.readControls || !row.filename?.endsWith(".vencord.js")) return;
    const record = ui.readControls(row.id);
    if (!record) return;
    const previous = peers.get(row);
    if (previous?.record === record) return previous.settings;
    try {
        const [owner, revision, rows] = JSON.parse(record);
        const validId = n => Number.isInteger(n) && n > 0 && n <= 0xffffffff;
        if (!validId(owner) || !validId(revision) || !Array.isArray(rows) || rows.length > 32) return;
        const def = Object.create(null), store = Object.create(null);
        for (const { key, field, value } of rows) {
            if (!controlKey(key) || Object.hasOwn(def, key) ||
                ![T.BOOLEAN, T.SELECT, T.SLIDER].includes(field.type) || !primitive(value)) continue;
            const safe = describe({ def: { [key]: field }, store: { [key]: value } }, key);
            if (!safe) continue;
            const d = def[key] = safe.field;
            if (d.options) {
                d.options.forEach(Object.freeze);
                Object.freeze(d.options);
            }
            if (d.markers) Object.freeze(d.markers);
            Object.freeze(d);
            Object.defineProperty(store, key, {
                enumerable: true,
                get: () => value,
                set(next) {
                    if (d.disabled || Object.is(next, value)) return;
                    let choice;
                    if (d.type === T.BOOLEAN && typeof next === "boolean") choice = +next;
                    if (d.type === T.SELECT) choice = d.options.findIndex(o => Object.is(o.value, next));
                    if (d.type === T.SLIDER && Number.isFinite(next) &&
                        next >= Math.min(...d.markers) && next <= Math.max(...d.markers)) choice = next;
                    if (choice === undefined || (d.type === T.SELECT && choice < 0) ||
                        ui.readControls(row.id) !== record || !ui.changeControl(row.id, key, owner, revision, choice))
                        throw Error("This control changed. Reopen the menu and try again.");
                }
            });
        }
        Object.freeze(def);
        Object.freeze(store);
        const settings = Object.freeze({ pluginName: row.id, def, descriptors: def, store });
        peers.set(row, { record, settings });
        return settings;
    } catch { return undefined; }
}
