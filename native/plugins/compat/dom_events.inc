// SPDX-License-Identifier: Apache-2.0
// DOM events travel only within a single plugin's document.
R"events(
    class Event {
        constructor(type, options = {}) {
            this.type = String(type);
            this.bubbles = !!options.bubbles;
            this.cancelable = !!options.cancelable;
            this.defaultPrevented = this.cancelBubble = this.immediate = false;
            this.target = this.currentTarget = null;
            this.eventPhase = 0;
            this.composed = !!options?.composed;
            this.isTrusted = false;
        }
        composedPath() { return paths.get(this)?.slice() ?? []; }
        preventDefault() { if (this.cancelable) this.defaultPrevented = true; }
        stopPropagation() { this.cancelBubble = true; }
        stopImmediatePropagation() { this.immediate = this.cancelBubble = true; }
    }
    class TransitionEvent extends Event {
        constructor(type, options = {}) {
            super(type,options);
            this.propertyName=String(options.propertyName ?? "");
            this.elapsedTime=Number(options.elapsedTime ?? 0);
            this.pseudoElement=String(options.pseudoElement ?? "");
        }
    }
    class MouseEvent extends Event {
        constructor(type, options = {}) {
            super(type, options);
            this.clientX=this.x=this.pageX=Number(options.clientX ?? 0);
            this.clientY=this.y=this.pageY=Number(options.clientY ?? 0);
            this.screenX=Number(options.screenX ?? 0);
            this.screenY=Number(options.screenY ?? 0);
            this.movementX=Number(options.movementX ?? 0);
            this.movementY=Number(options.movementY ?? 0);
            this.button=Number(options.button ?? 0);
            this.buttons=Number(options.buttons ?? 0);
            this.altKey=!!options.altKey;
            this.ctrlKey=!!options.ctrlKey;
            this.shiftKey=!!options.shiftKey;
            this.metaKey=!!options.metaKey;
            this.relatedTarget=options.relatedTarget ?? null;
        }
    }
    class PointerEvent extends MouseEvent {
        constructor(type, options = {}) {
            super(type,options);
            this.pointerId=Number(options.pointerId ?? 0);
            this.pointerType=String(options.pointerType ?? "");
            this.isPrimary=!!options.isPrimary;
            this.width=Number(options.width ?? 1);
            this.height=Number(options.height ?? 1);
            this.pressure=Number(options.pressure ?? 0);
        }
    }
    class KeyboardEvent extends Event {
        constructor(type, options = {}) {
            super(type, options);
            this.key = String(options.key ?? "");
            this.code = String(options.code ?? "");
            this.keyCode = this.which = Number(options.keyCode ?? options.which ?? 0);
            this.altKey = !!options.altKey;
            this.ctrlKey = !!options.ctrlKey;
            this.shiftKey = !!options.shiftKey;
            this.metaKey = !!options.metaKey;
            this.repeat = !!options.repeat;
        }
    }
    // Standalone targets are used as event buses by libraries. They do not
    // subscribe to native pointer input or make a passive panel interactive.
    const standalone = new WeakMap();
    const eventState = target => standalone.get(target) ?? target;
    class EventTarget {
        constructor() { standalone.set(this, Object.create(null)); }
        addEventListener(type, fn, options) { addListener(this, String(type), fn, options); }
        removeEventListener(type, fn, options) { removeListener(this, String(type), fn, options); }
        dispatchEvent(event) { return dispatchEvent.call(this, event); }
        static [Symbol.hasInstance](value) {
            if (this !== EventTarget) return Function.prototype[Symbol.hasInstance].call(this, value);
            return standalone.has(value) || value === document || value === window || nodes.has(value);
        }
    }
    class CustomEvent extends Event {
        constructor(type, options = {}) {
            super(type, options);
            this.detail = options?.detail ?? null;
        }
        initCustomEvent(type, bubbles, cancelable, detail = null) {
            if (this.currentTarget) return;
            Object.assign(this, new CustomEvent(type, { bubbles, cancelable, detail }));
        }
    }
    const paths = new WeakMap();
    const eventTypes = {EventTarget, Event, CustomEvent, MouseEvent, PointerEvent, KeyboardEvent, TransitionEvent};
    Object.assign(window,eventTypes);
    Object.assign(globalThis,eventTypes);
    function dispatchEvent(event) {
        if (!(event instanceof Event) || !event.type || event.currentTarget)
            throw TypeError("Expected a new event");
        event.target = this;
        event.cancelBubble = event.immediate = false;
        const path = [];
        let targets, visible=0, target=this;
        if (standalone.has(this)) path.push(this);
        else for (let node=this;node && path.length<2048;) {
            path.push(node);
            const host=event.composed && node.nodeType===11 && shadowHosts.get(node);
            if (host) {
                if (node.mode==="closed") visible=path.length;
                target=host;
                (targets??=new Map()).set(host,{target,visible});
            }
            node=host || node.parentNode;
        }
        if (path.at(-1) === document.body || path.at(-1) === document.head) path.push(document);
        if (path.at(-1) === document) path.push(window);
        paths.set(event, path);
        // Retarget across each boundary, excluding closed trees from the
        // path seen by listeners outside their host.
        if (targets) {
            let current={target:this,visible:0};
            for (const node of path) {
                current=targets.get(node)??current;
                targets.set(node,current);
            }
        }
        const run = (node, capture) => {
            if (targets) {
                const entry=targets.get(node);
                event.target=entry.target;
                paths.set(event,entry.visible ? (entry.path??=path.slice(entry.visible)) : path);
            }
            event.currentTarget = node;
            event.eventPhase = node === event.target ? 2 : capture ? 1 : 3;
            const state = eventState(node);
            const list = (capture ? state.captures : state.listeners)?.[event.type] || [];
            if (!capture && typeof node["on" + event.type] === "function" &&
                node["on" + event.type](event) === false) event.preventDefault();
            for (const fn of [...list]) {
                if (event.immediate) break;
                if (list.includes(fn)) fn.call(node, event);
            }
        };
        try {
            for (let i = path.length - 1; i > 0 && !event.cancelBubble; --i) run(path[i], true);
            if (!event.cancelBubble) {
                run(this, true);
                if (!event.immediate) run(this, false);
            }
            if (event.bubbles || targets)
                for (let i=1;i<path.length && !event.cancelBubble;++i)
                    if (event.bubbles || targets.get(path[i]).target===path[i]) run(path[i],false);
        } finally { event.target=target; event.currentTarget=null; event.eventPhase=0; paths.delete(event); }
        return !event.defaultPrevented;
    }
    const keyNames = {8:"Backspace",9:"Tab",13:"Enter",27:"Escape",32:"Space",
        33:"PageUp",34:"PageDown",35:"End",36:"Home",37:"ArrowLeft",38:"ArrowUp",
        39:"ArrowRight",40:"ArrowDown",45:"Insert",46:"Delete",106:"NumpadMultiply",
        107:"NumpadAdd",109:"NumpadSubtract",110:"NumpadDecimal",111:"NumpadDivide",
        186:"Semicolon",187:"Equal",188:"Comma",189:"Minus",190:"Period",191:"Slash",
        192:"Backquote",219:"BracketLeft",220:"Backslash",221:"BracketRight",222:"Quote"};
    function shortcutEvent(word) {
        const vk = word & 255, flags = word >> 8;
        const shiftKey = !!(flags & 1);
        const char = String.fromCharCode(vk);
        const code = vk >= 65 && vk <= 90 ? "Key" + char :
            vk >= 48 && vk <= 57 ? "Digit" + char :
            vk >= 112 && vk <= 135 ? "F" + (vk - 111) :
            vk >= 96 && vk <= 105 ? "Numpad" + (vk - 96) : keyNames[vk] || "Unidentified";
        const key = code.startsWith("Key") ? (shiftKey ? char : char.toLowerCase()) :
            code === "Comma" ? (shiftKey ? "<" : ",") : code === "Period" ? (shiftKey ? ">" : ".") :
            code.startsWith("Digit") ? char : code === "Space" ? " " : code;
        return new KeyboardEvent("keydown", {key, code, keyCode:vk,
            shiftKey, ctrlKey:!!(flags & 2), altKey:!!(flags & 4), bubbles:true, cancelable:true});
    }
    function shortcut(word, intercept) {
        const active = [document.body, document, window].some(node =>
            node.captures?.keydown?.length || node.listeners?.keydown?.length || typeof node.onkeydown === "function");
        if (active && word) {
            const event = shortcutEvent(word);
            if (!intercept?.(event)) document.body.dispatchEvent(event);
        }
        return active;
    }
)events"
