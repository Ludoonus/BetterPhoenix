// SPDX-License-Identifier: Apache-2.0
// An insertion can forward captured editor properties to an original
// component. Read only that data binding. Never run a patch as JavaScript or
// apply its regular expression to the native program.
const call = /^\s*,\s*\$self\.([$\w]+)\s*\(\s*\{([^{}]*)\}\s*\)\s*$/;
const binding = /^\s*([a-zA-Z_$][\w$]*)\s*:\s*\$([1-9]\d?)\s*$/;
const reserved = new Set(["key", "ref", "constructor", "__proto__", "prototype"]);

function insertion(replacement) {
    const { match, replace } = replacement ?? {};
    if (!(match instanceof RegExp) || typeof replace !== "string" || replace.length > 1024)
        return;
    const parsed = call.exec(replace);
    if (!parsed) return;
    const source = match.source;
    if (source.length > 2048) return;
    // Exactly two plain identifier captures must name the editor and text.
    // Unknown groups would shift the numbers. Reject them instead of guessing.
    const fields = [];
    const remaining = source.replace(/\b(editorRef|textValue):\(\\i\)/g, (_, name) => {
        fields.push(name);
        return "";
    });
    if (fields.length !== 2 || fields[0] === fields[1] || /\((?!\?(?:[:=!]|<[=!]))/.test(remaining))
        return;
    const props = new Map();
    for (const item of parsed[2].split(",")) {
        const pair = binding.exec(item);
        if (!pair || reserved.has(pair[1]) || props.has(pair[1])) return;
        const field = fields[Number(pair[2]) - 1];
        if (!field) return;
        props.set(pair[1], field);
    }
    if (props.size !== 2 || new Set(props.values()).size !== 2) return;
    return { method: parsed[1], props };
}

export function editorInsertion(plugin) {
    let result;
    for (const patch of plugin.patches ?? []) {
        for (const replacement of [patch.replacement].flat()) {
            const info = insertion(replacement);
            if (!info || patch.predicate?.() === false || replacement.predicate?.() === false) continue;
            const { method, props } = info;
            if (result || !Object.hasOwn(plugin, method) || typeof plugin[method] !== "function")
                throw Error("Missing or ambiguous editor component");
            result = {
                component: plugin[method],
                props: state => Object.fromEntries(Array.from(props, ([name, key]) => [name, state[key]]))
            };
        }
    }
    return result;
}
