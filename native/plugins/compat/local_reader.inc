// SPDX-License-Identifier: Apache-2.0
R"FILE(
    // Use the engine's typed-array codec. The encoded size is bounded
    // before decoding so an invalid data URL cannot allocate a large blob.
    const dataURL = blob => "data:" + (blob.type || "application/octet-stream") +
        ";base64," + blobData.get(blob).toBase64();
    function inlineBlob(url) {
        if (!url.startsWith("data:")) return;
        const comma = url.indexOf(",");
        if (comma < 0 || comma > 192 || url.length-comma-1 > 5592408)
            throw RangeError("Data URL exceeds the local size limit");
        const match = /^data:([\w.+-]+\/[\w.+-]+)?;base64$/i.exec(url.slice(0,comma));
        if (!match) throw TypeError("Expected a base64 data URL");
        return new Blob([Uint8Array.fromBase64(url.slice(comma+1))],{type:match[1]||"text/plain"});
    }
    // The private cache is shared by this plugin's panels, menus and
    // notices. A displayed frame can keep at most eight 512 px bitmaps.
    // An object URL is usable only while its owning worker still holds it.
    const pictures = new Map();
    function panelImage(url, frame) {
        if (typeof url !== "string") return;
        const local = url.startsWith("blob:null/");
        if (local ? !objectURLs.has(url) :
            url.length > 524288 || !/^data:image\/(?:png|jpeg|gif|bmp|webp);base64,/i.test(url)) return;
        const cached = pictures.get(url);
        if (cached) {
            cached.frame = frame;
            return cached.image;
        }
        if (pictures.size >= 8) {
            for (const [key, value] of pictures) if (value.frame !== frame) {
                pictures.delete(key);
                break;
            }
            if (pictures.size >= 8) return;
        }
        let image;
        try {
            const blob = local ? objectURLs.get(url) : inlineBlob(url);
            image = decodeImage(blobData.get(blob).buffer, true);
        } catch { /* Retain failed decodes too, until the source changes. */ }
        pictures.set(url, { frame, image });
        return image;
    }

    class FileReader {
        #emit = events(this);
        #request = 0;
        #state = 0;
        #result = null;
        #error = null;
        get readyState() { return this.#state; }
        get result() { return this.#result; }
        get error() { return this.#error; }
        get [Symbol.toStringTag]() { return "FileReader"; }
        #read(blob,convert) {
            if (!blobData.has(blob)) throw TypeError("Expected a Blob");
            if (this.#state === 1) throw Error("A read is already in progress");
            const request = ++this.#request;
            this.#result = this.#error = null;
            this.#state = 1;
            Promise.resolve().then(() => {
                if (request !== this.#request) return;
                this.#emit("loadstart");
                if (request !== this.#request) return;
                try { this.#result = convert(blob); }
                catch (e) { this.#error = e; }
                this.#state = 2;
                try { this.#emit(this.#error ? "error" : "load",this.#error); }
                finally { if (request === this.#request) this.#emit("loadend"); }
            });
        }
        readAsDataURL(blob) { this.#read(blob,dataURL); }
        readAsArrayBuffer(blob) { this.#read(blob,b => blobData.get(b).slice().buffer); }
        readAsText(blob,encoding) { this.#read(blob,b => new TextDecoder(encoding).decode(blobData.get(b))); }
        abort() {
            this.#result = null;
            if (this.#state !== 1) return;
            const request = ++this.#request;
            this.#state = 2;
            this.#emit("abort");
            if (request === this.#request) this.#emit("loadend");
        }
    }
    for (const target of [FileReader,FileReader.prototype])
        for (const [name,value] of [["EMPTY",0],["LOADING",1],["DONE",2]])
            Object.defineProperty(target,name,{value,enumerable:true});

    class Image {
        #emit = events(this);
        #src = "";
        #pending;
        complete = true;
        naturalWidth = 0;
        naturalHeight = 0;
        constructor(width=0,height=0) { this.width=width; this.height=height; }
        get src() { return this.#src; }
        set src(value) {
            const url = this.#src = String(value);
            const local = objectURLs.get(url);
            this.complete=false;
            this.naturalWidth=this.naturalHeight=0;
            const pending = this.#pending = Promise.resolve().then(() => {
                if (pending !== this.#pending) throw Error("Image source changed");
                const image = local ?? inlineBlob(url);
                if (!image) throw TypeError("Only local images can be decoded");
                const [width,height] = decodeImage(blobData.get(image).buffer);
                this.naturalWidth=width;
                this.naturalHeight=height;
                if (!this.width) this.width=width;
                if (!this.height) this.height=height;
            });
            const finish = (event,error) => {
                if (pending !== this.#pending) return;
                this.complete=true;
                this.#emit(event,error);
            };
            pending.then(() => finish("load"),e => finish("error",e));
        }
        decode() { return this.#pending ?? Promise.reject(TypeError("Set an image source first")); }
    }
)FILE"
