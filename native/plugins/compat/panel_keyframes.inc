// SPDX-License-Identifier: Apache-2.0
// Author CSS is data. Parse a bounded set of visual keyframes into the same
// native paint fields as transitions. No timers or per-frame React updates.
R"KEYFRAMES(
    const animationStates = new WeakMap(), animations = new Map();
    const supportedTracks = new Set(["opacity","color","background-color","transform","filter"]);
    function frameOffsets(label) {
        const values = [];
        for (const token of label.toLowerCase().split(",")) {
            const word=token.trim();
            const n=word==="from" ? 0 : word==="to" ? 1 :
                /^(?:\d*\.?\d+)%$/.test(word) ? parseFloat(word)/100 : NaN;
            if (!(n>=0 && n<=1) || values.length>=32) return [];
            values.push(n);
        }
        return values;
    }
    function addFrame(def, offsets, body) {
        if (!offsets.length || (def.count+=offsets.length)>128) return;
        for (const field of body) {
            const colon=field.indexOf(":");
            if (colon<1) continue;
            let key=field.slice(0,colon).trim().toLowerCase().replace(/^-webkit-/,"");
            if (key==="background") key="background-color";
            if (!supportedTracks.has(key)) continue;
            const value=field.slice(colon+1).trim();
            if (!value || /!\s*important$/i.test(value) || value.length>512) continue;
            const stops=def.tracks[key]??=new Map();
            for (const offset of offsets) stops.set(offset,value);
        }
    }
    const animationFields=["name","duration","timing-function","delay","iteration-count","direction","fill-mode","play-state"];
    function timingWords(text) {
        let name, time, delay=0, curve=curves.ease, count=1, direction="normal", fill="none", play="running";
        for (const token of text.split(/\s+/)) {
            const length=duration(token);
            if (length!==null) {
                if (time===undefined) time=length;
                else delay=length;
            } else if (Object.hasOwn(curves,token) || token==="linear") curve=curves[token];
            else if (token==="infinite") count=Infinity;
            else if (/^(?:\d*\.?\d+)$/.test(token)) count=Number(token);
            else if (["normal","reverse","alternate","alternate-reverse"].includes(token)) direction=token;
            else if (["both","forwards","backwards"].includes(token)) fill=token;
            else if (token==="running" || token==="paused") play=token;
            else if (token && token!=="none") {
                if (name || !/^[-_a-z][-\w]*$/i.test(token)) return;
                name=token;
            }
        }
        return {name,time,delay,curve,count,direction,fill,play};
    }
    function animationSpecs(s) {
        const values = [s.animation,...animationFields.map(k=>s["animation-"+k])];
        const lists=values.map(x=>x ? x.split(/\s*,\s*/,8) : []);
        const specs=[];
        for (let i=0;i<Math.max(lists[1].length,lists[0].length);i++) {
            const at=n=>lists[n][i%lists[n].length];
            const options=timingWords(at(0)??"");
            if (!options) continue;
            if (at(1)) options.name=at(1);
            if (at(2)) options.time=duration(at(2));
            if (at(3)) options.curve=Object.hasOwn(curves,at(3)) ? curves[at(3)] : undefined;
            if (at(4)) options.delay=duration(at(4)) ?? 0;
            if (at(5)) options.count=at(5)==="infinite" ? Infinity : Number(at(5));
            if (at(6)) options.direction=at(6);
            if (at(7)) options.fill=at(7);
            if (at(8)) options.play=at(8);
            if (options.name && options.name!=="none" && options.time>0 && options.count>0)
                specs.push(options);
        }
        return specs;
    }
    function animationPhase(spec, elapsed) {
        const {count,time,delay,fill,direction}=spec;
        let n=(elapsed-delay)/time;
        if (n<0 && fill!=="backwards" && fill!=="both") return;
        if (n>=count && fill!=="forwards" && fill!=="both") return;
        n=Math.min(count,Math.max(0,n));
        const cycle=n===count ? Math.ceil(n)-1 : Math.floor(n);
        const reverse=direction.endsWith("reverse") !== (direction.startsWith("alternate") && cycle%2===1);
        return reverse ? 1-(n-cycle) : n-cycle;
    }
    function trackValue(item, key, text) {
        const value=text.includes("var(") ? resolve(item.vars,text) : text;
        if (!value) return;
        if (key==="opacity") {
            const n=value.endsWith("%") ? Number(value.slice(0,-1))/100 : Number(value);
            if (Number.isFinite(n)) return Math.max(0,Math.min(1,n));
        } else if (key==="transform") {
            const shift=translation(value,item.fs);
            if (shift && (!shift[4] || item.pointer==="none")) return shift;
        } else if (key==="filter") {
            const m=/^brightness\((\d*\.?\d+)(%)?\)$/.exec(value);
            if (m) return Math.min(8,Number(m[1])/(m[2]?100:1));
            if (value==="none") return 1;
        } else if (key==="color" || key==="background-color") {
            return surfaceColor(value,item.fg);
        }
    }
    function animateItem(item) {
        const {style:s,node}=item;
        if (reduceMotion || item.hidden || (!s.animation && !s["animation-name"])) {
            animationStates.delete(node);
            return;
        }
        const token=attachment?.(node);
        const signature=[s.animation,...animationFields.map(k=>s["animation-"+k])].join("|");
        let state=animationStates.get(node);
        if (!state || state.attachment!==token || state.signature!==signature || state.defs!==animationRevision) {
            const previous=state?.attachment===token ? state?.runs : undefined;
            const runs=[];
            for (const spec of animationSpecs(s)) {
                const def=animations.get(spec.name);
                if (!def || def.count>128 || !def.keys.length) continue;
                const old=previous?.[runs.length];
                const elapsed=old?.def===def ? (old.paused ?? frameTime)-old.start : 0;
                runs.push({def,spec,start:frameTime-elapsed,paused:spec.play==="paused" ? frameTime : null});
            }
            state={attachment:token,signature,runs,defs:animationRevision};
            animationStates.set(node,state);
        }
        for (const {spec,def,start,paused} of state.runs) {
            const elapsed=(paused??frameTime)-start;
            const phase=animationPhase(spec,elapsed);
            const running=paused===null && elapsed<spec.delay+spec.time*spec.count;
            for (const key of def.keys) {
                const field=key==="color"?"fg":key==="background-color"?"background":
                    key==="filter"?"brightness":key==="transform"?"shift":key;
                const base=item[field] ?? (key==="transform" ? identity : surfaceColor(s["background-color"],item.fg) ?? 0);
                let left=base,right=base,from=0,to=1,valid=false;
                for (const [at,value] of def.tracks[key]) {
                    const target=trackValue(item,key,value);
                    if (target==null) continue;
                    valid=true;
                    if (phase===undefined) break;
                    if (at<=phase) { left=target; from=at; }
                    else { right=target; to=at; break; }
                }
                if (!valid) continue;
                if (running) moving=true;
                if (phase===undefined) continue;
                const t=to===from ? 0 : progress((phase-from)/(to-from),spec.curve);
                const mix=key==="transform" ? move : key.endsWith("color") ? mixArgb : scalar;
                item[field]=mix(left,right,t);
                if (key==="color" && running) item.colorMoving=true;
            }
        }
    }
)KEYFRAMES"
