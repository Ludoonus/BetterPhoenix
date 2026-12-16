// SPDX-License-Identifier: Apache-2.0
R"bpData(
// A dataset is a live view of the element's data-* attributes. Keep one
// lazily created view per node, including across React prop replacements.
const datasets = new WeakMap();
const attributeCase = key => key.replace(/[A-Z]/g, c => c.toLowerCase());
const dataField = name => name.slice(5).replace(/-([a-z])/g, (_, c) => c.toUpperCase());
function datasetFor(node) {
    if (datasets.has(node)) return datasets.get(node);
    const attr = key => typeof key === "string" && !/-[a-z]/.test(key)
        ? "data-" + key.replace(/[A-Z]/g, c => "-" + c.toLowerCase()) : null;
    function read(key) {
        const name = attr(key);
        if (!name) return;
        const source = node.props && Object.hasOwn(node.props, name) ? node.props : node;
        const value = Object.hasOwn(source, name) ? source[name] : null;
        if (typeof value === "string" || typeof value === "number" || typeof value === "boolean")
            return String(value);
    }
    function write(key, value) {
        const name = attr(key);
        if (name === null) throw SyntaxError("Invalid dataset property name");
        if (/[\0\s"'<>/=]/.test(name)) throw TypeError("Invalid data attribute name");
        node.setAttribute(name, String(value));
        return true;
    }
    const view = new Proxy(Object.create(null), {
        get: (_, key) => key === Symbol.toStringTag ? "DOMStringMap" : read(key),
        has: (_, key) => read(key) !== undefined,
        ownKeys() {
            const keys = new Set();
            for (const part of [node, node.props]) if (part)
                for (const name of Object.keys(part)) if (name.startsWith("data-") && !/[A-Z]/.test(name)) {
                    const key = dataField(name);
                    if (read(key) !== undefined) keys.add(key);
                }
            return [...keys];
        },
        getOwnPropertyDescriptor(_, key) {
            const value = read(key);
            if (value !== undefined) return { value, configurable:true, writable:true, enumerable:true };
        },
        set: (_, key, value) => write(key, value),
        defineProperty(_, key, descriptor) {
            if (!descriptor.configurable || !("value" in descriptor)) return false;
            return write(key, descriptor.value);
        },
        deleteProperty(_, key) {
            const name = attr(key);
            if (name && read(key) !== undefined) node.removeAttribute(name);
            return true;
        },
        setPrototypeOf: () => false,
        preventExtensions: () => false
    });
    datasets.set(node, view);
    return view;
}
)bpData"
