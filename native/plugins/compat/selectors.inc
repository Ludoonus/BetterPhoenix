// SPDX-License-Identifier: Apache-2.0
// Shared by the worker document and the native panel. Compile on stylesheet
// changes or once per query, never once per candidate element.
R"selectors(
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
function createSelectorEngine(root, focused, hovered, hostStyles=false) {
    // The class suffix is a build hash. A host component exposes a stable
    // bp- role. Preserve exact class matching for every plugin-owned node.
    function roleKey(key) {
        if (!hostStyles || key[0]!==".") return key;
        const role=/^\.([A-Za-z][A-Za-z0-9]*)_[A-Za-z0-9_-]{6}$/.exec(key);
        return role ? ".bp-"+role[1] : key;
    }
    const classCache = new WeakMap();
    function classTokens(node) {
        const value = node.className;
        if (!value || typeof value !== "string") return [];
        let cached = classCache.get(node);
        if (cached?.value !== value) {
            cached = {value, tokens:[...new Set(value.split(/\s+/))]};
            classCache.set(node,cached);
        }
        return cached.tokens;
    }

    // Each entry has at most one mandatory key. Anything without a safe
    // key (including :is(), :not() and attributes) stays in the common set.
    // Only cache the candidates. State, ancestry and attributes stay live.
    function index(entries) {
        if (entries.length<64) return () => entries;
        const byKey=new Map(), common=[], cache=new WeakMap();
        for (const entry of entries) {
            if (!entry.key) { common.push(entry); continue; }
            const key=roleKey(entry.key);
            if (!byKey.has(key)) byKey.set(key,[]);
            byKey.get(key).push(entry);
        }
        if (!byKey.size) return () => entries;
        const order=new Map(entries.map((entry,i)=>[entry,i]));
        return node=>{
            const {id,className,tagName}=node;
            const prior=cache.get(node);
            if (prior && prior.id===id && prior.className===className && prior.tagName===tagName)
                return prior.items;
            let items;
            const add=key=>{
                const group=byKey.get(key);
                if (group) (items ??= common.slice()).push(...group);
            };
            if (id) add("#"+id);
            if (hostStyles && node===root() && id!=="app-mount") add("#app-mount");
            if (tagName) add(tagName);
            if (className) {
                const tokens=classTokens(node);
                if (hostStyles && className.includes("_")) {
                    for (const key of new Set(tokens.map(t=>roleKey("."+t)))) add(key);
                } else for (const token of tokens) add("."+token);
            }
            if (items) items.sort((a,b)=>order.get(a)-order.get(b));
            else items=common;
            cache.set(node,{id,className,tagName,items});
            return items;
        };
    }

    function attribute(node, key) {
        if (key === "class" || key === "id") {
            const field = key === "class" ? "className" : "id";
            // The React renderer sets empty properties even for omitted attributes.
            const value = node.props ? node[field] || node.props[field] : node[field];
            return value == null ? null : String(value);
        }
        const values = node.props && Object.hasOwn(node.props,key) ? node.props : node;
        let value = Object.hasOwn(values,key) ? values[key] : null;
        if (value == null && key.startsWith("data-")) {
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
        return node => {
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

    function compile(text) {
        if (!text || text.length>2048) return null;
        const tokens = text.match(/\[(?:"[^"\\]*"|'[^'\\]*'|[^\]"'\\])*\]|[.#:]?[\w-]+|\s+|./gs);
        if (!tokens || tokens.length>384) return null;
        const hovers=[];
        let pos=0, remaining=0, probe=null, probeState=false;
        function space() {
            if (!/^\s/.test(tokens[pos])) return false;
            pos++;
            return true;
        }
        function chain(depth) {
            if (depth>6) return null;
            const parts=[];
            let score=0, relation=" ";
            do {
                const checks=[];
                let wantsHover=false, nestedHover=false, key="";
                const begin=pos;
                while (pos<tokens.length && !/^[\s,>+~)]/.test(tokens[pos])) {
                    const token=tokens[pos++], name=token.slice(1);
                    if (token===":is" || token===":where" || token===":not") {
                        if (tokens[pos++]!=="(") return null;
                        const branches=[];
                        let highest=0;
                        for (;;) {
                            space();
                            const sub=chain(depth+1);
                            if (!sub) return null;
                            branches.push(sub);
                            nestedHover ||= sub.subjectHover;
                            highest=Math.max(highest,sub.score);
                            if (tokens[pos]!==",") break;
                            pos++;
                        }
                        if (tokens[pos++]!==")") return null;
                        if (token!==":where") score+=highest;
                        checks.push(node=>branches.some(branch=>branch.match(node)) !== (token===":not"));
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
                        score+=1024;
                        checks.push(check);
                    } else if (token[0]===":") {
                        score+=1024;
                        if (name==="hover") wantsHover=true;
                        else if (name==="first-child") checks.push(node=>!elementSibling(node,-1));
                        else if (name==="last-child") checks.push(node=>!elementSibling(node,1));
                        else if (name==="only-child") checks.push(node=>!elementSibling(node,-1) && !elementSibling(node,1));
                        else if (name==="root") checks.push(node=>node===root());
                        else if (name==="disabled") checks.push(node=>attribute(node,"disabled")!=null);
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
                    if (wantsHover && !(probe===node ? probeState : hovered(node))) return false;
                    for (const check of checks) if (!check(node)) return false;
                    return true;
                };
                parts.push({relation,test,key,subjectHover:wantsHover || nestedHover});
                space();
                if (pos===tokens.length || tokens[pos]==="," || tokens[pos]===")") break;
                relation=/^[>+~]$/.test(tokens[pos]) ? tokens[pos++] : " ";
                if (relation!==" ") space();
            } while (true);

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
            for (let i=0;i<parts.length-(depth ? 1 : 0);i++) {
                if (!parts[i].subjectHover) continue;
                const hoverTest=node=>{
                    probe=node;
                    try {
                        remaining=512;
                        probeState=true;
                        const on=match(node,i);
                        probeState=false;
                        return on!==match(node,i) && remaining>=0;
                    } finally { probe=null; }
                };
                hoverTest.key=parts[i].key;
                hovers.push(hoverTest);
            }
            return {match,score,key:parts.at(-1).key,subjectHover:parts.at(-1).subjectHover};
        }
        const rule=chain(0);
        if (!rule || pos!==tokens.length) return null;
        return {score:rule.score,key:rule.key,hovers,test(node) {
            remaining=512;
            // Never invert an exhausted or unsupported exclusion to a match.
            return rule.match(node) && remaining>=0;
        }};
    }
    function query(text) {
        if (typeof text!=="string" || text.length>2048) return () => false;
        const rules=list(text).map(compile);
        if (rules.some(r=>!r)) return () => false;
        return node=>rules.some(rule=>rule.test(node));
    }
    return {compile,list,query,attribute,index};
}
)selectors"
