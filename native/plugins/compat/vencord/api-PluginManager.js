// SPDX-License-Identifier: Apache-2.0
const host = globalThis.VencordHost;
export function isPluginEnabled(name) {
    return host.isPluginEnabled(name);
}

// Share object identity with the default export of Vencord's virtual module.
export { plugins } from "./plugin-registry";

function evaluate(settings, condition) {
    return !!(typeof condition === "function" ? condition.call(settings) : condition);
}
export const isSettingHidden = (settings, field) => evaluate(settings, field.hidden);
export const isSettingDisabled = (settings, field) => evaluate(settings, field.disabled);
export function hasAnyVisibleSettings({ settings }) {
    return !!settings && Object.values(settings.def).some(field => !isSettingHidden(settings, field));
}
export function pluginRequiresRestart({ requiresRestart, patches }) {
    return !!(requiresRestart ?? patches?.length);
}