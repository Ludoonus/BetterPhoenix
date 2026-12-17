// SPDX-License-Identifier: Apache-2.0
// Shared plugin-owned tree. No Discord window or document is exposed.
R"DOM((function(document, window) {
)DOM"
#include "dom_events.inc"
R"DOM(    const create = document.createElement.bind(document);
    const nodes = new WeakSet();
    let fileClick, invalidateStyle, themeAddress, themeSheet;
    const textData=Symbol("text data");
    let collectionVersion=0;
    // A detached element can be reused in the very next animation frame.
    // Give each connected lifetime its own transition state without keeping
    // old elements alive or exposing internal objects on their attributes.
    const attachments=new WeakMap();
    document[Symbol.for("betterphoenix.attachment")]=node=>{
        let token=attachments.get(node);
        if (!token) attachments.set(node,token={});
        return token;
    };
    function changed(parent,node) {
        attachments.delete(node);
        ++collectionVersion;
        layoutObservers.changed();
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
    const tokens = node => String(node.className || "").split(/[\t\n\f\r ]+/).filter(Boolean);
    const words = node => new Set(tokens(node));
    function checkedToken(value) {
        const name=String(value);
        if (!name) throw SyntaxError("A class token is required");
        if (/[\t\n\f\r ]/.test(name)) {
            const e=Error("A class token cannot contain whitespace");
            e.name="InvalidCharacterError";
            throw e;
        }
        return name;
    }
    function classList(node) {
        const save = set => {
            if (set.size || node.hasAttribute("class")) node.setAttribute("class", [...set].join(" "));
        };
        return {
            get length() { return words(node).size; },
            get value() { return node.className; },
            set value(text) { node.className=text; },
            toString() { return this.value; },
            item(index) { return [...words(node)][Number(index)>>>0] ?? null; },
            contains(name) { return words(node).has(String(name)); },
            add(...items) { save(new Set([...tokens(node), ...items.map(checkedToken)])); },
            remove(...items) {
                const set=words(node);
                for (const name of items.map(checkedToken)) set.delete(name);
                save(set);
            },
            replace(previous, next) {
                const from=checkedToken(previous), to=checkedToken(next), set=words(node);
                if (!set.has(from)) return false;
                save(new Set([...set].map(name => name===from ? to : name)));
                return true;
            },
            toggle(name, force) {
                name=checkedToken(name);
                const set=words(node), found=set.has(name);
                const on=force===undefined ? !found : !!force;
                if (on!==found) {
                    if (on) set.add(name); else set.delete(name);
                    save(set);
                }
                return on;
            },
            keys() { return [...words(node)].keys(); },
            values() { return words(node).values(); },
            entries() { return [...words(node)].entries(); },
            [Symbol.iterator]() { return this.values(); },
            forEach(callback, context) {
                if (typeof callback!=="function") throw TypeError("Expected callback");
                for (const [i,token] of this.entries()) callback.call(context,token,i,this);
            }
        };
    }
)DOM"
#include "selectors.inc"
R"DOM(    const matcher=createSelectorEngine(()=>document.body,
        ()=>document.activeElement===document.body ? null : document.activeElement,
        node=>document.hoveredElements?.has(node),false,node=>document[Symbol.for("betterphoenix.active")]?.has(node));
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
    const moveTypes = ["mousemove","pointermove"];
    const movingOn = (target,type) => target.listeners?.[type]?.length ||
        target.captures?.[type]?.length || typeof target["on"+type] === "function";
    const needsMove = type => !!(movingOn(document,type) || movingOn(window,type));
    const deliverMove = sample => {
        const options = { ...sample, bubbles:true, cancelable:true };
        if (needsMove("pointermove"))
            document.dispatchEvent(new PointerEvent("pointermove", {
                ...options, button:-1, pointerId:1, pointerType:"mouse", isPrimary:true
            }));
        if (needsMove("mousemove")) document.dispatchEvent(new MouseEvent("mousemove",options));
    };
    let moving = false;
    function updateMove() {
        const next = moveTypes.some(needsMove);
        if (next === moving) return;
        (next ? startMove : stopMove)("mousemove", deliverMove);
        moving = next;
    }
    for (const target of [document,window]) for (const type of moveTypes) {
        let handler=null;
        Object.defineProperty(target,"on"+type,{
            configurable:true, enumerable:true, get:()=>handler,
            set(value) { handler=typeof value==="function" ? value : null; updateMove(); }
        });
    }
    const captureFor = (target,type,options) =>
        (standalone.has(target) || type==="keydown" || moveTypes.includes(type)) && (options===true || !!options?.capture);
    const registrations = new WeakMap();
    function addListener(target, type, fn, options, interactive=true) {
        const object = fn !== null && typeof fn === "object";
        if ((!object && typeof fn !== "function") || options?.signal?.aborted) return;
        const capture = captureFor(target,type,options);
        const key = capture ? "captures" : "listeners";
        const list = ((eventState(target)[key] ??= Object.create(null))[type] ??= []);
        if (list.some(item => (registrations.get(item)?.fn ?? item) === fn)) return;
        if (list.length >= 1024) throw RangeError("Listener limit reached");
        const { signal, once } = options ?? {};
        let listener = fn;
        if (signal || once || object) {
            const remove = () => removeListener(target, type, fn, capture);
            listener = function(event) {
                if (once) remove();
                return object ? fn.handleEvent(event) : fn.call(this, event);
            };
            registrations.set(listener, { fn, signal, remove });
            signal?.addEventListener("abort", remove, { once: true });
        }
        list.push(listener);
        if (!interactive || standalone.has(target)) return;
        if (moveTypes.includes(type)) updateMove();
        else if (!["beforeunload","selectionchange","resize","visibilitychange","transitionend","transitioncancel"].includes(type) &&
            !(target===window && (type==="focus" || type==="blur"))) document.interactive = true;
    }
    function removeListener(target, type, fn, options) {
        const capture = captureFor(target,type,options);
        const state = eventState(target);
        const list = (capture ? state.captures : state.listeners)?.[type];
        const i = list?.findIndex(item => (registrations.get(item)?.fn ?? item) === fn) ?? -1;
        if (i < 0) return;
        const [removed] = list.splice(i, 1);
        const row = registrations.get(removed);
        row?.signal?.removeEventListener("abort", row.remove);
        if (moveTypes.includes(type) && !standalone.has(target)) updateMove();
    }
)DOM"
#include "dom_geometry.inc"
#include "layout_observers.inc"
#include "field_selection.inc"
#include "inline_markup.inc"
#include "dom_watch.inc"
#include "dom_mutations.inc"
R"DOM(    // A fragment, a text replacement and a multi-node append each represent a
    // single change to the destination. Resolve and validate before detaching
    // anything. Existing parents still receive their own removal records.
    function changeChildren(parent, items, before, replace) {
        if (parent.nodeType === 3) throw TypeError("Invalid parent");
        if (before && before.parentNode !== parent) throw Error("Reference is not a child");
        if (replace && replace !== true && replace.parentNode !== parent) throw Error("Node is not a child");
        const source = items.map(asNode);
        const wanted = new Set();
        for (const node of source) {
            if (!nodes.has(node) || shadowHosts.has(node) || wouldCycle(node,parent)) throw TypeError("Invalid child");
            const add = child => { wanted.delete(child); wanted.add(child); };
            if (node.nodeType === 11) node.childNodes.forEach(add);
            else add(node);
        }
        const incoming = [...wanted];
        if (replace && replace !== true && incoming.length === 1 && incoming[0] === replace) return;
        const kept = replace === true ? 0 :
            parent.childNodes.reduce((n, child) => n + (child !== replace && !wanted.has(child)), 0);
        if (kept + incoming.length > 2048) throw RangeError("Too many children");
        while (before && wanted.has(before)) before = before.nextSibling;
        for (const node of source) if (node.nodeType === 11 && node.childNodes.length) {
            const contents = node.childNodes.splice(0);
            for (const child of contents) child.parentNode = null;
            if (mutations.active) mutations.children(node, null, contents, null, null);
        }
        for (const child of incoming) {
            if (replace === true && child.parentNode === parent && source.length === 1) continue;
            child.parentNode?.removeChild(child);
        }
        let removed = [];
        if (replace === true) removed = parent.childNodes.splice(0);
        else if (replace?.parentNode === parent) removed = parent.childNodes.splice(parent.childNodes.indexOf(replace), 1);
        if (!incoming.length && !removed.length) return;
        const offset = before ? parent.childNodes.indexOf(before) : parent.childNodes.length;
        const previous = parent.childNodes[offset - 1] ?? null;
        parent.childNodes.splice(offset, 0, ...incoming);
        for (const child of removed) child.parentNode = null;
        for (const child of incoming) child.parentNode = parent;
        if (mutations.active) mutations.children(parent, incoming, removed, previous, before);
        for (const child of removed) { changed(parent,child); notifyChange(removals,parent,child); }
        for (const child of incoming) { changed(parent,child); notifyChange(additions,parent,child); }
    }
)DOM"
#include "dom_dataset.inc"
R"DOM(    const element = {
        get dataset() { return datasetFor(this); },
        getBoundingClientRect() { return rectOf(boxOf(this)); },
        getClientRects() {
            const box=boxOf(this);
            const rects=box ? [rectOf(box)] : [];
            Object.defineProperty(rects,"item",{value(index){return this[index]??null;}});
            return rects;
        },
        get scrollTop() { return boxOf(this)?.viewport?.top??0; },
        set scrollTop(value) { scrollByAmount(this,undefined,value,false); },
        get scrollLeft() { return boxOf(this)?.viewport?.left??0; },
        set scrollLeft(value) { scrollByAmount(this,value,undefined,false); },
        get scrollHeight() { const v=boxOf(this)?.viewport; return v ? Math.ceil(v.page+v.limit) : this.clientHeight; },
        get scrollWidth() { const v=boxOf(this)?.viewport; return v ? Math.ceil(v.width+v.limitX) : this.clientWidth; },
        scroll(x,y) { scrollByAmount(this,x,y,false); },
        scrollTo(x,y) { scrollByAmount(this,x,y,false); },
        scrollBy(x,y) { scrollByAmount(this,x,y,true); },
        scrollIntoView(options) { bringIntoView(this,options); },
        get offsetWidth() { return Math.round(boxOf(this)?.w??0); },
        get offsetHeight() { return Math.round(boxOf(this)?.h??0); },
        get clientWidth() { return this===document.body ? window.innerWidth : Math.round(boxOf(this)?.viewport?.width??this.offsetWidth); },
        get clientHeight() { return this===document.body ? window.innerHeight : Math.round(boxOf(this)?.viewport?.page??this.offsetHeight); },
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
        get innerHTML() { return markup.serialize(markupHost(this)); },
        set innerHTML(value) {
            if (this.nodeType === 3) return;
            const next = markup.parse(value ?? "");
            markupHost(this).replaceChildren(next);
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
        get isConnected() { return rootOf(this,true)===document; },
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
            if (this.nodeType===3 || !nodes.has(child) || wouldCycle(child,this)) throw TypeError("Invalid child");
            if (before !== null && before.parentNode !== this) throw Error("Reference is not a child");
            if (child === before) return child;
            if (child.nodeType === 11) {
                changeChildren(this, [child], before);
                return child;
            }
            if (this.childNodes.length >= 2048 && child.parentNode !== this) throw RangeError("Too many children");
            if (child.parentNode) child.parentNode.removeChild(child);
            const index = before === null ? this.childNodes.length : this.childNodes.indexOf(before);
            this.childNodes.splice(index, 0, child);
            child.parentNode = this;
            if (mutations.active) mutations.children(this, [child], null, this.childNodes[index - 1] ?? null, before);
            changed(this,child);
            notifyChange(additions,this,child);
            return child;
        },
        appendChild(child) { return this.insertBefore(child); },
        append(...items) {
            if (items.length === 1) this.appendChild(asNode(items[0]));
            else if (items.length) changeChildren(this, items, null);
        },
        prepend(...items) {
            if (items.length === 1) this.insertBefore(asNode(items[0]), this.firstChild);
            else if (items.length) changeChildren(this, items, this.firstChild);
        },
        removeChild(child) {
            const index = this.childNodes.indexOf(child);
            if (index < 0) throw Error("Node is not a child");
            this.childNodes.splice(index, 1);
            child.parentNode = null;
            if (mutations.active) mutations.children(this, null, [child], this.childNodes[index - 1] ?? null, this.childNodes[index] ?? null);
            changed(this,child);
            notifyChange(removals,this,child);
            return child;
        },
        replaceChildren(...items) {
            changeChildren(this, items, null, true);
        },
        replaceChild(next, old) {
            if (!nodes.has(next) || !nodes.has(old)) throw TypeError("Expected child nodes");
            changeChildren(this, [next], old.nextSibling, old);
            return old;
        },
        remove() { this.parentNode?.removeChild(this); },
)DOM"
R"DOM(        setAttribute(key, value) {
            key = String(key);
            if (/^data-/i.test(key)) key=attributeCase(key);
            const binding=reflected.get(key);
            if (formFlag(this.tagName,key.toLowerCase())) { writeFlag(this,key.toLowerCase(),String(value)); return; }
            if (key==="style") { assignInline(this,String(value)); return; }
            if (this.tagName==="IMG" && imageField(key)) { imageAttribute(this,key,String(value)); return; }
            if (this.tagName==="AUDIO" && audioFields.has(key)) { audioAttribute(this,key,String(value)); return; }
            if (this.tagName==="CANVAS" && (key==="width" || key==="height")) { changeSize(this,key,value); return; }
            if (binding) { this[binding.field]=value; return; }
            const old = mutations.active ? matcher.attribute(this,key) : null;
            // React attributes live on a per-render copy of props.
            if (key.startsWith("data-") && this.props && Object.hasOwn(this.props,key)) this.props[key]=String(value);
            else this[key]=String(value);
            if (mutations.active) mutations.attributes(this, key, old);
        },
        getAttribute(key) {
            key=String(key);
            return matcher.attribute(this,/^data-/i.test(key) ? attributeCase(key) : key);
        },
        hasAttribute(key) { return this.getAttribute(key)!==null; },
        toggleAttribute(key, force) {
            key=String(key);
            const found=this.hasAttribute(key);
            const on=force===undefined ? !found : !!force;
            if (found!==on) {
                if (on) this.setAttribute(key,"");
                else this.removeAttribute(key);
            }
            return on;
        },
        removeAttribute(key) {
            key = String(key);
            if (/^data-/i.test(key)) key=attributeCase(key);
            const old = mutations.active ? matcher.attribute(this, key) : null;
            const binding=reflected.get(key);
            if (formFlag(this.tagName,key.toLowerCase())) { writeFlag(this,key.toLowerCase(),null); return; }
            if (key==="style") { inlineChange(this,null); return; }
            if (this.tagName==="CANVAS" && (key==="width" || key==="height")) {
                if (intrinsic(this,key)!=null) changeSize(this,key,null);
                return;
            }
            if (this.tagName==="AUDIO" && audioFields.has(key)) { audioAttribute(this,key,null); return; }
            if (this.tagName==="IMG" && imageField(key)) {
                if (this[imageKey](key)!=null) imageAttribute(this,key,null);
                return;
            }
            if (binding) {
                delete this[binding.slot];
                delete this[binding.field];
                ++collectionVersion;
            } else {
                if (key.startsWith("data-") && this.props) delete this.props[key];
                delete this[key];
            }
            if (old !== null) mutations.attributes(this, key, old);
        },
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
            if (formDisabled(this)) return;
            const e = new MouseEvent("click", {bubbles:true, cancelable:true, composed:true});
            if (this.dispatchEvent(e)) fileClick?.(this);
        },
        dispatchEvent,
        addEventListener(type, fn, options) {
            const native = ["click","contextmenu","input","change","cancel","focus","blur","select","keydown","mouseenter","mouseleave",
                  "dragstart","dragenter","dragleave","dragover","drop","dragend","transitionend","transitioncancel"].includes(type);
            addListener(this, String(type), fn, options, native);
        },
        removeEventListener(type, fn, options) {
            removeListener(this, type, fn, options);
        }
    };
    // Share one pair of accessors per reflected attribute. Preserve own
    // property presence for older React bundles without allocating a new
    // closure for every element. Both APIs enter the same setter exactly once.
    const reflected = new Map();
    for (const [name,field] of [["class","className"],["id","id"],["title","title"]]) {
        const slot=Symbol(name);
        const descriptor={
            configurable:true, enumerable:true,
            get() { return this[slot] ?? ""; },
            set(value) {
                const next=String(value);
                const old=this[slot] ?? null;
                if (old===null) Object.defineProperty(this,field,descriptor);
                if (name==="title" && next.trim()) document.interactive=true;
                this[slot]=next;
                if (old!==next && name!=="title") ++collectionVersion;
                if (mutations.active) mutations.attributes(this,name,old);
            }
        };
        reflected.set(name,{field,slot});
        Object.defineProperty(element,field,descriptor);
    }
)DOM"
#include "dom_styles.inc"
R"DOM(    const inputElement=Object.create(element,Object.getOwnPropertyDescriptors({
        get selectionStart() { return fieldRange(this)?.start ?? null; },
        set selectionStart(value) {
            const r=fieldRange(this);
            if (!r) return;
            const n=Number(value)>>>0;
            if (fieldRange(this)===r) setRange(this,n,Math.max(n,r.end),r.direction);
        },
        get selectionEnd() { return fieldRange(this)?.end ?? null; },
        set selectionEnd(value) {
            const r=fieldRange(this);
            if (r) setRange(this,r.start,value,r.direction);
        },
        get selectionDirection() { return fieldRange(this)?.direction ?? null; },
        set selectionDirection(value) {
            const r=fieldRange(this);
            if (r) setRange(this,r.start,r.end,value);
        },
        select() { setRange(this,0,0xffffffff,"none"); },
        setSelectionRange(start,end,direction) {
            if (arguments.length<2) throw TypeError("setSelectionRange needs a start and end");
            setRange(this,start,end,direction);
        }
    }));
)DOM"
#include "dom_nodes.inc"
R"DOM(    function adopt(node) {
        nodes.add(node);
        if (Object.hasOwn(node,"dataset")) delete node.dataset;
        if (Object.hasOwn(node,"style")) {
            const previous=node.style;
            delete node.style;
            if (previous && Object.keys(previous).length) assignInline(node,previous);
        }
        const type=node.nodeType===11 ? DocumentFragment : elementTypes[node.tagName] ?? HTMLElement;
        return Object.setPrototypeOf(node,type.prototype);
    }
    adopt(document.head);
    adopt(document.body);
    document.documentElement=document.body;
    document.createElement = createElement;
    document.importNode = (node,deep=false) => {
        if (!nodes.has(node)) throw TypeError("Expected a node from this plugin");
        return cloneTree(node,!!deep);
    };
    document.createDocumentFragment = () => adopt({
        ownerDocument:document, nodeType:11, nodeName:"#document-fragment", childNodes:[], parentNode:null
    });
    // Only text nodes own character data. A plugin may use a normal
    // element's data property for an arbitrary object.
    const characterData={
        enumerable:true, configurable:true,
        get() { return this[textData]; },
        set(value) {
            const old = this[textData];
            this[textData]=String(value);
            if (mutations.active && old !== undefined) mutations.text(this, old);
            if (this.parentNode?.tagName==="STYLE") changed(this.parentNode,this);
        }
    };
    document.createTextNode = text => {
        const node = document.createElement("span");
        Object.setPrototypeOf(node,Text.prototype);
        node.nodeType = 3;
        node.nodeName = "#text";
        Object.defineProperty(node,"data",characterData);
        node.data = text;
        return node;
    };
    const root = {childNodes:[document.head,document.body]};
)DOM"
#include "dom_traversal.inc"
R"DOM(    document.querySelector = selector => search(root,selector,true);
    document.querySelectorAll = selector => search(root,selector,false);
    let visible=false, focused=false;
    Object.defineProperties(document, {
        hidden:{enumerable:true,get:()=>!visible},
        visibilityState:{enumerable:true,get:()=>visible ? "visible" : "hidden"},
        hasFocus:{value:()=>focused}
    });
    // Only the native host knows which client owns this tree. Never expose
    // the foreground window, other processes or the user's desktop.
    function updateWindow(shown, active) {
        const next=!!shown, focus=next && !!active;
        const visibilityChanged=visible!==next, focusChanged=focused!==focus;
        visible=next;
        focused=focus;
        layoutObservers.visibility(next);
        function send(target,type,bubbles=false) {
            try { target.dispatchEvent(new Event(type,{bubbles})); }
            catch (error) { console.error(type,String(error)); }
        }
        if (focusChanged && !focus) send(window,"blur");
        if (visibilityChanged) send(document,"visibilitychange",true);
        if (focusChanged && focus) send(window,"focus");
    }
    window.document = document;
    // This worker can draw in-app notices. It has no Windows desktop
    // notification grant. Permission checks can use the ordinary fallback.
    class Notification {
        static get permission() { return "denied"; }
        static async requestPermission(callback) {
            if (typeof callback==="function") await Promise.resolve().then(()=>callback("denied"));
            return "denied";
        }
        constructor() { throw Error("Desktop notifications unavailable in this plugin"); }
    }
    window.Notification = globalThis.Notification = Notification;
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
            if (type === "keydown" || moveTypes.includes(type) || type === "selectionchange" ||
                type === "visibilitychange" || type === "transitionend" || type === "transitioncancel" ||
                (target === window && ["beforeunload","resize","focus","blur"].includes(type)))
                addListener(target, type, fn, options);
            else addListener(target, String(type), fn, options, false);
        };
        target.removeEventListener = function(type, fn, options) {
            removeListener(target, type, fn, options);
        };
    }
    globalThis.dispatchEvent = event => window.dispatchEvent(event);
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
        scope, createTooltip, shortcut, updateWindow,
        shadowFor(node) { return shadowRoots.get(node); },
        installImageDecoder(decoder) { decodeLocal=decoder; },
        installAudio(provider) { audioFor=provider; },
        installRepaint(request) { invalidatePanel=request; },
        installCanvas(provider) { getCanvas=provider; },
        bitmap(image) { return imageState.get(image)?.bitmap?.(); },
        activate(plugin) {
            this.attachThemeSheet();
            mutations.attach(plugin);
            return this.navigation?.(plugin);
        },
        deactivate() {
            this.navigation?.();
            mutations.stop();
        },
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
            return search(document.body, null, true, node => {
                const style=node[inlineKey];
                return style && !!(style.backgroundPosition || style.backgroundPositionX ||
                    style.backgroundPositionY || style.backgroundImage);
            })?.style;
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
            imagesClosed=true;
            decodeLocal=undefined;
            layoutObservers.dispose();
            mutations.dispose();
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
