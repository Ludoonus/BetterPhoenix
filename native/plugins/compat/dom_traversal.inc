// SPDX-License-Identifier: Apache-2.0
// Sibling edits use the same preflight and record queue as append/replace.
// All markup passes through the bounded, inert parser used for innerHTML.
R"WALK(    function adjacent(node, position, make, requireParent=false) {
        let parent, before;
        switch (String(position).toLowerCase()) {
        case "beforebegin": parent=node.parentNode; before=node; break;
        case "afterbegin": parent=node; before=node.firstChild; break;
        case "beforeend": parent=node; before=null; break;
        case "afterend": parent=node.parentNode; before=node.nextSibling; break;
        default: throw SyntaxError("Invalid insertion position");
        }
        if (!parent) {
            if (requireParent) throw Error("No parent for this position");
            return null;
        }
        const child=make();
        changeChildren(parent,[child],before,false);
        return child;
    }
    function liveElements(parent, match) {
        // Invalidate only after a structural, id or class change. Indexing
        // through all results then costs a single bounded tree traversal.
        let version=-1, list;
        function current() {
            if (version!==collectionVersion) {
                list=search(parent,null,false,n=>n.nodeType===1 && match(n));
                version=collectionVersion;
            }
            return list;
        }
        return collectionView(current);
    }
    function collectionView(current) {
        const target={
            get length() { return current().length; },
            item(i) { return current()[Number(i)>>>0] ?? null; },
            namedItem(name) {
                const id=String(name);
                return id && current().find(n=>n.id===id || n.getAttribute("name")===id) || null;
            },
            [Symbol.iterator]() { return current().values(); },
            [Symbol.toStringTag]: "HTMLCollection"
        };
        return new Proxy(target,{
            get(obj,key) {
                if (typeof key==="string" && /^(?:0|[1-9]\d*)$/.test(key)) return current()[key];
                return Reflect.get(obj,key);
            },
            has(obj,key) {
                return key in obj || (typeof key==="string" && /^(?:0|[1-9]\d*)$/.test(key) &&
                    Number(key)<current().length);
            }
        });
    }
    // Copy visible state, never React ownership, listeners, pending
    // requests, native references or arbitrary objects stored on the node.
    const reflectedContent=/^(?:id|className|title|role|type|name|value|defaultValue|checked|defaultChecked|disabled|readOnly|required|multiple|selected|defaultSelected|label|min|max|step|width|height|alt|placeholder|hidden|tabIndex|lang|dir|size|maxLength|htmlFor|src|href|(?:aria|data)-[\w-]+)$/;
    function copyScalars(from,to,filter) {
        if (!from || !to) return;
        for (const key of Object.keys(from)) {
            if ((filter && !filter.test(key)) || key==="__proto__") continue;
            const value=from[key];
            if (typeof value==="string" || typeof value==="boolean" || typeof value==="number") to[key]=value;
        }
    }
    function cloneTree(source,deep) {
        let remaining=2048;
        function copy(node,depth) {
            if (--remaining<0 || depth>48) throw RangeError("Clone exceeds tree limits");
            if (node.nodeType===3) return document.createTextNode(node.data);
            const target=node.nodeType===11 ? document.createDocumentFragment() : document.createElement(node.tagName);
            if (node.nodeType===1) {
                copyScalars(node.props,target,reflectedContent);
                copyScalars(node,target,reflectedContent);
                if (node[formBits]) for (const [key,text] of Object.entries(node[formBits]))
                    writeFlag(target,key,text);
                copyScalars(node.dataset,target.dataset);
                if (node.tagName==="IMG") for (const [key,value] of Object.entries(imageState.get(node)?.attrs ?? {}))
                    imageAttribute(target,key,value);
                if (node.tagName==="OPTION") target.defaultSelected=node.selected;
                if (node.tagName==="AUDIO") {
                    // Clones get independent media state. Apply loading policy
                    // before src even when attributes were assigned in reverse.
                    const attrs=audioFor(node).attrs;
                    for (const key of Object.keys(attrs)) if (key!=="src") audioAttribute(target,key,attrs[key]);
                    if (attrs.src!=null) audioAttribute(target,"src",attrs.src);
                }
                if (node.tagName==="CANVAS") for (const [key,value] of Object.entries(canvasSizes.get(node) ?? {}))
                    changeSize(target,key,value);
                if (node[inlineText]!==null) assignInline(target,node[inlineKey]);
            }
            if (deep) {
                const descendants=(from,to)=>{
                    for (const child of from.childNodes) {
                        const next=copy(child,depth+1);
                        next.parentNode=to;
                        to.childNodes.push(next);
                    }
                };
                descendants(node,target);
                if (node.tagName==="TEMPLATE") descendants(node.content,target.content);
            }
            return target;
        }
        return copy(source,0);
    }
    const finders={
        getElementsByClassName(value) {
            const names=String(value).split(/[\t\n\f\r ]+/).filter(Boolean);
            return liveElements(this===document?root:this, n=>{
                if (!names.length) return false;
                const classes=words(n);
                return names.every(name=>classes.has(name));
            });
        },
        getElementsByTagName(value) {
            const tag=String(value).toUpperCase();
            return liveElements(this===document?root:this,n=>tag==="*" || n.tagName===tag);
        }
    };
    Object.assign(document,finders);
    Object.assign(element,finders,{
        cloneNode(deep=false) { return cloneTree(this,!!deep); },
        getRootNode() {
            let top=this;
            for (let i=0;top.parentNode;i++) {
                if (i>=2048) throw RangeError("Too many ancestors");
                top=top.parentNode;
            }
            return top===document.body || top===document.head ? document : top;
        },
        before(...items) {
            if (this.parentNode) changeChildren(this.parentNode,items,this,false);
        },
        after(...items) {
            if (this.parentNode) changeChildren(this.parentNode,items,this.nextSibling,false);
        },
        replaceWith(...items) {
            if (this.parentNode) changeChildren(this.parentNode,items,this.nextSibling,this);
        },
        insertAdjacentElement(position, node) {
            if (!nodes.has(node) || node.nodeType!==1) throw TypeError("Expected an element");
            return adjacent(this,position,()=>node);
        },
        insertAdjacentText(position,text) {
            adjacent(this,position,()=>document.createTextNode(text));
        },
        insertAdjacentHTML(position,html) {
            adjacent(this,position,()=>markup.parse(String(html)),true);
        }
    });
    Object.defineProperties(element,{
        childElementCount:{get() { return this.children.length; }},
        firstElementChild:{get() { return this.childNodes.find(n=>n.nodeType===1) ?? null; }},
        lastElementChild:{get() {
            for (let i=this.childNodes.length-1;i>=0;i--)
                if (this.childNodes[i].nodeType===1) return this.childNodes[i];
            return null;
        }},
        outerHTML:{
            get() { return markup.serialize({childNodes:[this]}); },
            set(html) {
                if (this.parentNode) changeChildren(this.parentNode,
                    [markup.parse(html ?? "")],this.nextSibling,this);
            }
        }
    });
)WALK"
