// SPDX-License-Identifier: Apache-2.0
// Compiler-only realm. No plugin code or module initializers run here.
import { transform } from "sucrase";
import { parse as parseSyntax } from "sucrase/dist/esm/parser/index.js";
import { parse } from "es-module-lexer/js";

const allowed = new Set(BP_IMPORTS);
const maxModules = 96;
// Source roots are separate namespaces, even for relative imports. The
// platform APIs and the error boundary stay under host control.
const packages = new Set(["@vencord/discord-types/enums", "@api/DataStore", "@api/Notifications"]);
const roots = ["@debug/", "@components/", "@utils/", "@shared/", ...Array.from(packages, id => id + "/")];
const sourceApis = new Set(["@api/UserSettings", "@api/ServerList", "@api/ChatButtons", "@api/MessageEvents", "@api/Notices", "@api/Notifications/notificationLog"]);
const rootFor = id => roots.find(root => id.startsWith(root)) || (id.startsWith("@api/") ? "@api/" : undefined);
const hostOnly = new Set(["@components/ErrorBoundary", "@utils/discord", "@utils/Logger"]);
function local(from, request, textOnly = false) {
    const parts = from.split("/");
    parts.pop();
    for (const part of request.split("/")) {
        if (part === ".") continue;
        if (part === "..") {
            if (!parts.length) throw Error("Import leaves the selected plugin folder.");
            parts.pop();
        } else {
            if (!/^[\w.-]+$/.test(part) || part.endsWith(".")) throw Error("Unsupported local path " + request);
            parts.push(part);
        }
    }
    const path = parts.join("/");
    if (textOnly) {
        if (!/\.(?:txt|[jt]sx?|css)$/.test(path)) throw Error("Unsupported text resource " + request);
        return [path];
    }
    if (!path) return ["index.tsx", "index.ts", "index.js", "index.jsx"];
    if (path.endsWith(".js")) return [path, path.slice(0, -3) + ".ts", path.slice(0, -3) + ".tsx"];
    if (/\.(css|tsx?|jsx?)$/.test(path)) return [path];
    return [".tsx", ".ts", ".jsx", ".js", "/index.tsx", "/index.ts", "/index.jsx", "/index.js"]
        .map(ext => path + ext);
}

// Read only the exported definition. The pinned Sucrase parser labels
// object keys with their owning brace, even inside TSX, strings and comments.
function definition(source, file, tokens) {
    const text = i => tokens[i] ? source.slice(tokens[i].start, tokens[i].end) : "";
    const calls = [];
    for (let i = 0; i < tokens.length; ++i)
        if (text(i) === "definePlugin" && text(i+1) === "(" && text(i+2) === "{") calls.push(i);
    const start = calls.find(i => text(i-2) === "export" && text(i-1) === "default") ??
        (calls.length === 1 ? calls[0] : -1);
    const fail = message => { throw Error(message + " in " + file + "."); };
    if (start < 0) fail("Expected export default definePlugin");
    const owner = tokens[start+2].contextId;
    const literal = i => {
        const match = /^(["'])([A-Za-z0-9][\w .()-]{0,79})\1$/.exec(text(i));
        if (!match || /[. ]$/.test(match[2])) fail("Expected a literal plugin ID");
        return match[2];
    };
    const endValue = i => {
        if (![",", "}"].includes(text(i))) fail("Use literal plugin metadata");
    };
    let name, dependencies;
    for (let i = start + 3; i < tokens.length; ++i) {
        if (tokens[i].contextId !== owner) continue;
        if (text(i) === "}") break;
        const key = text(i).replace(/^['"]|['"]$/g, "");
        if (key !== "name" && key !== "dependencies") continue;
        if (text(i+1) !== ":") fail("Expected a literal " + key);
        if (key === "name") {
            if (name) fail("Duplicate plugin name");
            name = literal(i+2);
            endValue(i+3);
            continue;
        }
        if (dependencies || text(i+2) !== "[") fail("Expected one literal dependencies array");
        dependencies = [];
        let j = i + 3;
        while (text(j) !== "]") {
            const id = literal(j++);
            if (!dependencies.includes(id)) dependencies.push(id);
            if (dependencies.length > 32) fail("Too many plugin dependencies");
            if (text(j) === "]") break;
            if (text(j++) !== ",") fail("Expected a list of plugin IDs");
        }
        endValue(j+1);
    }
    if (!name) fail("Expected definePlugin with a literal plugin name");
    return { name, dependencies: (dependencies || []).join(",") };
}

globalThis.compilePlugin = function(entry, folder = "", repository = false, revision) {
    // Keep each plugin a separate root even when following a relative
    // import from a helper. Each explicit alias stays in the same ZIP.
    function pluginRoot(id) {
        if (!repository || !id.startsWith("@plugins/")) return;
        const label = id.split("/", 2)[1];
        if (!/^[\w-][\w.-]*$/.test(label) || label.endsWith(".") || label === "node_modules")
            throw Error("Unsupported plugin folder in " + id);
        return "@plugins/" + label + "/";
    }
    const self = folder && "@plugins/" + folder + "/";
    const sources = new Map();
    const modules = new Map();
    let metadata, media = false, control = false;
    function resolve(from, specifier) {
        if (specifier === "~git-hash" || specifier === "~git-remote") {
            if (modules.has(specifier)) return specifier;
            if (modules.size >= maxModules) throw Error("Plugin has too many imports.");
            let value;
            if (specifier === "~git-hash") {
                if (!repository || typeof revision !== "string" || !/^(?:[a-f0-9]{40}|[a-f0-9]{64})$/.test(revision))
                    throw Error("Missing Git revision. Choose the original repository ZIP downloaded from GitHub.");
                value = revision.slice(0, 7);
            } else {
                const manifest = repository && readSource("~git-remote");
                let repo;
                if (manifest) {
                    try { repo = JSON.parse(manifest)?.repository; }
                    catch { throw Error("Invalid package.json in the repository ZIP."); }
                }
                const url = typeof repo === "string" ? repo : repo?.url;
                const match = typeof url === "string" && /^(?:(?:git\+)?https:\/\/github\.com\/|git@github\.com:)([a-zA-Z0-9-]+\/[\w-][\w.-]*?)(?:\.git)?$/.exec(url);
                if (!match) throw Error("Missing GitHub repository in the ZIP's package.json.");
                value = match[1];
            }
            // A real default export also supports re-exports through other modules.
            modules.set(specifier, { deps: Object.create(null),
                code: "exports.__esModule=true;exports.default=" + JSON.stringify(value) });
            return specifier;
        }
        if (hostOnly.has(specifier)) return specifier;
        if (allowed.has(specifier) && specifier.startsWith("@api/")) return specifier;
        const textOnly = specifier.startsWith("file://");
        const managed = !textOnly && specifier.endsWith(".css?managed");
        const request = textOnly ? "./" + specifier.slice(7) : managed ? specifier.slice(0, -8) : specifier;
        if (request.startsWith("@api/") && !sourceApis.has(request) && !packages.has(request))
            throw Error(from + " needs an unsupported import: " + request);
        if (from.startsWith("@api/") && ["./ContextMenu", "./Settings", "./PluginManager"].includes(request))
            return "@api/" + request.slice(2);
        if (self && request + "/" === self) return resolve("root", "./" + entry);
        // Imports back into the selected folder reuse the original local records.
        if (self && request.startsWith(self)) return resolve("root", "./" + specifier.slice(self.length));
        const target = packages.has(request) ? request + "/index" : request;
        const sibling = pluginRoot(target);
        const alias = sibling || rootFor(target);
        if (!alias && allowed.has(specifier)) return specifier;
        if (!alias && !/^\.{1,2}(\/|$)/.test(request))
            throw Error(from + " needs an unsupported import: " + request);
        const root = alias || pluginRoot(from) || rootFor(from) || "";
        const parent = alias ? "root" : from.slice(root.length);
        // Bare aliases and explicit /index imports share extension order.
        const path = sibling && target + "/" === sibling ? "index" : alias ? target.slice(root.length) : request;
        for (const relative of local(parent, path, textOnly)) {
            const file = root + relative;
            let source = sources.get(file);
            if (source == null) {
                source = readSource(file);
                if (source == null) continue;
                sources.set(file, source);
            }
            const key = file + (textOnly ? "?text" : managed ? "?managed" : "");
            if (modules.has(key)) return key;
            if (modules.size >= maxModules) throw Error("Plugin has too many imports.");
            const item = { deps: Object.create(null), code: "" };
            modules.set(key, item);
            if (textOnly) item.code = "module.exports=" + JSON.stringify(source);
            else if (file.endsWith(".css")) {
                const text = JSON.stringify(source);
                item.code = managed ? "module.exports=" + text : "globalThis.VencordHost.enableStyle(" + text + ")";
            } else {
                const options = { transforms: ["typescript"], disableESTransforms: true,
                    production: true, jsxRuntime: "automatic", filePath: file };
                if (file.endsWith("x")) options.transforms.push("jsx");
                const esm = transform(source, options).code;
                // Preserve cycles by registering the record before descending.
                const imports = parse(esm, file)[0];
                for (const ref of imports) {
                    if (ref.d !== -1 || typeof ref.n !== "string")
                        throw Error(file + " uses a dynamic import or import.meta.");
                    item.deps[ref.n] = resolve(file, ref.n);
                }
                item.code = transform(esm, { transforms: ["imports"], disableESTransforms: true, filePath: file }).code;
                if (file === entry || /\b(?:SPOTIFY_PLAYER_STATE|vcSpotifyMarker|SpotifyStore)\b/.test(esm)) {
                    const { tokens } = parseSyntax(esm, false, false, false);
                    if (file === entry) metadata = definition(esm, file, tokens);
                    const token = i => tokens[i] ? esm.slice(tokens[i].start, tokens[i].end) : "";
                    for (let i = 0; i < tokens.length; ++i) {
                        const key = token(i);
                        // Only a value import or literal store lookup requests media.
                        // Type-only imports have already been erased by Sucrase.
                        if (key === "SpotifyStore" && token(i-1) !== "as" &&
                            imports.some(ref => ref.n === "@webpack/common" &&
                                tokens[i].start >= ref.ss && tokens[i].end <= ref.se)) media = true;
                        if (/^["']SpotifyStore["']$/.test(key) && token(i-1) === "(" &&
                            ["findStore", "findStoreLazy", "byStoreName", "getStore"].includes(token(i-2)))
                            media = true;
                        if (/^(?:SPOTIFY_PLAYER_STATE|["']SPOTIFY_PLAYER_STATE["'])$/.test(key)) media = true;
                        if (/^["']vcSpotifyMarker["']$/.test(key) && token(i-1) === "(" &&
                            ["findByProps", "findByPropsLazy"].includes(token(i-2))) {
                            media = control = true;
                        }
                    }
                }
            }
            return key;
        }
        if (alias && !sibling && allowed.has(specifier)) return specifier;
        if (root) throw Error("Missing " + request + " imported from " + from + ". Choose the full Vencord repository ZIP with " + root + " sources.");
        throw Error("Missing " + request + " imported from " + from + ".");
    }
    const main = resolve("root", "./" + entry);
    // A framework dependency is supplied only when the original API is
    // actually present in this graph. Other plugin IDs still need a worker.
    const supplied = new Set();
    if (modules.has("@api/ServerList.tsx")) supplied.add("ServerListAPI");
    if (modules.has("@api/UserSettings.ts")) supplied.add("UserSettingsAPI");
    metadata.dependencies = metadata.dependencies.split(",").filter(id => !supplied.has(id)).join(",");
    const files = [...modules].map(([key, { code, deps }]) =>
        "[" + JSON.stringify(key) + ",[" + JSON.stringify(deps) +
        ",function(module,exports,require){\n" + code + "\n}]]");
    const body = "globalThis.__bpSource = [" + JSON.stringify(main) + ",new Map([\n" + files.join(",\n") + "\n])];\n";
    // Each request must match an immutable cached URL. Never execute a
    // network response or copy unrelated files from the source directory.
    const assets = BP_RESOURCES.filter(resource => [...sources.values()].some(s => s.includes(resource.url)));
    return { ...metadata, media, control, sprite: assets.find(a => a.sprite)?.sprite ?? "", body };
};
