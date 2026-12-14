// SPDX-License-Identifier: Apache-2.0
// One-shot BetterDiscord observers only see this plugin's document.
// With no subscribers, tree edits cost one Set size check.
R"watch(
    const additions = new Set(), removals = new Set();
    function observe(set, item) {
        if (set.size>=256) throw RangeError("Too many pending DOM subscriptions");
        set.add(item);
        return () => { set.delete(item); };
    }
    function onAdded(selector, callback) {
        if (typeof callback!=="function") throw TypeError("Expected an addition callback");
        const existing = document.body.querySelector(selector);
        if (existing) return callback(existing);
        return observe(additions,{selector,callback});
    }
    function onRemoved(node, callback) {
        if (!nodes.has(node) || typeof callback!=="function") throw TypeError("Expected a node and removal callback");
        return observe(removals,{node,callback});
    }
    function notifyChange(set, parent, changed) {
        if (!set.size || !document.body.contains(parent)) return;
        for (const item of set) {
            if (item.pending) continue;
            const match = set===additions
                ? (changed.nodeType===1 && (changed.matches(item.selector) ? changed : changed.querySelector(item.selector)))
                : changed.contains(item.node);
            if (!match) continue;
            item.pending = true;
            Promise.resolve().then(() => {
                if (!set.delete(item)) return;
                if (set===additions) item.callback(match);
                else item.callback();
            });
        }
    }
    function animate(update, duration, options = {}) {
        const timing = options.timing ?? (progress => progress);
        const ms = Number(duration);
        if (typeof update!=="function" || typeof timing!=="function" || !Number.isFinite(ms))
            throw TypeError("Expected an update callback and a finite duration");
        const start = performance.now();
        let active = true;
        const advance = now => {
            const fraction = ms>0 ? Math.max(0,Math.min(1,(now-start)/ms)) : 1;
            update(timing(fraction));
            if (active && fraction<1) id=requestAnimationFrame(advance);
        };
        let id=requestAnimationFrame(advance);
        return () => {
            if (!active) return;
            active=false;
            cancelAnimationFrame(id);
        };
    }
)watch"
