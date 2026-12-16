// SPDX-License-Identifier: Apache-2.0
// Bounded, inert markup for plugin-owned elements. Never creates resource
// elements, parses script, assigns event handlers or follows URL attributes.
R"MARKUP(
    const markup = (() => {
        const tags = new Set(("div p section header footer aside h1 h2 h3 h4 h5 h6 ol ul li " +
            "pre table thead tbody tfoot tr td th fieldset legend label button span a b strong i em code u s small kbd template input textarea select option optgroup").split(" "));
        const names = {amp:"&", lt:"<", gt:">", quot:'"', apos:"'", nbsp:"\u00a0"};
        const decode = text => text.replace(/&(?:(amp|lt|gt|quot|apos|nbsp);|#([0-9]+|[xX][0-9a-fA-F]+);?)/g, (_, name, code) => {
            if (name) return names[name];
            const value = Number("0" + code);
            return value > 0 && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff)
                ? String.fromCodePoint(value) : "\ufffd";
        });
        const allowed = /^(?:id|class|title|role|disabled|(?:aria|data)-[a-z][a-z0-9_-]{0,55})$/;
        const controls = {
            INPUT:new Set(["name","value","placeholder","type","checked","readonly","required","min","max","step","maxlength"]),
            TEXTAREA:new Set(["name","placeholder","readonly","required","maxlength"]),
            SELECT:new Set(["name","multiple","required"]),
            OPTION:new Set(["value","label","selected"]),
            OPTGROUP:new Set(["label"])
        };
        const booleans = new Set(["disabled","readonly","checked","selected","multiple","required"]);
        const property = {readonly:"readOnly",maxlength:"maxLength",selected:"defaultSelected"};
        const inputTypes = new Set(["text","number","checkbox","date","datetime-local","time","range","hidden"]);
        function attributes(node, text) {
            const attr = /\s+([a-z][\w-]{0,63})(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'<>/=]+)))?/iy;
            let offset = 0;
            for (let n=0; offset<text.length; n++) {
                if (n>=24) throw RangeError("Too many markup attributes");
                attr.lastIndex = offset;
                const part = attr.exec(text);
                if (!part) return;
                offset = attr.lastIndex;
                const key = part[1].toLowerCase();
                if (!allowed.test(key) && !controls[node.tagName]?.has(key)) continue;
                const value = decode(part[2] ?? part[3] ?? part[4] ?? "");
                if (booleans.has(key)) node[property[key] ?? key]=true;
                else if (key==="type") node.type=inputTypes.has(value.toLowerCase()) ? value.toLowerCase() : "hidden";
                else if (key==="maxlength") {
                    if (/^\d{1,6}$/.test(value)) node.maxLength=Math.min(Number(value),4096);
                }
                else node.setAttribute(key, value);
                if (key.startsWith("data-")) node.dataset[key.slice(5).replace(/-([a-z])/g, (_,c)=>c.toUpperCase())] = value;
            }
        }
        function parse(input) {
            const html = String(input);
            if (html.length > 131072) throw RangeError("Markup exceeds the text limit");
            const root = document.createDocumentFragment();
            const stack = [root];
            let count = 0;
            const add = child => {
                if (++count > 256) throw RangeError("Too many markup nodes");
                markupHost(stack[stack.length - 1]).appendChild(child);
            };
            const text = value => {
                if (value) add(document.createTextNode(decode(value)));
            };
            let start = 0;
            for (const match of html.matchAll(/<(\/?)([a-z][\w-]{0,31})(?=[\s/>])([^<>]{0,1024})>/gi)) {
                if (match.index<start) continue;
                const [token, closing, raw, tail] = match, tag = raw.toLowerCase();
                if (!tags.has(tag) && tag !== "br") continue;
                text(html.slice(start, match.index));
                start = match.index + token.length;
                if (closing) {
                    if (stack.length>1 && !tail.trim() && stack[stack.length - 1].tagName === tag.toUpperCase()) {
                        stack.pop();
                    } else text(token);
                } else if (tag === "br") text("\n");
                else {
                    if (stack.length > 12) throw RangeError("Too many nested markup tags");
                    const node = document.createElement(tag);
                    if (tail) attributes(node,tail);
                    add(node);
                    if (tag==="textarea") {
                        // Textarea content is literal, even when it looks like
                        // nested fields, anchors or a second template.
                        const end=/<\/textarea\s*>/ig;
                        end.lastIndex=start;
                        const stop=end.exec(html);
                        const plain=decode(html.slice(start,stop?.index ?? html.length)).replace(/^\r?\n/,"");
                        start=stop ? end.lastIndex : html.length;
                        if (plain && ++count>256) throw RangeError("Too many markup nodes");
                        node.value=node.defaultValue=node.textContent=plain;
                    } else if (tag!=="input" && !tail.trimEnd().endsWith("/")) stack.push(node);
                }
            }
            text(html.slice(start));
            return root;
        }
        function parseHTML(input, fragment = false) {
            const root = parse(input);
            if (fragment) return root;
            if (root.childNodes.length === 1) return root.firstChild;
            const list = root.childNodes.slice();
            Object.defineProperty(list,"item",{value:index => list[index] ?? null});
            return list;
        }
        function serialize(parent) {
            const escape = value => String(value).replaceAll("&","&amp;").replaceAll("<","&lt;").replaceAll(">","&gt;");
            let result = "", count = 0;
            const append = s => {
                if (result.length+s.length>131072) throw RangeError("Markup exceeds the text limit");
                result += s;
            };
            function children(node,depth) {
                if (depth>12) throw RangeError("Too many nested markup tags");
                for (const child of node.childNodes) {
                    if (++count>256) throw RangeError("Too many markup nodes");
                    if (child.nodeType===3) { append(escape(child.data)); continue; }
                    const tag = child.tagName.toLowerCase();
                    if (!tags.has(tag)) { append(escape(child.textContent)); continue; }
                    append("<"+tag);
                    for (const key of Object.keys(child)) {
                        const name=key==="className" ? "class" : key==="defaultSelected" ? "selected" :
                            key==="maxLength" ? "maxlength" : key==="readOnly" ? "readonly" : key;
                        if (!allowed.test(name) && !controls[child.tagName]?.has(name)) continue;
                        const value=child[key], flag=booleans.has(name);
                        if (flag ? !value : typeof value!=="string" && typeof value!=="number") continue;
                        append(" "+name+'="'+(flag ? "" : escape(String(value)).replaceAll('"',"&quot;"))+'"');
                    }
                    append(">");
                    if (tag==="input") continue;
                    children(markupHost(child),depth+1);
                    append("</"+tag+">");
                }
            }
            children(parent,0);
            return result;
        }
        return {parse,parseHTML,serialize};
    })();
)MARKUP"
