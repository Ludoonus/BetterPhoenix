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
    class HTMLAnchorElement extends HTMLElement {}
    class HTMLStyleElement extends HTMLElement {}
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
)NODES"
#include "dom_image.inc"
#include "dom_canvas.inc"
R"NODES(
    const elementTypes = Object.assign(Object.create(null), {
        A:HTMLAnchorElement, DIV:HTMLDivElement, SPAN:HTMLSpanElement, BUTTON:HTMLButtonElement,
        INPUT:HTMLInputElement, TEXTAREA:HTMLTextAreaElement, STYLE:HTMLStyleElement, IMG:HTMLImageElement, CANVAS:HTMLCanvasElement
    });
    const domTypes = { Node,Element,HTMLElement,Text,DocumentFragment,Image,HTMLImageElement,HTMLCanvasElement,
        HTMLAnchorElement,HTMLDivElement,HTMLSpanElement,HTMLButtonElement,HTMLStyleElement,
        HTMLInputElement,HTMLTextAreaElement };
    Object.assign(window,domTypes);
    Object.assign(globalThis,domTypes);
)NODES"
