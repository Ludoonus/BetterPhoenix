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
    function scrollbarParts(item,axis,matched) {
        if (!matched?.length) return;
        let parts;
        for (const rule of matched) {
            if (rule.axis && rule.axis!==axis) continue;
            const props=item.rtl && rule.props.rtl || rule.props;
            const part=(parts??=Object.create(null))[rule.bar]??={style:Object.create(item.vars)};
            Object.assign(part.style,props.normal);
            if (props.important) Object.assign(part.priority??=Object.create(null),props.important);
        }
        if (parts) for (const part of Object.values(parts)) {
            const s=Object.assign(part.style,part.priority);
            for (const k of Object.keys(s)) if (!k.startsWith("--")) s[k]=computedValue(s,k);
            part.hidden=s.display==="none" || s.visibility==="hidden";
            part.fg=surfaceColor(s.color,item.fg) || item.fg;
            part.fs=item.fs;
        }
        return parts;
    }
    function scrollbarBox(ops,part,rect,ink,round=0) {
        if (part?.hidden || rect[2]<=0 || rect[3]<=0) return;
        if (!part) {
            if (ink) ops.push([0,...rect,ink,round]);
            return;
        }
        const s=part.style;
        part.border=borders(part);
        if (s["background-clip"]==="content-box")
            part.insets=sides.map((side,i)=>pixels(s["padding-"+side],part.fs,rect[2])+(part.border?.sizes[i]??0));
        const bg=s["background-color"];
        const radius=s["border-radius"] || s[separateCorners] ?
            cornerRadii(s,part.fs,rect[2],rect[3]) : round;
        drawBox(part,rect,radius,bg ? surfaceColor(bg,part.fg) : ink,ops);
    }
    function drawScrollbars(view,x,y,item,ops,normalSize=4,normalInk="#ffffff57") {
        const width=item.style["scrollbar-width"];
        const vertical=view.wheel && view.limit && view.page>=12;
        const horizontal=view.horizontal && view.limitX && view.width>=12;
        if (width==="none" || (!vertical && !horizontal)) return;
        const pair=sideLengths(item.scrollbarColor || "");
        const foreground=pair.length===2 ? color(pair[0]) : undefined;
        const background=pair.length===2 ? color(pair[1]) : undefined;
        const styled=foreground!=null && background!=null;
        const thumb=styled ? foreground : color(normalInk);
        // Standard non-auto properties override the WebKit pseudo-elements.
        const match=item.scope ? item.scope.scrollbars : scrollbarRules;
        const matched=match && !styled && width!=="thin" ?
            match(item.node).filter(r=>r.test(item.node)) : null;
        const w=view.width,h=view.page;
        const vs=vertical && scrollbarParts(item,"vertical",matched);
        const hs=horizontal && scrollbarParts(item,"horizontal",matched);
        function thickness(parts,key,available) {
            if (parts?.bar?.hidden) return 0;
            const size=pixels(parts?.bar?.style[key],item.fs,available,width==="thin"?3:normalSize);
            return size>0 && available>=size+2 ? Math.min(32,size) : 0;
        }
        const vw=vertical ? thickness(vs,"width",w) : 0;
        const hh=horizontal ? thickness(hs,"height",h) : 0;
        const corner=vw && hh && (vs || hs);
        function paint(parts,alongY,size,span,limit,offset) {
            if (!size || span<=0) return;
            const rect=alongY ? [x+w-size-2,y,size,span] : [x,y+h-size-2,span,size];
            const length=Math.min(span,Math.max(12,span*span/(span+limit)));
            const pos=(span-length)*offset/limit;
            scrollbarBox(ops,parts?.bar,rect);
            scrollbarBox(ops,parts?.track,rect,styled ? background : 0,size/2);
            scrollbarBox(ops,parts?.["track-piece"],rect);
            const box=alongY ? [rect[0],y+pos,size,length] : [x+pos,rect[1],length,size];
            scrollbarBox(ops,parts?.thumb,box,thumb,size/2);
        }
        paint(vs,true,vw,h-(corner ? hh+2 : 0),view.limit,view.top);
        paint(hs,false,hh,w-(corner ? vw+2 : 0),view.limitX,view.left);
        if (corner) scrollbarBox(ops,vs?.corner??hs?.corner,[x+w-vw-2,y+h-hh-2,vw,hh]);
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
