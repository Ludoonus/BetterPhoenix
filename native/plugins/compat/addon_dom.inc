// SPDX-License-Identifier: Apache-2.0
// Shared plugin-owned tree. No Discord window or document is exposed.
R"DOM((function(document, window) {
)DOM"
#include "dom_events.inc"
R"DOM(    const create = document.createElement.bind(document);
    const nodes = new WeakSet();
    const classes = new WeakMap();
    const tokens = node => String(node.className || "").split(/\s+/).filter(Boolean);
    const words = node => new Set(tokens(node));
    function classList(node) {
        const save = set => { node.className = [...set].join(" "); };
        return {
            add(...items) { save(new Set([...tokens(node), ...items])); },
            contains(name) { return words(node).has(name); },
            remove(...items) { const set = words(node); for (const item of items) set.delete(item); save(set); },
            toggle(name, force) {
                const set = words(node);
                const on = force === undefined ? !set.has(name) : !!force;
                if (on) set.add(name); else set.delete(name);
                save(set);
                return on;
            }
        };
    }
)DOM"
#include "selectors.inc"
R"DOM(    const matcher=createSelectorEngine(()=>document.body,
        ()=>document.activeElement===document.body ? null : document.activeElement,
        node=>document.hoveredElements?.has(node));
    function search(parent, selector, first, match = matcher.query(selector)) {
        const result = [];
        const stack = [...parent.childNodes].reverse();
        for (let i=0; stack.length && i<2048; i++) {
            const node = stack.pop();
            if (match(node)) {
                if (first) return node;
                result.push(node);
            }
            for (let j=node.childNodes.length-1; j>=0; j--) stack.push(node.childNodes[j]);
        }
        return first ? null : result;
    }
    function asNode(item) {
        return nodes.has(item) ? item : document.createTextNode(String(item));
    }
    const element = {
        set title(value) {
            document.interactive = true;
            Object.defineProperty(this,"title",{value:String(value),writable:true,enumerable:true,configurable:true});
        },
        get firstChild() { return this.childNodes[0] ?? null; },
        get lastChild() { return this.childNodes.at(-1) ?? null; },
        get children() { return this.childNodes.filter(x => x.nodeType === 1); },
        get parentElement() { return this.parentNode; },
        get previousElementSibling() { return elementSibling(this,-1); },
        get nextElementSibling() { return elementSibling(this,1); },
        get previousSibling() {
            const list = this.parentNode?.childNodes;
            return list?.[list.indexOf(this)-1] ?? null;
        },
        get nextSibling() {
            const list = this.parentNode?.childNodes;
            return list?.[list.indexOf(this)+1] ?? null;
        },
        get isConnected() { return document.body.contains(this) || document.head.contains(this); },
        get classList() {
            if (!classes.has(this)) classes.set(this, classList(this));
            return classes.get(this);
        },
        contains(child) {
            for (let n=0; nodes.has(child) && n<2048; n++, child=child.parentNode)
                if (child === this) return true;
            return false;
        },
        insertBefore(child, before = null) {
            if (!nodes.has(child) || child.contains(this)) throw TypeError("Invalid child");
            if (before !== null && before.parentNode !== this) throw Error("Reference is not a child");
            if (child === before) return child;
            if (this.childNodes.length >= 2048 && child.parentNode !== this) throw RangeError("Too many children");
            if (child.parentNode) child.parentNode.removeChild(child);
            const index = before === null ? this.childNodes.length : this.childNodes.indexOf(before);
            this.childNodes.splice(index, 0, child);
            child.parentNode = this;
            return child;
        },
        appendChild(child) { return this.insertBefore(child); },
        append(...items) { for (const item of items) this.appendChild(asNode(item)); },
        prepend(...items) { for (const item of items.reverse()) this.insertBefore(asNode(item), this.firstChild); },
        removeChild(child) {
            const index = this.childNodes.indexOf(child);
            if (index < 0) throw Error("Node is not a child");
            this.childNodes.splice(index, 1);
            child.parentNode = null;
            return child;
        },
        replaceChildren(...items) {
            while (this.firstChild) this.removeChild(this.firstChild);
            this.append(...items);
        },
        remove() { this.parentNode?.removeChild(this); },
        setAttribute(key, value) { this[key === "class" ? "className" : key] = String(value); },
        getAttribute(key) { return matcher.attribute(this,key); },
        hasAttribute(key) { return this.getAttribute(key)!==null; },
        removeAttribute(key) { delete this[key === "class" ? "className" : key]; },
        matches(selector) { return matcher.query(selector)(this); },
        closest(selector) {
            const match=matcher.query(selector);
            for (let node=this,i=0;node && i<2048;node=node.parentNode,i++)
                if (match(node)) return node;
            return null;
        },
        querySelector(selector) { return search(this, selector, true); },
        querySelectorAll(selector) { return search(this, selector, false); },
        dispatchEvent,
        addEventListener(type, fn, options) {
            if (!["click","contextmenu","input","change","focus","blur","keydown","mouseenter","mouseleave"].includes(type) || typeof fn !== "function") return;
            const key = type === "keydown" && (options === true || options?.capture) ? "captures" : "listeners";
            const list = ((this[key] ??= Object.create(null))[type] ??= []);
            if (!list.includes(fn)) list.push(fn);
            document.interactive = true;
        },
        removeEventListener(type, fn, options) {
            const list = (type === "keydown" && (options === true || options?.capture) ? this.captures : this.listeners)?.[type];
            const i = list?.indexOf(fn) ?? -1;
            if (i >= 0) list.splice(i, 1);
        }
    };
    function adopt(node) {
        nodes.add(node);
        return Object.setPrototypeOf(node, element);
    }
    adopt(document.head);
    adopt(document.body);
    document.createElement = tag => adopt(create(tag));
    document.createTextNode = text => {
        const node = document.createElement("span");
        node.nodeType = 3;
        node.nodeName = "#text";
        node.textContent = String(text);
        return node;
    };
    const root = {childNodes:[document.head,document.body]};
    document.querySelector = selector => search(root,selector,true);
    document.querySelectorAll = selector => search(root,selector,false);
    window.document = document;
    for (const target of [document, window]) {
        target.dispatchEvent = dispatchEvent;
        for (const method of ["addEventListener","removeEventListener"]) {
            const fallback = target[method];
            target[method] = function(type, ...args) {
                if (type === "keydown") return element[method].call(target, type, ...args);
                return fallback?.call(target, type, ...args);
            };
        }
    }
    document.bpShortcutEvent = shortcutEvent;
    document.activeElement = document.body;
    // One native hint per document. The public object remains owned by the
    // addon and its target. Keep no registry of detached elements.
    let activeTip;
    Object.defineProperty(document,"panelTooltip",{get() {
        if (activeTip && !activeTip.node.isConnected) activeTip.hide();
        return activeTip;
    }});
    function createTooltip(node, label, options = {}) {
        if (!nodes.has(node) || node.nodeType !== 1) throw TypeError("Expected a plugin element");
        if (typeof label !== "string") throw TypeError("Native tooltips require a text label");
        const {style="primary", side="top", preventFlip=false, disabled=false} = options;
        if (!["top","right","bottom","left"].includes(side)) throw Error("Invalid tooltip side: " + side);
        if (!["primary","info","success","warn","danger"].includes(style)) throw Error("Invalid tooltip style: " + style);
        const tip = {
            node, label, style, side, preventFlip, disabled, active:false,
            show() {
                if (activeTip !== tip) activeTip?.hide();
                activeTip = tip;
                tip.active = true;
            },
            hide() {
                if (activeTip === tip) activeTip = undefined;
                tip.active = false;
            }
        };
        node.addEventListener("mouseenter", () => { if (!tip.disabled) tip.show(); });
        node.addEventListener("mouseleave", tip.hide);
        return tip;
    }
    const styles = new Map();
    function scope(name) {
        return {
            get screenWidth() { return window.innerWidth; },
            get screenHeight() { return window.innerHeight; },
            createElement(tag, options = {}, ...children) {
                const node = document.createElement(tag);
                Object.assign(node, options);
                node.append(...children);
                return node;
            },
            addStyle(id, css) {
                if (css === undefined && name) { css = id; id = name; }
                if (typeof id !== "string" || !id || typeof css !== "string")
                    throw TypeError("Expected a style ID and CSS text");
                if (!styles.has(id)) {
                    const tag = document.createElement("style");
                    tag.id = id;
                    document.head.appendChild(tag);
                    styles.set(id, tag);
                }
                styles.get(id).textContent = css;
            },
            removeStyle(id = name) {
                styles.get(id)?.remove();
                styles.delete(id);
            }
        };
    }
    return {
        scope, createTooltip, shortcut,
        get spriteStyle() {
            return search(document.body, null, true, node => !!node.style?.backgroundPosition)?.style;
        },
        dispose() { activeTip?.hide(); for (const tag of styles.values()) tag.remove(); styles.clear(); }
    };
})(document,window))DOM"
