// SPDX-License-Identifier: Apache-2.0
R"length(
// Preserve spaces inside a value such as calc(100% - 2rem) when
// expanding the sides of a shorthand. A comma never separates sides.
function sideLengths(text,background=false) {
    if (!background && !text.includes("(")) return text.split(/\s+/);
    const out=[];
    for (let i=0,start=0,depth=0;i<=text.length;i++) {
        if (text[i]==="(") depth++;
        else if (text[i]===")") depth--;
        if (depth<0 || depth>24) return [];
        const slash=background && !depth && text[i]==="/";
        if (i===text.length || slash || (!depth && /\s/.test(text[i]))) {
            if (i>start) out.push(text.slice(start,i));
            if (slash) out.push("/");
            start=i+1;
            if (out.length>(background ? 12 : 4) || i===text.length && depth) return [];
        }
    }
    return out;
}

function lengthUnit(n,unit,em,basis) {
    switch (unit) {
        case "%": return n*basis/100;
        case "em": return n*em;
        case "rem": return n*16;
        case "vw": return n*window.innerWidth/100;
        case "vh": return n*window.innerHeight/100;
        case "vmax": return n*Math.max(window.innerWidth,window.innerHeight)/100;
        case "vmin": return n*Math.min(window.innerWidth,window.innerHeight)/100;
        default: return n;
    }
}

// Resolve lengths after var() substitution. Each pair records a value and
// whether it has a length dimension. Only numbers can scale a length.
// Cache a small number of results with all four changing inputs.
const lengths=new Map();
function mathPixels(v,em,basis) {
    if (v.length>512) return;
    const {innerWidth:w,innerHeight:h}=window;
    const prior=lengths.get(v);
    if (prior && prior.em===em && prior.basis===basis && prior.w===w && prior.h===h) return prior.result;
    let i=0, remaining=64;
    const space=()=>{while(i<v.length && /\s/.test(v[i])) i++;};
    const atom=/([+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)(px|em|rem|vw|vh|vmax|vmin|%)?|(?:(calc|min|max|clamp)?\()/y;
    function component(depth) {
        if (depth>8 || --remaining<0) return;
        space();
        atom.lastIndex=i;
        const part=atom.exec(v);
        if (!part) return;
        i=atom.lastIndex;
        if (part[1]) {
            const number=Number(part[1]);
            if (Math.abs(number)>4096) return;
            return [lengthUnit(number,part[2],em,basis),!!part[2]];
        }
        const kind=part[3];
        if (!kind && !depth) return;
        const values=[];
        let unit;
        for (;;) {
            const arg=sum(depth+1);
            if (!arg || (values.length && arg[1]!==unit) || values.length===8) return;
            values.push(arg[0]);
            unit=arg[1];
            space();
            if (v[i]===")") { i++; break; }
            if (v[i++]!=="," || !kind || kind==="calc") return;
        }
        if (kind==="clamp") {
            if (values.length!==3) return;
            return [Math.max(values[0],Math.min(values[1],values[2])),unit];
        }
        return [kind==="min" ? Math.min(...values) : kind==="max" ? Math.max(...values) : values[0], unit];
    }
    function product(depth) {
        const left=component(depth);
        if (!left) return;
        for (;;) {
            const end=i;
            space();
            const op=v[i];
            if (op!=="*" && op!=="/") { i=end; return left; }
            i++;
            const right=component(depth);
            if (!right || right[1] && (left[1] || op==="/")) return;
            left[0]=op==="*" ? left[0]*right[0] : left[0]/right[0];
            if (!Number.isFinite(left[0])) return;
            left[1] ||= right[1];
        }
    }
    function sum(depth) {
        const left=product(depth);
        if (!left) return;
        for (;;) {
            const end=i;
            space();
            const op=v[i];
            if (op!=="+" && op!=="-") return left;
            if (end===i || !/\s/.test(v[++i])) return;
            const right=product(depth);
            if (!right || right[1]!==left[1]) return;
            left[0]+=op==="+" ? right[0] : -right[0];
            if (!Number.isFinite(left[0])) return;
        }
    }
    const value=component(0);
    const result=i===v.length && value?.[1] && Number.isFinite(value[0])
        ? Math.max(-4096,Math.min(4096,value[0])) : undefined;
    if (lengths.size>=96) lengths.delete(lengths.keys().next().value);
    lengths.set(v,{em,basis,w,h,result});
    return result;
}
)length"
