// SPDX-License-Identifier: Apache-2.0
R"panel(    // Nested viewports keep only the element's own offsets between frames.
    // The ordered list of visible ports is rebuilt in paint order. The native
    // dialog still owns the outer scroll range and focus restoration.
    const viewports=new WeakMap();
    const ports=[], clippedControls=[];
    const notifyScroll=globalThis.document?.[Symbol.for("betterphoenix.scroll")];
    function measureViewport(item,contentH) {
        const {style:s}=item;
        if (!s.overflow && !s["overflow-x"] && !s["overflow-y"]) return;
        const [x,y=x]=String(s.overflow||"visible").trim().split(/\s+/,2);
        const ox=s["overflow-x"]||x,oy=s["overflow-y"]||y;
        const allows=v=>v==="auto" || v==="scroll" || v==="overlay";
        const wheel=allows(oy), horizontal=allows(ox);
        if ((!wheel && !horizontal) || !item.children.length) {
            item.crop=ox==="hidden" || ox==="clip" || oy==="hidden" || oy==="clip";
            return;
        }
        const [pt,pr,pb,pl]=item.insets;
        const [bt,br,bb,bl]=item.border?.sizes||[0,0,0,0];
        const width=Math.max(0,item.w-bl-br),page=Math.max(0,item.h-bt-bb);
        let right=pl,bottom=contentH+pt;
        for (const c of item.children) {
            right=Math.max(right,c.x+c.w);
            bottom=Math.max(bottom,c.y+c.h);
        }
        // Keep clip axes immovable, even when the opposite axis scrolls.
        const limitX=ox==="clip" ? 0 : Math.max(0,Math.ceil(right+pr-item.w));
        const limit=oy==="clip" ? 0 : Math.max(0,Math.ceil(bottom+pb-item.h));
        item.extent={page,width,limitX,limit,wheel:wheel || oy==="visible",
            horizontal:horizontal || ox==="visible"};
    }
    function useViewport(item) {
        if (!item.extent || item.node.nodeType!==1) return;
        let view=viewports.get(item.node);
        if (!view) viewports.set(item.node,view={left:0,top:0});
        Object.assign(view,item.extent);
        view.top=view.paintedY=Math.min(view.top,view.limit);
        view.left=view.paintedX=Math.min(view.left,view.limitX);
        item.viewport=view;
    }
    function drawScrollbars(view,x,y,style,ops) {
        if (style["scrollbar-width"]==="none") return;
        const w=view.width,h=view.page;
        const size=style["scrollbar-width"]==="thin" ? 3 : 4;
        const pair=sideLengths(style["scrollbar-color"] || "");
        const foreground=pair.length===2 ? color(pair[0]) : undefined;
        const background=pair.length===2 ? color(pair[1]) : undefined;
        const styled=foreground!=null && background!=null;
        const thumb=styled ? foreground : color("#ffffff57");
        if (view.wheel && view.limit && w>=size+2 && h>=12) {
            if (styled && background) ops.push([0,x+w-size-2,y,size,h,background,size/2]);
            const length=Math.max(12,h*h/(h+view.limit));
            ops.push([0,x+w-size-2,y+(h-length)*view.top/view.limit,size,length,thumb,size/2]);
        }
        if (view.horizontal && view.limitX && h>=size+2 && w>=12) {
            if (styled && background) ops.push([0,x,y+h-size-2,w,size,background,size/2]);
            const length=Math.max(12,w*w/(w+view.limitX));
            ops.push([0,x+(w-length)*view.left/view.limitX,y+h-size-2,length,size,thumb,size/2]);
        }
    }
    function scrollList(key,x,y) {
        const wheel=key==="WheelDown" || key==="WheelUp";
        const down=key==="WheelDown" || key==="PageDown";
        let child;
        for (let i=ports.length-1;i>=0;--i) {
            const {node,view,clip,contain}=ports[i];
            if (child ? !node.contains(child) : wheel ?
                x<clip.x || y<clip.y || x>=clip.x+clip.w || y>=clip.y+clip.h :
                !focused || !node.contains(focused)) continue;
            child=node;
            if (!view.wheel || !view.limit) continue;
            const step=wheel ? 54 : Math.max(24,view.page-24);
            const top=Math.max(0,Math.min(view.limit,view.top+(down ? step : -step)));
            if (top===view.top) {
                if (contain) return true;
                continue;
            }
            view.top=top;
            notifyScroll?.(node);
            return true;
        }
        return false;
    }
    function revealInLists(node) {
        if (!node || !ports.length) return;
        const hit=clippedControls.find(h=>h.node===node) || hits.find(h=>h.node===node);
        if (!hit) return;
        let {x,y,w,h}=hit.whole||hit;
        for (let i=ports.length-1;i>=0;--i) {
            const p=ports[i], v=p.view;
            if (p.node===node || !p.node.contains(node)) continue;
            const align=(start,length,page)=>start<0 ? start : Math.max(0,Math.min(start,start+length-page));
            const top=Math.min(v.limit,Math.max(0,v.paintedY+align(y-p.y,h,v.page)));
            const left=Math.min(v.limitX,Math.max(0,v.paintedX+align(x-p.x,w,v.width)));
            if (top!==v.top || left!==v.left) {
                v.top=top;
                v.left=left;
                notifyScroll?.(p.node);
            }
            x+=v.paintedX-left;
            y+=v.paintedY-top;
        }
    }
)panel"
