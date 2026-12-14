// SPDX-License-Identifier: Apache-2.0
// One weak entry per transitioning element. Time comes from the host's
// monotonic clock, so input frequency cannot advance the animation.
R"motion(
    const motion = new WeakMap();
    let frameTime = 0, moving = false, reduceMotion = false;
    const curves = {
        ease:[.25,.1,.25,1], "ease-in":[.42,0,1,1],
        "ease-out":[0,0,.58,1], "ease-in-out":[.42,0,.58,1]
    };
    function progress(t, curve) {
        if (!curve || t<=0 || t>=1) return t;
        const cubic = (u,a,b) => ((1-3*b+3*a)*u+3*b-6*a)*u*u+3*a*u;
        let lo=0, hi=1;
        for(let i=0; i<12; i++) {
            const mid=(lo+hi)/2;
            if(cubic(mid,curve[0],curve[2]) < t) lo=mid;
            else hi=mid;
        }
        return cubic((lo+hi)/2,curve[1],curve[3]);
    }
    function duration(text) {
        const m=/^(-?(?:\d+\.?\d*|\.\d+))(ms|s)$/.exec(text);
        if(!m) return null;
        return Math.min(10000,Math.max(-10000,Number(m[1])*(m[2]==="ms"?1:1000)));
    }
    function timing(style) {
        const list = key => style[key]?.split(/\s*,\s*/,16);
        const properties=list("transition-property"), times=list("transition-duration");
        const delays=list("transition-delay"), functions=list("transition-timing-function");
        const values=list("transition") ?? [""];
        const result=Object.create(null);
        for(let i=0; i<(properties??values).length; i++) {
            let property="all", time=null, delay=0, easing="ease";
            for(const token of values[i%values.length].split(/\s+/,6)) {
                if(!token) continue;
                const n=duration(token);
                if(n!==null) {
                    if(time===null) time=n;
                    else delay=n;
                } else if(token==="linear" || Object.hasOwn(curves,token)) easing=token;
                else property=token;
            }
            if(properties) property=properties[i%properties.length];
            if(times) time=duration(times[i%times.length]);
            if(delays) delay=duration(delays[i%delays.length])??0;
            if(functions) easing=functions[i%functions.length];
            if(easing!=="linear" && !Object.hasOwn(curves,easing)) continue;
            if(property==="background") property="background-color";
            for(const name of ["height","opacity","filter","transform","color","background-color","fill","stroke"]) {
                if(property===name || property==="all")
                    result[name]={time,delay,curve:curves[easing]};
            }
        }
        return result;
    }
    // Keep percentages separate until layout knows the final border box.
    // Measuring a flex or grid cell twice must not restart a transition.
    const identity=[0,0,0,0];
    function translation(value,fs) {
        if(!value || value==="none") return identity;
        const match=/^translate([XY]?)\(\s*([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|vw|vh|%)?)(?:\s*,\s*([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|vw|vh|%)?))?\s*\)$/i.exec(value);
        if(!match || match[1] && match[3]) return null;
        const shift=[0,0,0,0];
        const length=(v,axis)=>{
            if(v.endsWith("%")) shift[axis+1]=pixels(v,fs,100)/100;
            else shift[axis]=pixels(v,fs,0);
        };
        length(match[2],match[1].toUpperCase()==="Y"?2:0);
        if(match[3]) length(match[3],2);
        return shift;
    }
    function same(a,b) {
        return a===b || (Array.isArray(a) && Array.isArray(b) && a.every((v,i)=>v===b[i]));
    }
    const scalar=(a,b,t)=>a+(b-a)*t;
    const move=(a,b,t)=>a.map((v,i)=>scalar(v,b[i],t));
    // Packed ARGB endpoints. Interpolate premultiplied channels to avoid
    // dark edges when a solid fades into a transparent background.
    function mixArgb(a,b,t) {
        if(t===0 || t===1) return t===0?a:b;
        const left=(a>>>24)*(1-t),right=(b>>>24)*t,alpha=left+right;
        if(alpha<.5) return 0;
        const channel=n=>Math.round((((a>>>n)&255)*left+((b>>>n)&255)*right)/alpha);
        return Math.round(alpha)*0x1000000+channel(16)*65536+channel(8)*256+channel(0);
    }
    function phase(track) {
        const t=Math.max(0,Math.min(1,(frameTime-track.start)/track.time));
        return progress(t,track.curve);
    }
    function interpolate(state, key, target, mix=scalar) {
        const spec=state.spec[key];
        if(!(spec?.time>0) || target===null) {
            if(target===null) state[key]=undefined;
            else if(state[key]?.time || !same(state[key]?.to,target)) state[key]={to:target};
            return target;
        }
        let track=state[key];
        if(!track) {
            state[key]={to:target};
            return target;
        }
        if(!same(track.to,target)) {
            const t=track.time ? phase(track) : 1;
            const from=track.time ? mix(track.from,track.to,t) : track.to;
            // Use the elapsed fraction for reversals. Packed colors and
            // multi-axis coordinates do not have a scalar distance.
            const factor=track.time && same(target,track.origin) ? 1-(1-t)*track.factor : 1;
            if(same(from,target) || !factor) {
                state[key]={to:target};
                return target;
            }
            track=state[key]={from,to:target,origin:track.to,curve:spec.curve,factor,
                start:frameTime+spec.delay*(spec.delay<0 ? factor : 1),time:spec.time*factor};
        }
        if(!track.time) return target;
        if(frameTime>=track.start+track.time) {
            state[key]={to:target};
            return target;
        }
        moving=true;
        return mix(track.from,track.to,phase(track));
    }
    function surfaceColor(value,fg) {
        if(!value || value==="none") return 0;
        return /^currentcolor$/i.test(value) ? fg : color(value);
    }
    function applyMotion(item,parent) {
        const {node,style:s,fs}=item;
        if(s.transform) item.shift=translation(s.transform,fs);
        if(parent?.colorMoving && (!s.color || /^(?:inherit|unset|currentcolor)$/i.test(s.color))) item.colorMoving=true;
        const opacity=s.opacity?.endsWith("%") ? parseFloat(s.opacity)/100 : Number(s.opacity);
        item.opacity=Number.isFinite(opacity) ? Math.max(0,Math.min(1,opacity)) : 1;
        const light=/^brightness\((\d*\.?\d+)(%)?\)$/.exec(s.filter);
        item.brightness=light ? Math.min(8,Number(light[1])/(light[2]?100:1)) : 1;
        if(reduceMotion || (!s.transition && !s["transition-duration"])) {
            motion.delete(node);
            return;
        }
        const signature=[s.transition,s["transition-duration"],s["transition-property"],
            s["transition-timing-function"],s["transition-delay"]].join("|");
        let state=motion.get(node);
        if(!state) motion.set(node,state={});
        if(state.signature!==signature) {
            state.signature=signature;
            state.spec=timing(s);
        }
        const size=/^(?:\d*\.?\d+)(?:px|em|rem)?$/.test(s.height) ? pixels(s.height,fs,0) : null;
        const h=interpolate(state,"height",size);
        if(h!==null && h!==size) s.height=h+"px";
        item.opacity=interpolate(state,"opacity",item.opacity);
        item.brightness=interpolate(state,"filter",item.brightness);
        if(state.spec.transform || state.transform || item.shift)
            item.shift=interpolate(state,"transform",s.transform ? item.shift : identity,move);
        if(state.spec.color || state.color) {
            // An inherited foreground is already the parent's current
            // sample. Interpolating it again leaves descendants behind.
            const target=item.fg;
            if(item.colorMoving) state.color=undefined;
            else item.fg=interpolate(state,"color",target,mixArgb);
            item.colorMoving=item.colorMoving || item.fg!==target;
        }
        const background=s["background-color"];
        if(state.spec["background-color"] || state["background-color"]) {
            const ink=surfaceColor(background,item.fg) ?? null;
            if(item.colorMoving && /^currentcolor$/i.test(background)) state["background-color"]=undefined;
            else item.background=interpolate(state,"background-color",ink,mixArgb);
        }
        // Inherited paint follows its owner. Never write a child's sample
        // through the prototype shared by adjacent SVG paths.
        if(item.vector && item.vector===parent?.vector) state.fill=state.stroke=undefined;
        else if(item.vector) for(const key of ["fill","stroke"]) {
            if(!state.spec[key] && !state[key]) continue;
            const raw=Object.hasOwn(item.vector,key) && item.vector[key];
            const target=raw && raw!=="none" && !/^currentcolor$/i.test(raw) ? color(raw) ?? null : null;
            const ink=interpolate(state,key,target,mixArgb);
            if(ink!==null) item.vector[key]=ink;
        }
    }
)motion"
