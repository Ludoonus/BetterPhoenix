// SPDX-License-Identifier: Apache-2.0
// Explicit horizontal flex sizing and wrapping. Compute bases without
// recursive layout, then measure each child once at its assigned width.
R"flex(
    function flexDeclaration(result,value) {
        let grow="1", shrink="1", basis="auto";
        if (value==="none") grow=shrink="0";
        else if (value==="initial") grow="0";
        else if (value!=="auto") {
            const parts=value.split(/\s+/), unitless=/^(?:\d+(?:\.\d+)?|\.\d+)$/;
            if (unitless.test(parts[0])) {
                grow=parts.shift();
                if (unitless.test(parts[0])) shrink=parts.shift();
            }
            basis=parts.shift()??"0%";
            if (parts.length || (basis!=="auto" && basis!=="0" &&
                !/^(?:\d+(?:\.\d+)?|\.\d+)(?:px|%|em|rem|vw|vh)$/.test(basis))) return;
        }
        result["flex-grow"]=grow;
        result["flex-shrink"]=shrink;
        result["flex-basis"]=basis;
    }
    function orderItems({style,children}) {
        if (children.length<2 || !["flex","inline-flex","grid","inline-grid"].includes(style.display) ||
            !children.some(c=>c.style.order!=null)) return;
        const position=c=>{
            const v=c.style.order;
            if (c.style.position==="absolute" || v==null || !/^[+-]?\d+$/.test(v)) return 0;
            const n=Number(v);
            return Number.isSafeInteger(n) && n>=-32768 && n<=32767 ? n : 0;
        };
        // Stable sort keeps equal-ranked children in document order.
        children.sort((a,b)=>position(a)-position(b));
    }
    // Return null when normal alignment still applies. Automatic margins
    // consume only the remaining positive space after track/flex sizing.
    function autoOffset(first,last,free) {
        if (first==="auto") return Math.max(0,free)/(last==="auto" ? 2 : 1);
        return last==="auto" ? 0 : null;
    }
    function positioned(start,end,span,size,a,b,reverse=false) {
        if (start!=null && end!=null) {
            const offset=autoOffset(a,b,span-size-start-end);
            if (offset!=null) return start+offset;
        }
        return end!=null && (start==null || reverse) ? span-size-end : start??0;
    }
    function mainAxis(style,reverse) {
        const name=style["justify-content"];
        // Logical start and end stay fixed when the main axis reverses.
        return !reverse ? name : name==="start" ? "flex-end" : name==="end" ? "flex-start" : name;
    }
    function distributeSpace(align,free,count) {
        if (free<=0 || !count) return [0,0];
        switch (align) {
            case "end": case "flex-end": return [free,0];
            case "center": return [free/2,0];
            case "space-between": return [0,count>1 ? free/(count-1) : 0];
            case "space-around": return [free/(count*2),free/count];
            case "space-evenly": return [free/(count+1),free/(count+1)];
            default: return [0,0];
        }
    }
    function flexLine(line,free) {
        const adding=free>0;
        // Freeze children at their limits and redistribute the remainder.
        // Cap passes for adversarial chains of nearly identical constraints.
        for (let pass=0;pass<8 && Math.abs(free)>.001;pass++) {
            let weight=0;
            for (const c of line) {
                c.weight=adding ? (c.width<c.max ? c.grow : 0) :
                    (c.width>c.min ? c.shrink*c.base : 0);
                weight+=c.weight;
            }
            if (!weight) return;
            const share=free/(adding ? Math.max(1,weight) : weight);
            let constrained=false;
            for (const c of line) if (c.weight) {
                const target=c.width+c.weight*share;
                const next=Math.max(c.min,Math.min(c.max,target));
                constrained ||= next!==target;
                free-=next-c.width;
                c.width=next;
            }
            if (!constrained) return;
        }
    }
    function flexRows(item,flow,fixed,inside,height,pl,gap) {
        const s=item.style, wrap=s["flex-wrap"]==="wrap";
        const reversed=s["flex-direction"]==="row-reverse";
        const fromRight=reversed!==item.rtl;
        if (!flow.length || (!wrap && !item.flexIntrinsic && !flow.some(({style:c})=>
            c["flex-grow"]!=null || c["flex-shrink"]!=null || c["flex-basis"]!=null ||
            c["margin-left"]==="auto" || c["margin-right"]==="auto"))) return;
        const lines=[];
        let line=[],extent=0,used=0;
        const gy=pixels(s["row-gap"]??s.gap,item.fs,inside);
        const finish=()=>{
            flexLine(line,inside-extent);
            let wide=0,tall=0,auto=0;
            for (const entry of line) {
                const c=entry.item;
                layout(c,inside,height,undefined,entry.width);
                wide+=c.outerW;
                auto+=+(c.style["margin-left"]==="auto") + +(c.style["margin-right"]==="auto");
                tall=Math.max(tall,c.outerH);
            }
            wide+=gap*(line.length-1);
            const free=inside-wide;
            const share=auto ? Math.max(0,free)/auto : 0;
            const [left,extra]=distributeSpace(mainAxis(s,reversed),share ? 0 : free,line.length);
            let offset=left;
            for (const {item:c} of line) {
                if (share && c.style[fromRight ? "margin-right" : "margin-left"]==="auto") offset+=share;
                c.x+=pl+(fromRight ? inside-offset-c.outerW : offset);
                if (share && c.style[fromRight ? "margin-left" : "margin-right"]==="auto") offset+=share;
                offset+=c.outerW+gap+extra;
            }
            if (lines.length) used+=gy;
            lines.push({line,tall});
            used+=tall;
            line=[];
            extent=0;
        };
        const factor=(value,otherwise)=>{
            const n=Number(value);
            return n>=0 && Number.isFinite(n) ? Math.min(1000,n) : otherwise;
        };
        for (let i=0;i<flow.length;i++) {
            const c=flow[i],cs=c.style;
            const px=(name,fallback=0)=>pixels(cs[name],c.fs,inside,fallback);
            const margins=px("margin-left")+px("margin-right");
            const insets=px("padding-left")+px("padding-right")+(c.border?.x??0);
            const extra=cs["box-sizing"]==="content-box" ? insets : 0;
            const min=Math.max(0,px("min-width")+extra,insets);
            const max=Math.max(min,px("max-width",Infinity)+extra);
            const grow=factor(cs["flex-grow"],0),shrink=factor(cs["flex-shrink"],1);
            let basis=boxLength(cs["flex-basis"],c.fs,inside,extra,-1);
            if (basis<0) {
                // Keep nested flex labels at their measured widths instead of
                // splitting the total equally between long and short actions.
                c.flexIntrinsic=fixed[i]<0;
                const natural=fixed[i]>=0 ? fixed[i] : naturalWidth(c,inside,false);
                basis=Math.max(0,natural-margins);
            }
            const width=Math.max(min,Math.min(max,basis));
            if (wrap && line.length && extent+gap+width+margins>inside+.001) finish();
            if (line.length) extent+=gap;
            extent+=width+margins;
            line.push({item:c,min,max,grow,shrink,base:basis,width});
        }
        finish();
        return {used,place(top,available) {
            const free=Math.max(0,available-used);
            const align=s["align-content"]??"stretch";
            const [offset,extra]=distributeSpace(align,free,lines.length);
            const stretch=align==="stretch" || !wrap ? free/lines.length : 0;
            top+=wrap ? offset : 0;
            for (const {line,tall} of lines) {
                for (const {item:c} of line) {
                    c.y+=top;
                    alignRow(c,s,tall+stretch);
                }
                top+=tall+stretch+gy+extra;
            }
        }};
    }
    function alignRow(c,parent,height) {
        const self=c.style["align-self"];
        const align=!self || self==="auto" ? parent["align-items"] : self;
        const amount=height-c.outerH;
        const auto=autoOffset(c.style["margin-top"],c.style["margin-bottom"],amount);
        if (auto!=null) { c.y+=auto; return; }
        if (align==="center") c.y+=amount/2;
        if (align==="end" || align==="flex-end") c.y+=amount;
        if (align==="stretch") stretchCell(c,amount,height);
    }
)flex"
