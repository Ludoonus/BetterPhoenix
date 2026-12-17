// SPDX-License-Identifier: Apache-2.0
// Shared by plugin styles and native Quick CSS. Decoding stays with the
// worker's existing eight-image, 512 px cache. No file or HTTP resolver.
R"panel(    function backgroundSource(raw) {
        if (!raw || raw.length>524320 || !/^url\(/i.test(raw) || !raw.endsWith(")")) return;
        let url=raw.slice(4,-1).trim();
        if (url[0]==='"' || url[0]==="'") {
            if (url.at(-1)!==url[0]) return;
            url=url.slice(1,-1);
        }
        if (url.startsWith("blob:null/") || /^data:image\/(?:png|jpeg|gif|webp|bmp);base64,/i.test(url)) return url;
    }

    const initialBackground={
        "background-color":"transparent", "background-image":"none", "background-size":"auto",
        "background-position":"0 0", "background-repeat":"repeat"
    };
    const backgroundKeys=Object.keys(initialBackground);
    const backgroundCache=Symbol();
    function computedValue(style,key) {
        const value=style[key];
        if (!value || typeof value!=="object") return resolve(style,value);
        // Parsed rules are shared. Keep substitutions on this element only.
        if (value.offsets) return splitEdges(resolve(style,value.offsets),value.count)[value.i];
        const saved=style[backgroundCache];
        if (saved?.input===value) return saved.parts[key];
        const parts=backgroundParts(resolve(style,value.background)) ?? initialBackground;
        style[backgroundCache]={input:value,parts};
        return parts[key];
    }

    function backgroundParts(raw) {
        if (!raw) return;
        if (raw.length>16384)
            return backgroundSource(raw) ? {...initialBackground,"background-image":raw} : undefined;
        const words=sideLengths(raw,true);
        if (!words.length) return;
        const position=[],size=[],repeat=[];
        let slash=false, image, tint, last;
        const length=v=>/^(?:0|-?(?:\d+\.?\d*|\.\d+)(?:%|px|em|rem))$/.test(v) && Math.abs(parseFloat(v))<=4096;
        for (const token of words) {
            if (token==="/") {
                if (slash || last!==position) return;
                slash=true;
                last=size;
            } else if (token==="none" || /^(?:url|(?:linear|radial)-gradient)\(/i.test(token) && token.endsWith(")")) {
                if (image) return;
                image=token;
                last=null;
            } else if (/^(?:repeat(?:-x|-y)?|no-repeat)$/.test(token)) {
                if (repeat.length && (last!==repeat || repeat.length===2 || /-[xy]$/.test(token) || /-[xy]$/.test(repeat[0]))) return;
                repeat.push(token);
                last=repeat;
            } else if (slash && last===size && (/^(?:auto|cover|contain)$/.test(token) || length(token))) {
                if (token.startsWith("-") || size.length===2 ||
                    size.length && (size[0]==="cover" || size[0]==="contain" || token==="cover" || token==="contain")) return;
                size.push(token);
            } else if (!slash && (/^(?:left|right|top|bottom|center)$/.test(token) || length(token))) {
                if (position.length && last!==position) return;
                position.push(token);
                last=position;
            } else {
                if (tint || !/^currentcolor$/i.test(token) && color(token)==null) return;
                tint=token;
                last=null;
            }
        }
        const at=position.join(" ");
        if (slash && !size.length || at && !imagePosition(at,16,true)) return;
        return {"background-color":tint??"transparent","background-image":image??"none",
            "background-size":size.join(" ")||"auto","background-position":at||"0 0",
            "background-repeat":repeat.join(" ")||"repeat"};
    }

    // The positioning area is the padding box. A background never contributes
    // to the intrinsic size, hit area or keyboard order of the element.
    function backgroundTile(item,w,h,natural,clip) {
        const s=item.style, fs=item.fs;
        const edge=item.border?.sizes;
        // Position relative to the padding box even if the paint rectangle
        // starts at a clipped edge.
        const left=(edge?.[3]??0)-(clip?.[3]??0),top=(edge?.[0]??0)-(clip?.[0]??0);
        const width=w-left-(edge?.[1]??0)+(clip?.[1]??0),height=h-top-(edge?.[2]??0)+(clip?.[2]??0);
        if (!(width>0 && height>0)) return null;
        const size=s["background-size"]??"auto";
        let bw=width,bh=height;
        if (size==="cover" || size==="contain") {
            if (natural) {
                const scale=(size==="cover" ? Math.max : Math.min)(width/natural[0],height/natural[1]);
                bw=natural[0]*scale;
                bh=natural[1]*scale;
            }
        } else {
            const [sx,sy="auto"]=size.split(/\s+/);
            if (sx!=="auto") bw=pixels(sx,fs,width,width);
            if (sy!=="auto") bh=pixels(sy,fs,height,height);
            if (natural) {
                if (sx==="auto") bw=sy==="auto" ? natural[0] : bh*natural[0]/natural[1];
                if (sy==="auto") bh=sx==="auto" ? natural[1] : bw*natural[1]/natural[0];
            }
        }
        if (!(bw>0 && bh>0 && bw<=16384 && bh<=16384)) return null;
        const pos=imagePosition(s["background-position"],fs,true)??[0,0,0,0];
        const rx=left+(width-bw)*pos[0]+pos[1],ry=top+(height-bh)*pos[2]+pos[3];
        if (!natural && !rx && !ry && bw===w && bh===h) return;
        const repeat=s["background-repeat"]??"repeat";
        const [x,y=x]=repeat.split(/\s+/);
        const mode=repeat==="repeat-x" ? 1 : repeat==="repeat-y" ? 2 :
            (x==="repeat" ? 1 : 0) | (y==="repeat" ? 2 : 0);
        return [mode&1 ? rx%bw : rx,mode&2 ? ry%bh : ry,bw,bh,mode];
    }
    // Use the same box geometry for element and scrollbar backgrounds.
    // The border is painted over the fill unless the sheet clips it away.
    function drawBox(item,rect,radius,background,ops) {
        const s=item.style;
        const shadows=s["box-shadow"] && shadowParts(s["box-shadow"]);
        if (shadows?.length) drawShadows(shadows,false,item,rect,radius,ops);
        if (background || s["background-image"]) {
            const clip=s["background-clip"];
            const edges=clip==="padding-box" ? item.border?.sizes :
                clip==="content-box" ? item.insets : null;
            let area=rect, corners=radius;
            if (edges) {
                const [t,r,b,l]=edges;
                area=[rect[0]+l,rect[1]+t,rect[2]-l-r,rect[3]-t-b];
                corners=insetRadii(radius,t,r,b,l);
            }
            if (area[2]>0 && area[3]>0) {
                if (background) ops.push([0,...area,background,corners]);
                if (s["background-image"]) drawBackground(item,area,corners,ops,edges);
            }
        }
        if (shadows?.length) drawShadows(shadows,true,item,rect,radius,ops);
        if (item.border && item.border.inks.some(Boolean))
            ops.push([7,...rect,radius,...item.border.sizes,...item.border.inks]);
    }
    function drawBackground(item,rect,radius,ops,clip) {
        const value=item.style["background-image"];
        if (!value || value==="none") return;
        const gradient=value.length<=512 && /^(?:linear|radial)-gradient\(/i.test(value);
        let data;
        if (!gradient) {
            if (!localImage) return;
            const source=backgroundSource(value);
            if (!source || !(data=localImage(source,imageFrame??={}))) return;
        }
        const tile=backgroundTile(item,rect[2],rect[3],data,clip);
        if (tile===null) return;
        if (gradient) {
            if (tile || value[0]==="r" || value[0]==="R") ops.radials=(ops.radials || 0)+1;
            if (tile) ops.push([6,...rect,0,radius,value,tile]);
            else ops.push([6,...rect,0,radius,value]);
        } else ops.push([8,...rect,0,radius,item.imageFilter??1,0,data,undefined,tile]);
    }
)panel"
