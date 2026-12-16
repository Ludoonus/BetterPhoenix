// SPDX-License-Identifier: Apache-2.0
// A color may contain spaces and nested commas. Only top-level commas
// separate shadows. Reject the entire declaration when any item is invalid.
R"panel(    function shadowParts(raw,text=false) {
        if (!raw || raw.length>2048) return;
        if (raw.toLowerCase()==="none") return [];
        const values=[];
        let depth=0,start=-1,metrics=[],done=false,inset=false,ink;
        for (let i=0;i<=raw.length;i++) {
            const c=raw[i];
            if (i<raw.length && (depth || (c!=="," && !/\s/.test(c)))) {
                if (start<0) start=i;
                if (c==="(" && ++depth>24) return;
                if (c===")" && --depth<0) return;
                continue;
            }
            if (start>=0) {
                const v=raw.slice(start,i).toLowerCase();
                start=-1;
                if (/^[+-]?(?:\d+|\d*\.\d+)(?:px|r?em|vw|vh|vmax|vmin)?$/.test(v)) {
                    if (done || metrics.length>=(text?3:4) || Math.abs(parseFloat(v))>4096 ||
                        (metrics.length===2 && parseFloat(v)<0) ||
                        (parseFloat(v)!==0 && !/[a-z]$/.test(v))) return;
                    metrics.push(v);
                } else {
                    if (metrics.length) done=true;
                    if (v==="inset") {
                        if (text || inset) return;
                        inset=true;
                    } else {
                        if (ink!==undefined) return;
                        ink=v==="currentcolor" ? null : color(v);
                        if (ink===undefined) return;
                    }
                }
            }
            if (i===raw.length || c===",") {
                if (depth || metrics.length<2 || values.length>=4) return;
                values.push({metrics,inset,ink});
                metrics=[]; done=inset=false; ink=undefined;
            }
        }
        return values;
    }
    // Resolve em at the element that declared the shadow. Descendants
    // inherit computed lengths, even if they use a different font size.
    function textShadows(raw,fs,parent) {
        if (!raw) return parent?.textShadows;
        const list=shadowParts(raw,true);
        if (!list) return parent?.textShadows;
        if (!list.length) return;
        const result=[];
        for (let i=list.length-1;i>=0;i--) {
            const {metrics,ink}=list[i];
            const [x,y,blur=0]=metrics.map(v=>pixels(v,fs,0));
            if (!(Math.abs(x)<=4096 && Math.abs(y)<=4096 && blur>=0 && blur<=32)) return;
            result.push([ink,x,y,blur]);
        }
        return result;
    }
    function shadeText(op,list) {
        const a=op[15]*Math.PI/180, c=Math.cos(a), s=Math.sin(a);
        const layers=[];
        for (const [ink,x,y,blur] of list) {
            const color=ink??op[5];
            if (color>>>24) layers.push([color,x*c-y*s,x*s+y*c,blur]);
        }
        if (layers.length) {
            // Keep the input rectangle unchanged. The combined operation
            // uses the normal clipped painter and fades once as a group.
            op[0]=12;
            op[16]=layers;
        }
    }
    function shadowBounds(op,x,y,right,bottom) {
        let l=x,t=y,r=right,b=bottom;
        for (const [,dx,dy,blur] of op[16]) {
            const pad=2*blur+2;
            l=Math.min(l,x+dx-pad); t=Math.min(t,y+dy-pad);
            r=Math.max(r,right+dx+pad); b=Math.max(b,bottom+dy+pad);
        }
        return [l,t,r,b];
    }
    // Emit back-to-front in two passes. An inner shadow is relative to
    // the padding edge, an outer one to the border. Neither creates a hit.
    function drawShadows(shadows,inset,item,rect,radius,ops) {
        let [x,y,w,h]=rect;
        if (inset && item.border) {
            const [t,r,b,l]=item.border.sizes;
            x+=l; y+=t; w-=l+r; h-=t+b;
            if (!(w>0 && h>0)) return;
            radius=Math.max(0,radius-Math.max(t,r,b,l));
        }
        for (let n=shadows.length-1;n>=0;n--) {
            const s=shadows[n];
            if (s.inset!==inset) continue;
            const ink=s.ink??item.fg;
            if (!(ink>>>24)) continue;
            const [dx,dy,blur=0,spread=0]=s.metrics.map(v=>pixels(v,item.fs,0));
            if (blur>128 || (!inset && (w+2*spread<=0 || h+2*spread<=0))) continue;
            ops.push([11,x,y,w,h,ink,radius,dx,dy,blur,spread,inset?1:0]);
        }
    }
)panel"
