// SPDX-License-Identifier: Apache-2.0
// Supply real shared prototypes for the plugin-owned tree. Keep element
// patches local to the QuickJS realm that installed them.
R"NODES(
    class Node extends EventTarget {
        constructor() { throw TypeError("Use a document factory to create a node"); }
        static [Symbol.hasInstance](value) {
            if (this === Node) return value === document || nodes.has(value);
            if (this === Element) return nodes.has(value) && value.nodeType === 1;
            return Function.prototype[Symbol.hasInstance].call(this,value);
        }
    }
    for (const [name, value] of Object.entries({
        ELEMENT_NODE:1, TEXT_NODE:3, COMMENT_NODE:8, DOCUMENT_NODE:9, DOCUMENT_FRAGMENT_NODE:11
    })) {
        Object.defineProperty(Node, name, {value, enumerable:true});
        Object.defineProperty(Node.prototype, name, {value, enumerable:true});
    }
    document.nodeType = Node.DOCUMENT_NODE;
    document.nodeName = "#document";
    function Element() { throw TypeError("Use document.createElement()"); }
    Object.setPrototypeOf(Element, Node);
    Element.prototype = Object.setPrototypeOf(element, Node.prototype);
    Object.defineProperty(element, "constructor", {value:Element, configurable:true, writable:true});
    for (const name of ["nodeValue","textContent","firstChild","lastChild","parentElement",
        "previousSibling","nextSibling","isConnected","contains","insertBefore","appendChild",
        "removeChild","replaceChild"]) {
        Object.defineProperty(Node.prototype,name,Object.getOwnPropertyDescriptor(element,name));
        delete element[name];
    }

    class HTMLElement extends Element {}
    class HTMLDivElement extends HTMLElement {}
    class HTMLSpanElement extends HTMLElement {}
    class HTMLButtonElement extends HTMLElement {}
    class HTMLFieldSetElement extends HTMLElement {}
    class HTMLAnchorElement extends HTMLElement {}
    class HTMLStyleElement extends HTMLElement {}
    const templateFragments=new WeakMap(), templateHosts=new WeakMap();
    class HTMLTemplateElement extends HTMLElement {
        get content() {
            if (!nodes.has(this) || this.tagName!=="TEMPLATE") throw TypeError("Expected a template");
            if (!templateFragments.has(this)) {
                const fragment=document.createDocumentFragment();
                templateFragments.set(this,fragment);
                templateHosts.set(fragment,this);
            }
            return templateFragments.get(this);
        }
    }
    // Tree queries stop at a template. Hierarchy checks must still reject
    // inserting a template or its ancestor into the template's own contents.
    function wouldCycle(child,parent) {
        for (let n=0;parent;++n) {
            if (n>=2048 || child===parent) return true;
            parent=parent.parentNode ?? templateHosts.get(parent) ?? shadowHosts.get(parent);
        }
        return false;
    }
    function markupHost(node) {
        return node.tagName==="TEMPLATE" ? node.content : node;
    }
    class HTMLInputElement extends HTMLElement {}
    class HTMLTextAreaElement extends HTMLElement {}
    Object.setPrototypeOf(inputElement, HTMLElement.prototype);
    Object.setPrototypeOf(HTMLInputElement.prototype,inputElement);
    Object.setPrototypeOf(HTMLTextAreaElement.prototype,inputElement);
    // Reuse the tree's existing fragment and character operations. The
    // element brand check above still excludes these two node types.
    class Text extends Node {
        constructor(data="") { return document.createTextNode(data); }
    }
    class DocumentFragment extends Node {
        constructor() { return document.createDocumentFragment(); }
    }
    Object.setPrototypeOf(Text.prototype,element);
    Object.setPrototypeOf(DocumentFragment.prototype,element);
    const shadowHosts=new WeakMap(), shadowRoots=new WeakMap();
    class ShadowRoot extends DocumentFragment {
        constructor() { throw TypeError("Use attachShadow()"); }
        get host() { return shadowHosts.get(this); }
        getElementById(id) {
            id=String(id);
            return id && this.querySelectorAll("[id]").find(n=>n.id===id) || null;
        }
    }
    function rootOf(node,composed) {
        for (let i=0;i<2048;i++) {
            if (node===document.body || node===document.head) return document;
            const next=node.parentNode ?? (composed ? shadowHosts.get(node) : null);
            if (!next) return node;
            node=next;
        }
        throw RangeError("Too many ancestors");
    }
    const shadowTags=new Set(["ARTICLE","ASIDE","BLOCKQUOTE","BODY","DIV","FOOTER","H1","H2","H3",
        "H4","H5","H6","HEADER","MAIN","NAV","P","SECTION","SPAN"]);
    Object.defineProperties(element,{
        shadowRoot:{configurable:true,get() {
            const root=shadowRoots.get(this);
            return root?.mode==="open" ? root : null;
        }},
        attachShadow:{configurable:true,writable:true,value(options) {
            const mode=options?.mode;
            if (mode!=="open" && mode!=="closed") throw TypeError("Invalid shadow root mode");
            if (!nodes.has(this) || this.nodeType!==1 || shadowRoots.has(this) ||
                (!shadowTags.has(this.tagName) && !/^[A-Z][A-Z0-9._]*-[A-Z0-9._-]*$/.test(this.tagName)))
                throw Object.assign(Error("Unsupported shadow host"),{name:"NotSupportedError"});
            const root=document.createDocumentFragment();
            Object.setPrototypeOf(root,ShadowRoot.prototype);
            Object.defineProperty(root,"mode",{value:mode,enumerable:true});
            shadowHosts.set(root,this);
            shadowRoots.set(this,root);
            changed(this,root);
            return root;
        }}
    });
)NODES"
#include "dom_image.inc"
#include "dom_audio.inc"
#include "dom_choices.inc"
#include "dom_canvas.inc"
R"NODES(
    const elementTypes = Object.assign(Object.create(null), {
        FIELDSET:HTMLFieldSetElement, SELECT:HTMLSelectElement, OPTION:HTMLOptionElement, OPTGROUP:HTMLOptGroupElement,
        TEMPLATE:HTMLTemplateElement, A:HTMLAnchorElement, DIV:HTMLDivElement, SPAN:HTMLSpanElement, BUTTON:HTMLButtonElement,
        INPUT:HTMLInputElement, TEXTAREA:HTMLTextAreaElement, STYLE:HTMLStyleElement, IMG:HTMLImageElement, AUDIO:HTMLAudioElement, CANVAS:HTMLCanvasElement
    });
    // Boolean attributes use presence, including disabled="false". Keep
    // the original string for attribute queries without mutating React props.
    const descriptors=new Map();
    function writeFlag(node,key,text) {
        const field=formFlag(node.tagName,key);
        const old=matcher.attribute(node,key);
        if (old===null && text===null) return;
        if (!node[formBits]) node[formBits]=Object.create(null);
        node[formBits][key]=text;
        if (!Object.hasOwn(node,field)) Object.defineProperty(node,field,descriptors.get(key));
        if (mutations.active) mutations.attributes(node,key,old);
    }
    for (const key of ["disabled","readonly","multiple","required"]) {
        for (const [tag,Type] of Object.entries(elementTypes)) {
            const field=formFlag(tag,key);
            if (!field) continue;
            if (!descriptors.has(key)) descriptors.set(key,{
                configurable:true, enumerable:true,
                get() {
                    const bits=this[formBits];
                    if (bits && Object.hasOwn(bits,key)) return bits[key]!==null;
                    return !!this.props?.[field];
                },
                set(value) {
                    if (!!value!==this[field]) writeFlag(this,key,value ? "" : null);
                }
            });
            Object.defineProperty(Type.prototype,field,descriptors.get(key));
        }
    }
    const domTypes = { Node,Element,HTMLElement,Text,DocumentFragment,ShadowRoot,Image,HTMLImageElement,HTMLCanvasElement,HTMLFieldSetElement,
        Audio,HTMLMediaElement,HTMLAudioElement,MediaError,
        Option,HTMLOptionElement,HTMLSelectElement,HTMLOptGroupElement,
        HTMLAnchorElement,HTMLDivElement,HTMLSpanElement,HTMLButtonElement,HTMLStyleElement,HTMLTemplateElement,
        HTMLInputElement,HTMLTextAreaElement };
    Object.assign(window,domTypes);
    Object.assign(globalThis,domTypes);
)NODES"
