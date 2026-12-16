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
        box.viewport=item?.viewport;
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
    // Positions belong to the measured element, never to a recycled row index.
    // DOM and native wheel input share this single offset and the next paint.
    let invalidatePanel;
    const scrollPending=new WeakSet();
    function scrollChanged(node) {
        if (!nodes.has(node) || scrollPending.has(node)) return;
        scrollPending.add(node);
        Promise.resolve().then(() => {
            scrollPending.delete(node);
            if (!boxOf(node)) return;
            node.dispatchEvent(new Event("scroll"));
            if (typeof node.props?.onScroll!=="function") return;
            const e={type:"scroll",target:node,currentTarget:node,bubbles:false};
            if (globalThis.VencordHost?.event) VencordHost.event(node,"onScroll",e);
            else if (document.commitEvent) document.commitEvent(node,"onScroll",e);
            else node.props.onScroll(e);
        });
    }
    Object.defineProperty(document,Symbol.for("betterphoenix.scroll"),{value:scrollChanged});
    function moveViewport(node,view,left,top) {
        const clamp=(value,limit)=>Number.isFinite(value) ? Math.max(0,Math.min(value,limit)) : 0;
        const x=clamp(left,view.limitX),y=clamp(top,view.limit);
        if (x===view.left && y===view.top) return;
        view.left=x;
        view.top=y;
        invalidatePanel?.();
        scrollChanged(node);
    }
    function scrollByAmount(node,x,y,relative) {
        const view=boxOf(node)?.viewport;
        if (!view) return;
        const options=x!=null && typeof x==="object";
        if (options) { y=x.top; x=x.left; }
        const value=(v,offset)=>v===undefined ? offset : +v+(relative ? offset : 0);
        moveViewport(node,view,value(x,view.left),value(y,view.top));
    }
    function bringIntoView(node,options) {
        const target=boxOf(node);
        if (!target) return;
        const block=options===false ? "end" : options?.block??"start";
        const inline=options?.inline??"nearest";
        function shift(start,size,page,mode) {
            if (mode==="center") return start+(size-page)/2;
            if (mode==="end") return start+size-page;
            if (mode!=="nearest") return start;
            const end=start+size-page;
            if (start*end<=0) return 0;
            return Math.abs(start)<Math.abs(end) ? start : end;
        }
        let x=target.x,y=target.y;
        for (let p=node.parentNode;p;p=p.parentNode) {
            const box=boxOf(p);
            const view=box?.viewport;
            if (!view) continue;
            const beforeX=view.paintedX,beforeY=view.paintedY;
            const dx=x-box.x-(box.edges?.[3]??0)+beforeX-view.left;
            const dy=y-box.y-(box.edges?.[0]??0)+beforeY-view.top;
            moveViewport(p,view,view.left+shift(dx,target.w,view.width,inline),
                view.top+shift(dy,target.h,view.page,block));
            x+=beforeX-view.left;
            y+=beforeY-view.top;
            if (options?.container==="nearest") break;
        }
    }
)DOM"
