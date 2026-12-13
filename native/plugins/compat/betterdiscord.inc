// SPDX-License-Identifier: Apache-2.0
// One worker per plugin. Use a CommonJS function scope so script declarations
// cannot collide with the host, and top-level returns work as in BetterDiscord.
R"BD(((source, tags, filename, size, added, modified) => {
    const meta = {
        ...tags,
        format: "jsdoc",
        id: tags.name || filename,
        slug: filename.slice(0, -".plugin.js".length).replaceAll(" ", "-"),
        filename, size, added, modified,
        runAt: tags.runAt === "idle" ? "idle" : "connection"
    };
    const module = { filename, exports: {} };
    function require() {
        throw new TypeError("Node modules are unavailable in a BetterDiscord plugin worker.");
    }
    const execute = Function("require", "module", "exports", "__filename", "__dirname", source);
    execute(require, module, module.exports, filename, "plugins");
    const exported = module.exports?.default ?? module.exports;
    const lifecycle = obj => typeof obj?.start === "function" && typeof obj?.stop === "function";
    // Legacy BetterPhoenix objects may omit stop(). Their worker still
    // owns cleanup. Keep validation strict for factory-created instances.
    if (typeof exported === "object" && typeof exported?.start === "function") return exported;
    let instance = exported;
    if (typeof exported === "function" && !lifecycle(exported))
        instance = exported.prototype ? new exported(meta) : exported(meta);
    if (!lifecycle(instance))
        throw new TypeError("BetterDiscord plugin must provide start() and stop().");
    return instance;
}))BD"
