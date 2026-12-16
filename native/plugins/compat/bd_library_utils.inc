// SPDX-License-Identifier: Apache-2.0
// Public library helpers scoped to one add-on, its own DOM and native timers.
// No callback traverses a Discord document or invokes a system command.
R"BDCFG(        const scheduled=new Map();
        const cancellers=new WeakMap();
        const localSheets=new Set();
        let generation=0;
        function suppress(fn,context,options) {
            return function(...args) {
                try { return fn.apply(this,args); }
                catch (error) {
                    if (!options?.ignoreErrors) console.error(String(context??"Callback"),String(error));
                }
            };
        }
        function cancel(id) {
            if (cancellers.has(id)) return cancellers.get(id)();
            const handle=id?.timer ?? id;
            if (typeof handle!=="number") return;
            const item=scheduled.get(handle);
            if (item) { scheduled.delete(handle); item.cancel(); }
            else clearTimeout(handle);
        }
        const TimeUtils={
            suppress,
            clear(...handles) { for (const id of handles.flat(10)) cancel(id); },
            interval(fn,delay,...args) {
                if (typeof fn!=="function" || !Number.isFinite(delay) || delay<1) return;
                const invoke=suppress(fn,"Interval");
                let tick=0;
                const handle=setInterval(()=>invoke(handle,tick++,...args),delay);
                scheduled.set(handle,{cancel:()=>clearInterval(handle)});
                return handle;
            },
            timeout(fn,delay,...args) {
                if (typeof fn!=="function") return;
                const invoke=suppress(fn,"Timeout");
                const owner=generation;
                let left=Math.max(0,parseFloat(delay)||0),began,closed=false;
                const task={
                    pause() {
                        if (closed || task.timer==null) return;
                        clearTimeout(task.timer);
                        scheduled.delete(task.timer);
                        delete task.timer;
                        left=Math.max(0,left-(performance.now()-began));
                    },
                    resume() {
                        if (closed || owner!==generation || task.timer!=null) return;
                        began=performance.now();
                        task.timer=setTimeout(()=>{
                            if (closed || owner!==generation) return;
                            scheduled.delete(task.timer);
                            closed=true;
                            invoke(task,...args);
                        },left);
                        scheduled.set(task.timer,{cancel() {
                            closed=true;
                            clearTimeout(task.timer);
                        }});
                    }
                };
                cancellers.set(task,()=>{ task.pause(); closed=true; });
                task.resume();
                return task;
            }
        };
        function releaseUtilities() {
            ++generation;
            for (const task of scheduled.values()) task.cancel();
            scheduled.clear();
            for (const id of localSheets) BdApi.DOM.removeStyle(id);
            localSheets.clear();
        }
        const hiddenDisplay=new WeakMap();
        function nodes(input) {
            const results=[];
            for (const part of [input].flat(10)) {
                if (typeof part==="string" && part.trim()) results.push(...document.querySelectorAll(part));
                else if (part?.nodeType && part.ownerDocument===document) results.push(part);
                else if (typeof part?.item==="function") {
                    for (const node of Array.from(part)) if (node?.ownerDocument===document) results.push(node);
                }
            }
            return results;
        }
        const classesOf=list=>list.flat(10).filter(s=>typeof s==="string")
            .flatMap(s=>s.split(/[,\s]+/)).map(s=>s.replace(/^\./,"")).filter(Boolean);
        const DOMUtils={
            formatClassName:(...args)=>BdApi.Utils.className(...args),
            create(html) {
                if (typeof html!=="string" || !html.trim()) return null;
                const node=BdApi.DOM.parseHTML(html);
                if (!Array.isArray(node)) return node;
                const wrapper=document.createElement("span");
                wrapper.append(...node);
                return wrapper;
            },
            getParent(selector,node) {
                if (node?.ownerDocument!==document) return null;
                return nodes(selector).find(parent=>parent.contains(node)) ?? null;
            },
            getRects(node) {
                return node?.ownerDocument===document && node.getBoundingClientRect?.() ||
                    {x:0,y:0,left:0,top:0,right:0,bottom:0,width:0,height:0};
            },
            getWidth:node=>DOMUtils.getRects(node).width,
            getHeight:node=>DOMUtils.getRects(node).height,
            remove(...items) { for (const n of nodes(items)) n.remove(); },
            addClass(target,...names) {
                const tokens=classesOf(names);
                for (const n of nodes(target)) n.classList?.add(...tokens);
            },
            removeClass(target,...names) {
                const tokens=classesOf(names);
                for (const n of nodes(target)) n.classList?.remove(...tokens);
            },
            containsClass(target,...names) {
                const tokens=classesOf(names);
                return tokens.length>0 && nodes(target).some(n=>tokens.every(t=>n.classList?.contains(t)));
            },
            removeClassFromDOM(...names) {
                for (const token of classesOf(names)) DOMUtils.removeClass("."+token,token);
            },
            toggle(...args) {
                const visible=typeof args.at(-1)==="boolean" ? args.pop() : undefined;
                for (const n of nodes(args)) {
                    if (!n.style) continue;
                    const show=visible ?? n.style.display==="none";
                    if (!show) {
                        if (!hiddenDisplay.has(n)) hiddenDisplay.set(n,n.style.display);
                        n.style.display="none";
                    } else if (hiddenDisplay.has(n) || n.style.display==="none") {
                        n.style.display=hiddenDisplay.get(n) || "";
                        hiddenDisplay.delete(n);
                    }
                }
            },
            hide:(...items)=>DOMUtils.toggle(...items,false),
            show:(...items)=>DOMUtils.toggle(...items,true),
            appendLocalStyle(id,css) {
                const name="library-style-"+field(id);
                BdApi.DOM.addStyle(name,css);
                localSheets.add(name);
            },
            removeLocalStyle(id) {
                const name="library-style-"+field(id);
                if (localSheets.delete(name)) BdApi.DOM.removeStyle(name);
            }
        };
)BDCFG"
R"BDCFG(        // Work only on React elements and child lists supplied by this
        // worker. Never mutate a node to mark it visited.
        function treeMatch(query) {
            const list=value=>[value].flat().filter(x=>x!=null);
            const names=list(query.name),types=list(query.type),keys=list(query.key);
            const spec=Array.isArray(query.props) ? query.props : list(query.props);
            return node=>{
                const type=node.type;
                if (type && names.some(s=>type.displayName===s || type.name===s || type.render?.displayName===s)) return true;
                if (types.includes(type) || keys.some(k=>node.key!=null && String(k)===String(node.key))) return true;
                const props=node.props ?? node.memoizedProps;
                const match=entry=>{
                    if (!Array.isArray(entry)) return props[entry]!==undefined;
                    const [key,expected]=entry;
                    const actual=props[key];
                    if (key==null || actual==null || expected==null) return false;
                    return list(expected).some(value=>key==="className" ?
                        typeof actual==="string" && actual.split(/\s+/).includes(value) : Object.is(actual,value));
                };
                if (spec.length && props && (query.someProps ? spec.some(match) : spec.every(match))) return true;
                return typeof query.filter==="function" && query.filter(node);
            };
        }
        function findElement(root,query,parent) {
            const none=parent ? [null,-1] : null;
            if (!root || !record(query)) return none;
            const all=!parent && query.all, found=[];
            const match=treeMatch(query), seen=new Set();
            const limit=query.unlimited ? 64 : Math.min(64,Math.max(0,query.depth??30));
            let left=4096;
            function walk(node,depth,list,index,owner) {
                if (!node || typeof node!=="object" || seen.has(node) || depth>limit || left<=0) return;
                seen.add(node);
                const many=Array.isArray(node);
                if (!many && (!parent || list || owner) && match(node)) {
                    if (all) found.push(node);
                    else if (!parent) return node;
                    else if (list) return [list,index];
                    else if (!Object.isFrozen(owner)) {
                        const children=[node];
                        owner.children=children;
                        return [children,0];
                    }
                }
                if (many) {
                    for (let i=0;i<node.length && left-->0;i++) {
                        const result=walk(node[i],depth+1,node,i);
                        if (result) return result;
                    }
                } else {
                    const props=node.props ?? node.memoizedProps ?? node;
                    if (props.children!=null && left-->0)
                        return walk(props.children,depth+1,null,0,props);
                }
            }
            const node=root.nodeType ? BdApi.ReactUtils.getInternalInstance(root) : root;
            const result=walk(node,0);
            return all ? found : result ?? none;
        }
        function toTextValue(rich) {
            if (!Array.isArray(rich) || rich.length>4096) return "";
            let size=0,budget=4096;
            function plain(node,depth) {
                if (!node || depth>32 || --budget<0) throw TypeError("Unsupported rich text");
                if (typeof node.text==="string") {
                    size+=node.text.length;
                    if (size>65536) throw RangeError("Too much local text");
                    return node.text;
                }
                if (!Array.isArray(node.children) || node.children.length>budget)
                    throw TypeError("Unsupported rich text");
                return node.children.map(child=>plain(child,depth+1)).join("");
            }
            try { return rich.map(row=>plain(row,0)).join("\n"); }
            catch { return ""; }
        }
)BDCFG"
