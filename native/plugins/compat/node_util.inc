// SPDX-License-Identifier: Apache-2.0
// Pure, worker-local helpers. No Node runtime or process access.
R"UTIL(
        let utilities;
        function utilityModule() {
            const asyncVersion=Symbol.for("nodejs.util.promisify.custom");
            const custom=Symbol.for("nodejs.util.inspect.custom");
            const callable=fn=>{
                if (typeof fn!=="function") throw TypeError("Expected a function");
                return fn;
            };
            function promisify(original) {
                const special=callable(original)[asyncVersion];
                const result=special!==undefined ? callable(special) : function(...args) {
                    return new Promise((resolve,reject)=>{
                        args.push((error,value)=>error ? reject(error) : resolve(value));
                        Reflect.apply(original,this,args);
                    });
                };
                Object.defineProperty(result,asyncVersion,{value:result,configurable:true});
                return result;
            }
            promisify.custom=asyncVersion;
            function callbackify(original) {
                callable(original);
                return function(...args) {
                    const callback=callable(args.pop());
                    Reflect.apply(original,this,args).then(
                        value=>callback.call(this,null,value),
                        reason=>callback.call(this,reason || Object.assign(new Error("Promise was rejected with a falsy value"),{
                            code:"ERR_FALSY_VALUE_REJECTION",reason
                        }))
                    );
                };
            }
            function inherits(child,parent) {
                callable(child);
                callable(parent);
                if (!parent.prototype || !child.prototype) throw TypeError("Expected constructors");
                Object.defineProperty(child,"super_",{value:parent,configurable:true,writable:true});
                Object.setPrototypeOf(child.prototype,parent.prototype);
            }

            const limit=16384;
            const clip=text=>text.length<=limit ? text : text.slice(0,limit-1)+"…";
            const bounded=(n,fallback,max)=>n===null ? max :
                Number.isInteger(n) ? Math.max(0,Math.min(n,max)) : fallback;
            // Resolve data descriptors only. Looking at an object must not
            // evaluate its accessors, including constructor or toStringTag.
            function data(value,key) {
                for (let at=value,i=0;at && i<24;at=Object.getPrototypeOf(at),++i) {
                    const desc=Object.getOwnPropertyDescriptor(at,key);
                    if (desc) return desc.value;
                }
            }
            function quoted(value) {
                if (value.includes("'") && !value.includes('"')) return JSON.stringify(value);
                return "'"+JSON.stringify(value).slice(1,-1).replace(/\\"/g,'"').replace(/'/g,"\\'")+"'";
            }
            function inspect(value,options,legacyDepth,legacyColors) {
                const settings=typeof options==="boolean" ?
                    {showHidden:options,depth:legacyDepth,colors:legacyColors} : options ?? {};
                const depth=bounded(settings.depth,2,12);
                const arrayLimit=bounded(settings.maxArrayLength,100,256);
                const textLimit=bounded(settings.maxStringLength,4096,8192);
                const width=bounded(settings.breakLength,80,limit);
                const paint=(value,start,end=39)=>settings.colors ?
                    "\x1b["+start+"m"+value+"\x1b["+end+"m" : value;
                const active=new Map();
                let references=0,remaining=512,budget=limit;
                const special=text=>paint(text,36);
                function visit(item,level) {
                    if (--remaining<0 || budget<=0 || level>12) return "…";
                    const kind=typeof item;
                    if (item===null) return paint("null",1,22);
                    if (kind==="undefined") return paint("undefined",90);
                    if (kind==="string") {
                        const end=Math.min(item.length,textLimit,budget);
                        budget-=end;
                        const left=item.length-end;
                        return paint(quoted(item.slice(0,end)),32)+(left ?
                            "... "+left+" more character"+(left===1?"":"s") : "");
                    }
                    if (kind==="symbol") return paint(clip(String(item)),32);
                    if (kind==="function") {
                        const name=data(item,"name");
                        return special("[Function"+(typeof name==="string" && name ? ": "+clip(name) : " (anonymous)")+"]");
                    }
                    if (kind!=="object") return paint(Object.is(item,-0)?"-0":String(item)+(kind==="bigint"?"n":""),33);
                    const seen=active.get(item);
                    if (seen) return special("[Circular *"+(seen.id ||= ++references)+"]");
                    const marker={};
                    active.set(item,marker);
                    try {
                        const hook=settings.customInspect===false ? null : data(item,custom);
                        if (typeof hook==="function" && hook!==inspect) {
                            const next=hook.call(item,depth-level,{ ...settings,depth },inspect);
                            if (next!==item) return typeof next==="string" ? clip(next) : visit(next,level+1);
                        }
                        const array=Array.isArray(item);
                        const proto=Object.getPrototypeOf(item);
                        const ctor=proto && data(proto,"constructor");
                        const name=typeof ctor==="function" && data(ctor,"name");
                        const tag=typeof name==="string" && name ? name.slice(0,128) : "Object";
                        if (tag==="Date") {
                            const time=Date.prototype.getTime.call(item);
                            return paint(Number.isNaN(time)?"Invalid Date":new Date(time).toISOString(),35);
                        }
                        if (tag==="RegExp") {
                            const read=key=>Object.getOwnPropertyDescriptor(RegExp.prototype,key)?.get?.call(item);
                            const flags=["hasIndices","global","ignoreCase","multiline","dotAll","unicode","unicodeSets","sticky"];
                            return paint("/"+read("source")+"/"+flags.map((k,i)=>read(k)?"dgimsuvy"[i]:"").join(""),31);
                        }
                        if (tag.endsWith("Error")) {
                            const message=data(item,"message"),stack=data(item,"stack");
                            if (typeof message==="string") return clip(typeof stack==="string" && stack.startsWith(tag) ?
                                stack : tag+(message?": "+message:""));
                        }
                        if (level>depth) return special("["+(array?"Array":tag)+"]");
                        let prefix=array || tag==="Object" ? "" : tag+" ";
                        if (!proto) prefix="[Object: null prototype] ";
                        const parts=[];
                        const member=(desc)=>{
                            if ("value" in desc) return visit(desc.value,level+1);
                            return special(desc.get ? desc.set ? "[Getter/Setter]" : "[Getter]" : "[Setter]");
                        };
                        if (array) {
                            const length=Object.getOwnPropertyDescriptor(item,"length").value;
                            let i=0;
                            while (i<length && i<arrayLimit && remaining>0 && budget>0) {
                                const desc=Object.getOwnPropertyDescriptor(item,i);
                                if (desc) { parts.push(member(desc)); ++i; continue; }
                                const first=i++;
                                while (i<length && i<arrayLimit && !Object.hasOwn(item,i)) ++i;
                                parts.push(paint("<"+(i-first)+" empty item"+(i-first===1?"":"s")+">",90));
                            }
                            if (i<length) parts.push("... "+(length-i)+" more item"+(length-i===1?"":"s"));
                            if (settings.showHidden) parts.push("[length]: "+paint(String(length),33));
                        } else if (tag==="Map" || tag==="Set") {
                            const map=tag==="Map", proto=map?Map.prototype:Set.prototype;
                            const size=Object.getOwnPropertyDescriptor(proto,"size").get.call(item);
                            prefix=tag+"("+size+") ";
                            for (const entry of proto.entries.call(item)) {
                                if (parts.length>=arrayLimit || remaining<=0 || budget<=0) { parts.push("…"); break; }
                                parts.push((map ? visit(entry[0],level+1)+" => " : "")+visit(entry[1],level+1));
                            }
                            if (settings.sorted) parts.sort();
                        } else {
                            const keys=Reflect.ownKeys(item);
                            if (settings.sorted && keys.length<=512)
                                keys.sort((a,b)=>String(a).localeCompare(String(b)));
                            let examined=0;
                            for (const key of keys) {
                                if (++examined>512 || parts.length>=256 || remaining<=0 || budget<=0) {
                                    parts.push("…"); break;
                                }
                                const desc=Object.getOwnPropertyDescriptor(item,key);
                                if (!desc || !(desc.enumerable || settings.showHidden)) continue;
                                const text=String(key).slice(0,256);
                                const label=typeof key==="symbol" || !desc.enumerable ? "["+text+"]" :
                                    /^[a-zA-Z_$][a-zA-Z0-9_$]*$/.test(text) ? text : paint(quoted(text),32);
                                budget-=label.length;
                                parts.push(label+": "+member(desc));
                            }
                        }
                        const open=array ? "[" : "{",close=array ? "]" : "}";
                        if (marker.id) prefix=special("<ref *"+marker.id+">")+" "+prefix;
                        if (!parts.length) return prefix+open+close;
                        const line=prefix+open+" "+parts.join(", ")+" "+close;
                        if (settings.compact!==false && (settings.compact===true || line.length<=width))
                            return clip(line);
                        const indent="  ".repeat(level);
                        return clip(prefix+open+"\n"+indent+"  "+parts.join(",\n"+indent+"  ")+"\n"+indent+close);
                    } catch { return special("[Uninspectable]"); }
                    finally { active.delete(item); }
                }
                return clip(visit(value,0));
            }
            inspect.custom=custom;

            function formatWithOptions(options,...args) {
                if (!options || typeof options!=="object") throw TypeError("Expected formatting options");
                let index=0,out="";
                const plain=value=>typeof value==="string" ? value : inspect(value,options);
                if (typeof args[0]==="string" && args.length>1) {
                    index=1;
                    out=clip(args[0]).replace(/%[sdifjoOc%]/g,token=>{
                        if (token==="%%") return "%";
                        if (index>=args.length || index>64) return token;
                        const next=args[index++];
                        switch (token) {
                            case "%c": return "";
                            case "%s": return next && typeof next==="object" ?
                                inspect(next,{...options,depth:0,colors:false,compact:true}) :
                                typeof next==="bigint" ? String(next)+"n" : clip(String(next));
                            case "%d": case "%i": case "%f":
                                if (typeof next==="symbol") return "NaN";
                                if (typeof next==="bigint" && token!=="%f") return String(next)+"n";
                                return String(token==="%i" ? parseInt(next) : token==="%f" ? parseFloat(next) : Number(next));
                            case "%j":
                                try { return clip(JSON.stringify(next) ?? "undefined"); }
                                catch (error) {
                                    if (/circular|cyclic/i.test(error.message)) return "[Circular]";
                                    throw error;
                                }
                            case "%o": return inspect(next,{...options,depth:4,showHidden:true});
                            default: return inspect(next,options);
                        }
                    });
                }
                for (;index<args.length && index<64 && out.length<limit;++index)
                    out+=(index?" ":"")+clip(plain(args[index]));
                return clip(out);
            }
            return { inspect, promisify, callbackify, inherits, formatWithOptions,
                format:(...args)=>formatWithOptions({},...args) };
        }
)UTIL"
