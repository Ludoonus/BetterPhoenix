// SPDX-License-Identifier: Apache-2.0
R"CANVAS(((draw, localBitmap, changed) => {
    const surfaces=new WeakMap(), contexts=new WeakMap(), bitmaps=new WeakMap();
    const key=Symbol();
    function valid(width,height) {
        if (!Number.isInteger(width) || !Number.isInteger(height) || width<0 || height<0 ||
            width>4096 || height>4096 || width*height>4194304)
            throw RangeError("Canvas dimensions exceed the local pixel limit");
    }
    function size(w,h) {
        w=Math.trunc(w); h=Math.trunc(h);
        valid(w,h);
        if (!w || !h) throw RangeError("Image dimensions must be positive");
        return [w,h];
    }
    class ImageData {
        constructor(first,second,third) {
            let data,w,h;
            if (first instanceof Uint8ClampedArray) {
                data=first;
                [w,h]=size(second,third==null || typeof third==="object" ? first.length/(4*second) : third);
                if (w*h*4!==data.length) throw RangeError("Invalid RGBA buffer length");
            } else {
                if (ArrayBuffer.isView(first)) throw TypeError("Expected a Uint8ClampedArray");
                [w,h]=size(first,second);
                data=new Uint8ClampedArray(w*h*4);
            }
            Object.defineProperties(this,{width:{value:w},height:{value:h},data:{value:data},colorSpace:{value:"srgb"}});
        }
    }
    function identity() { return [1,0,0,1,0,0]; }
    function initial() {
        return {
            font:defaults,align:"start",baseline:"alphabetic",direction:"inherit",
            matrix:identity(),alpha:1,copy:false,fill:"#000000",stroke:"#000000",
            fillInk:0xff000000,strokeInk:0xff000000,smooth:true,lineWidth:1
        };
    }
    function resize(node) {
        const s=surfaces.get(node);
        if (!s) return;
        s.w=node.width;
        s.h=node.height;
        s.data=s.preview=undefined;
        s.style=initial();
        s.saved.length=0;
        if (node.isConnected) changed();
    }
    function access(node) {
        let s=surfaces.get(node);
        if (!s) {
            s={node,saved:[]};
            surfaces.set(node,s);
        }
        if (s.w!==node.width || s.h!==node.height) resize(node);
        valid(s.w,s.h);
        if (s.w && s.h && !s.data) s.data=new ArrayBuffer(s.w*s.h*4);
        return s;
    }
    function context(node) {
        const s=access(node);
        if (!s.ctx) {
            s.ctx=new CanvasRenderingContext2D(key);
            contexts.set(s.ctx,node);
        }
        return s.ctx;
    }
    function state(ctx) {
        const canvas=contexts.get(ctx);
        if (!canvas) throw TypeError("Invalid canvas context");
        return access(canvas);
    }
    function dirty(s) {
        s.preview=undefined;
        if (s.node.isConnected) changed();
    }
    function frame(node) {
        if (!surfaces.has(node)) return;
        const s=access(node);
        if (!s.data) return;
        return s.preview ??= Math.max(s.w,s.h)<=512 ? [s.w,s.h,s.w,s.h,s.data] :
            draw(4,s.w,s.h,s.data);
    }
    function snapshot(source) {
        if (surfaces.has(source) || source instanceof HTMLCanvasElement || source instanceof OffscreenCanvas) {
            const s=access(source);
            if (s.data) return [s.w,s.h,s.w,s.h,s.data];
        } else if (bitmaps.has(source)) {
            const image=bitmaps.get(source);
            if (image) return image;
        } else {
            const image=localBitmap(source);
            if (image) return image;
        }
        throw TypeError("Expected a loaded local image or canvas");
    }
    function encode(node) {
        const s=access(node);
        return s.data && new Uint8Array(draw(3,s.w,s.h,s.data));
    }
    function url(node) {
        const bytes=encode(node);
        return bytes ? "data:image/png;base64,"+bytes.toBase64() : "data:,";
    }
    function blob(node,callback) {
        if (typeof callback!=="function") throw TypeError("Expected a Blob callback");
        const bytes=encode(node);
        queueMicrotask(()=>callback(bytes ? new Blob([bytes],{type:"image/png"}) : null));
    }
    function dimensions(x,y,w,h,round=false) {
        const args=[x,y,w,h].map(round ? Math.trunc : Number);
        if (!args.every(Number.isFinite)) return;
        [x,y,w,h]=args;
        if (w<0) { x+=w; w=-w; }
        if (h<0) { y+=h; h=-h; }
        return [x,y,w,h];
    }
    function rect(ctx,op,x,y,w,h) {
        const s=state(ctx),r=dimensions(x,y,w,h);
        if (!s.data || !r || !r[2] || !r[3]) return;
        const p=s.style;
        draw(op,s.w,s.h,s.data,...p.matrix,p.alpha,+p.copy,op===7?p.strokeInk:p.fillInk,...r,p.lineWidth);
        dirty(s);
    }
    function color(ctx,prop,input) {
        if (typeof input!=="string") return;
        const ink=draw(input);
        if (ink===undefined) return;
        const p=state(ctx).style;
        p[prop]=input;
        p[prop+"Ink"]=ink;
    }
    function multiply([a,b,c,d,e,f],[u,v,w,x,y,z]) {
        return [a*u+c*v,b*u+d*v,a*w+c*x,b*w+d*x,a*y+c*z+e,b*y+d*z+f];
    }
)CANVAS"
R"CANVAS(
    function font(value) {
        if (typeof value!=="string" || value.length>512) return;
        const match=/^((?:(?:normal|bold|bolder|lighter|italic|oblique|[1-9]00)\s+)*)(\d+(?:\.\d+)?|\.\d+)(px|pt|em|rem)(?:\s*\/\s*(?:normal|[\d.]+(?:px|em|%)?))?\s+(.+)$/i.exec(value.trim());
        if (!match) return;
        const styles=match[1].toLowerCase();
        const size=Number(match[2])*({px:1,pt:4/3,em:16,rem:16})[match[3].toLowerCase()];
        if (!(size>0 && size<=1024)) return;
        let family=match[4].split(",")[0].trim().replace(/^(['"])(.+)\1$/,"$2");
        if (!family || family.length>128 || /[\r\n\0]/.test(family)) return;
        switch (family.toLowerCase()) {
            case "system-ui": case "sans-serif": family="Segoe UI"; break;
            case "serif": family="Times New Roman"; break;
            case "monospace": family="Consolas"; break;
        }
        const flags=(/\b(?:bold|bolder|[6-9]00)\b/.test(styles)?1:0) | (/\b(?:italic|oblique)\b/.test(styles)?2:0);
        return {name:value.trim(),family,size,flags};
    }
    const defaults=font("10px sans-serif");
    const baselines=["alphabetic","top","hanging","middle","ideographic","bottom"];
    function label(ctx,op,input,x,y,width) {
        const text=String(input).replace(/[\t\n\f\r]/g," ").replace(/\0/g,"\ufffd");
        if (text.length>2048) throw RangeError("Canvas labels are limited to 2048 characters");
        x=Number(x); y=Number(y);
        const limit=width===undefined ? 0 : Number(width);
        const s=state(ctx), p=s.style, {family,size,flags}=p.font;
        if (op!==9 && (!s.data || !Number.isFinite(x) || !Number.isFinite(y) ||
            (width!==undefined && !(limit>0 && Number.isFinite(limit))))) return;
        const rtl=p.direction==="rtl";
        const align=p.align==="center" ? .5 : +(p.align==="right" || p.align===(rtl?"start":"end"));
        const metrics=draw(op,s.w,s.h,s.data,...(op===9?identity():p.matrix),p.alpha,+p.copy,
            op===11?p.strokeInk:p.fillInk,x,y,limit,size,flags,align,baselines.indexOf(p.baseline),p.lineWidth,+rtl,family,text);
        if (op!==9) { dirty(s); return; }
        const [advance,actualBoundingBoxLeft,actualBoundingBoxRight,actualBoundingBoxAscent,
            actualBoundingBoxDescent,fontBoundingBoxAscent,fontBoundingBoxDescent]=metrics;
        return {width:advance,actualBoundingBoxLeft,actualBoundingBoxRight,actualBoundingBoxAscent,
            actualBoundingBoxDescent,fontBoundingBoxAscent,fontBoundingBoxDescent};
    }
    class CanvasRenderingContext2D {
        constructor(slot) { if (slot!==key) throw TypeError("Use getContext('2d')"); }
        get canvas() { return contexts.get(this); }
        get fillStyle() { return state(this).style.fill; }
        set fillStyle(value) { color(this,"fill",value); }
        get strokeStyle() { return state(this).style.stroke; }
        set strokeStyle(value) { color(this,"stroke",value); }
        get font() { return state(this).style.font.name; }
        set font(v) { const parsed=font(v); if (parsed) state(this).style.font=parsed; }
        get textBaseline() { return state(this).style.baseline; }
        set textBaseline(v) { if (baselines.includes(v)) state(this).style.baseline=v; }
        get textAlign() { return state(this).style.align; }
        set textAlign(v) { if (["left","right","center","start","end"].includes(v)) state(this).style.align=v; }
        get direction() { return state(this).style.direction; }
        set direction(v) { if (["ltr","rtl","inherit"].includes(v)) state(this).style.direction=v; }
        measureText(text) { return label(this,9,text,0,0); }
        fillText(text,x,y,maxWidth) { label(this,10,text,x,y,maxWidth); }
        strokeText(text,x,y,maxWidth) { label(this,11,text,x,y,maxWidth); }
        get lineWidth() { return state(this).style.lineWidth; }
        set lineWidth(v) { v=Number(v); if (v>0 && v<=4096) state(this).style.lineWidth=v; }
        get globalAlpha() { return state(this).style.alpha; }
        set globalAlpha(v) { v=Number(v); if (v>=0 && v<=1) state(this).style.alpha=v; }
        get globalCompositeOperation() { return state(this).style.copy ? "copy":"source-over"; }
        set globalCompositeOperation(v) {
            if (v==="copy" || v==="source-over") state(this).style.copy=v==="copy";
        }
        get imageSmoothingEnabled() { return state(this).style.smooth; }
        set imageSmoothingEnabled(v) { state(this).style.smooth=!!v; }
        save() {
            const s=state(this);
            if (s.saved.length>=128) throw RangeError("Canvas state stack is full");
            s.saved.push({...s.style});
        }
        restore() { const s=state(this); if (s.saved.length) s.style=s.saved.pop(); }
        reset() { resize(this.canvas); }
        getTransform() {
            const [a,b,c,d,e,f]=state(this).style.matrix;
            return {a,b,c,d,e,f};
        }
        resetTransform() { state(this).style.matrix=identity(); }
        setTransform(...values) {
            if (!values.length) return this.resetTransform();
            if (values.length===1) {
                const {a=1,b=0,c=0,d=1,e=0,f=0}=values[0];
                values=[a,b,c,d,e,f];
            }
            const m=values.map(Number);
            if (m.length===6 && m.every(Number.isFinite)) state(this).style.matrix=m;
        }
        transform(a,b,c,d,e,f) {
            const m=[a,b,c,d,e,f].map(Number);
            const p=state(this).style, next=multiply(p.matrix,m);
            if (next.every(Number.isFinite)) p.matrix=next;
        }
        translate(x,y) { this.transform(1,0,0,1,x,y); }
        rotate(angle) {
            const c=Math.cos(angle),s=Math.sin(angle);
            this.transform(c,s,-s,c,0,0);
        }
        scale(x,y) { this.transform(x,0,0,y,0,0); }
        fillRect(x,y,w,h) { rect(this,5,x,y,w,h); }
        clearRect(x,y,w,h) { rect(this,6,x,y,w,h); }
        strokeRect(x,y,w,h) { rect(this,7,x,y,w,h); }
        createImageData(w,h) {
            if (w instanceof ImageData) return new ImageData(w.width,w.height);
            return new ImageData(Math.abs(w),Math.abs(h));
        }
        getImageData(x,y,w,h) {
            const r=dimensions(x,y,w,h,true);
            if (!r) throw TypeError("Invalid readback area");
            [x,y,w,h]=r;
            const out=new ImageData(w,h);
            const s=state(this);
            if (s.data && x<s.w && y<s.h && x+w>0 && y+h>0)
                draw(1,s.w,s.h,s.data,x,y,w,h,out.data.buffer,0,0,0,w,h);
            return out;
        }
        putImageData(image,x,y,...area) {
            if (!(image instanceof ImageData)) throw TypeError("Expected ImageData");
            if (area.length && area.length<4) throw TypeError("Expected a complete dirty rectangle");
            const {width:w,height:h,data}=image;
            const r=area.length ? dimensions(...area.slice(0,4),true) : [0,0,w,h];
            const s=state(this);
            x=Math.trunc(x); y=Math.trunc(y);
            if (!s.data || !r || !(x<s.w && y<s.h && x+w>0 && y+h>0)) return;
            const l=Math.max(0,r[0]), t=Math.max(0,r[1]);
            const right=Math.min(w,r[0]+r[2]),bottom=Math.min(h,r[1]+r[3]);
            if (l>=right || t>=bottom) return;
            draw(2,s.w,s.h,s.data,x,y,w,h,data.buffer,data.byteOffset,l,t,right,bottom);
            dirty(s);
        }
        drawImage(source,...coords) {
            if (![2,4,8].includes(coords.length)) throw TypeError("Invalid drawImage arguments");
            const s=state(this);
            if (!s.data) return;
            const [w,h,,,data]=snapshot(source);
            const crop=coords.length===8 ? dimensions(...coords.slice(0,4)) : [0,0,w,h];
            const dest=coords.length===2 ? dimensions(...coords,w,h) : dimensions(...coords.slice(-4));
            if (!crop || !dest || !crop[2] || !crop[3] || !dest[2] || !dest[3]) return;
            for (let i=0;i<2;++i) {
                const end=Math.min(i?h:w,crop[i]+crop[i+2]);
                const first=Math.max(0,crop[i]);
                if (end<=first) return;
                const scale=dest[i+2]/crop[i+2];
                dest[i]+=(first-crop[i])*scale;
                dest[i+2]=(end-first)*scale;
                crop[i]=first;
                crop[i+2]=end-first;
            }
            const p=s.style;
            draw(8,s.w,s.h,s.data,...p.matrix,p.alpha,+p.copy,+p.smooth,...dest,...crop,w,h,
                data===s.data ? data.slice(0) : data);
            dirty(s);
        }
    }
)CANVAS"
R"CANVAS(    class OffscreenCanvas {
        #w; #h;
        constructor(w,h) {
            this.#w=Number(w)>>>0;
            this.#h=Number(h)>>>0;
            valid(this.#w,this.#h);
        }
        get width() { return this.#w; }
        get height() { return this.#h; }
        set width(value) { const w=Number(value)>>>0; valid(w,this.#h); this.#w=w; resize(this); }
        set height(value) { const h=Number(value)>>>0; valid(this.#w,h); this.#h=h; resize(this); }
        getContext(type,options) { return type==="2d" ? context(this,options) : null; }
        async convertToBlob() {
            const bytes=encode(this);
            if (!bytes) throw RangeError("Canvas has no pixels");
            return new Blob([bytes],{type:"image/png"});
        }
        transferToImageBitmap() {
            const result=new ImageBitmap(key,snapshot(this));
            resize(this);
            return result;
        }
    }
    class ImageBitmap {
        constructor(slot,pixels) {
            if (slot!==key) throw TypeError("Use createImageBitmap");
            bitmaps.set(this,pixels);
        }
        close() { bitmaps.set(this,null); }
        get width() { return bitmaps.get(this)?.[0] ?? 0; }
        get height() { return bitmaps.get(this)?.[1] ?? 0; }
    }
    async function createImageBitmap(source,...args) {
        const options=typeof args.at(-1)==="object" ? args.pop() : {};
        if (args.length && args.length!==4) throw TypeError("Invalid crop");
        let image;
        if (source instanceof ImageData) {
            const copy=new OffscreenCanvas(source.width,source.height);
            copy.getContext("2d").putImageData(source,0,0);
            image=copy.transferToImageBitmap();
        } else {
            const [w,h,,,buffer]=snapshot(source);
            image=new ImageBitmap(key,[w,h,w,h,surfaces.has(source)?buffer.slice(0):buffer]);
        }
        const {resizeWidth,resizeHeight}=options ?? {};
        if (!args.length && resizeWidth==null && resizeHeight==null) return image;
        const crop=args.length ? dimensions(...args,true) : [0,0,image.width,image.height];
        if (!crop || !crop[2] || !crop[3]) throw RangeError("Invalid crop");
        const [w,h]=size(resizeWidth ?? (resizeHeight==null ? crop[2] : Math.ceil(crop[2]*resizeHeight/crop[3])),
            resizeHeight ?? (resizeWidth==null ? crop[3] : Math.ceil(crop[3]*resizeWidth/crop[2])));
        const target=new OffscreenCanvas(w,h);
        target.getContext("2d").drawImage(image,...crop,0,0,w,h);
        return target.transferToImageBitmap();
    }
    return {context,resize,url,blob,frame,CanvasRenderingContext2D,ImageData,OffscreenCanvas,ImageBitmap,createImageBitmap};
}))CANVAS"
