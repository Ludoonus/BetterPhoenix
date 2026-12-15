// SPDX-License-Identifier: Apache-2.0
// Use the legacy spacing scale as actual stylesheet exports. A worker
// that never reads one of these classes never installs the stylesheet.
export function spacing() {
    const keys = [
        "marginTop4 marginTop8 marginTop12 marginTop16 marginTop20 marginTop24 marginTop32 marginTop40 marginTop60",
        "marginBottom4 marginBottom8 marginBottom12 marginBottom16 marginBottom20 marginBottom24 marginBottom32 marginBottom40 marginBottom60"
    ].join(" ").split(" ");
    const rules = keys.map(key => {
        const side = key.startsWith("marginTop") ? "top" : "bottom";
        return "." + key + "-bp{margin-" + side + ":" + key.match(/\d+$/)[0] + "px}";
    });
    let sheet;
    const names = {};
    for (const key of keys) Object.defineProperty(names, key, {
        enumerable: true,
        get() {
            if (!sheet) {
                sheet = document.createElement("style");
                sheet.textContent = rules.join("");
                document.head.insertBefore(sheet, document.head.firstChild);
            }
            return key + "-bp";
        }
    });
    return { names, remove() { sheet?.remove(); sheet = undefined; } };
}
