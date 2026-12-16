// SPDX-License-Identifier: Apache-2.0
// Retain the scope of each shorthand until variables have an element to
// resolve against. Independent physical slots make Object.assign apply the
// same cascade and !important precedence as other properties.
R"panel(    const borderMark=Symbol("border");
    const edgeKeys=sides.map(side=>["width","style","color"].map(field=>Symbol(side+field)));
    function borderParts(raw,field,single) {
        if (!raw || raw.length>2048) return;
        const parts=[];
        let start=-1,level=0;
        for (let i=0;i<=raw.length;i++) {
            const c=raw[i];
            if (i===raw.length || (!level && /\s/.test(c))) {
                if (start>=0) {
                    parts.push(raw.slice(start,i));
                    if (parts.length>(field<0 ? 3 : single ? 1 : 4)) return;
                    start=-1;
                }
            } else {
                if (start<0) start=i;
                if (c==="(" && ++level>24) return;
                if (c===")" && --level<0) return;
            }
        }
        if (level || !parts.length) return;
        const values=[];
        for (const token of parts) {
            let v=token.toLowerCase(),part;
            if (["solid","none","hidden"].includes(v)) part=1;
            else if (["thin","medium","thick"].includes(v) ||
                     /^(?:0|(?:\d+\.?\d*|\.\d+)(?:px|rem|em))$/.test(v)) part=0;
            else {
                part=2;
                if (v!=="currentcolor") {
                    v=color(v);
                    if (v==null) return;
                }
            }
            if (field<0) {
                if (values[part]!=null) return;
                values[part]=v;
            } else if (field===part) values.push(v);
            else return;
        }
        if (field<0) return [values[0]??"medium",values[1]??"none",values[2]??"currentcolor"];
        const [t,r=t,b=t,l=r]=values;
        return single ? [t,t,t,t] : [t,r,b,l];
    }
    // Expand into independent cascade slots. Resolve variables after each
    // rule, inline style and !important declaration has found its element.
    const cornerNames=["top-left","top-right","bottom-right","bottom-left"].map(s=>"border-"+s+"-radius");
    const cornerKeys=cornerNames.map(key=>Symbol(key)), separateCorners=Symbol("separate corners");
    function setCorner(target,name,raw) {
        if (name==="border-radius") {
            target[name]=raw;
            target[separateCorners]=false;
            for (const key of cornerKeys) target[key]=undefined;
            return true;
        }
        const i=cornerNames.indexOf(name);
        if (i<0) return false;
        target[cornerKeys[i]]=raw;
        target[separateCorners]=true;
        return true;
    }
    function cornerRadii(s,fs,w,h) {
        const raw=s["border-radius"];
        if (!raw && !s[separateCorners]) return 0;
        const spec=raw||"0";
        // Keep the original scalar operation for ordinary circular corners.
        if (!s[separateCorners] && !/[\s%/]/.test(raw)) return Math.max(0,pixels(raw,fs,w));
        let slash=-1;
        if (spec.includes("/")) {
            let depth=0;
            for (let i=0;i<spec.length;i++) {
                if (spec[i]==="(") depth++;
                else if (spec[i]===")") depth--;
                else if (!depth && spec[i]==="/") {
                    if (slash>=0) return 0;
                    slash=i;
                }
            }
        }
        const sides=axis=>{
            const list=sideLengths(axis.trim());
            if (!list.length || list.length>4 || list.includes("")) return;
            const [a,b=a,c=a,d=b]=list;
            return [a,b,c,d];
        };
        const horizontal=sides(slash<0 ? spec : spec.slice(0,slash));
        const vertical=slash<0 ? horizontal : sides(spec.slice(slash+1));
        if (!horizontal || !vertical) return 0;
        const result=[];
        for (let i=0;i<4;i++) {
            let x=horizontal[i],y=vertical[i];
            const override=s[cornerKeys[i]];
            if (override) {
                const value=resolve(s,override);
                const pair=value && sideLengths(value.trim());
                if (!pair?.length || pair.length>2) { result.push(0,0); continue; }
                x=pair[0];
                y=pair[1]??x;
            }
            result.push(Math.max(0,pixels(x,fs,w)),Math.max(0,pixels(y,fs,h)));
        }
        return result;
    }
    function insetRadii(corners,t,r,b,l) {
        if (!corners) return 0;
        if (!Array.isArray(corners) && t===r && b===l && t===b) return Math.max(0,corners-t);
        const offsets=[l,t,r,t,r,b,l,b];
        return offsets.map((edge,i)=>Math.max(0,(Array.isArray(corners)?corners[i]:corners)-edge));
    }
    function setBorder(target,name,raw) {
        if (name.endsWith("-radius") && setCorner(target,name,raw)) return true;
        const m=/^border(?:-(top|right|bottom|left))?(?:-(width|style|color))?$/.exec(name);
        if (!m) return false;
        const side=sides.indexOf(m[1]);
        const field=["width","style","color"].indexOf(m[2]);
        const entry={raw,field,single:side>=0};
        if (!raw.includes("var(")) {
            entry.parts=borderParts(raw,field,entry.single);
            if (!entry.parts) return true;
        }
        target[borderMark]=true;
        for (let i=0;i<4;i++) if (side<0 || i===side)
            for (let f=0;f<3;f++) if (field<0 || f===field)
                target[edgeKeys[i][f]]=entry;
        return true;
    }
    function borders(item) {
        const s=item.style;
        if (!s[borderMark]) return;
        let cache;
        function read(i,f) {
            const d=s[edgeKeys[i][f]];
            if (!d) return;
            let parts=d.parts;
            if (!parts) {
                cache??=new Map();
                if (!cache.has(d)) cache.set(d,borderParts(resolve(s,d.raw),d.field,d.single));
                parts=cache.get(d);
            }
            return parts?.[d.field<0 ? f : i];
        }
        const sizes=[0,0,0,0],inks=[0,0,0,0];
        for (let i=0;i<4;i++) {
            if (read(i,1)!=="solid") continue;
            const w=read(i,0)??"medium",ink=read(i,2);
            sizes[i]=w==="thin" ? 1 : w==="medium" ? 3 : w==="thick" ? 5 : pixels(w,item.fs,0);
            inks[i]=ink==null || ink==="currentcolor" ? item.fg : ink;
        }
        if (sizes.some(w=>w>0)) return {sizes,inks,x:sizes[1]+sizes[3],y:sizes[0]+sizes[2]};
    }
)panel"
