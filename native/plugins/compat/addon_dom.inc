// SPDX-License-Identifier: Apache-2.0
// Shared plugin-owned tree. No Discord window or document is exposed.
R"DOM((function(document, window) {
)DOM"
#include "dom_events.inc"
R"DOM(    const create = document.createElement.bind(document);
    const nodes = new WeakSet();
    let fileClick, invalidateStyle, themeAddress, themeSheet;
    const textData=Symbol("text data");
    function changed(parent,node) {
        if ((parent===document.head && node.tagName==="STYLE") ||
            (parent?.tagName==="STYLE" && parent.parentNode===document.head)) invalidateStyle?.();
    }
    function createElement(tag) {
        const node=adopt(create(tag));
        if (node.tagName==="STYLE") {
            for (const key of ["disabled","media","type"]) {
                let value=key==="disabled"?false:"";
                Object.defineProperty(node,key,{
                    configurable:true, enumerable:true,
                    get() { return value; },
                    set(next) {
                        next=key==="disabled" ? !!next : String(next);
                        if (value===next) return;
                        value=next;
                        if (node.parentNode===document.head) invalidateStyle?.();
                    }
                });
            }
        }
        return node;
    }
    const classes = new WeakMap();
    const rendererVersion=Symbol.for("betterphoenix.renderer.version");
    const scalarText=Symbol("legacy scalar text");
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
    function search(parent, selector, first, match = matcher.query(selector,true)) {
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
    // Native pointer delivery is active only while this plugin has listeners.
    // The native host supplies client-relative coordinates inside its own window.
    const startMove = document.addEventListener.bind(document);
    const stopMove = document.removeEventListener.bind(document);
    const deliverMove = ({ clientX, clientY }) => document.dispatchEvent(
        Object.assign(new Event("mousemove", { bubbles: true }), { clientX, clientY }));
    let moving = false;
    function updateMove() {
        const next = !!(document.listeners?.mousemove?.length || window.listeners?.mousemove?.length);
        if (next === moving) return;
        (next ? startMove : stopMove)("mousemove", deliverMove);
        moving = next;
    }
    const registrations = new WeakMap();
    function addListener(target, type, fn, options) {
        if (typeof fn !== "function" || options?.signal?.aborted) return;
        const capture = type === "keydown" && (options === true || options?.capture);
        const key = capture ? "captures" : "listeners";
        const list = ((target[key] ??= Object.create(null))[type] ??= []);
        if (list.some(item => (registrations.get(item)?.fn ?? item) === fn)) return;
        if (list.length >= 1024) throw RangeError("Listener limit reached");
        const { signal, once } = options ?? {};
        let listener = fn;
        if (signal || once) {
            const remove = () => removeListener(target, type, fn, capture);
            listener = function(event) {
                if (once) remove();
                return fn.call(this, event);
            };
            registrations.set(listener, { fn, signal, remove });
            signal?.addEventListener("abort", remove, { once: true });
        }
        list.push(listener);
        if (type === "mousemove") updateMove();
        else if (type !== "beforeunload" && type !== "selectionchange" && type !== "resize") document.interactive = true;
    }
    function removeListener(target, type, fn, options) {
        const capture = type === "keydown" && (options === true || options?.capture);
        const list = (capture ? target.captures : target.listeners)?.[type];
        const i = list?.findIndex(item => (registrations.get(item)?.fn ?? item) === fn) ?? -1;
        if (i < 0) return;
        const [removed] = list.splice(i, 1);
        const row = registrations.get(removed);
        row?.signal?.removeEventListener("abort", row.remove);
        if (type === "mousemove") updateMove();
    }
)DOM"
#include "dom_geometry.inc"
#include "field_selection.inc"
#include "inline_markup.inc"
#include "dom_watch.inc"
R"DOM(    const element = {
        get selectionStart() { const range = activeRange(); return range?.node === this ? range.start : null; },
        get selectionEnd() { const range = activeRange(); return range?.node === this ? range.end : null; },
        getBoundingClientRect() { return rectOf(boxOf(this)); },
        getClientRects() {
            const box=boxOf(this);
            const rects=box ? [rectOf(box)] : [];
            Object.defineProperty(rects,"item",{value(index){return this[index]??null;}});
            return rects;
        },
        get offsetWidth() { return Math.round(boxOf(this)?.w??0); },
        get offsetHeight() { return Math.round(boxOf(this)?.h??0); },
        get clientWidth() { return this===document.body ? window.innerWidth : this.offsetWidth; },
        get clientHeight() { return this===document.body ? window.innerHeight : this.offsetHeight; },
        set title(value) {
            document.interactive = true;
            Object.defineProperty(this,"title",{value:String(value),writable:true,enumerable:true,configurable:true});
        },
        get textContent() {
            if (this.nodeType===3) return this.data;
            const children=this.childNodes;
            if (!children.length) return "";
            if (children.length===1 && children[0].nodeType===3) return children[0].data;
            const stack=[this],parts=[];
            let visited=0;
            while (stack.length) {
                const node=stack.pop();
                if (++visited>2048) throw RangeError("Too many descendants");
                if (node.nodeType===3) parts.push(node.data);
                else for (let i=node.childNodes.length;i--;) stack.push(node.childNodes[i]);
            }
            return parts.join("");
        },
        set textContent(value) {
            const text=value==null ? "" : String(value);
            if (this.nodeType===3) { this.data=text; return; }
            // The first embedded host wrote textContent="" after *every*
            // props update, including parents with mounted React children.
            // Only clear scalar text that host supplied itself. Explicit
            // text nodes, just like child components, belong to React.
            const legacy=this.props && !this[rendererVersion] &&
                Object.hasOwn(this,"className") && Object.hasOwn(this,"id");
            if (legacy && value==="" && this.childNodes.length &&
                !(this.childNodes.length===1 && this.firstChild[scalarText])) return;
            if (!text) { this.replaceChildren(); return; }
            const child=document.createTextNode(text);
            if (legacy) child[scalarText]=true;
            this.replaceChildren(child);
        },
        get innerHTML() { return markup.serialize(this); },
        set innerHTML(value) {
            if (this.nodeType === 3) return;
            const next = markup.parse(value ?? "");
            this.replaceChildren(next);
        },
        get nodeValue() { return this.nodeType===3 ? this.data : null; },
        set nodeValue(value) { if (this.nodeType===3) this.textContent=value; },
        get firstChild() { return this.childNodes[0] ?? null; },
        get lastChild() { return this.childNodes.at(-1) ?? null; },
        get children() { return this.childNodes.filter(x => x.nodeType === 1); },
        get parentElement() { return this.parentNode?.nodeType===1 ? this.parentNode : null; },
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
            if (this.nodeType===3 || !nodes.has(child) || child.contains(this)) throw TypeError("Invalid child");
            if (before !== null && before.parentNode !== this) throw Error("Reference is not a child");
            if (child === before) return child;
            if (child.nodeType === 11) {
                if (this.childNodes.length + child.childNodes.length > 2048) throw RangeError("Too many children");
                // Take a snapshot because moving a child drains the fragment.
                for (const node of child.childNodes.slice()) this.insertBefore(node, before);
                return child;
            }
            if (this.childNodes.length >= 2048 && child.parentNode !== this) throw RangeError("Too many children");
            if (child.parentNode) child.parentNode.removeChild(child);
            const index = before === null ? this.childNodes.length : this.childNodes.indexOf(before);
            this.childNodes.splice(index, 0, child);
            child.parentNode = this;
            changed(this,child);
            notifyChange(additions,this,child);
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
            changed(this,child);
            notifyChange(removals,this,child);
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
        click() {
            if (this.disabled || this.props?.disabled) return;
            const e = new Event("click", {bubbles:true, cancelable:true});
            if (this.dispatchEvent(e)) fileClick?.(this);
        },
        dispatchEvent,
        addEventListener(type, fn, options) {
            if (!["click","contextmenu","input","change","cancel","focus","blur","select","keydown","mouseenter","mouseleave",
                  "dragstart","dragenter","dragleave","dragover","drop","dragend"].includes(type) || typeof fn !== "function") return;
            addListener(this, type, fn, options);
        },
        removeEventListener(type, fn, options) {
            removeListener(this, type, fn, options);
        }
    };
    function adopt(node) {
        nodes.add(node);
        return Object.setPrototypeOf(node, element);
    }
    adopt(document.head);
    adopt(document.body);
    document.documentElement=document.body;
    document.createElement = createElement;
    document.createDocumentFragment = () => adopt({
        ownerDocument:document, nodeType:11, nodeName:"#document-fragment", childNodes:[], parentNode:null
    });
    // Only text nodes own character data. A plugin may use a normal
    // element's data property for an arbitrary object.
    const characterData={
        enumerable:true, configurable:true,
        get() { return this[textData]; },
        set(value) {
            this[textData]=String(value);
            if (this.parentNode?.tagName==="STYLE") changed(this.parentNode,this);
        }
    };
    document.createTextNode = text => {
        const node = document.createElement("span");
        node.nodeType = 3;
        node.nodeName = "#text";
        Object.defineProperty(node,"data",characterData);
        node.data = text;
        return node;
    };
    const root = {childNodes:[document.head,document.body]};
    document.querySelector = selector => search(root,selector,true);
    document.querySelectorAll = selector => search(root,selector,false);
    window.document = document;
    // Each local plugin document has its own opaque origin. URL inspection
    // must not reveal any client page, profile, or path on disk.
    const address = "about:blank";
    const navigate = () => { throw Error("Native plugin documents do not support navigation"); };
    const location = Object.freeze({
        get href() { return address; }, set href(value) { navigate(); },
        origin: "null", protocol: "about:", host: "", hostname: "", port: "",
        pathname: "blank", search: "", hash: "",
        assign: navigate, replace: navigate, reload: navigate,
        toString() { return address; },
        [Symbol.toStringTag]: "Location"
    });
    for (const scope of new Set([window, globalThis, document])) {
        Object.defineProperty(scope, "location", { enumerable:true, get:()=>location, set:navigate });
    }
    for (const key of ["URL", "documentURI", "baseURI"])
        Object.defineProperty(document, key, { enumerable:true, value:address });
    for (const target of [document, window]) {
        target.dispatchEvent = dispatchEvent;
        target.addEventListener = function(type, fn, options) {
            if (type === "keydown" || type === "mousemove" || type === "selectionchange" ||
                ((type === "beforeunload" || type === "resize") && target === window))
                addListener(target, type, fn, options);
        };
        target.removeEventListener = function(type, fn, options) {
            removeListener(target, type, fn, options);
        };
    }
    globalThis.addEventListener = window.addEventListener;
    globalThis.removeEventListener = window.removeEventListener;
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
)DOM"
R"DOM(    const styles = new Map();
    function scope(name) {
        return {
            get screenWidth() { return window.innerWidth; },
            get screenHeight() { return window.innerHeight; },
            parseHTML: markup.parseHTML, onAdded, onRemoved, animate,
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
        installThemeSheet(address, changed) {
            themeAddress=address;
            invalidateStyle=changed;
            this.attachThemeSheet();
        },
        // Module evaluation and each activation need one host stylesheet.
        // The same worker may be started again after a stop or failed start.
        attachThemeSheet() {
            if (themeSheet?.parentNode===document.head) return;
            const link=document.createElement("link");
            link.rel="stylesheet";
            link.type="text/css";
            link.href=themeAddress;
            document.head.prepend(link);
            themeSheet=link;
        },
        // Only the enabled worker compiles its own style text. Never send
        // raw CSS or arbitrary document contents across the process boundary.
        styleSource() {
            const parts=[];
            let remaining=65536;
            for (const node of document.head.childNodes) {
                if (node.tagName!=="STYLE" || node.disabled || node.parentNode!==document.head) continue;
                if (node.media && !/^(all|screen)$/i.test(node.media.trim())) continue;
                if (node.type && node.type!=="text/css") continue;
                const text=node.textContent;
                if (!text || typeof text!=="string") continue;
                remaining-=text.length+1;
                if (remaining<0) return "";
                parts.push(text);
            }
            return parts.join("\n");
        },
        installFileClick(callback) { fileClick=callback; },
        unload() {
            if (window.listeners?.beforeunload?.length || window.onbeforeunload)
                window.dispatchEvent(new Event("beforeunload"));
        },
        get spriteStyle() {
            return search(document.body, null, true, node => !!(node.style?.backgroundPosition ||
                node.style?.backgroundPositionX || node.style?.backgroundPositionY || node.style?.backgroundImage))?.style;
        },
        spriteLayout(sw, sh, vw, vh) {
            const style = this.spriteStyle;
            if (!style) return undefined;
            if (style.display === "none" || style.visibility === "hidden" ||
                style.visibility === "collapse" || style.backgroundImage === "none") return null;
            const length = (input, reference, fallback) => {
                const text = String(input ?? "").trim();
                if (!text || text === "auto") return fallback;
                if (!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:px|%)?$/.test(text)) return NaN;
                return parseFloat(text) * (text.endsWith("%") ? reference / 100 : 1);
            };
            const width = Math.round(length(style.width, vw, sw));
            const height = Math.round(length(style.height, vh, sh));
            const place = (start, end, space, size) => Math.round(length(start, space,
                space - size - length(end, space, space - size)));
            const left = place(style.left, style.right, vw, width);
            const top = place(style.top, style.bottom, vh, height);
            const size = String(style.backgroundSize ?? "").trim().split(/\s+/);
            let bw, bh;
            if (size[0] === "cover" || size[0] === "contain") {
                const scale = (size[0] === "cover" ? Math.max : Math.min)(width / sw, height / sh);
                bw = sw * scale; bh = sh * scale;
            } else {
                bw = length(size[0], width, null);
                bh = length(size[1], height, null);
                if (bw === null) bw = bh === null ? sw : bh * sw / sh;
                if (bh === null) bh = bw * sh / sw;
            }
            bw = Math.round(bw); bh = Math.round(bh);
            const position = String(style.backgroundPosition || "0 0").trim().split(/\s+/);
            if (position.length > 2 || size.length > 2) return null;
            let [x, y] = position;
            if (x === "top" || x === "bottom" || y === "left" || y === "right") [x, y] = [y, x];
            const offset = (value, space, low, high) => Math.round(value === low ? 0 : value === high ? space :
                !value || value === "center" ? space / 2 : length(value, space, 0));
            const dx = offset(style.backgroundPositionX || x, width - bw, "left", "right");
            const dy = offset(style.backgroundPositionY || y, height - bh, "top", "bottom");
            const repeat = String(style.backgroundRepeat || "repeat").trim().split(/\s+/);
            const rx = repeat[0] !== "no-repeat" && repeat[0] !== "repeat-y";
            const ry = (repeat[1] ?? repeat[0]) !== "no-repeat" && repeat[0] !== "repeat-x";
            const alpha = Math.round(Math.min(1, length(style.opacity, 1, 1)) * 255);
            const args = [width, height, bw, bh, dx, dy, +rx + 2 * ry, alpha, left, top];
            return args.every(n => Number.isFinite(n) && Math.abs(n) <= 1048576) ? args : null;
        },
        dispose() {
            additions.clear();
            removals.clear();
            themeSheet?.remove();
            themeSheet=undefined;
            activeTip?.hide();
            for (const tag of styles.values()) tag.remove();
            styles.clear();
        }
    };
})(document,window))DOM"
