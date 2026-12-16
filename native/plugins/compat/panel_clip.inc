// SPDX-License-Identifier: Apache-2.0
R"panel(    // Retain the laid-out box for DOM measurements. Only presentation,
    // focus and pointer targets use the intersection of visible ancestors.
    function visiblePart(clip,x,y,w,h) {
        const l=Math.max(x,clip.x), t=Math.max(y,clip.y);
        const r=Math.min(x+w,clip.x+clip.w), b=Math.min(y+h,clip.y+clip.h);
        return r>l && b>t ? {x:l,y:t,w:r-l,h:b-t} : null;
    }
    function drawChildren(item,x,y,ops,path,legend,dragId,dropParent,clip) {
        if (!item.children.length) return;
        const {style,viewport:view}=item;
        let mark=-1;
        const [top,right,bottom,left]=item.border?.sizes||[0,0,0,0];
        if (view || item.crop) {
            const w=item.w-left-right, h=item.h-top-bottom;
            if (!(w>0 && h>0)) return;
            const box=clip ? visiblePart(clip,x+left,y+top,w,h) : {x:x+left,y:y+top,w,h};
            if (!box) return;
            if (!clip || box.x!==clip.x || box.y!==clip.y || box.w!==clip.w || box.h!==clip.h) {
                mark=ops.length;
                ops.push([9,box.x,box.y,box.w,box.h]);
            }
            clip=box;
            if (view && !item.hidden && !item.inert && (view.limit || view.limitX)) {
                clip.scroll=true;
                const chain=style["overscroll-behavior-y"]||style["overscroll-behavior"];
                ports.push({node:item.node,view,clip,x:x+left,y:y+top,contain:chain==="contain" || chain==="none"});
            }
        }
        const dx=x-(view?.left??0),dy=y-(view?.top??0);
        for (const child of orderedChildren(item)) draw(child,dx,dy,ops,path,legend,dragId,dropParent,clip);
        if (view && !item.hidden) drawScrollbars(view,x+left,y+top,style,ops);
        if (mark>=0) {
            if (ops.length===mark+1) ops.pop();
            else ops.push([10]);
        }
    }
)panel"
