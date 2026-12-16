// SPDX-License-Identifier: Apache-2.0
R"CANVAS(
    let getCanvas;
    const canvasSizes=new WeakMap();
    const intrinsic=(node,k)=>canvasSizes.get(node)?.[k] ?? node.props?.[k] ?? null;
    function changeSize(node,key,next) {
        if (!nodes.has(node) || node.tagName!=="CANVAS") throw TypeError("Expected a canvas");
        let size=canvasSizes.get(node);
        if (!size) canvasSizes.set(node,size=Object.create(null));
        const old=intrinsic(node,key);
        if (next===null) delete size[key];
        else size[key]=String(next);
        ++collectionVersion;
        if (mutations.active) mutations.attributes(node,key,old);
        getCanvas?.(false)?.resize(node);
    }
    function lengthOf(node,key,fallback) {
        const raw=intrinsic(node,key);
        return raw!=null && /^\s*\d+\s*$/.test(String(raw)) ? Number(raw)>>>0 : fallback;
    }
    class HTMLCanvasElement extends HTMLElement {
        [imageKey](name) { return intrinsic(this,name); }
        get width() { return lengthOf(this,"width",300); }
        get height() { return lengthOf(this,"height",150); }
        set width(value) { changeSize(this,"width",Number(value)>>>0); }
        set height(value) { changeSize(this,"height",Number(value)>>>0); }
        getContext(type,options) {
            return type==="2d" ? getCanvas(true).context(this,options) : null;
        }
        toDataURL(type,quality) { return getCanvas(true).url(this,type,quality); }
        toBlob(callback,type,quality) { getCanvas(true).blob(this,callback,type,quality); }
    }
)CANVAS"
