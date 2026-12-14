// SPDX-License-Identifier: Apache-2.0
R"JS(
    // Each worker owns its native storage. One database is one bounded write,
    // so an abort or a quota failure cannot publish a partial transaction.
    function databaseFactory() {
        const later = fn => Promise.resolve().then(fn);
        function emit(target, type, result) {
            target.readyState = "done";
            target.result = result;
            target["on" + type]?.call(target, { type, target, currentTarget: target });
        }
        function fail(target, error, type = "error") {
            target.error = error;
            emit(target, type);
        }
        function key(value) {
            if (typeof value === "string" || Number.isFinite(value)) return value;
            throw new TypeError("Expected a string or finite number key");
        }
        // Tag containers separately from data. User field names never act as tags.
        function pack(value, depth = 0) {
            if (depth > 40) throw new TypeError("Cyclic or deeply nested value");
            const child = v => pack(v, depth + 1);
            if (value === null || typeof value === "boolean" || typeof value === "string" || Number.isFinite(value)) return value;
            if (value === undefined) return ["undefined"];
            if (typeof value === "bigint") return ["bigint", String(value)];
            if (value instanceof Date) return ["date", value.toISOString()];
            if (value instanceof Set) return ["set", Array.from(value, child)];
            if (value instanceof Map) return ["map", Array.from(value, ([k,v]) => [child(k), child(v)])];
            if (Array.isArray(value)) return ["array", Array.from(value, child)];
            const binary = workerApi?.encoded(value);
            if (binary !== undefined) return value instanceof workerApi.File
                ? ["file",new Binary(binary),value.type,value.name,value.lastModified]
                : ["blob",new Binary(binary),value.type];
            if (typeof value === "object" && [null, Object.prototype].includes(Object.getPrototypeOf(value)))
                return ["object", Object.keys(value).map(k => [k, child(value[k])])];
            throw new TypeError("Unsupported database value");
        }
        function unpack(value) {
            if (!Array.isArray(value)) return value;
            const [kind, data] = value;
            switch (kind) {
                case "undefined": return undefined;
                case "bigint": return BigInt(data);
                case "date": return new Date(data);
                case "set": return new Set(data.map(unpack));
                case "blob": return new (localWorkers().Blob)([Uint8Array.fromBase64(data.text)],{type:value[2]});
                case "file": return new (localWorkers().File)([Uint8Array.fromBase64(data.text)],value[3],
                    {type:value[2],lastModified:value[4]});
                case "map": return new Map(data.map(([k,v]) => [unpack(k), unpack(v)]));
                case "array": return data.map(unpack);
                case "object": return Object.fromEntries(data.map(([k,v]) => [k, unpack(v)]));
                default: throw new Error("Unknown database record");
            }
        }
        // User objects are always tagged arrays in pack(). Only the codec
        // below can emit an untagged reference into the binary side data.
        class Binary {
            constructor(text) { this.text=text; }
        }
        function save(id, stores) {
            let bytes="";
            const index=stringify([...stores], (key,value) => {
                if (!(value instanceof Binary)) return value;
                const start=bytes.length;
                if (start+value.text.length>1024*1024) throw RangeError("Plugin storage limit reached");
                bytes+=value.text;
                return {start,end:bytes.length};
            });
            put(id,index,bytes);
        }
        function load(id, index) {
            if (index === undefined) return new Map();
            let bytes="";
            return new Map(parse(index,(key,value) => {
                if (!value || typeof value!=="object" || Array.isArray(value)) return value;
                const {start,end}=value;
                if (!Number.isInteger(start) || !Number.isInteger(end) ||
                    start<0 || end<start || end>1024*1024) throw Error("Invalid binary reference");
                while (bytes.length<end) {
                    const part=get("B"+Math.floor(bytes.length/65536)+":"+id);
                    if (!part || part.length<Math.min(65536,end-bytes.length))
                        throw Error("Missing binary data");
                    bytes+=part;
                }
                return new Binary(bytes.slice(start,end));
            }));
        }
        function transaction(db, id, name, mode) {
            if (mode !== "readonly" && mode !== "readwrite") throw new TypeError("Invalid transaction mode");
            const pending = [];
            let active = true;
            const tx = {
                db, mode, error: null,
                objectStore(store) {
                    if (store !== name) throw new Error("Store outside transaction");
                    return api;
                },
                abort() {
                    if (!active) throw new Error("Inactive transaction");
                    active = false;
                }
            };
            function request(write, prepare) {
                if (!active) throw new Error("Inactive transaction");
                try {
                    if (write && mode !== "readwrite") throw new Error("Read-only transaction");
                    const run = prepare();
                    const req = { readyState: "pending", transaction: tx, source: api };
                    pending.push({ req, run });
                    return req;
                } catch (error) { active = false; throw error; }
            }
            const ordered = rows => [...rows.keys()].sort((a,b) => typeof a !== typeof b
                ? (typeof a === "number" ? -1 : 1) : a < b ? -1 : a > b ? 1 : 0);
            const api = {
                name, transaction: tx,
                get(k) { return request(false, () => { key(k); return rows => unpack(rows.get(k)); }); },
                put(v, k) {
                    return request(true, () => {
                        key(k);
                        const snapshot = pack(v);
                        return rows => { rows.set(k, snapshot); return k; };
                    });
                },
                delete(k) { return request(true, () => { key(k); return rows => { rows.delete(k); }; }); },
                clear() { return request(true, () => rows => rows.clear()); },
                count() { return request(false, () => rows => rows.size); },
                getAllKeys() { return request(false, () => ordered); },
                getAll() { return request(false, () => rows => ordered(rows).map(k => unpack(rows.get(k)))); }
            };
            // Run transactions in submission order, including writes queued
            // synchronously by a read's success callback.
            later(() => {
                try {
                    const stores = load(id,get(id));
                    const rows = new Map(stores.get(name));
                    for (const {req,run} of pending) {
                        if (!active) break;
                        emit(req, "success", run(rows));
                    }
                    if (!active) throw new Error("Transaction aborted");
                    if (mode === "readwrite") {
                        stores.set(name, [...rows]);
                        save(id,stores);
                    }
                } catch (error) {
                    active = false;
                    for (const {req} of pending) if (req.readyState === "pending") fail(req, error);
                    fail(tx, error, "abort");
                    return;
                }
                active = false;
                emit(tx, "complete");
            });
            return tx;
        }
        return Object.freeze({
            open(name, version = 1) {
                name = String(name);
                const id = "I" + name;
                const req = { readyState: "pending" };
                later(() => {
                    try {
                        if (version !== 1) throw new Error("Only database version 1 is supported");
                        const saved = get(id);
                        const stores = load(id,saved);
                        let upgrading = saved === undefined, closed = false;
                        const db = {
                            name, version,
                            close() { closed = true; },
                            createObjectStore(store, options) {
                                if (!upgrading || stores.has(store) || options !== undefined || typeof store !== "string")
                                    throw new Error("Expected a new store with explicit keys");
                                stores.set(store, []);
                            },
                            transaction(store, mode = "readonly") {
                                if (closed || upgrading || !stores.has(store)) throw new Error("Unavailable database store");
                                return transaction(db, id, store, mode);
                            }
                        };
                        if (upgrading) {
                            emit(req, "upgradeneeded", db);
                            upgrading = false;
                            save(id,stores);
                        }
                        emit(req, "success", db);
                    } catch (error) { fail(req, error); }
                });
                return req;
            }
        });
    }
    globalThis.indexedDB = window.indexedDB = databaseFactory();
)JS"
