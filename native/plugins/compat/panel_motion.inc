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
        return Math.min(60000,Math.max(-60000,Number(m[1])*(m[2]==="ms"?1:1000)));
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
    const identity=[0,0,0,0,0];
    function translation(value,fs) {
        if(!value || value==="none") return identity;
        const shift=[0,0,0,0,0];
        const rotate=/(?:^|\s+)rotate\(\s*([+-]?(?:\d+\.?\d*|\.\d+))(deg|turn|rad|grad)?\s*\)\s*$/i.exec(value);
        if(rotate) {
            const n=Number(rotate[1]);
            if(!Number.isFinite(n) || Math.abs(n)>36000 || (!rotate[2] && n)) return null;
            const unit=rotate[2]?.toLowerCase();
            shift[4]=n*(unit==="turn"?360:unit==="rad"?180/Math.PI:unit==="grad" ? .9 : 1);
            value=value.slice(0,rotate.index).trim();
            if(!value) return shift;
        }
        const match=/^translate([XY]?)\(\s*([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|vw|vh|%)?)(?:\s*,\s*([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|vw|vh|%)?))?\s*\)$/i.exec(value);
        if(!match || match[1] && match[3]) return null;
        const length=(v,axis)=>{
            if(v.endsWith("%")) shift[axis+1]=pixels(v,fs,100)/100;
            else shift[axis]=pixels(v,fs,0);
        };
        length(match[2],match[1].toUpperCase()==="Y"?2:0);
        if(match[3]) length(match[3],2);
        return shift;
    }
    function same(a,b) {
        return a===b || (Array.isArray(a) && Array.isArray(b) && a.length===b.length && a.every((v,i)=>v===b[i]));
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
    const attachment=globalThis.document?.[Symbol.for("betterphoenix.attachment")];
    // Resolve at the end of the JS turn. Event handlers can detach or
    // recycle a whole subtree, so never call them in the middle of paint.
    function finishTransition(node,state,key,track,replaced=false) {
        if (!track?.time || !state.attachment) return;
        const token=state.attachment;
        const elapsed=Math.max(0,frameTime-track.start);
        const cancelled=replaced && elapsed<track.time;
        const type=cancelled?"transitioncancel":"transitionend";
        const elapsedTime=(cancelled ? elapsed : track.time)/1000;
        Promise.resolve().then(()=>{
            if (!node.isConnected || token!==attachment(node)) return;
            node.dispatchEvent(new TransitionEvent(type,{propertyName:key,elapsedTime,bubbles:true}));
        }).catch(error=>console.error(type,String(error)));
    }
    function discardTransitions(node,state) {
        if (!state) return;
        for (const key of Object.keys(state.spec)) finishTransition(node,state,key,state[key],true);
    }
    function interpolate(node,state, key, target, mix=scalar) {
        const spec=state.spec[key];
        if(!(spec?.time>0) || target===null) {
            finishTransition(node,state,key,state[key],true);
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
            finishTransition(node,state,key,track,true);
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
        if(reduceMotion || frameTime>=track.start+track.time) {
            finishTransition(node,state,key,track);
            state[key]={to:target};
            return target;
        }
        moving=true;
        return mix(track.from,track.to,phase(track));
    }
    const imageFilters=new Map();
    function imageFilter(value) {
        if (!value || value==="none") return 1;
        if (value.length>512) return;
        const light=/^brightness\((\d*\.?\d+)(%)?\)$/.exec(value);
        if (light) return Math.min(8,Number(light[1])/(light[2]?100:1));
        if (!nativeFilter) return;
        if (imageFilters.has(value)) return imageFilters.get(value);
        const parsed=nativeFilter(value);
        if (imageFilters.size>=32) imageFilters.delete(imageFilters.keys().next().value);
        imageFilters.set(value,parsed);
        return parsed;
    }
    function mixFilters(left,right,t) {
        if (typeof left==="number" && typeof right==="number") return scalar(left,right,t);
        if (t<=0 || t>=1) return t<=0 ? left : right;
        const expand=v=>Array.isArray(v) ? v : v===1 ? [] : nativeFilter("brightness("+v+")");
        const a=expand(left),b=expand(right);
        if (!a || !b) return t<.5 ? left : right;
        // Pad a shorter compatible list with each function's no-op value.
        // Different function orders are discrete, not interchangeable.
        const out=[];
        for (let i=0;i<Math.max(a.length,b.length);i+=3) {
            if (a[i]!=null && b[i]!=null && a[i]!==b[i]) return t<.5 ? left : right;
            const neutral=a[i+2]??b[i+2];
            out.push(a[i]??b[i],scalar(a[i+1]??neutral,b[i+1]??neutral,t),neutral);
        }
        return out;
    }
    function surfaceColor(value,fg) {
        if(!value || value==="none") return 0;
        return /^currentcolor$/i.test(value) ? fg : color(value);
    }
    function applyMotion(item,parent) {
        const {node,style:s,fs}=item;
        if(s.transform) {
            const shift=translation(s.transform,fs);
            // Until input regions can rotate, keep interactive boxes and
            // their paint in the same unrotated coordinate system.
            item.shift=shift?.[4] && item.pointer!=="none" ? null : shift;
        }
        if(parent?.colorMoving && (!s.color || /^(?:inherit|unset|currentcolor)$/i.test(s.color))) item.colorMoving=true;
        const opacity=s.opacity?.endsWith("%") ? parseFloat(s.opacity)/100 : Number(s.opacity);
        item.opacity=Number.isFinite(opacity) ? Math.max(0,Math.min(1,opacity)) : 1;
        item.imageFilter=s.filter && (item.tag==="IMG" || item.tag==="CANVAS") ? imageFilter(s.filter)??1 : 1;
        if(!s.transition && !s["transition-duration"]) {
            discardTransitions(node,motion.get(node));
            motion.delete(node);
            return;
        }
        const signature=[s.transition,s["transition-duration"],s["transition-property"],
            s["transition-timing-function"],s["transition-delay"]].join("|");
        let state=motion.get(node);
        const token=attachment?.(node);
        if(!state || state.attachment!==token) motion.set(node,state={attachment:token});
        if(state.signature!==signature) {
            state.signature=signature;
            state.spec=timing(s);
        }
        const size=/^(?:\d*\.?\d+)(?:px|em|rem)?$/.test(s.height) ? pixels(s.height,fs,0) : null;
        const h=interpolate(node,state,"height",size);
        if(h!==null && h!==size) s.height=h+"px";
        item.opacity=interpolate(node,state,"opacity",item.opacity);
        item.imageFilter=interpolate(node,state,"filter",item.imageFilter,mixFilters);
        if(state.spec.transform || state.transform || item.shift)
            item.shift=interpolate(node,state,"transform",s.transform ? item.shift : identity,move);
        if(state.spec.color || state.color) {
            // An inherited foreground is already the parent's current
            // sample. Interpolating it again leaves descendants behind.
            const target=item.fg;
            if(item.colorMoving) state.color=undefined;
            else item.fg=interpolate(node,state,"color",target,mixArgb);
            item.colorMoving=item.colorMoving || item.fg!==target;
        }
        const background=s["background-color"];
        if(state.spec["background-color"] || state["background-color"]) {
            const ink=surfaceColor(background,item.fg) ?? null;
            if(item.colorMoving && /^currentcolor$/i.test(background)) state["background-color"]=undefined;
            else item.background=interpolate(node,state,"background-color",ink,mixArgb);
        }
        // Inherited paint follows its owner. Never write a child's sample
        // through the prototype shared by adjacent SVG paths.
        if(item.vector && item.vector===parent?.vector) state.fill=state.stroke=undefined;
        else if(item.vector) for(const key of ["fill","stroke"]) {
            if(!state.spec[key] && !state[key]) continue;
            const raw=Object.hasOwn(item.vector,key) && item.vector[key];
            const target=raw && raw!=="none" && !/^currentcolor$/i.test(raw) ? color(raw) ?? null : null;
            const ink=interpolate(node,state,key,target,mixArgb);
            if(ink!==null) item.vector[key]=ink;
        }
    }
    // Reuse measured geometry only on a clock tick with no script,
    // viewport, input or style changes. A normal layout replaces the
    // retained tree. Hit regions are always laid out from scratch.
    let passiveFrame;
    const shifted=(values,axis,span)=>values
        ? Math.max(-4096,Math.min(4096,values[axis]+values[axis+1]*span)) : 0;
    function retainPassive(root) {
        if (motion.has(root.node) || animationStates.has(root.node) || root.children.length>512) return;
        const tracks=[];
        for (const item of root.children) {
            if (item.children.length || item.image || item.cover || item.vector || !item.text || animationStates.has(item.node)) return;
            const state=motion.get(item.node);
            if (!state) continue;
            for (const key of Object.keys(state.spec))
                if (key!=="opacity" && key!=="transform" && state[key]?.time) return;
            tracks.push({item,state,x:item.x-shifted(item.shift,0,item.w),y:item.y-shifted(item.shift,2,item.h)});
        }
        if (tracks.length) passiveFrame={root,tracks,width:window.innerWidth,height:window.innerHeight};
    }
    function advancePassive() {
        if (!passiveFrame || passiveFrame.width!==window.innerWidth || passiveFrame.height!==window.innerHeight) return;
        for (const {item,state,x,y} of passiveFrame.tracks) {
            const node=item.node;
            if (state.opacity) item.opacity=interpolate(node,state,"opacity",state.opacity.to);
            if (state.transform) {
                item.shift=interpolate(node,state,"transform",state.transform.to,move);
                item.x=x+shifted(item.shift,0,item.w);
                item.y=y+shifted(item.shift,2,item.h);
            }
        }
        return passiveFrame.root;
    }
)motion"
