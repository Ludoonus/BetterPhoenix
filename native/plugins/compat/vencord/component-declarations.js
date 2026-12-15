// SPDX-License-Identifier: Apache-2.0
const originalSlot = () => null;

// Read a declarative append to the original children list. A declaration
// can select ordinary properties from this component's public props. No
// replacement text, method calls or computed properties are evaluated.
const identifier = /^[A-Za-z_$][\w$]*$/;
function property(value) {
    if (!identifier.test(value) || ["__proto__", "prototype", "constructor", "key", "ref"].includes(value))
        throw Error("Invalid component projection");
    return value;
}
function childInsertion(text) {
    const insertion = /^\$1\s*\[\s*\$2\s*,\s*\$self\.([\w$]+)\(\s*\{([^{}]*)\}\s*\)\s*\]$/.exec(text);
    if (!insertion) return null;
    const paths = new Map();
    const fields = insertion[2].trim().replace(/,$/, "").split(",");
    if (fields.length > 16) throw Error("Too many component props");
    for (const field of fields) {
        if (!field && fields.length === 1) break;
        const pair = field.split(":");
        if (pair.length !== 2) throw Error("Unsupported component expression");
        const key = property(pair[0].trim());
        const path = pair[1].trim().split(/\??\./).map(property);
        if (paths.has(key) || path.length < 3 || path.length > 8 ||
            path[0] !== "this" || path[1] !== "props")
            throw Error("Unsupported component projection");
        paths.set(key, path.slice(2));
    }
    return {
        method: property(insertion[1]),
        project(props) {
            const result = Object.create(null);
            for (const [key, path] of paths) {
                let value = props;
                for (const part of path)
                    value = value != null && Object.hasOwn(value, part) ? value[part] : undefined;
                result[key] = value;
            }
            return result;
        }
    };
}
function componentWrapper(text) {
    const wrapper = /^\$self\.([$\w]+)\s*,\s*\{\s*([$\w]+)\s*:\s*\$1\s*,\s*$/.exec(text);
    if (!wrapper) return null;
    const prop = property(wrapper[2]);
    return { method: property(wrapper[1]), project: () => ({ [prop]: originalSlot }) };
}
function trailingFragment(text, match) {
    // Only accept replacement of the trailing row's child container.
    // No provider expressions, replacement callbacks or arbitrary code.
    const method = /^\$1\s*\$self\.([\w$]+)\s*,\s*$/.exec(text);
    if (!method || !match.source.includes("trailing:") || !match.source.includes("Fragment")) return null;
    return { method: property(method[1]), project: () => ({ children: null }) };
}
const surfaces = new Map([
    ['?"BACK_FORWARD_NAVIGATION":', ["titlebarTrailing", trailingFragment]],
    ["#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}", ["accountPanel", componentWrapper]],
    ['"RTCConnectionMenu"', ["voiceStatus", childInsertion]]
]);
export function declaredMounts(plugin) {
    const mounts = new Map();
    for (const patch of plugin.patches ?? []) {
        const surface = surfaces.get(patch.find);
        if (!surface || patch.predicate?.() === false) continue;
        const [slot, parse] = surface;
        for (const replacement of [patch.replacement].flat()) {
            if (replacement?.predicate?.() === false) continue;
            // A module can contain unrelated controls. Only the trailing row belongs
            // to this slot. Leave separate start hooks (e.g. shortcuts) independent.
            if (parse === trailingFragment && replacement?.match instanceof RegExp &&
                !replacement.match.source.includes("trailing:")) continue;
            if (typeof replacement?.replace !== "string" || !(replacement.match instanceof RegExp))
                throw Error("Unsupported component declaration for " + slot);
            const child = parse(replacement.replace, replacement.match);
            if (!child && parse === componentWrapper)
                throw Error("Unsupported component wrapper for " + slot);
            if (!child || !Object.hasOwn(plugin, child.method) ||
                typeof plugin[child.method] !== "function" || mounts.size)
                throw Error("Missing, unsupported or ambiguous component for " + slot);
            mounts.set(slot, { component: plugin[child.method], project: child.project });
        }
    }
    return mounts;
}
