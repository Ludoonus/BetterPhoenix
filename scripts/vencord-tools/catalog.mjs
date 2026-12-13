// SPDX-License-Identifier: Apache-2.0
import { readFile } from "node:fs/promises";
import { runInNewContext } from "node:vm";
import path from "node:path";

// Only the ID and folder of an upstream top-level entry are build inputs.
// Editing a compatibility assessment must not change the runtime.
export async function pluginIds() {
    const csv = await readFile(new URL("../../docs/COMPATIBILITY_BACKLOG.csv", import.meta.url), "utf8");
    const ids = Object.create(null);
    for (const row of csv.split(/\r?\n/)) {
        if (!row.startsWith("top,")) continue;
        const fields = [...(row + ",").matchAll(/("(?:[^"]|"")*"|[^",]*),/g)].map(m => m[1]);
        const name = fields[1];
        const match = /^https:\/\/raw\.githubusercontent\.com\/Vendicated\/Vencord\/[a-f0-9]{40}\/src\/plugins\/([\w-][\w.-]*)\/index\.tsx?$/.exec(fields[6]);
        if (!match || !/^[A-Za-z0-9][\w .()-]{0,79}$/.test(name) || Object.hasOwn(ids, match[1]))
            throw Error("Invalid plugin identity or duplicate folder in COMPATIBILITY_BACKLOG.csv: " + name);
        ids[match[1]] = name;
    }
    if (!Object.keys(ids).length) throw Error("Missing top-level plugin identities.");
    return ids;
}

// Only use the hash-checked checkout prepared by check-portable. Parse
// declarations with the embedded compiler. Never execute an entry point.
export async function verifyPluginIds(checkout, folders) {
    const ids = await pluginIds();
    const realm = {};
    runInNewContext(await readFile(new URL("./compiler.min.js", import.meta.url), "utf8"), realm);
    if (Object.keys(ids).length !== folders.size) throw Error("Plugin inventory size differs from repository.");
    for (const folder of folders) {
        if (!Object.hasOwn(ids, folder)) throw Error("Missing identity for " + folder);
        const dir = path.join(checkout, "src", "plugins", folder);
        let entry = "index.tsx";
        let source;
        try { source = await readFile(path.join(dir, entry), "utf8"); }
        catch (error) {
            if (error.code !== "ENOENT") throw error;
            entry = "index.ts";
            source = await readFile(path.join(dir, entry), "utf8");
        }
        const actual = realm.pluginId(source, entry);
        if (actual !== ids[folder]) throw Error("Plugin ID changed: " + folder + " exports " + actual);
    }
    console.log("PASS %d original plugin IDs match the standalone import catalog", folders.size);
}
