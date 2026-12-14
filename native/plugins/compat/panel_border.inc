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
    function setBorder(target,name,raw) {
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
