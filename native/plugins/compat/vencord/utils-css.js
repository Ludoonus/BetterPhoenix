// SPDX-License-Identifier: Apache-2.0
export function createAndAppendStyle(id, target) {
    const node = document.createElement("style");
    node.id = id;
    target.appendChild(node);
    return node;
}

export function classNameToSelector(classes, prefix = "") {
    return classes.split(" ").map(token => "." + prefix + token).join("");
}

export function classNameFactory(prefix = "") {
    return (...parts) => {
        const names = new Set();
        for (const part of parts) {
            if (!part) continue;
            if (typeof part === "string") names.add(part);
            else if (Array.isArray(part)) for (const name of part) names.add(name);
            else if (typeof part === "object")
                for (const name of Object.keys(part)) if (part[name]) names.add(name);
        }
        return [...names].map(name => prefix + name).join(" ");
    };
}
