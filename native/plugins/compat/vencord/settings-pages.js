// SPDX-License-Identifier: Apache-2.0
// Settings entries belong to the original framework module in this worker.
// Re-read the list on demand so startup, removal and teardown take effect.
export function registeredPages(settingsSource) {
    const entries = settingsSource?.customEntries;
    if (!Array.isArray(entries) || !entries.length) return [];
    if (entries.length > 32) throw RangeError("Too many custom settings pages");
    const keys = new Set();
    return entries.map(entry => {
        const { key, title, panelTitle, Component, Icon } = entry ?? {};
        if (typeof key !== "string" || !key || key.length > 128 || keys.has(key) ||
            typeof title !== "string" || !title.trim() || title.length > 128 ||
            (panelTitle != null && (typeof panelTitle !== "string" || panelTitle.length > 128)) ||
            (typeof Component !== "function" && typeof Component?.$$typeof !== "symbol"))
            throw TypeError("Invalid or duplicate custom settings page");
        keys.add(key);
        return { key, title: panelTitle || title, Component, Icon };
    });
}
