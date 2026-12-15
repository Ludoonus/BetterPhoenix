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
    class File extends Blob {
        #name;
        #lastModified;
        constructor(parts, name, options = {}) {
            super(parts,options);
            this.#name = String(name).replaceAll("/",":");
            this.#lastModified = Math.trunc(Number(options.lastModified ?? Date.now()));
        }
        get name() { return this.#name; }
        get lastModified() { return this.#lastModified; }
        get webkitRelativePath() { return ""; }
        get [Symbol.toStringTag]() { return "File"; }
    }
    class FileList {
        constructor(files) {
            for (const [i,file] of files.entries()) Object.defineProperty(this,i,{value:file,enumerable:true});
            Object.defineProperty(this,"length",{value:files.length});
            Object.freeze(this);
        }
        item(index) { return this[index >>> 0] ?? null; }
        *[Symbol.iterator]() { for (let i=0;i<this.length;i++) yield this[i]; }
        get [Symbol.toStringTag]() { return "FileList"; }
    }
    function fileList(rows) {
        const types = new Map([
            ["json","application/json"], ["txt","text/plain"], ["css","text/css"], ["csv","text/csv"],
            ["png","image/png"], ["jpg","image/jpeg"], ["jpeg","image/jpeg"], ["gif","image/gif"],
            ["bmp","image/bmp"], ["webp","image/webp"], ["avif","image/avif"], ["svg","image/svg+xml"]
        ]);
        return new FileList(rows.map(([name,lastModified,data]) => new File([data],name,{
            type:types.get(name.slice(name.lastIndexOf(".")+1).toLowerCase()) ?? "", lastModified
        })));
    }
    function createObjectURL(blob) {
        if (!blobData.has(blob)) throw TypeError("Expected a Blob from this plugin");
        if (objectURLs.size >= 128) throw RangeError("Too many active object URLs");
        const url = "blob:null/" + crypto.randomUUID();
        objectURLs.set(url, blob);
        return url;
    }
    function revokeObjectURL(url) {
        const key=String(url);
        objectURLs.delete(key);
        pictures.delete(key);
    }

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
        pictures.clear();
    }
)JS"
