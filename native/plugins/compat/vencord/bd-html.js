// SPDX-License-Identifier: Apache-2.0
// A small form reader for older getSettingsPanel() results. It builds the
// same private nodes as BdApi.DOM. No browser, remote resources or scripts.
const elements = new Set("div span form fieldset legend section p b strong small em i h1 h2 h3 h4 h5 h6 br hr style label button input textarea select option optgroup".split(" "));
const empty = new Set(["br", "hr", "input"]);
const entities = {amp:"&", lt:"<", gt:">", quot:'"', apos:"'", nbsp:"\u00a0"};
function decode(text) {
    return text.replace(/&(amp|lt|gt|quot|apos|nbsp|#\d{1,7}|#x[\da-f]{1,6});/gi, (raw, key) => {
        if (key[0] !== "#") return entities[key.toLowerCase()] ?? raw;
        const code = key[1].toLowerCase() === "x" ? parseInt(key.slice(2), 16) : Number(key.slice(1));
        return code && code <= 0x10ffff && (code < 0xd800 || code > 0xdfff) ? String.fromCodePoint(code) : "\ufffd";
    });
}

function setAttribute(node, attr, raw) {
    const value = decode(raw);
    if (attr === "class") node.className = value;
    else if (attr === "style") {
        for (const entry of value.split(";")) {
            const split = entry.indexOf(":");
            const name = entry.slice(0, split).trim();
            if (split > 0 && /^[a-z][-a-z]*$/.test(name)) node.style[name] = entry.slice(split + 1).trim();
        }
    } else if (attr.startsWith("on")) {
        // Never compile text from a rendered form. Only a literal handler
        // defined by the loaded plugin can be bound by the loader.
        const fn = document.bpInlineHandler?.(attr, raw);
        if (!fn) throw TypeError("This form needs a dynamic event handler.");
        node[attr] = fn;
        if (attr === "onkeydown" && /\.(keyCode|which|code)\b/.test(raw) && /\bpreventDefault\s*\(/.test(raw))
            node.bpKeyInput = true;
    } else if (node.tagName === "OPTION" && attr === "selected") node.defaultSelected = true;
    else if (node.tagName === "SELECT" && attr === "multiple") node.multiple = true;
    else if ((node.tagName === "OPTION" || node.tagName === "OPTGROUP") && attr === "label") node.label = value;
    else if (attr === "checked" || attr === "disabled") node[attr] = true;
    else if (attr === "readonly") node.readOnly = true;
    else if (attr === "maxlength") node.maxLength = Number(value);
    else if (attr === "tabindex") node.tabIndex = Number(value);
    else if (/^(id|type|name|value|title|role|for|min|max|step|placeholder|(?:data|aria)-[a-z0-9-]+)$/.test(attr))
        node[attr] = value;
}

function caption(node) {
    return node?.childNodes.filter(n => n.nodeType === 3).map(n => n.textContent).join(" ").trim().slice(0, 100);
}

function prepare(control) {
    const parent = control.parentNode;
    const label = parent.tagName === "LABEL" ? parent : null;
    const group = caption(label ? label.parentNode : parent);
    const title = caption(label) || control.placeholder || caption(control) || control.name;
    if (title) control["aria-label"] ??= group ? group + " · " + title : title;
    if (control.tagName === "BUTTON" || control.tagName === "TEXTAREA" || control.tagName === "SELECT") return;
    const type = control.type = (control.type || "text").toLowerCase();
    control.value ??= type === "radio" || type === "checkbox" ? "on" : "";
    if (type === "hidden") { control.style.display = "none"; return; }
    if (["text", "search", "url", "tel", "email", "number", "range", "date", "time", "datetime-local"].includes(type)) return;
    if (type !== "checkbox" && type !== "radio") throw TypeError("This form needs an unsupported input type.");
    control.checked ??= false;
    control.role = type;
    Object.defineProperties(control, {
        "aria-checked": {get() { return control.checked; }},
        textContent: {get() { return control.checked && type === "checkbox" ? "✓" : ""; }}
    });
}

const base = [
    ".bd-html-form label{display:flex;align-items:center;gap:8px;min-height:29px}",
    ".bd-html-form textarea{min-height:84px;max-height:200px;padding:6px 9px;line-height:20px;background:var(--input-background-default);border-radius:5px}",
    ".bd-html-form input,.bd-html-form select,.bd-html-form button{height:32px;padding:5px 9px;margin:3px 0;background-color:var(--input-background-default);border-radius:5px;line-height:21px}",
    ".bd-html-form input[type=checkbox]{width:21px;height:21px;padding:0;text-align:center;background-color:var(--background-mod-strong)}",
    ".bd-html-form input[aria-checked=true]{background-color:var(--brand-500);color:white}",
    ".bd-html-form input[type=radio]{width:20px;height:20px;padding:0;border-radius:50%}",
    ".bd-html-form fieldset{padding:8px;gap:6px}.bd-html-form legend{font-weight:600}",
    ".bd-html-form button{background-color:var(--background-mod-strong);text-align:center;cursor:pointer}",
    ".bd-html-form hr{height:1px;background-color:var(--background-mod-strong)}",
    ".bd-html-form br{height:5px}"
].join("");

export function readForm(html) {
    if (!html || html.length > 262144) throw RangeError("The settings form is empty or too long.");
    const root = document.createElement("div");
    root.className = "bd-html-form";
    const stack = [root], controls = [];
    const tag = /<(\/?)([a-z][a-z0-9-]*)\s*/iy;
    const attr = /([-\w:]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'=<>]+)))?\s*/y;
    const malformed = () => { throw TypeError("This plugin returned an incomplete settings form."); };
    let at = 0, count = 0, sheet = base;
    while (at < html.length) {
        if (++count > 4096 || stack.length > 32) throw RangeError("Settings form limit reached.");
        const parent = stack.at(-1);
        if (html[at] !== "<") {
            const end = html.indexOf("<", at);
            const text = html.slice(at, end < 0 ? html.length : end).replace(/\s+/g, " ").trim();
            if (text) {
                const run = document.createTextNode(decode(text));
                run.style.lineHeight = "21px";
                parent.appendChild(run);
            }
            at = end < 0 ? html.length : end;
            continue;
        }
        if (html.startsWith("<!--", at)) {
            const end = html.indexOf("-->", at + 4);
            if (end < 0) malformed();
            at = end + 3;
            continue;
        }
        tag.lastIndex = at;
        const match = tag.exec(html);
        if (!match) malformed();
        const name = match[2].toLowerCase();
        at = tag.lastIndex;
        if (!elements.has(name)) throw TypeError("This form needs an unsupported HTML element.");
        if (match[1]) {
            if (html[at++] !== ">") malformed();
            if (empty.has(name)) continue;
            if (stack.length === 1 || stack.pop().tagName !== name.toUpperCase()) malformed();
            continue;
        }
        const node = document.createElement(name);
        parent.appendChild(node);
        for (let n = 0; html[at] !== ">" && !html.startsWith("/>", at); n++) {
            attr.lastIndex = at;
            const field = attr.exec(html);
            if (!field || n >= 48) malformed();
            setAttribute(node, field[1].toLowerCase(), field[2] ?? field[3] ?? field[4] ?? "");
            at = attr.lastIndex;
        }
        const single = html[at] === "/";
        at += single ? 2 : 1;
        if (name === "input" || name === "button" || name === "textarea" || name === "select") controls.push(node);
        if (single || empty.has(name)) continue;
        if (name === "textarea") {
            // RCDATA. A tag inside this text is content, never a control.
            const close = /<\/textarea\s*>/ig;
            close.lastIndex = at;
            const end = close.exec(html);
            if (!end || end.index - at > 32768) malformed();
            node.value = decode(html.slice(at, end.index)).replace(/\r\n?/g, "\n").replace(/^\n/, "");
            at = close.lastIndex;
        } else if (name === "style") {
            const close = /<\/style\s*>/ig;
            close.lastIndex = at;
            const end = close.exec(html);
            if (!end || end.index - at > 32768) malformed();
            node.style.display = "none";
            sheet += "\n" + html.slice(at, end.index);
            at = close.lastIndex;
        } else stack.push(node);
    }
    if (stack.length !== 1) malformed();
    const checked = new Map();
    for (const control of controls) {
        prepare(control);
        if (control.type !== "radio" || !control.checked || !control.name) continue;
        // The last checked radio wins, independently for each form and name.
        const scope = control.closest("form") || root;
        if (!checked.has(scope)) checked.set(scope, new Map());
        const group = checked.get(scope);
        const previous = group.get(control.name);
        if (previous) previous.checked = false;
        group.set(control.name, control);
    }
    return {node:root, sheet};
}
