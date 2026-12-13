// SPDX-License-Identifier: Apache-2.0
R"JS(
    const blobData = new WeakMap();
    const objectURLs = new Map();
    const workers = new Map();
    class Blob {
        #type;
        constructor(parts = [], options = {}) {
            const type = String(options.type ?? "");
            this.#type = /[^\x20-\x7e]/.test(type) ? "" : type.toLowerCase();
            const chunks = [];
            let size = 0;
            for (const part of parts) {
                const data = blobData.get(part) ?? (ArrayBuffer.isView(part)
                    ? new Uint8Array(part.buffer, part.byteOffset, part.byteLength)
                    : part instanceof ArrayBuffer ? new Uint8Array(part) : new TextEncoder().encode(String(part)));
                if ((size += data.byteLength) > 4 * 1024 * 1024) throw RangeError("Blob exceeds 4 MiB");
                chunks.push(data);
            }
            const bytes = new Uint8Array(size);
            let offset = 0;
            for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.byteLength; }
            blobData.set(this, bytes);
        }
        get type() { return this.#type; }
        get size() { return blobData.get(this).length; }
        get [Symbol.toStringTag]() { return "Blob"; }
        async arrayBuffer() { return blobData.get(this).slice().buffer; }
        async bytes() { return blobData.get(this).slice(); }
        async text() { return new TextDecoder().decode(blobData.get(this)); }
        slice(start, end, type) { return new Blob([blobData.get(this).subarray(start, end)], { type }); }
    }
    function createObjectURL(blob) {
        if (!blobData.has(blob)) throw TypeError("Expected a Blob from this plugin");
        if (objectURLs.size >= 128) throw RangeError("Too many active object URLs");
        const url = "blob:null/" + crypto.randomUUID();
        objectURLs.set(url, blob);
        return url;
    }
    function revokeObjectURL(url) { objectURLs.delete(String(url)); }

    class Worker {
        #id;
        constructor(url, options = {}) {
            const blob = objectURLs.get(String(url));
            if (!blob) throw TypeError("Only this plugin's local Blob URLs can start workers");
            if (options.type && options.type !== "classic") throw TypeError("Module workers are unavailable");
            if (blob.type && !/^(?:text|application)\/(?:java|ecma)script(?:;|$)/i.test(blob.type))
                throw TypeError("Expected a JavaScript worker");
            const dispatch = events(this);
            this.#id = startWorker(blobData.get(blob).buffer, String(options.name ?? ""));
            workers.set(this.#id, dispatch);
        }
        postMessage(data, options) {
            if (workers.has(this.#id)) sendClone(value => postWorker(this.#id, value), data, options);
        }
        terminate() {
            if (workers.delete(this.#id)) stopWorker(this.#id);
        }
    }
    function receiveWorker(id, type, data) {
        const dispatch = workers.get(id);
        if (type === "close" || type === "error") workers.delete(id);
        if (dispatch && type !== "close") dispatch(type, data);
    }
    function disposeWorkers() {
        for (const id of workers.keys()) stopWorker(id);
        workers.clear();
        objectURLs.clear();
    }
)JS"
