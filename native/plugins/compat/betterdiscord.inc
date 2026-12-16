// SPDX-License-Identifier: Apache-2.0
// One worker per plugin. Use a CommonJS function scope so script declarations
// cannot collide with the host, and top-level returns work as in BetterDiscord.
R"BD(((source, tags, filename, size, added, modified, configure, settingsOnly) => {
    const meta = {
        ...tags,
        format: "jsdoc",
        id: tags.name || filename,
        slug: filename.slice(0, -".plugin.js".length).replaceAll(" ", "-"),
        filename, size, added, modified,
        runAt: tags.runAt === "idle" ? "idle" : "connection"
    };
    const prepare = configure?.(meta, !settingsOnly);
    const module = { filename, exports: {} };
)BD"
#include "node_events.inc"
R"BD(
    let events;
    function require(id) {
        if (id === "events" || id === "node:events") return events ??= eventsModule();
        throw new TypeError("Node modules are unavailable in a BetterDiscord plugin worker.");
    }
    // Legacy settings can refer to literal event attributes in the plugin
    // source. Never evaluate a string taken from names, data or generated HTML.
    if (/\bon(?:keydown|input|change|click)\s*=/i.test(source)) {
        const handlers = new Map();
        const literal = /\b(on(?:keydown|input|change|click))\s*=\s*(?:"([^"\n]{1,2048})"|'([^'\n]{1,2048})')/gi;
        for (const match of source.matchAll(literal)) {
            if (handlers.size >= 128) break;
            const code = match[2] ?? match[3];
            if (code.includes("$" + "{")) continue;
            const key = match[1].toLowerCase() + "\n" + code;
            if (!handlers.has(key)) handlers.set(key, () => Function("event", code));
        }
        document.bpInlineHandler = (name, code) => handlers.get(name + "\n" + code)?.();
    }
    const execute = Function("require", "module", "exports", "__filename", "__dirname", source);
    execute(require, module, module.exports, filename, "plugins");
    const exported = module.exports?.default ?? module.exports;
    const lifecycle = obj => typeof obj?.start === "function" && typeof obj?.stop === "function";
    // Legacy BetterPhoenix objects may omit stop(). Their worker still
    // owns cleanup. Keep validation strict for factory-created instances.
    const finish = instance => {
        const throughLibrary = prepare?.(instance) === true;
        return settingsOnly ? [instance, throughLibrary] : instance;
    };
    if (typeof exported === "object" && typeof exported?.start === "function") return finish(exported);
    let instance = exported;
    if (typeof exported === "function" && !lifecycle(exported))
        instance = exported.prototype ? new exported(meta) : exported(meta);
    if (!lifecycle(instance))
        throw new TypeError("BetterDiscord plugin must provide start() and stop().");
    return finish(instance);
}))BD"
