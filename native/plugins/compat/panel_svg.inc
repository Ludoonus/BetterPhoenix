// SPDX-License-Identifier: Apache-2.0
R"panel(    // Attributes provide local SVG presentation defaults, below the CSS
    // cascade. Resolve variables on the declaring element while letting
    // currentColor follow each descendant's own computed foreground.
    const vectorAttributes=[
        ["fill"],["fill-rule","fillRule"],["fill-opacity","fillOpacity"],
        ["stroke"],["stroke-width","strokeWidth"],["stroke-opacity","strokeOpacity"],
        ["stroke-linecap","strokeLinecap"],["stroke-linejoin","strokeLinejoin"]
    ];
    function inheritVector(item,ancestor) {
        const {style,props,tag}=item;
        const shape=tag==="SVG" || !!ancestor;
        if (!shape && style.fill==null && style.stroke==null && style["stroke-width"]==null &&
            style["fill-rule"]==null && style["fill-opacity"]==null && style["stroke-opacity"]==null &&
            style["stroke-linecap"]==null && style["stroke-linejoin"]==null) return;
        let vector=ancestor;
        for (const [name,jsx] of vectorAttributes) {
            const raw=style[name] ?? (shape ? props[name] ?? (jsx && props[jsx]) : undefined);
            if (raw==null || raw==="inherit" || raw==="unset") continue;
            const value=resolve(item.vars,String(raw));
            if (value==null || value.length>512) continue;
            if (vector===ancestor) vector=Object.create(ancestor??null);
            vector[name]=value.trim();
        }
        item.vector=vector ?? Object.create(null);
    }
    function vectorColor(value,fg,opacity) {
        if (value==="none") return 0;
        const ink=typeof value==="number" ? value : color(value) ?? fg;
        if (opacity==null) return ink;
        const amount=opacity.endsWith("%") ? Number(opacity.slice(0,-1))/100 : Number(opacity);
        if (!Number.isFinite(amount) || amount>=1) return ink;
        return amount<=0 ? 0 : (ink&0xffffff)+Math.round((ink>>>24)*amount)*16777216;
    }
    // Restrict masks to local monochrome paths in the same SVG. No external
    // references, nested masks or bitmap allocation for an icon.
    function maskPaths(value,children) {
        if (!value) return;
        const match=/^url\(#([\w-]+)\)$/.exec(value);
        if (!match) return;
        const mask=children.find(child=>child.tag==="MASK" && child.props.id===match[1]);
        if (!mask || !mask.children.length || mask.children.length>12) return;
        const layers=[];
        for (const {tag,props,vars} of mask.children) {
            if (tag!=="PATH" || !props.d || props.d.length>2048 || props.mask) return;
            const stroke=props.stroke && props.stroke!=="none";
            const ink=color(resolve(vars,stroke?props.stroke:props.fill));
            const width=stroke?Number(props.strokeWidth??1):0;
            if ((ink!==0xffffffff && ink!==0xff000000) || !Number.isFinite(width) || width<0 || width>128) return;
            layers.push([props.d,ink===0xffffffff?1:0,width]);
        }
        return layers;
    }
    // Map nested SVG viewports once. Each shape uses viewBox coordinates.
    // Native clipping, opacity groups and masks apply to both paint passes.
    function svg(item,bounds,ops,depth=0) {
        if (depth>8) return;
        const {props,children}=item;
        const vb=String(props.viewBox||"0 0 24 24").trim().split(/[\s,]+/).map(Number);
        if (vb.length!==4 || !vb.every(Number.isFinite) || vb[2]<1 || vb[3]<1) return;
        const zoom=Math.min(bounds[2]/vb[2],bounds[3]/vb[3]);
        if (!Number.isFinite(zoom) || zoom<=0) return;
        const w=vb[2]*zoom,h=vb[3]*zoom;
        const align=String(props.preserveAspectRatio||"");
        const x=bounds[0]+(bounds[2]-w)*(align.includes("xMin")?0:align.includes("xMax")?1:.5);
        const y=bounds[1]+(bounds[3]-h)*(align.includes("YMin")?0:align.includes("YMax")?1:.5);
        const drawShapes=(nodes,level)=>{
            if (level>8) return;
            for (const c of nodes) {
                if (c.hidden || c.opacity===0) continue;
                const p=c.props, cs=c.style, v=c.vector;
                const start=c.opacity<1 ? ops.length : -1;
                if (c.tag==="G") {
                    drawShapes(c.children,level+1);
                } else {
                    const size=(name,i=2,def=0)=>pixels(String(cs[name]??p[name]??""),c.fs,vb[i],def);
                    let shape;
                    if (c.tag==="PATH" && typeof p.d==="string") {
                        shape=p.d;
                    } else if (c.tag==="CIRCLE" || c.tag==="ELLIPSE") {
                        const circle=c.tag==="CIRCLE";
                        const rx=size(circle?"r":"rx"), ry=circle?rx:size("ry",3);
                        if (!(rx>0 && ry>0)) continue;
                        shape=[1,size("cx")-rx,size("cy",3)-ry,2*rx,2*ry];
                    } else if (c.tag==="LINE") {
                        shape=[2,size("x1"),size("y1",3),size("x2"),size("y2",3)];
                    } else if (c.tag==="RECT" || c.tag==="SVG") {
                        const sub=c.tag==="SVG";
                        const left=size("x"),top=size("y",3),sw=size("width",2,sub?vb[2]:0),sh=size("height",3,sub?vb[3]:0);
                        if (!(sw>0 && sh>0)) continue;
                        if (sub) svg(c,[x+(left-vb[0])*zoom,y+(top-vb[1])*zoom,sw*zoom,sh*zoom],ops,level+1);
                        else shape=[3,left,top,sw,sh,size("rx")||size("ry",3)];
                    } else if (c.tag==="POLYLINE" || c.tag==="POLYGON") {
                        const points=String(p.points??"");
                        if (!points || points.length>2048 || !/^[-+.,\s\deE]+$/.test(points)) continue;
                        shape="M"+points+(c.tag==="POLYGON"?"Z":"");
                    }
                    if (shape && v) {
                        const fill=c.tag==="LINE" ? 0 : vectorColor(v.fill,c.fg,v["fill-opacity"]);
                        const stroke=v.stroke ? vectorColor(v.stroke,c.fg,v["stroke-opacity"]) : 0;
                        const width=stroke ? pixels(v["stroke-width"]??"1",c.fs,vb[2],1) : 0;
                        const outlined=width>0 && width<=128 && stroke>>>24;
                        if (!outlined && !(fill>>>24)) continue;
                        const op=[2,x,y,w,h,fill,shape,...vb,maskPaths(p.mask,children),v["fill-rule"]==="evenodd"?1:0];
                        if (outlined) {
                            const cap=v["stroke-linecap"],join=v["stroke-linejoin"];
                            op.push(width,stroke,cap==="round"?1:cap==="square"?2:0,join==="round"?1:join==="bevel"?2:0);
                        }
                        ops.push(op);
                    }
                }
                if (start>=0) blend(ops,start,c.opacity);
            }
        };
        drawShapes(children,depth);
    }
)panel"
