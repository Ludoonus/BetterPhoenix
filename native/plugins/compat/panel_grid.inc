// SPDX-License-Identifier: Apache-2.0
// Row-major CSS Grid for the shared native panel renderer. Unsupported
// line placement or track syntax falls back to the ordinary block layout.
R"grid(
    // The panel host sizes native controls as border boxes. An explicit
    // content-box adds insets only to authored dimensions. A grid track,
    // a flex allocation, an auto size and a stretch target already include them.
    function boxLength(value,fs,span,insets,fallback=0) {
        if (!insets) return pixels(value,fs,span,fallback);
        const size=pixels(value,fs,span,NaN);
        return Number.isFinite(size) ? Math.max(0,size)+insets : fallback;
    }
    function horizontalInset(item,span) {
        const {style:s,fs}=item;
        return s["box-sizing"]==="content-box" ? (item.border?.x??0)+
            pixels(s["padding-left"],fs,span)+pixels(s["padding-right"],fs,span) : 0;
    }
    function reservedWidth(item,span) {
        const {style:s,fs}=item;
        const extra=horizontalInset(item,span);
        const width=boxLength(s.width,fs,span,extra,-1);
        if (!extra || width<0) return width;
        return Math.max(extra,boxLength(s["min-width"],fs,span,extra),
            Math.min(width,boxLength(s["max-width"],fs,span,extra,Infinity)));
    }
    function gridTracks(value,width,fs,gap,count) {
        if (!value || value.length>512) return;
        const unit=/^(?:0|\d+(?:\.\d+)?(?:px|%|em|rem))$/;
        // A fixed repeat can appear anywhere among other tracks. Expand one
        // level only. Bound both the count and output before allocating.
        let invalid=false;
        value=value.replace(/(^|\s)repeat\(\s*(\d+)\s*,\s*((?:minmax\([^()]*\)|[^()])+)\)(?=\s|$)/g,
            (_,space,number,group)=>{
                const times=Number(number),unit=group.trim();
                if (!unit || times<1 || times>32 || unit.length*times>4096) {
                    invalid=true;
                    return "";
                }
                return space+Array(times).fill(unit).join(" ");
            });
        if (invalid || value.length>4096) return;
        const repeat=/^repeat\(\s*(auto-fill|auto-fit)\s*,\s*(.+)\)$/.exec(value);
        let n=1;
        if (repeat) {
            value=repeat[2].trim();
            const min=/^minmax\(\s*([^,]+),/.exec(value)?.[1].trim();
            if (!min || !unit.test(min)) return;
            const size=pixels(min,fs,width);
            if (!(size>0)) return;
            n=Math.max(1,Math.floor((width+gap)/(size+gap)));
            if (repeat[1]==="auto-fit") n=Math.min(n,Math.max(1,count));
            if (n>32) return;
        }
        const parts=value.replace(/minmax\([^()]*\)/g,s=>s.replace(/\s+/g,"")).trim().split(/\s+/);
        if (parts.length*n>32) return;
        const tracks=[];
        for (let i=0;i<n;i++) for (let part of parts) {
            const limit=/^minmax\(([^,]+),(\d+(?:\.\d+)?fr)\)$/.exec(part);
            let min=0;
            if (limit) {
                if (!unit.test(limit[1])) return;
                min=pixels(limit[1],fs,width);
                part=limit[2];
            }
            const fr=/^(\d+(?:\.\d+)?)fr$/.exec(part);
            if (fr && Number(fr[1])>=0.001 && Number(fr[1])<=1000) tracks.push({size:min,fr:Number(fr[1])});
            else if (unit.test(part)) tracks.push({size:pixels(part,fs,width)});
            else if (part==="auto" || part==="max-content" || part==="min-content")
                tracks.push({intrinsic:part,size:0});
            else return;
        }
        return tracks;
    }
    function naturalWidth(cell,width,shortest,depth=0) {
        const {node,style,fs,children}=cell;
        const px=name=>pixels(style[name],fs,width);
        const padding=px("padding-left")+px("padding-right")+(cell.border?.x??0);
        const margin=px("margin-left")+px("margin-right");
        if (style.width && !style.width.includes("%")) {
            const fixed=reservedWidth(cell,width);
            if (fixed>=0) return fixed+margin;
        }
        let content=0;
        const text=cell.run;
        if (text) {
            const run=shortest ? text.split(/\s+/).reduce((a,b)=>a.length>=b.length?a:b,"") : text;
            content=wrappedHeight && wrap(cell,run,width,true) || run.length*fs*.58;
        } else if (depth<6) {
            const row=(style.display==="flex" || style.display==="inline-flex") && !style["flex-direction"]?.startsWith("column");
            let count=0;
            for (const child of children) {
                if (child.style.position==="absolute") continue;
                if (row && count++) content+=pixels(style["column-gap"]??style.gap,fs,width);
                const size=naturalWidth(child,width,shortest,depth+1);
                content=row ? content+size : Math.max(content,size);
            }
        }
        return margin+Math.max(px("min-width")+(style["box-sizing"]==="content-box"?padding:0),padding+content);
    }
    // Stretch the measured box once. Re-running layout for every taller
    // neighbour would multiply work inside nested grids. The resulting box
    // is shared by native paint, accessibility and pointer hit testing.
    function stretchCell(c,rem,span) {
        const s=c.style;
        if (rem<=0 || (s.height && s.height!=="auto") || c.tag==="SVG" || c.tag==="IMG" ||
            s["margin-top"]==="auto" || s["margin-bottom"]==="auto") return;
        const extraInsets=s["box-sizing"]==="content-box" ? c.insets[0]+c.insets[2] : 0;
        const limit=boxLength(s["max-height"],c.fs,span,extraInsets,Infinity);
        const extra=Math.min(rem,limit-c.h);
        if (!(extra>0)) return;
        c.h+=extra;
        c.outerH+=extra;
        if (c.content) c.content[3]+=extra;
        const flex=s.display==="flex" || s.display==="inline-flex";
        const reversed=s["flex-direction"]==="column-reverse";
        const column=reversed || s["flex-direction"]==="column";
        for (const child of c.children) {
            if (child.style.position==="absolute") {
                if (child.style.bottom!=null && child.style.top==null) child.y+=extra;
                continue;
            }
            if (!flex) continue;
            const align=column ? mainAxis(s,reversed) : child.style["align-self"]??s["align-items"];
            if (align==="center") child.y+=extra/2;
            else if (reversed!==(align==="end" || align==="flex-end")) child.y+=extra;
        }
    }
    function gridLayout(item,flow,inside,height,pl,pt) {
        const {style:s,fs}=item;
        const gx=Math.max(0,pixels(s["column-gap"],fs,inside));
        const gy=Math.max(0,pixels(s["row-gap"],fs,inside));
        const tracks=gridTracks(s["grid-template-columns"],inside,fs,gx,flow.length);
        if (!tracks || s["grid-auto-flow"]==="column" || flow.some(c=>
            c.style["grid-column"] || c.style["grid-row"] || c.style["grid-area"])) return;
        const n=tracks.length;
        for (let i=0;i<flow.length;i++) {
            const t=tracks[i%n];
            if (t.intrinsic) t.size=Math.max(t.size,naturalWidth(flow[i],inside,t.intrinsic==="min-content"));
        }
        const available=Math.max(0,inside-gx*(n-1));
        let free=available,weight=0;
        for (const t of tracks) {
            if (t.fr) weight+=t.fr;
            else free-=t.size;
        }
        // Freeze tracks whose minimum is larger than their flexible share.
        for (const t of tracks.filter(t=>t.fr).sort((a,b)=>b.size/b.fr-a.size/a.fr)) {
            t.size=Math.max(t.size,free*t.fr/weight);
            free-=t.size;
            weight-=t.fr;
        }
        const total=tracks.reduce((sum,t)=>sum+t.size,0);
        if (total>available) for (const t of tracks) t.size*=available/total;
        let top=0;
        for (let i=0;i<flow.length;i+=n) {
            let left=pl,line=0;
            for (let j=0;j<n && i+j<flow.length;j++) {
                const c=flow[i+j], width=tracks[j].size;
                layout(c,width,height);
                const start=item.rtl ? pl+inside-(left-pl)-width : left;
                const align=autoOffset(c.style["margin-left"],c.style["margin-right"],width-c.outerW);
                c.x+=start+(align ?? (item.rtl ? width-c.outerW : 0));
                left+=width+gx;
                line=Math.max(line,c.outerH);
            }
            for (let j=0;j<n && i+j<flow.length;j++) {
                const c=flow[i+j],self=c.style["align-self"];
                const align=self && self!=="auto" ? self : s["align-items"];
                const rem=line-c.outerH;
                const auto=autoOffset(c.style["margin-top"],c.style["margin-bottom"],rem);
                if (auto!=null) { c.y+=pt+top+auto; continue; }
                if (!align || align==="normal" || align==="stretch") stretchCell(c,rem,height);
                c.y+=pt+top+(align==="center"?rem/2:align==="end" || align==="flex-end"?rem:0);
            }
            top+=line+gy;
        }
        return Math.max(0,top-gy);
    }
)grid"
