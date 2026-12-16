// SPDX-License-Identifier: Apache-2.0
R"DOM(    // Coordinates are local to the native plugin surface, in CSS pixels.
    // Reading a rectangle never lays out the tree or calls the host again.
    const measured = new WeakMap();
    class DOMRect {
        constructor(x=0, y=0, width=0, height=0) {
            this.x=Number(x); this.y=Number(y);
            this.width=Number(width); this.height=Number(height);
        }
        static fromRect({x,y,width,height}={}) { return new DOMRect(x,y,width,height); }
        get left() { return Math.min(this.x,this.x+this.width); }
        get top() { return Math.min(this.y,this.y+this.height); }
        get right() { return Math.max(this.x,this.x+this.width); }
        get bottom() { return Math.max(this.y,this.y+this.height); }
        toJSON() {
            const {x,y,width,height,left,top,right,bottom}=this;
            return {x,y,width,height,left,top,right,bottom};
        }
    }
    globalThis.DOMRect=window.DOMRect=DOMRect;
    Object.defineProperty(document,Symbol.for("betterphoenix.box"),{value(node,surface,x,y,w,h,item,background,clip) {
        let box=measured.get(node);
        if (!box) measured.set(node,box={});
        box.surface=surface;
        box.revision=surface.revision;
        box.x=x; box.y=y; box.w=w; box.h=h;
        // Keep resolved declarations and scalars only. Retaining the item
        // would keep its descendant layout tree alive after this frame.
        box.insets=item?.insets;
        box.edges=item?.border?.sizes;
        box.clip=clip;
        box.style=item?.style;
        box.vars=item?.vars;
        box.fs=item?.fs;
        box.weight=item?.weight;
        box.fg=item?.fg;
        box.hidden=item?.hidden;
        box.background=background;
    }});
    function boxOf(node) {
        const box=measured.get(node);
        if (!box || box.revision!==box.surface.revision || !box.surface.root?.contains(node)) return;
        return box;
    }
    function rectOf(box) {
        return box ? new DOMRect(box.x+box.surface.dx,box.y+box.surface.dy,box.w,box.h) : new DOMRect();
    }
)DOM"
