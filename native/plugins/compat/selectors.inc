// SPDX-License-Identifier: Apache-2.0
// Shared by the worker document and the native panel. Compile on stylesheet
// changes or once per query, never once per candidate element.
R"selectors(
// Shared by CSS, DOM events and the panel input path. The disabled property
// belongs to the individual element. :disabled also accounts for its owners.
const formBits=Symbol.for("betterphoenix.formAttributes");
const formNames=new Set(["BUTTON","FIELDSET","INPUT","OPTGROUP","OPTION","SELECT","TEXTAREA"]);
function formFlag(tag,key) {
    if (key==="disabled" && formNames.has(tag)) return key;
    if (key==="readonly" && (tag==="INPUT" || tag==="TEXTAREA")) return "readOnly";
    if (key==="multiple" && (tag==="SELECT" || tag==="INPUT")) return key;
    if (key==="required" && (tag==="INPUT" || tag==="SELECT" || tag==="TEXTAREA")) return key;
}
function formDisabled(node) {
    if (node.disabled ?? node.props?.disabled) return true;
    if (!formNames.has(node.tagName)) return false;
    if (node.tagName==="OPTION" || node.tagName==="OPTGROUP") {
        const group=node.parentNode;
        return node.tagName==="OPTION" && group?.tagName==="OPTGROUP" && !!(group.disabled ?? group.props?.disabled);
    }
    let child=node;
    for (let depth=0;depth<48;++depth) {
        const field=child.parentNode;
        if (!field) return false;
        if (field.tagName==="FIELDSET" && (field.disabled ?? field.props?.disabled)) {
            if (child.tagName!=="LEGEND" || field.childNodes.find(n=>n.tagName==="LEGEND")!==child) return true;
        }
        child=field;
    }
    return true;
}
// Ignore text for element relationships. Read the current children on each
// lookup so moves and React rerenders never leave stale sibling pointers.
function elementSibling(node, step, accept) {
    const list=node.parentNode?.childNodes;
    if (!list || list.length>2048) return null;
    const start=list.indexOf(node);
    if (start<0) return null;
    for (let i=start+step;i>=0 && i<list.length;i+=step) {
        const sibling=list[i];
        if (sibling.nodeType===1 && (!accept || accept(sibling))) return sibling;
    }
    return null;
}
function createSelectorEngine(root, focused, hovered, hostStyles=false, active=()=>false) {
    // The class suffix is a build hash. A host component exposes a stable
    // bp- role. Preserve exact class matching for every plugin-owned node.
    function roleKey(key) {
        if (!hostStyles || key[0]!==".") return key;
        const role=/^\.([A-Za-z][A-Za-z0-9]*)_[A-Za-z0-9_-]{6}$/.exec(key);
        return role ? ".bp-"+role[1] : key;
    }
    // These are styling roles of components supplied by the native host.
    // Keep aliases out of className, classList and public DOM queries.
    const controlRoles=hostStyles ? new Map([
        ["bp-menu-item","bp-item"], ["bp-menu-hint","bp-hint"],
        ["bp-menu-control","bp-controlItem"], ["bp-menu-separator","bp-separator"],
        ["bp-dialog","bp-modal"], ["bp-dialog-header","bp-header"],
        ["bp-dialog-title","bp-title"], ["bp-dialog-subtitle","bp-subtitle"],
        ["bp-dialog-footer","bp-footer"], ["bp-dialog-close","bp-closeButton"],
        ["bp-dialog-action","bp-button"], ["bp-notice-action","bp-button"],
        ["bp-tab-selected","bp-selected"], ["bd-radio-selected","bp-selected"],
        ["bd-switch","bp-switch"], ["bd-setting-note","bp-description"],
        ["bd-button","bp-button"],["bd-button-filled","bp-lookFilled"],
        ["bd-button-outlined","bp-lookOutlined"],["bd-button-link","bp-lookLink"],
        ["bd-button-blank","bp-lookBlank"],["bd-button-color-brand","bp-colorBrand"],
        ["bd-button-color-red","bp-colorRed"],["bd-button-color-green","bp-colorGreen"],
        ["bd-button-color-yellow","bp-colorYellow"],["bd-button-color-primary","bp-colorPrimary"],
        ["bd-button-color-white","bp-colorWhite"],["bd-button-color-transparent","bp-colorTransparent"],
        ["bd-button-small","bp-sizeSmall"],["bd-button-medium","bp-sizeMedium"],
        ["bd-button-large","bp-sizeLarge"],["bd-button-tiny","bp-sizeTiny"],
        ["bd-button-icon","bp-sizeIcon"],["bd-setting-name","bp-label"],
        ["bd-setting-selected","bp-selected"],["bp-field-selected","bp-selected"],
        ["bd-setting-range","bp-slider"],["bd-checkbox","bp-checkbox"],["bd-radio-option","bp-option"],
        ["bd-settings-title","bp-title"],["bd-setting-disabled","bp-disabled"],
        ["bd-notice-button","bp-button"],["bd-notice-close","bp-closeButton"],
        ["bd-notice-content","bp-content"],["bd-spinner","bp-spinner"],["bp-dialog-body","bp-content"],
        ["bp-field-note","bp-description"],["bp-notice-close","bp-closeButton"],["bp-tabs","bp-tabBar"],
        ["bp-menu-search","bp-searchBar"],["bp-tab","bp-item"],["bp-input-button","bp-button"]
    ]) : null;
    function componentRole(name,tag) {
        if (!controlRoles) return;
        if ((name==="bp-field-entry" || name==="bd-setting-control") &&
            (tag==="INPUT" || tag==="TEXTAREA")) return "bp-input";
        return controlRoles.get(name);
    }
    const classCache = new WeakMap();
    // A mount point represents its native host for styles only. Never put
    // synthetic class names in the DOM or expose them to plugin queries.
    let omitSlot;
    function styleClasses(node) {
        if (hostStyles && node!==omitSlot && node.parentNode===root() &&
            (node.slot==="accountPanel" || node.slot==="voiceStatus")) {
            const role=node.slot==="voiceStatus" ? "bp-panels bp-voiceStatus" : "bp-panels";
            return node.className ? role+" "+node.className : role;
        }
        return node.className;
    }
    function classTokens(node,value=styleClasses(node)) {
        if (!value || typeof value !== "string") return [];
        let cached = classCache.get(node);
        if (cached?.value !== value || cached.tag!==node.tagName) {
            const tokens=new Set(value.split(/\s+/));
            if (controlRoles && (value.includes("bp-") || value.includes("bd-"))) {
                for (const token of tokens) {
                    const role=componentRole(token,node.tagName);
                    if (role) tokens.add(role);
                }
            }
            cached = {value, tag:node.tagName, tokens:[...tokens]};
            classCache.set(node,cached);
        }
        return cached.tokens;
    }

    // Each entry has at most one mandatory key. Never extract a required
    // key from an optional branch or a negation. A class substring can
    // narrow the search, but the complete selector still decides the match.
    // Only cache the candidates. State, ancestry and attributes stay live.
    function index(entries) {
        // Even a modest form can have hundreds of elements. Only tiny
        // rule sets are cheaper to scan than to look up by mandatory key.
        if (entries.length<8) return () => entries;
        const byKey=new Map(), common=[], cache=new WeakMap();
        let fragments=false;
        for (const entry of entries) {
            if (!entry.key) { common.push(entry); continue; }
            const key=roleKey(entry.key);
            if (key[0]==="@") fragments=true;
            if (!byKey.has(key)) byKey.set(key,[]);
            byKey.get(key).push(entry);
        }
        if (!byKey.size) return () => entries;
        const order=new Map(entries.map((entry,i)=>[entry,i]));
        return node=>{
            const {id,tagName}=node, className=styleClasses(node);
            const isRoot=hostStyles && node===root();
            // React can supply props.className before the element property
            // changes. Attribute selectors use the actual attribute value.
            const raw=fragments ? attribute(node,"class") : null;
            const prior=cache.get(node);
            if (prior && prior.id===id && prior.className===className && prior.raw===raw &&
                prior.tagName===tagName && prior.isRoot===isRoot) return prior.items;
            if (raw && raw.length>1024) return entries;
            let items;
            const add=key=>{
                const group=byKey.get(key);
                if (group) (items ??= common.slice()).push(...group);
            };
            if (id) add("#"+id);
            if (isRoot && id!=="app-mount") add("#app-mount");
            if (tagName) add(tagName);
            if (className) {
                const tokens=classTokens(node,className);
                if (hostStyles && className.includes("_")) {
                    for (const key of new Set(tokens.map(t=>roleKey("."+t)))) add(key);
                } else for (const token of tokens) add("."+token);
            }
            if (fragments) {
                // Preserve source order and visit a rule at most once even
                // when the same fragment occurs repeatedly or as an alias.
                const seen=new Set();
                if (raw) for (let i=0;i+3<=raw.length;i++) seen.add(raw.slice(i,i+3));
                if (className) for (const token of classTokens(node,className))
                    if (token.startsWith("bp-") && token.length>=6) seen.add(token.slice(3,6));
                for (const fragment of seen) add("@"+fragment);
            }
            if (items) items.sort((a,b)=>order.get(a)-order.get(b));
            else items=common;
            cache.set(node,{id,className,raw,tagName,isRoot,items});
            return items;
        };
    }

    function attribute(node, key) {
        if (formNames.has(node.tagName)) {
            const name=key.toLowerCase();
            const field=formFlag(node.tagName,name);
            if (field) {
                const bits=node[formBits];
                if (bits && Object.hasOwn(bits,name)) return bits[name];
                return (node[field] ?? node.props?.[field]) ? "" : null;
            }
        }
        if ((node.tagName==="IMG" && ["src","srcset","width","height"].includes(key)) ||
            (node.tagName==="AUDIO" && ["src","loop","autoplay","preload","muted"].includes(key)) ||
            (node.tagName==="CANVAS" && (key==="width" || key==="height"))) {
            const value=node[Symbol.for("betterphoenix.imageAttribute")]?.(key);
            if (value!=null) return String(value);
        }
        if (key==="style" && Symbol.for("betterphoenix.cssText") in node)
            return node[Symbol.for("betterphoenix.cssText")];
        if (key === "class" || key === "id") {
            const field = key === "class" ? "className" : "id";
            // The React renderer sets empty properties even for omitted attributes.
            const value = node.props ? node[field] || node.props[field] :
                Object.hasOwn(node,field) ? node[field] : null;
            return value == null ? null : String(value);
        }
        const values = node.props && Object.hasOwn(node.props,key) ? node.props : node;
        let value = Object.hasOwn(values,key) ? values[key] : null;
        if (value == null && key.startsWith("data-") && Object.hasOwn(node,"dataset")) {
            const field = key.slice(5).replace(/-([a-z])/g, (_,c) => c.toUpperCase());
            if (node.dataset && Object.hasOwn(node.dataset,field)) value = node.dataset[field];
        }
        if (typeof value === "boolean" && !/^(aria|data)-/.test(key)) return value ? "" : null;
        return ["string","number","boolean"].includes(typeof value) ? String(value) : null;
    }

    function attributeTest(token) {
        const m = /^\[\s*([\w-]+)\s*(?:([*^$~|]?=)\s*(?:"([^"\\]*)"|'([^'\\]*)'|([\w-]+))(?:\s+([isIS]))?\s*)?\]$/.exec(token);
        if (!m) return null;
        const [,key,op,quoted,single,bare,flag] = m;
        const fold = flag?.toLowerCase() === "i" ? s => s.replace(/[A-Z]/g,c=>c.toLowerCase()) : s => s;
        const expected = fold(quoted ?? single ?? bare ?? "");
        // Class-prefix selectors are the other common spelling of a CSS
        // module role. Require the separator, so bar never matches barFill.
        const prefix=hostStyles && key==="class" && (op==="^=" || op==="*=") &&
            /^([A-Za-z][A-Za-z0-9]*)_{1,2}$/.exec(expected);
        const alias=prefix && "bp-"+prefix[1];
        const test=node => {
            if (alias) {
                const tokens=classTokens(node);
                if (op==="^=" ? fold(tokens[0]??"")===alias ||
                    fold(componentRole(tokens[0],node.tagName)??"")===alias : tokens.some(s=>fold(s)===alias))
                    return true;
            }
            const value = attribute(node,key);
            if (value == null || !op) return value != null;
            const actual = fold(value);
            if (op === "=") return actual === expected;
            if (op === "|=") return actual === expected || actual.startsWith(expected+"-");
            if (!expected) return false;
            if (op === "^=") return actual.startsWith(expected);
            if (op === "$=") return actual.endsWith(expected);
            if (op === "~=") return actual.split(/\s+/).includes(expected);
            return actual.includes(expected);
        };
        // Every positive comparison needs this literal, including a CSS
        // module prefix mapped to a host role. Short and case-insensitive
        // comparisons remain in the general path.
        if (hostStyles && key==="class" && op && flag?.toLowerCase()!=="i" &&
            (prefix ? prefix[1] : expected).length>=3) test.key="@"+expected.slice(0,3);
        return test;
    }

    // Only split commas outside functions and quoted attribute values.
    function list(text) {
        const result = [];
        let start=0, depth=0, quote="";
        for (let i=0;i<text.length;i++) {
            const c=text[i];
            if (c==="\\") { i++; continue; }
            if (quote) { if (quote===c) quote=""; continue; }
            if (c==="'" || c==='"') quote=c;
            else if (c==="(" || c==="[") depth++;
            else if (c===")" || c==="]") { if (--depth<0) return []; }
            else if (!depth && c===",") { result.push(text.slice(start,i).trim()); start=i+1; }
        }
        if (depth || quote) return [];
        result.push(text.slice(start).trim());
        return result;
    }

)selectors"
R"selectors(    function sequence(expr) {
        const text=expr.trim().toLowerCase();
        if (text==="odd") return n=>n%2===1;
        if (text==="even") return n=>n%2===0;
        if (/^[+-]?\d{1,6}$/.test(text)) {
            const value=Number(text);
            return n=>n===value;
        }
        const m=/^([+-]?)(\d{0,6})n(?:\s*([+-])\s*(\d{1,6}))?$/.exec(text);
        if (!m) return null;
        const a=(m[1]==="-"?-1:1)*Number(m[2]||1);
        const b=(m[3]==="-"?-1:1)*Number(m[4]||0);
        return n=>a===0 ? n===b : (n-b)%a===0 && (n-b)/a>=0;
    }

    // Index element siblings once per parent, shared by every position
    // selector in this paint or query. Text nodes never affect the count.
    function position(node,pass,typed,last) {
        const parent=node.parentNode;
        if (!parent) return 1;
        let group=pass?.order?.get(parent);
        if (!group) {
            const list=parent.childNodes;
            if (!list || list.length>2048) return 0;
            group={total:0,types:new Map(),items:new Map()};
            for (const item of list) {
                if (item.nodeType===3) continue;
                const type=item.tagName;
                const index=(group.types.get(type)||0)+1;
                group.types.set(type,index);
                group.items.set(item,[++group.total,index]);
            }
            if (pass) (pass.order ??= new WeakMap()).set(parent,group);
        }
        const entry=group.items.get(node);
        if (!entry) return 0;
        const index=entry[typed ? 1 : 0];
        return last ? (typed ? group.types.get(node.tagName) : group.total)+1-index : index;
    }

    // Sibling searches in a single synchronous layout or query can share
    // suffixes. Never reuse results across paints, separate queries or the
    // simulated hover states used to construct native hit regions.
    let frame;
    function beginPass() { frame={}; }
    function compile(text,queryPass) {
        if (!text || text.length>2048) return null;
        const tokens = text.match(/\[(?:"[^"\\]*"|'[^'\\]*'|[^\]"'\\])*\]|[.#:]?[\w-]+|\s+|./gs);
        if (!tokens || tokens.length>384) return null;
        const hovers=[];
        // A press may be held while the pointer is outside its target.
        // Keep the two states independent, including inside :not() and :has().
        let pos=0, remaining=0, probe=null, probeState=0, states=0;
        const hoverBit=1, activeBit=2;
        function varies(test,node,index) {
            probeState=0;
            const off=test(node,index);
            for (let state=states;state;state=(state-1)&states) {
                probeState=state;
                if (off!==test(node,index)) { probeState=0; return remaining>=0; }
            }
            probeState=0;
            return false;
        }
        function following(pass,part,node,list,accepts) {
            const groups=pass.siblings ??= new WeakMap();
            let memo=groups.get(part);
            if (!memo) groups.set(part,memo=new WeakMap());
            const previous=memo.get(node);
            if (previous?.answer!==undefined) return previous.answer;
            const start=previous?.through ?? list.indexOf(node);
            if (start<0) return false;
            // All peers up to the next match have the same answer. If the
            // search runs out of work, resume at the last proven nonmatch.
            const run=previous ?? {through:start};
            memo.set(node,run);
            for (let i=start+1;i<list.length;i++) {
                const next=list[i];
                if (next.nodeType===3) remaining--;
                else if (accepts(next) && remaining>=0) return run.answer=true;
                if (remaining<0) return false;
                const known=memo.get(next);
                if (known?.answer!==undefined) return run.answer=known.answer;
                run.through=known?.through ?? i;
                memo.set(next,run);
                i=run.through;
            }
            return run.answer=false;
        }

        function space() {
            if (!/^\s/.test(tokens[pos])) return false;
            pos++;
            return true;
        }
        function chain(depth,insideHas=false,anchor=null,outer=null) {
            if (depth>6) return null;
            const parts=[];
            let score=0, relation=" ";
            if (anchor && /^[>+~]$/.test(tokens[pos])) { relation=tokens[pos++]; space(); }
            do {
                const checks=[];
                let relations;
                let pointer=0, nestedHover=false, key="";
                const begin=pos;
                while (pos<tokens.length && !/^[\s,>+~)]/.test(tokens[pos])) {
                    const token=tokens[pos++], name=token.slice(1);
                    if (token===":has" || token===":is" || token===":where" || token===":not") {
                        const relative=token===":has";
                        if ((relative && insideHas) || tokens[pos++]!=="(") return null;
                        const branches=[];
                        const slot=parts.length;
                        const subject=node=>affects(node,slot);
                        let highest=0;
                        for (;;) {
                            space();
                            const sub=chain(depth+1,insideHas || relative,relative ? subject : null,
                                relative ? null : subject);
                            if (!sub) return null;
                            branches.push(sub);
                            if (!relative) nestedHover ||= sub.subjectHover;
                            highest=Math.max(highest,sub.score);
                            if (tokens[pos]!==",") break;
                            pos++;
                        }
                        if (tokens[pos++]!==")") return null;
                        if (token!==":where") score+=highest;
                        if (relative) {
                            // Reject cheap subject mismatches before walking any relatives.
                            (relations ??= []).push(node=>branches.some(branch=>branch.forward(node)));
                        } else checks.push(node=>branches.some(branch=>branch.match(node)) !== (token===":not"));
                    } else if (token[0]==="#") {
                        if (!name) return null;
                        key=token;
                        score+=1048576;
                        checks.push(node=>node.id===name || (hostStyles && name==="app-mount" && node===root()));
                    } else if (token[0]===".") {
                        if (!name) return null;
                        score+=1024;
                        if (!key.startsWith("#")) key=token;
                        const alias=roleKey(token).slice(1);
                        checks.push(node=>{
                            const tokens=classTokens(node);
                            return tokens.includes(name) || (alias!==name && tokens.includes(alias));
                        });
                    } else if (token[0]==="[") {
                        const check=attributeTest(token);
                        if (!check) return null;
                        if (!key && check.key) key=check.key;
                        score+=1024;
                        checks.push(check);
                    } else if (token[0]===":") {
                        score+=1024;
                        if (name==="hover" || name==="active") {
                            pointer|=name==="hover" ? hoverBit : activeBit;
                            states|=pointer;
                        }
                        else if (name==="empty") checks.push(node=>{
                            // Comments and zero-length text nodes do not count.
                            // Whitespace is content. Keep nested exclusions bounded.
                            const children=node.childNodes;
                            if (!children?.length) return !node.textContent;
                            for (const child of children) {
                                if (--remaining<0 || child.nodeType===1 ||
                                    (child.nodeType===3 && child.textContent)) return false;
                            }
                            return true;
                        });
                        else if (name==="first-child") checks.push(node=>!elementSibling(node,-1));
                        else if (name==="last-child") checks.push(node=>!elementSibling(node,1));
                        else if (name==="only-child") checks.push(node=>!elementSibling(node,-1) && !elementSibling(node,1));
                        else if (name==="nth-child" || name==="nth-last-child" ||
                                 name==="nth-of-type" || name==="nth-last-of-type" ||
                                 name==="first-of-type" || name==="last-of-type" || name==="only-of-type") {
                            let accepts=n=>n===1;
                            if (name.startsWith("nth-")) {
                                if (tokens[pos++]!=="(") return null;
                                const end=tokens.indexOf(")",pos);
                                if (end<0 || !(accepts=sequence(tokens.slice(pos,end).join("")))) return null;
                                pos=end+1;
                            }
                            const typed=name.endsWith("-of-type"), last=name.includes("last");
                            checks.push(node=>{
                                const pass=queryPass || frame;
                                const n=position(node,pass,typed,last);
                                if (!n) { remaining=-1; return false; }
                                return accepts(n) && (name!=="only-of-type" || position(node,pass,true,true)===1);
                            });
                        }
                        else if (name==="root") checks.push(node=>node===root());
                        else if (name==="disabled" || name==="enabled")
                            checks.push(node=>formNames.has(node.tagName) && formDisabled(node)===(name==="disabled"));
                        else if (name==="checked") checks.push(node=>!!(node.props?.checked??node.checked??node.props?.defaultChecked));
                        else if (name==="focus" || name==="focus-visible") checks.push(node=>node===focused());
                        else if (name==="focus-within") checks.push(node=>focused() && node.contains(focused()));
                        else return null;
                    } else {
                        if (pos!==begin+1) return null;
                        if (token==="*") continue;
                        if (!/^[\w-]+$/.test(token)) return null;
                        score++;
                        const tag=token.toUpperCase();
                        key=tag;
                        checks.push(node=>node.tagName===tag);
                    }
                }
                if (pos===begin || parts.length>=48) return null;
                const test=node=>{
                    if (!node || node.nodeType===3) return false;
                    if ((pointer&hoverBit) && !(probe===node ? probeState&hoverBit : hovered(node))) return false;
                    if ((pointer&activeBit) && !(probe===node ? probeState&activeBit : active(node))) return false;
                    for (const check of checks) if (!check(node)) return false;
                    if (relations) for (const check of relations) if (!check(node)) return false;
                    return true;
                };
                parts.push({relation,test,key,subjectHover:!!pointer || nestedHover});
                space();
                if (pos===tokens.length || tokens[pos]==="," || tokens[pos]===")") break;
                relation=/^[>+~]$/.test(tokens[pos]) ? tokens[pos++] : " ";
                if (relation!==" ") space();
            } while (true);

)selectors"
R"selectors(            // A relative selector starts at the subject. Walk forward so a
            // sibling or descendant cannot match through an unrelated ancestor.
            function forward(node,index=0,level=0) {
                if (remaining<0 || level>64) { remaining=-1; return false; }
                const part=parts[index];
                function accepts(next) {
                    return --remaining>=0 && part.test(next) &&
                        (index+1===parts.length || forward(next,index+1,level+1));
                }
                if (part.relation==="+" || part.relation==="~") {
                    const list=node.parentNode?.childNodes;
                    if (!list) return false;
                    if (list.length>2048) { remaining=-1; return false; }
                    const pass=queryPass || frame;
                    if (!probe && pass && part.relation==="~") return following(pass,part,node,list,accepts);
                    const start=list.indexOf(node);
                    if (start<0) return false;
                    for (let i=start+1;i<list.length && remaining>=0;i++) {
                        if (list[i].nodeType===3) { remaining--; continue; }
                        if (accepts(list[i])) return true;
                        if (part.relation==="+") break;
                    }
                    return false;
                }
                const children=node.childNodes;
                if (!children) return false;
                for (let i=0;i<children.length && remaining>=0;i++) {
                    const next=children[i];
                    if (next.nodeType===3) { remaining--; continue; }
                    if (accepts(next)) return true;
                    if (part.relation===" " && next.childNodes?.length && forward(next,index,level+1))
                        return true;
                }
                return false;
            }

            // A hover inside :has() belongs to the relative element. Only
            // create a hit region if changing that hover could affect a
            // matching subject, including through :not(), :is() and :where().
            function affects(node,index) {
                if (outer && index===parts.length-1) return outer(node);
                return varies(match,node,index);
            }
            function reachesAnchor(node,index) {
                if (--remaining<0) return false;
                const relation=parts[index].relation;
                const visit=prev=>index ? reachesAnchor(prev,index-1) : anchor(prev);
                if (relation==="+") {
                    const prev=elementSibling(node,-1);
                    return !!prev && visit(prev);
                }
                if (relation==="~") return !!elementSibling(node,-1,n=>remaining<0 || visit(n));
                for (let prev=node.parentNode;prev && remaining>=0;prev=prev.parentNode) {
                    if (visit(prev)) return true;
                    if (relation===">") break;
                }
                return false;
            }

            // A closer ancestor may fail a child combinator while a more
            // distant ancestor succeeds. Bound retries across nested groups.
            function match(node,index=parts.length-1) {
                if (--remaining<0 || !parts[index].test(node)) return false;
                if (!index) return true;
                const relation=parts[index].relation;
                if (relation==="+") return match(elementSibling(node,-1),index-1);
                if (relation==="~") {
                    // Spend the same backtracking budget as ancestor walks.
                    const sibling=elementSibling(node,-1,n=>remaining<0 || match(n,index-1));
                    return remaining>=0 && !!sibling;
                }
                for (let n=node.parentNode;n && remaining>=0;n=n.parentNode) {
                    if (match(n,index-1)) return true;
                    if (relation===">") break;
                }
                return false;
            }
            // A nested :hover belongs to the surrounding subject. A bare
            // :hover in .tile:is(:hover,.active) must not capture every node.
            for (let i=0;i<parts.length-(depth && !anchor ? 1 : 0);i++) {
                if (!parts[i].subjectHover) continue;
                const hoverTest=node=>{
                    probe=node;
                    try {
                        remaining=512;
                        if (!anchor) return affects(node,i);
                        return varies(parts[i].test,node,i) && reachesAnchor(node,i) && remaining>=0;
                    } finally { probe=null; }
                };
                hoverTest.key=parts[i].key;
                hovers.push(hoverTest);
            }
            return {match,forward,score,key:parts.at(-1).key,subjectHover:parts.at(-1).subjectHover};
        }
        const rule=chain(0);
        if (!rule || pos!==tokens.length) return null;
        return {score:rule.score,key:rule.key,hovers,active:!!(states&activeBit),test(node) {
            remaining=512;
            // Never invert an exhausted or unsupported exclusion to a match.
            return rule.match(node) && remaining>=0;
        }};
    }
    function query(text,oneSearch=false) {
        if (typeof text!=="string" || text.length>2048) return () => false;
        const pass=oneSearch ? {} : null;
        const rules=list(text).map(raw=>compile(raw,pass));
        if (rules.some(r=>!r)) return () => false;
        return node=>rules.some(rule=>rule.test(node));
    }
    function withoutSlot(rule,node) {
        const previous=omitSlot;
        omitSlot=node;
        try { return rule.test(node); }
        finally { omitSlot=previous; }
    }
    return {compile,list,query,attribute,index,beginPass,withoutSlot};
}
)selectors"
