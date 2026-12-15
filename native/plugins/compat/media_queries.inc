// SPDX-License-Identifier: Apache-2.0
// Shared by the stylesheet compiler and worker-local matchMedia. Compile
// once, then use the same document viewport, appearance and motion settings.
R"query(
    const mediaSize=1, mediaMotion=2, mediaScheme=4;
    function compileMediaQuery(source) {
        let needs=0;
        const never=()=>false;
        if (!source || source.length>512) return {needs,matches:never};
        function feature(part) {
            const body=/^\(\s*([^()]+?)\s*\)$/.exec(part)?.[1];
            if (!body) return null;
            const choice=/^([a-z-]+)(?:\s*:\s*([a-z-]+))?$/.exec(body);
            if (choice) {
                const [,name,value]=choice;
                if (name==="prefers-color-scheme" && (value==="light" || value==="dark")) {
                    needs|=mediaScheme;
                    return (w,h,light)=>light===(value==="light");
                }
                if (name==="prefers-reduced-motion" && (!value || value==="no-preference" || value==="reduce")) {
                    needs|=mediaMotion;
                    return (w,h,light,reduced)=>reduced===(value!=="no-preference");
                }
                if (name==="orientation" && (value==="portrait" || value==="landscape")) {
                    needs|=mediaSize;
                    return (w,h)=>(w>h)===(value==="landscape");
                }
                return null;
            }
            const size=/^(?:(min|max)-)?(width|height)\s*(:|<=|>=|=|<|>)\s*(\d+(?:\.\d+)?|\.\d+)(px|em|rem)?$/.exec(body);
            if (!size || (size[1] && size[3]!==":") || (!size[5] && Number(size[4])!==0)) return null;
            const length=Number(size[4])*(size[5]==="em" || size[5]==="rem" ? 16 : 1);
            if (!Number.isFinite(length)) return null;
            const axis=size[2], op=size[1]==="min" ? ">=" : size[1]==="max" ? "<=" : size[3];
            needs|=mediaSize;
            return (w,h)=>{
                const n=axis==="width" ? w : h;
                return op===">=" ? n>=length : op==="<=" ? n<=length :
                    op===">" ? n>length : op==="<" ? n<length : n===length;
            };
        }
        const variants=[];
        for (let branch of source.toLowerCase().split(",")) {
            branch=branch.trim();
            const negate=/^not\s+/.test(branch), only=/^only\s+/.test(branch);
            const parts=branch.replace(/^(?:not|only)\s+/,"").split(/\s+and\s+/);
            const typed=/^(all|print|screen)$/.test(parts[0]);
            if (only && !typed) continue;
            const screen=!typed || parts.shift()!=="print";
            const tests=parts.map(feature);
            // Unknown or malformed branches stay inactive even under "not".
            if (tests.some(test=>!test)) continue;
            variants.push((w,h,light,reduced)=>{
                let value=screen;
                if (value) for (const test of tests) if (!test(w,h,light,reduced)) { value=false; break; }
                return value!==negate;
            });
        }
        return {needs,matches(w,h,light,reduced) {
            for (const test of variants) if (test(w,h,light,reduced)) return true;
            return false;
        }};
    }
)query"
