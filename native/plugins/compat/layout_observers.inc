// SPDX-License-Identifier: Apache-2.0
// The worker owns these nodes. Observe the geometry committed by the native
// renderer, without scanning Discord, polling, or requesting another layout.
R"FOCUS(
    const layoutObservers = (() => {
        const states = new WeakMap(), active = new Set(), pending = new Set();
        let total = 0, closed = false, queued = false, dirty = false, shown = true;
        const limit = 512;
        function element(node) {
            if (!nodes.has(node) || node.nodeType !== 1) throw TypeError("Expected a plugin-owned element");
        }
        function create(observer, callback, resize) {
            if (typeof callback !== "function") throw TypeError("Expected an observer callback");
            states.set(observer, { observer, callback, resize, targets:new Map(), records:[] });
        }
        function state(observer) {
            const value = states.get(observer);
            if (!value || closed) throw TypeError("Inactive layout observer");
            return value;
        }
        function watch(observer, node, box) {
            element(node);
            const s = state(observer);
            const previous = s.targets.get(node);
            if (previous && previous.box === box) return;
            if (!previous) {
                if (total >= limit) throw RangeError("Too many layout observations");
                ++total;
            }
            s.targets.set(node, { box, width:0, height:0 });
            active.add(s);
            changed();
        }
        function unwatch(observer, node) {
            element(node);
            const s = state(observer);
            if (s.targets.delete(node)) {
                --total;
                if (!s.targets.size) active.delete(s);
                s.records = s.records.filter(entry => entry.target !== node);
                if (!s.records.length) pending.delete(s);
            }
        }
        function clear(s) {
            total -= s.targets.size;
            s.targets.clear();
            s.records.length = 0;
            pending.delete(s);
            active.delete(s);
        }
        function deliver() {
            queued = false;
            const list = Array.from(pending);
            pending.clear();
            for (const s of list) {
                if (!s.records.length) continue;
                const batch = s.records.splice(0);
                try { s.callback.call(s.observer, batch, s.observer); }
                catch (error) { try { console.error("Layout observer failed", error); } catch {} }
            }
        }
        function queue(s, entry) {
            // Preserve threshold crossings, coalesce consecutive size changes.
            if (s.resize) {
                const index = s.records.findIndex(value => value.target === entry.target);
                if (index >= 0) { s.records[index] = entry; return; }
            }
            if (s.records.length === limit) s.records.shift();
            s.records.push(entry);
            pending.add(s);
            if (queued) return;
            queued = true;
            Promise.resolve().then(deliver);
        }
        class ResizeObserverEntry {
            constructor(target, x, y, w, h, outerW, outerH, scale) {
                const sizes = (inlineSize, blockSize) => Object.freeze([Object.freeze({inlineSize,blockSize})]);
                this.target = target;
                this.contentRect = new DOMRect(x, y, w, h);
                this.contentBoxSize = sizes(w, h);
                this.borderBoxSize = sizes(outerW, outerH);
                this.devicePixelContentBoxSize = sizes(Math.round(w * scale), Math.round(h * scale));
            }
        }
        function resize(s, target, last, box) {
            const insets = box?.insets;
            const x = insets?.[3] ?? 0, y = insets?.[0] ?? 0;
            const width = box?.w ?? 0, height = box?.h ?? 0;
            const w = Math.max(0, width - x - (insets?.[1] ?? 0));
            const h = Math.max(0, height - y - (insets?.[2] ?? 0));
            const scale = window.devicePixelRatio || 1;
            const border = last.box === "border-box", device = last.box === "device-pixel-content-box";
            const nextW = border ? width : device ? Math.round(w * scale) : w;
            const nextH = border ? height : device ? Math.round(h * scale) : h;
            if (nextW === last.width && nextH === last.height) return;
            last.width = nextW;
            last.height = nextH;
            // Content offsets are relative to the inner border edge.
            queue(s, new ResizeObserverEntry(target, x - (box?.edges?.[3] ?? 0),
                y - (box?.edges?.[0] ?? 0), w, h, width, height, scale));
        }
        class ResizeObserver {
            constructor(callback) { create(this, callback, true); }
            observe(target, options) {
                const box = options?.box ?? "content-box";
                if (!["content-box","border-box","device-pixel-content-box"].includes(box))
                    throw TypeError("Unknown observed box");
                watch(this, target, box);
            }
            unobserve(target) { unwatch(this, target); }
            disconnect() { clear(state(this)); }
        }
        function margins(value) {
            const parts = String(value).trim().split(/\s+/);
            if (parts.length > 4 || parts.some(v => !/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|%)$/i.test(v)
                || !Number.isFinite(parseFloat(v)))) throw SyntaxError("Use one to four px or % margins");
            const [top, right=top, bottom=top, left=right] = parts;
            return [top,right,bottom,left].map(v => [parseFloat(v),v.endsWith("%")]);
        }
        function thresholds(value) {
            const input = typeof value === "object" && value?.[Symbol.iterator] ? value : [value];
            const list = [];
            for (const item of input) {
                const n = Number(item);
                if (!Number.isFinite(n) || n < 0 || n > 1 || list.length >= 256)
                    throw RangeError("Expected up to 256 thresholds from zero to one");
                list.push(n);
            }
            if (!list.length) list.push(0);
            return Object.freeze(list.sort((a,b) => a-b));
        }
        class IntersectionObserverEntry {
            constructor(target, bounds, rect, overlap, inside, ratio) {
                this.time = globalThis.performance?.now?.() ?? Date.now();
                this.target = target;
                this.rootBounds = bounds;
                this.boundingClientRect = rect;
                this.intersectionRect = overlap;
                this.isIntersecting = inside;
                this.intersectionRatio = ratio;
            }
        }
        function intersect(s, target, last, box) {
            const root = s.root;
            const custom = root && root !== document;
            const reference = custom ? boxOf(root) : undefined;
            const surface = box?.surface;
            const viewport = custom ? rectOf(reference) :
                new DOMRect(0, 0, surface?.width ?? window.innerWidth ?? 0, surface?.height ?? window.innerHeight ?? 0);
            const [top,right,bottom,left] = s.margins.map(([n,pct]) => pct ? n * viewport.width / 100 : n);
            const x = viewport.x-left, y = viewport.y-top;
            const w = viewport.width+left+right, h = viewport.height+top+bottom;
            const rect = rectOf(box), clip = box?.clip;
            let l = Math.max(rect.left,x), t = Math.max(rect.top,y);
            let r = Math.min(rect.right,x+w), b = Math.min(rect.bottom,y+h);
            if (clip) {
                const cx = clip.x+surface.dx, cy = clip.y+surface.dy;
                l = Math.max(l,cx); t = Math.max(t,cy);
                r = Math.min(r,cx+clip.w); b = Math.min(b,cy+clip.h);
            }
            const inside = !!box && shown && r >= l && b >= t &&
                (!custom || (!!reference && reference.surface === surface && root !== target && root.contains(target)));
            const area = rect.width*rect.height;
            const ratio = !inside ? 0 : area ? Math.min(1, (r-l)*(b-t)/area) : 1;
            const index = s.thresholds.findIndex(n => n > ratio);
            if (last.index === index && last.inside === inside) return;
            last.index = index;
            last.inside = inside;
            queue(s, new IntersectionObserverEntry(target, new DOMRect(x,y,Math.max(0,w),Math.max(0,h)), rect,
                inside ? new DOMRect(l,t,r-l,b-t) : new DOMRect(), inside, ratio));
        }
        class IntersectionObserver {
            constructor(callback, options) {
                create(this, callback, false);
                const s = state(this);
                s.root = options?.root ?? null;
                if (s.root !== null && s.root !== document) element(s.root);
                s.margins = margins(options?.rootMargin ?? "0px");
                s.thresholds = thresholds(options?.threshold ?? 0);
            }
            get root() { return state(this).root; }
            get rootMargin() { return state(this).margins.map(([n,pct]) => n+(pct ? "%" : "px")).join(" "); }
            get thresholds() { return state(this).thresholds; }
            observe(target) { watch(this, target); }
            unobserve(target) { unwatch(this, target); }
            disconnect() { clear(state(this)); }
            takeRecords() {
                const s = state(this);
                pending.delete(s);
                return s.records.splice(0);
            }
        }
        function refresh() {
            dirty = false;
            for (const s of active) {
                for (const [node, last] of s.targets) {
                    const box = boxOf(node);
                    if (s.resize) resize(s,node,last,box);
                    else intersect(s,node,last,box);
                }
            }
        }
        function changed() {
            if (!total || dirty) return;
            dirty = true;
            Promise.resolve().then(() => { if (dirty) refresh(); });
        }
        // The renderer calls this once per completed surface. An unchanged
        // frame must not enqueue jobs, since jobs themselves invalidate paint.
        Object.defineProperty(document, Symbol.for("betterphoenix.layout"), { value(surface, w, h) {
            surface.width = w;
            surface.height = h;
            if (total) refresh();
        }});
        const constructors = { IntersectionObserver, IntersectionObserverEntry, ResizeObserver, ResizeObserverEntry };
        Object.assign(window, constructors);
        Object.assign(globalThis, constructors);
        return {
            changed,
            visibility(visible) { if (visible !== shown) { shown = visible; changed(); } },
            dispose() {
                closed = true;
                dirty = false;
                for (const s of active) clear(s);
                pending.clear();
            }
        };
    })();
)FOCUS"
