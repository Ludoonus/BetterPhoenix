// SPDX-License-Identifier: Apache-2.0
// Compiler-only realm. No plugin code or module initializers run here.
import { transform } from "sucrase";
import { parse as parseSyntax } from "sucrase/dist/esm/parser/index.js";
import { IdentifierRole } from "sucrase/dist/esm/parser/tokenizer/index.js";
import { parse } from "es-module-lexer/js";

const allowed = new Set(BP_IMPORTS);
const libraries = BP_LIBRARIES;
const maxModules = 160;
// Source roots are separate namespaces, even for relative imports. The
// platform APIs and the error boundary stay under host control.
const packages = new Set(["@vencord/discord-types/enums", "@api/DataStore", "@api/Notifications"]);
const roots = ["@debug/", "@components/", "@utils/", "@shared/", ...Array.from(packages, id => id + "/")];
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
    const declarations = new Set();
    for (let i = start + 3; i < tokens.length; ++i) {
        if (tokens[i].contextId !== owner) continue;
        if (text(i) === "}") break;
        const key = text(i).replace(/^['"]|['"]$/g, "");
        if (key === "chatBarButton" || key === "onBeforeMessageSend" || key === "onBeforeMessageEdit") declarations.add(key);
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
    return { name, dependencies: (dependencies || []).join(","), declarations };
}

// Standalone imports may only read a known sibling's declared name.
// A method, settings object, named export or side-effect import needs the
// real module and its dependencies from the user-selected repository.
function readsNameOnly(source, ref, tokens) {
    const text = i => tokens[i] ? source.slice(tokens[i].start, tokens[i].end) : "";
    const start = tokens.findIndex(t => t.start === ref.ss);
    if (start < 0 || text(start) !== "import" || text(start+2) !== "from" ||
        tokens[start+3]?.start !== ref.s - 1) return false;
    const binding = text(start+1);
    if (!/^[a-zA-Z_$][\w$]*$/.test(binding)) return false;
    let used = false;
    for (let i = 0; i < tokens.length; ++i) {
        if (i === start+1 || text(i) !== binding) continue;
        if ((text(i+1) !== "." && text(i+1) !== "?.") || text(i+2) !== "name") return false;
        used = true;
    }
    return used;
}

// Used by the offline catalog check. The compiler realm is separate from
// the worker that runs the installed addon.
// A type can share a name with a top-level runtime value. Sucrase sometimes
// retains a named import after erasing the annotation, then redirects reads
// of the local value to an import that never existed at runtime. Only elide
// bindings proven to have a top-level value declaration. Keep side effects,
// mixed imports and references shadowed only in a nested scope intact.
function elideTypes(code, file) {
    const tokens = parseSyntax(code, false, false, false).tokens;
    const text = t => code.slice(t.start, t.end);
    const locals = new Set(tokens.filter(t => t.identifierRole === IdentifierRole.TopLevelDeclaration).map(text));
    const shadowed = tokens.filter(t => t.identifierRole === IdentifierRole.ImportDeclaration && locals.has(text(t)));
    if (!shadowed.length) return code;
    for (const ref of parse(code, file)[0].reverse()) {
        if (ref.d !== -1 || !shadowed.some(t => t.start >= ref.ss && t.end < ref.s)) continue;
        const group = tokens.filter(t => t.start >= ref.ss && t.end < ref.s);
        if (group.length < 5 || text(group[0]) !== "import" || text(group[1]) !== "{" ||
            text(group.at(-2)) !== "}" || text(group.at(-1)) !== "from") continue;
        const kept = [];
        for (let i = 2; i < group.length - 2;) {
            const first = group[i++];
            if (text(first) === ",") continue;
            const renamed = text(group[i]) === "as";
            if (renamed) ++i;
            const binding = renamed ? group[i++] : first;
            if (!locals.has(text(binding))) kept.push(code.slice(first.start, binding.end));
        }
        const statement = kept.length
            ? "import {" + kept.join(",") + "} from " + code.slice(ref.s - 1, ref.se) : "";
        code = code.slice(0, ref.ss) + statement + code.slice(ref.se);
    }
    return code;
}

function transpile(source, file) {
    const transforms = file.endsWith("x") ? ["typescript", "jsx"] : ["typescript"];
    const code = transform(source, { transforms, disableESTransforms: true,
        production: true, jsxRuntime: "automatic", filePath: file }).code;
    return /\.tsx?$/.test(file) && /\b(?:const|var|let)\s+[\w$]+\s*:/.test(source) && code.includes("import")
        ? elideTypes(code, file) : code;
}

// Preserve literal expressions from the selected repository. Never execute
// its webpack implementation, getters, dependencies or computed exports.
function regexpExports(source) {
    const constants = [];
    if (!source) return constants;
    const { tokens } = parseSyntax(source, false, true, false);
    const token = i => source.slice(tokens[i].start, tokens[i].end);
    for (let i = 0; i + 5 < tokens.length; i++) {
        if (token(i) !== "export" || token(i+1) !== "const" || token(i+3) !== "=" ||
            token(i+5) !== ";" || !/^[\w$]{1,100}Regex$/.test(token(i+2))) continue;
        const literal = token(i+4);
        if (literal.length > 2048 || !literal.startsWith("/") || literal.lastIndexOf("/") < 1) continue;
        const end = literal.lastIndexOf("/");
        constants.push([token(i+2), literal.slice(1, end), literal.slice(end+1)]);
        if (constants.length === 32) break;
    }
    return constants;
}

globalThis.pluginId = function(source, file) {
    const esm = transpile(source, file);
    return definition(esm, file, parseSyntax(esm, false, false, false).tokens).name;
};
globalThis.onlyNameImports = function(source, file, specifier) {
    const esm = transpile(source, file);
    const refs = parse(esm, file)[0].filter(ref => ref.n === specifier);
    const tokens = parseSyntax(esm, false, false, false).tokens;
    return refs.length > 0 && refs.every(ref => ref.d === -1 && readsNameOnly(esm, ref, tokens));
};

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
    let usesConstants = false, usesPattern = false, usesDraftStore = false, usesMessageStore = false, readsSelection = false;
    function resolve(from, specifier) {
        if (specifier === "~plugins") return specifier;
        if (Object.hasOwn(libraries, specifier)) {
            if (!modules.has(specifier)) {
                if (modules.size >= maxModules) throw Error("Plugin has too many imports.");
                modules.set(specifier, { deps: Object.create(null), code: libraries[specifier] });
            }
            return specifier;
        }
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
        // An API index may re-export a host module using its relative path.
        // Resolve root-level imports through the same alias table as addons.
        if (/^@api\/[^/]+$/.test(from) && /^\.\/[A-Za-z]+$/.test(request))
            return resolve(from, "@api/" + request.slice(2));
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
                // Reuse syntax conversion only. The module graph, declarations,
                // media detection and per-plugin scopes are rebuilt below.
                const shared = repository && file.startsWith("@") && typeof sharedTranslation === "function";
                const cached = shared ? sharedTranslation(file) : undefined;
                const esm = cached?.[0] ?? transpile(source, file);
                // Preserve cycles by registering the record before descending.
                const imports = parse(esm, file)[0];
                let tokens;
                for (const ref of imports) {
                    if (ref.d !== -1 || typeof ref.n !== "string")
                        throw Error(file + " uses a dynamic import or import.meta.");
                    if (!repository && ref.n.startsWith("@plugins/") && ref.n + "/" !== self &&
                        Object.hasOwn(BP_PLUGIN_IDS, ref.n.slice(9))) {
                        tokens ??= parseSyntax(esm, false, false, false).tokens;
                        if (!readsNameOnly(esm, ref, tokens))
                            throw Error(file + " needs the original " + ref.n + " module. Choose the complete Vencord repository ZIP or folder.");
                        item.deps[ref.n] = ref.n;
                        continue;
                    }
                    if (repository && (ref.n === "@webpack" || ref.n === "@webpack/common")) {
                        const statement = esm.slice(ref.ss, ref.se);
                        if (ref.n === "@webpack") usesPattern ||= /\b[\w$]+Regex\b/.test(statement);
                        else {
                            usesConstants ||= /\b(?:Constants|DraftType)\b/.test(statement);
                            usesDraftStore ||= /\bDraftStore\b/.test(statement);
                        }
                    }
                    item.deps[ref.n] = resolve(file, ref.n);
                }
                item.code = cached?.[1] ?? transform(esm, { transforms: ["imports"], disableESTransforms: true, filePath: file }).code;
                if (shared && !cached) sharedTranslation(file, esm, item.code);
                if (file === entry || /\b(?:SPOTIFY_PLAYER_STATE|vcSpotifyMarker|SpotifyStore|MessageStore|getSelection)\b/.test(esm)) {
                    tokens ??= parseSyntax(esm, false, false, false).tokens;
                    if (file === entry) metadata = definition(esm, file, tokens);
                    const token = i => tokens[i] ? esm.slice(tokens[i].start, tokens[i].end) : "";
                    for (let i = 0; i < tokens.length; ++i) {
                        const key = token(i);
                        // Discover native selection consumers from executable tokens.
                        // Comments, strings and erased type declarations do not opt in.
                        if (key === "getSelection" && (token(i+1) === "(" || token(i+1) === "?.") &&
                            (token(i-1) === "." || token(i-1) === "?.") &&
                            ["document","window","globalThis"].includes(token(i-2))) readsSelection = true;
                        // Only a value import or literal store lookup requests media.
                        // Type-only imports have already been erased by Sucrase.
                        if ((key === "SpotifyStore" || key === "MessageStore") && token(i-1) !== "as" &&
                            imports.some(ref => ref.n === "@webpack/common" &&
                                tokens[i].start >= ref.ss && tokens[i].end <= ref.se)) {
                            if (key === "MessageStore") usesMessageStore = true;
                            else media = true;
                        }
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
    function record([key, { code, deps }]) {
        return "[" + JSON.stringify(key) + ",[" + JSON.stringify(deps) +
            ",function(module,exports,require){\n" + code + "\n}]]";
    }
    function settingGraph() {
        const root = "@components/settings/tabs/plugins/";
        const before = modules.size;
        const registry = resolve("root", root + "components");
        const style = resolve("root", root + "styles.css");
        const extra = [...modules].slice(before).map(record);
        return "() => [" + JSON.stringify(registry) + "," + JSON.stringify(style) +
            ",new Map([\n" + extra.join(",\n") + "\n])]";
    }
    // A native request for just the framework never resolves an add-on
    // entry. Its source is the same verified ZIP as the desktop catalog.
    if (!entry && repository) return { body: settingGraph() };
    const main = resolve("root", "./" + entry);
    // Framework hooks can be declared without importing their API. Resolve
    // that repository's module just as an explicit import would. A partial
    // archive still imports and reports missing providers at activation.
    function supply(file) {
        if (!repository || modules.has(file)) return;
        const source = readSource(file);
        if (source == null) return;
        sources.set(file, source);
        resolve("root", file);
    }
    // @webpack's proxies come from this archive's utility module. Preserve
    // its same-tick destructuring and cache semantics whenever available.
    if ([...modules.values()].some(item => Object.hasOwn(item.deps, "@webpack")))
        supply("@utils/lazy.ts");
    if (usesConstants) supply("@vencord/discord-types/enums/index.ts");
    const patterns = usesPattern ? regexpExports(readSource("@webpack/webpack.ts")) : [];
    const { declarations } = metadata;
    if (declarations.has("onBeforeMessageSend") || declarations.has("onBeforeMessageEdit"))
        supply("@api/MessageEvents.ts");
    if (declarations.has("chatBarButton")) supply("@api/ChatButtons.tsx");
    delete metadata.declarations;
    // A framework dependency is supplied only when the original API is
    // actually present in this graph. Other plugin IDs still need a worker.
    const supplied = new Set();
    if (modules.has("@api/ServerList.tsx")) supplied.add("ServerListAPI");
    if (modules.has("@api/UserSettings.ts")) supplied.add("UserSettingsAPI");
    metadata.dependencies = metadata.dependencies.split(",").filter(id => !supplied.has(id)).join(",");
    const assets = BP_RESOURCES.filter(resource => [...sources.values()].some(s => s.includes(resource.url)));
    const files = [...modules].map(record);
    const label = /^[\w-][\w.-]{0,119}$/.test(folder) ? folder : "";
    let body = "globalThis.__bpSource = [" + JSON.stringify(main) + ",new Map([\n" + files.join(",\n") + "\n])," + JSON.stringify(label) +
        (patterns.length || usesDraftStore || usesMessageStore || readsSelection ? "," + JSON.stringify(patterns) : "") +
        (usesDraftStore || usesMessageStore || readsSelection ? "," + usesDraftStore : "") +
        (usesMessageStore || readsSelection ? "," + usesMessageStore : "") +
        (readsSelection ? ",true" : "") + "];\n";

    // A full Vencord checkout may provide its own setting editors. Resolve
    // them through the same bounded importer. Defer their module records,
    // initializers and styles until the user opens the settings dialog.
    if (repository && [...modules.values()].some(item => Object.hasOwn(item.deps, "@api/Settings"))) {
        const declared = { media, control };
        try {
            body += "globalThis.__bpSettingViews = " + settingGraph() + ";\n";
        } catch {
            // Older or partial repositories still have the manager editor.
        }
        // Importing optional UI cannot grant another media capability.
        ({ media, control } = declared);
    }
    // Each request must match an immutable cached URL. Never execute a
    // network response or copy unrelated files from the source directory.
    return { ...metadata, media, control, sprite: assets.find(a => a.sprite)?.sprite ?? "", body };
};
