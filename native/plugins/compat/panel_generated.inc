// SPDX-License-Identifier: Apache-2.0
R"panel(    // Generated content is a layout box, never a DOM child or an input
    // target. Parse a bounded sequence of strings and local label attributes.
    // An unsupported token invalidates the whole value, including any prefix.
    function generatedText(raw,node) {
        if (!raw || raw.length>512) return;
        let value="",i=0,parts=0;
        const space=()=>{ while (i<raw.length && /[\t\r\n\f ]/.test(raw[i])) i++; };
        space();
        while (i<raw.length) {
            if (++parts>16) return;
            const quote=raw[i++];
            if (quote==='"' || quote==="'") {
                while (i<raw.length && raw[i]!==quote) {
                    const c=raw[i++];
                    if (c==="\n" || c==="\r" || c==="\f") return;
                    if (c!=="\\") { value+=c; continue; }
                    if (i===raw.length) return;
                    const hex=/^[a-f0-9]{1,6}/i.exec(raw.slice(i,i+6));
                    if (!hex) {
                        if (raw[i]==="\r" && raw[i+1]==="\n") i++;
                        if (!/[\n\r\f]/.test(raw[i])) value+=raw[i];
                        i++;
                        continue;
                    }
                    i+=hex[0].length;
                    if (raw[i]==="\r" && raw[i+1]==="\n") i++;
                    if (i<raw.length && /[\t\r\n\f ]/.test(raw[i])) i++;
                    const n=parseInt(hex[0],16);
                    value+=String.fromCodePoint(n && n<=0x10ffff && !(n>=0xd800 && n<=0xdfff) ? n : 0xfffd);
                }
                if (raw[i++]!==quote) return;
            } else {
                const match=/^attr\(\s*(aria-label|title|data-[\w-]+)\s*\)/.exec(raw.slice(i-1,i+85));
                if (!match) return;
                i+=match[0].length-1;
                const key=match[1];
                const text=node.props?.[key] ?? node.getAttribute?.(key);
                if (typeof text==="string" || typeof text==="number") value+=String(text).slice(0,512);
            }
            if (value.length>512) return;
            space();
        }
        if (parts) return value;
    }
    const generatedNodes=new WeakMap();
    const replaced=new Set(["INPUT","SELECT","TEXTAREA","OPTION","CANVAS","IMG","SVG","VIDEO","AUDIO","BR","HR"]);
    function decoration(parent,side,rules,depth,budget) {
        if (!rules) return;
        const style=mergeDecoration(parent,rules,parent.rtl);
        if (!style.content) return;
        if (style.display==="none" || budget.decorations>=128 || depth>=48) return;
        const text=generatedText(style.content.startsWith("var(") ? resolve(style,style.content) : style.content,parent.node);
        if (text===undefined) return;
        // Stable identity keeps transitions and keyframes attached to the
        // originating element. The weak entry expires when that element does.
        let boxes=generatedNodes.get(parent.node);
        if (!boxes) generatedNodes.set(parent.node,boxes={});
        const node=boxes[side] ??= {nodeType:0,tagName:"SPAN",inert:true};
        node.textContent=text;
        budget.decorations++;
        return tree(node,parent,depth+1,budget,style);
    }
    function addDecoration(rules,props) {
        if (!rules) return [props];
        rules.push(props);
        return rules;
    }
    function mergeDecoration(parent,rules,rtl,replayed=false) {
        let priority,logical=false;
        const style=Object.create(parent.vars);
        for (const original of rules) {
            if (original.rtl) logical=true;
            const props=rtl && original.rtl || original;
            Object.assign(style,props.normal);
            if (props.important) Object.assign(priority??=Object.create(null),props.important);
        }
        if (priority) Object.assign(style,priority);
        if (logical && !replayed && (rtl ? style.direction==="ltr" : style.direction==="rtl"))
            return mergeDecoration(parent,rules,!rtl,true);
        return style;
    }
)panel"
