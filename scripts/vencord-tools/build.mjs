// SPDX-License-Identifier: Apache-2.0
// Rebuild the embedded import tools. End users do not run this script.
import path from "node:path";
import { createHash } from "node:crypto";
import { fileURLToPath } from "node:url";
import { readFile, writeFile, readdir } from "node:fs/promises";
import { createRequire } from "node:module";
import { toolHashes } from "./integrity.mjs";
import { pluginIds } from "./catalog.mjs";
import { aliases, registerHostAliases } from "../vencord-aliases.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../..");
const shim = path.join(root, "native/plugins/compat/vencord");
const tools = path.resolve(process.argv[2] || here);
const modules = path.join(tools, "node_modules");
const { build } = createRequire(path.join(tools, "package.json"))("esbuild");
const supported = [...Object.keys(aliases), "@intrnl/xxhash64", "react", "react/jsx-runtime"];
const imports = supported.map((key,i) => "import * as m" + i + " from " + JSON.stringify(key) + ";").join("\n")
    + "\nexport const hostImports = new Map([" + supported.map((key,i) =>
        "[" + JSON.stringify(key) + ",Object.assign({__esModule:true},m" + i + ")]").join(",") + "]);";

const ids = await pluginIds();
const resources = JSON.parse(await readFile(path.join(here,"assets.json"),"utf8"));

const packages = new Set();
function recordPackages(result) {
    for (const [name, info] of Object.entries(Object.values(result.metafile.outputs)[0].inputs)) {
        if (!info.bytesInOutput) continue;
        const resolved = path.resolve(root,name);
        if (!resolved.includes("node_modules")) continue;
        const parts = resolved.split(path.sep+"node_modules"+path.sep).at(-1).split(path.sep);
        packages.add(parts.slice(0,parts[0].startsWith("@")?2:1).join("/"));
    }
}

// Never load the filesystem or a network module at plugin startup. Put these
// small, pinned dependencies in the importer only. A compiled entry carries
// just the packages it actually references, evaluated in its own worker.
const libraries = {};
for (const [name, exports] of Object.entries({
    "@vap/core/ipc": "*",
    fflate: "{ deflateSync, inflateSync }",
    gifenc: "*",
    "p-limit": "{ default, limitFunction }"
})) {
    const result = await build({
        stdin: { contents: "export " + exports + " from " + JSON.stringify(name), resolveDir: tools },
        absWorkingDir: root, bundle: true, write: false, format: "cjs", minify: true,
        platform: "browser", nodePaths: [modules], charset: "ascii", metafile: true, legalComments: "none"
    });
    recordPackages(result);
    libraries[name] = result.outputFiles[0].text;
}
for (const [file, source, globalName] of [
    ["compiler", path.join(here, "compiler.js")],
    ["host", path.join(shim, "entry.cjs"), "startHost"],
    ["url", path.join(here, "url.cjs"), "urlApi"],
    ["syntax", path.join(here, "syntax.cjs"), "syntaxApi"],
]) {
    const result = await build({
        ...(globalName ? { globalName } : {}),
        entryPoints: [source], bundle: true, write: false, format: "iife", minify: true,
        absWorkingDir: root, platform: "neutral", mainFields: ["module","main"],
        charset: "ascii", jsx: "automatic", metafile: true, legalComments: "none",
        define: { global:"globalThis", "process.env.NODE_ENV": '"production"', ...(file === "url" ? {} : { BP_PLUGIN_IDS: JSON.stringify(ids) }),
            ...(file === "compiler" ? { BP_LIBRARIES: JSON.stringify(libraries) } : {}),
            BP_IMPORTS: JSON.stringify(supported), BP_RESOURCES: JSON.stringify(resources.filter(asset => asset.sprite)) },
        nodePaths: [modules],
        plugins: [{name:"host-imports", setup(b) {
            b.onResolve({filter:/^betterphoenix:imports$/}, () => ({path:"imports", namespace:"host"}));
            b.onLoad({filter:/.*/,namespace:"host"}, () => ({contents:imports,resolveDir:shim}));
            b.onResolve({filter:/^betterphoenix:entry$/}, request =>
                b.resolve(path.join(here,"load.js"), {resolveDir:here,kind:request.kind}));
            registerHostAliases(b, shim);
        }}]
    });
    const compiled = result.outputFiles[0].text;
    const output = globalName ? "(()=>{" + compiled + "return " + globalName + ";})()" : compiled;
    recordPackages(result);
    await writeFile(path.join(here, file + ".min.js"), output);
    console.log(file, output.length);
}
const notices = [];
for (const name of [...packages].sort()) {
    const base = path.join(modules,name);
    const meta = JSON.parse(await readFile(path.join(base,"package.json"),"utf8"));
    const license = (await readdir(base)).find(f => /^licen[cs]e(\.(txt|md))?$/i.test(f));
    let text;
    if (license) text = await readFile(path.join(base,license),"utf8");
    else if (name === "@vap/core" && meta.version === "0.0.12") {
        // The npm tarball omitted LICENSE. Preserve the notice from the exact gitHead.
        // https://github.com/Vap0r1ze/vapcord/blob/a6d3c6af4e5a533f91363d2c617b849b9f08ce10/LICENSE
        text = (await readFile(path.join(here,"LICENSE-vap-core.txt"),"utf8")).replaceAll("\r\n","\n");
        if (createHash("sha256").update(text).digest("hex") !== "0ea62b4fa6c9aa6686296acc5704dd13dd44fd3ddb5afeb8a3688ac646ce32ed")
            throw Error("Unexpected @vap/core notice");
    } else throw Error("Missing license for " + name);
    notices.push(name + " " + meta.version + "\n" + text.replaceAll("\r\n","\n").trim());
}
console.log([...packages].sort().join(", "));
await writeFile(path.join(here, "NOTICE.txt"), notices.join("\n\n") + "\n");
await writeFile(path.join(here, "SHA256SUMS"), await toolHashes());
