// SPDX-License-Identifier: Apache-2.0
// Mutation records belong to one plugin document. The host only queues a
// microtask when a subscription matches. No OS event hook or timer is needed.
R"observer(
    const mutations = (() => {
        const states = new WeakMap();
        const pending = new Set();
        let byNode = new WeakMap(), generation = 0, registrations = 0;
        let scheduled = false, lifecycle;
        const list = values => Object.freeze(Object.defineProperty(values, "item", {
            value(index) { return this[index] ?? null; }
        }));
        const empty = list([]);
        class MutationRecord {
            constructor(type, target, added, removed, previousSibling, nextSibling, attributeName, oldValue) {
                this.type = type;
                this.target = target;
                this.addedNodes = added;
                this.removedNodes = removed;
                this.previousSibling = previousSibling;
                this.nextSibling = nextSibling;
                this.attributeName = attributeName;
                this.attributeNamespace = null;
                this.oldValue = oldValue;
                Object.freeze(this);
            }
        }
        function options(raw) {
            if (raw == null) throw TypeError("Missing observation options");
            const {childList, subtree, attributeFilter, attributeOldValue, characterDataOldValue} = raw;
            const filter = attributeFilter !== undefined;
            if (filter && (attributeFilter == null || typeof attributeFilter === "string" ||
                typeof attributeFilter[Symbol.iterator] !== "function"))
                throw TypeError("Expected a list of attribute names");
            const attributes = raw.attributes === undefined
                ? filter || attributeOldValue !== undefined : !!raw.attributes;
            const characterData = raw.characterData === undefined
                ? characterDataOldValue !== undefined : !!raw.characterData;
            if (!(childList || attributes || characterData) ||
                (!attributes && (filter || attributeOldValue)) || (!characterData && characterDataOldValue))
                throw TypeError("Incompatible mutation options");
            return {childList:!!childList, subtree:!!subtree, attributes, characterData,
                attributeOldValue:!!attributeOldValue, characterDataOldValue:!!characterDataOldValue,
                filter:filter ? new Set(Array.from(attributeFilter, String)) : null};
        }
        function entries(node) {
            let at = byNode.get(node);
            if (!at) byNode.set(node, at = new Set());
            return at;
        }
        // A registration retains its bucket, never its target. Detached
        // elements can be collected without a matching disconnect call.
        function clearDetached(state, source) {
            for (const row of state.detached) {
                if (source && row.source !== source) continue;
                row.bucket.delete(row);
                state.detached.delete(row);
            }
        }
        function current(observer) {
            const state = states.get(observer);
            if (!state) throw TypeError("Invalid MutationObserver");
            if (state.generation !== generation) {
                state.generation = generation;
                state.queue.length = 0;
                state.owned.clear();
                state.detached.clear();
            }
            return state;
        }
        class MutationObserver {
            constructor(callback) {
                if (typeof callback !== "function") throw TypeError("Expected a mutation callback");
                states.set(this, {generation, callback, queue:[], owned:new Set(), detached:new Set()});
            }
            observe(target, init) {
                if (target !== document && !nodes.has(target)) throw TypeError("Expected a plugin document or node");
                const config = options(init);
                const state = current(this);
                const bucket = entries(target);
                for (const row of bucket) if (row.observer === this && !row.source) {
                    clearDetached(state, row);
                    row.config = config;
                    return;
                }
                if (state.owned.size >= 2048) throw RangeError("Too many observed nodes");
                const row = {observer:this, bucket, config};
                bucket.add(row);
                state.owned.add(row);
                registrations++;
            }
            disconnect() {
                const state = current(this);
                clearDetached(state);
                for (const row of state.owned) row.bucket.delete(row);
                registrations -= state.owned.size;
                state.owned.clear();
                state.queue.length = 0;
                pending.delete(this);
            }
            takeRecords() {
                return current(this).queue.splice(0);
            }
        }
        function report(error) {
            try { console.error("Mutation observer failed", error); } catch {}
        }
        function deliver(version) {
            if (version !== generation) return;
            scheduled = false;
            const observers = [...pending];
            pending.clear();
            for (const observer of observers) {
                if (version !== generation) break;
                const state = current(observer);
                clearDetached(state);
                if (!state.queue.length) continue;
                const records = state.queue.splice(0);
                try { state.callback.call(observer, records, observer); }
                catch (error) { report(error); }
            }
        }
        function schedule(observer) {
            pending.add(observer);
            if (scheduled) return;
            scheduled = true;
            const version = generation;
            Promise.resolve().then(() => deliver(version));
        }
        // A removed subtree still delivers changes up to the next observer
        // checkpoint. Reobserving the old root cancels its transient entries.
        function detached(observer, registration, node) {
            const state = current(observer);
            const bucket = entries(node);
            const source = registration.source ?? registration;
            for (const row of bucket) if (row.source === source) return;
            const row = {observer, bucket, config:source.config, source};
            bucket.add(row);
            state.detached.add(row);
            schedule(observer);
        }
        function record(type, target, previous = null, name = null, add, remove, left = null, right = null) {
            if (!registrations) return;
            let interested;
            for (let node = target, depth = 0; node && depth < 2048; depth++) {
                const bucket = byNode.get(node);
                if (bucket) for (const row of bucket) {
                    const {observer, config} = row;
                    if (node !== target && !config.subtree) continue;
                    if (remove && config.subtree) for (const child of remove) detached(observer, row, child);
                    if (!config[type] || (name !== null && config.filter && !config.filter.has(name))) continue;
                    interested ??= new Map();
                    const old = type === "attributes" ? config.attributeOldValue :
                        type === "characterData" && config.characterDataOldValue;
                    if (old || !interested.has(observer)) interested.set(observer, old ? previous : null);
                }
                node = node === document ? null : node === document.head || node === document.body
                    ? document : node.parentNode;
            }
            if (!interested) return;
            const added = add?.length ? list(add) : empty;
            const removed = remove?.length ? list(remove) : empty;
            for (const [observer, old] of interested) {
                const state = current(observer);
                if (state.queue.length >= 8192) throw RangeError("Too many pending mutation records");
                state.queue.push(new MutationRecord(type, target, added, removed, left, right, name, old));
                schedule(observer);
            }
        }
        Object.assign(window, {MutationObserver, MutationRecord});
        Object.assign(globalThis, {MutationObserver, MutationRecord});
        return {
            get active() { return registrations !== 0; },
            attributes(target, name, old) { record("attributes", target, old, name); },
            text(target, old) { record("characterData", target, old); },
            children(parent, added, removed, previous, next) {
                record("childList", parent, null, null, added, removed, previous, next);
            },
            attach(plugin) {
                if (!plugin || typeof plugin.observer !== "function" || lifecycle) return;
                lifecycle = new MutationObserver(records => {
                    for (const mutation of records) {
                        try { plugin.observer(mutation); } catch (error) { report(error); }
                    }
                });
                lifecycle.observe(document, {childList:true, subtree:true});
            },
            stop() { lifecycle?.disconnect(); lifecycle = undefined; },
            dispose() {
                for (const observer of pending) current(observer).queue.length = 0;
                pending.clear();
                lifecycle = undefined;
                byNode = new WeakMap();
                generation++;
                registrations = 0;
                scheduled = false;
            }
        };
    })();
)observer"
