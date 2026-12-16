// SPDX-License-Identifier: Apache-2.0
// Both creation paths use the same element and the same local-only image
// decoder. A replacement source retires the old request before it can paint
// or fire events. No network or arbitrary file reads are performed.
R"PICTURE(
    const imageState = new WeakMap();
    let decodeLocal, imagesClosed = false;
    const imageKey = Symbol.for("betterphoenix.imageAttribute");
    function imageField(name) {
        return name==="src" || name==="srcset" || name==="width" || name==="height";
    }
    function imageAttribute(node, name, value) {
        if (!nodes.has(node) || node.tagName!=="IMG") throw TypeError("Expected a plugin image");
        let state = imageState.get(node);
        if (!state) imageState.set(node,state={ attrs:Object.create(null), w:0, h:0 });
        const old = state.attrs[name] ?? null;
        if (value===null) delete state.attrs[name];
        else state.attrs[name]=value;
        if (old!==value) ++collectionVersion;
        if (mutations.active) mutations.attributes(node,name,old);
        if (name!=="src") return;
        state.w=state.h=0;
        state.bitmap=undefined;
        state.request=undefined;
        state.loading=false;
        if (value===null || imagesClosed) return;
        state.loading=true;
        // Capture a blob URL while it is still registered. A plugin can
        // revoke it immediately after assigning the source.
        const read = /^(?:data:image\/|blob:null\/)/i.test(value) && decodeLocal?.(value);
        const request = state.request = Promise.resolve().then(() => {
            if (imagesClosed || state.request !== request) throw Error("Image source changed");
            if (!read) throw TypeError("Only local images can be decoded");
            const [w,h] = read();
            // A canvas can draw the same source many times per frame. Decode
            // lazily once, retaining only this image's current pixel buffer.
            let pixels;
            state.bitmap=()=>pixels ??= read(true);
            state.w=w;
            state.h=h;
        });
        function finish(type) {
            if (imagesClosed || state.request !== request) return;
            state.loading=false;
            try { node.dispatchEvent(new Event(type)); }
            catch (error) { console.error("Image event",error); }
        }
        request.then(()=>finish("load"),()=>finish("error"));
    }
    function dimension(node, name) {
        const value = node[imageKey](name);
        if (value!=null && /^\d+$/.test(String(value)))
            return Math.min(Number(value),0xffffffff);
        return name==="width" ? node.naturalWidth : node.naturalHeight;
    }
    class HTMLImageElement extends HTMLElement {
        [imageKey](name) { return imageState.get(this)?.attrs[name] ?? this.props?.[name] ?? null; }
        get src() { return this[imageKey]("src") ?? ""; }
        set src(value) { imageAttribute(this,"src",String(value)); }
        get srcset() { return this[imageKey]("srcset") ?? ""; }
        set srcset(value) { imageAttribute(this,"srcset",String(value)); }
        get currentSrc() { return this.src; }
        get complete() { return !imageState.get(this)?.loading; }
        get naturalWidth() { return imageState.get(this)?.w ?? 0; }
        get naturalHeight() { return imageState.get(this)?.h ?? 0; }
        get width() { return dimension(this,"width"); }
        set width(value) { imageAttribute(this,"width",String(Number(value)>>>0)); }
        get height() { return dimension(this,"height"); }
        set height(value) { imageAttribute(this,"height",String(Number(value)>>>0)); }
        decode() {
            return imageState.get(this)?.request ?? Promise.reject(TypeError("Set an image source first"));
        }
    }
    function Image(width,height) {
        if (!new.target) throw TypeError("Use new Image()");
        const image=document.createElement("img");
        if (width!==undefined) image.width=width;
        if (height!==undefined) image.height=height;
        return image;
    }
    Image.prototype=HTMLImageElement.prototype;
)PICTURE"
