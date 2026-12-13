// SPDX-License-Identifier: Apache-2.0
import { useSyncExternalStore } from "react";
import { publishModule } from "./webpack";
import { UserSettingsProtoStore as store } from "@webpack/common";

const subscribe = fn => {
    store.addChangeListener(fn);
    return () => store.removeChangeListener(fn);
};
const validName = name => typeof name === "string" && /^[a-zA-Z][\w-]{0,79}$/.test(name);
const scalar = value => typeof value === "boolean" || Number.isFinite(value) ||
    (typeof value === "string" && value.length <= 4096);

// The connection owns the authoritative values. Do not copy account data
// to the plugin's local settings, nor treat a proposed edit as confirmed.
export function connectUserSettings(host, provider) {
    if (!provider || !Array.isArray(provider.settings) || !provider.settings.length ||
        provider.settings.length > 512 || typeof provider.subscribe !== "function")
        throw Error("No Phoenix user settings connection. Account settings are unavailable.");

    let active = true;
    const definitions = Object.create(null);
    for (const item of provider.settings) {
        const { group, name, read, write } = item;
        if (!validName(group) || !validName(name) || typeof read !== "function" ||
            (write !== undefined && typeof write !== "function"))
            throw TypeError("Invalid setting descriptor");
        const signature = JSON.stringify(group) + "," + JSON.stringify(name);
        if (Object.hasOwn(definitions, signature)) throw Error("Duplicate user setting");
        function check() {
            if (!active) throw Error("User settings connection closed");
        }
        function getSetting() {
            check();
            const value = read.call(item);
            if (!scalar(value)) throw TypeError("Unsupported user setting value");
            return value;
        }
        // Serialize edits per key. Each callback sees the provider value after
        // the previous operation settles, including after a rejected write.
        let tail;
        function updateSetting(change) {
            async function apply() {
                check();
                if (!write) throw Error("This setting is read-only");
                const current = getSetting();
                const next = typeof change === "function" ? change(current) : change;
                if (!scalar(next) || typeof next !== typeof current) throw TypeError("Invalid user setting value");
                check();
                await write.call(item, next);
                check();
            }
            const result = tail ? tail.then(apply) : apply();
            tail = result.catch(() => {});
            return result;
        }
        definitions[signature] = Object.freeze({
            userSettingsAPIGroup: group, userSettingsAPIName: name,
            getSetting, updateSetting,
            useSetting: () => useSyncExternalStore(subscribe, getSetting)
        });
    }

    const retire = publishModule("user-settings", Object.freeze(definitions), Object.keys(definitions));
    let unsubscribe;
    function close() {
        if (!active) return;
        active = false;
        host.settingsConnected = false;
        retire();
        if (typeof unsubscribe === "function") unsubscribe();
    }
    try {
        // Let the original API locate its module. A provider missing its
        // required descriptors must fail before any plugin starts.
        if (!Reflect.ownKeys(host.userSettings.UserSettings).length)
            throw Error("Missing user setting definitions");
        unsubscribe = provider.subscribe(() => {
            if (active) host.dispatch({ type: "USER_SETTINGS_PROTO_UPDATE" });
        });
        if (typeof unsubscribe !== "function") throw Error("Missing settings subscription cleanup");
        host.settingsConnected = true;
        return close;
    } catch (error) {
        close();
        throw error;
    }
}
