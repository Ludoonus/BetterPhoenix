// SPDX-License-Identifier: Apache-2.0
// Store plain values for native rendering. Only an add-on that asks for
// .style gets a CSS declaration object. No view is allocated in layout.
R"STYLE(    const inlineKey=Symbol.for("betterphoenix.inline");
    const inlineText=Symbol.for("betterphoenix.cssText");
    const storeKey=Symbol("style values");
    const emptyStyle=Object.freeze(Object.create(null));
    const styleViews=new WeakMap();
    const important=/\s*!important\s*$/i;
    const cssName=name=>name.startsWith("--") ? name :
        name.replace(/[A-Z]/g, c=>"-"+c.toLowerCase());
    const jsName=name=>name.startsWith("--") ? name :
        name.replace(/-([a-z])/g, (_,c)=>c.toUpperCase());
    const isDeclaration=name=>/^(?:--[\w-]+|-?[a-zA-Z][\w-]*)$/.test(name) &&
        !["cssText","length","setProperty","getPropertyPriority","getPropertyValue","removeProperty","item"].includes(name);
    function serializeInline(values) {
        return Object.keys(values).map(k=>cssName(k)+": "+values[k]+";").join(" ");
    }
    function parseInline(input) {
        if (input.length>131072) throw RangeError("Inline stylesheet too large");
        const next=Object.create(null);
        let token="", quote="", depth=0, count=0;
        function consume() {
            const colon=token.indexOf(":");
            if (colon<1) return;
            const raw=token.slice(0,colon).trim();
            const name=jsName(raw.startsWith("--") ? raw : raw.toLowerCase());
            const value=token.slice(colon+1).trim();
            if (!isDeclaration(name) || !value) return;
            if (++count>512) throw RangeError("Too many inline declarations");
            if (!important.test(next[name]) || important.test(value)) next[name]=value;
        }
        for (let i=0;i<input.length;i++) {
            const c=input[i];
            if (c==="\\") { token+=input.slice(i,i+2); ++i; continue; }
            if (quote) {
                if (quote===c) quote="";
            } else if (c==="/" && input[i+1]==="*") {
                const end=input.indexOf("*/",i+2);
                if (end<0) break;
                i=end+1;
                continue;
            } else if (c==='"' || c==="'") quote=c;
            else if (c==="(") ++depth;
            else if (c===")" && depth) --depth;
            else if (c===";" && !depth) { consume(); token=""; continue; }
            token+=c;
        }
        if (!depth && !quote) consume();
        return next;
    }
    function inlineChange(node,next) {
        const old=mutations.active ? node[inlineText] : null;
        if (next===null) delete node[storeKey];
        else node[storeKey]=next;
        if (mutations.active && old!==node[inlineText]) mutations.attributes(node,"style",old);
    }
    function setInline(node,name,value,priority) {
        if (!isDeclaration(name)) return;
        const raw=node[inlineKey];
        const text=value==null ? "" : String(value).trim();
        if (!text) {
            if (!Object.hasOwn(raw,name)) return;
        } else {
            if (priority && String(priority).toLowerCase()!=="important") return;
            if (important.test(text)) return;
            if (name.length>256 || (!Object.hasOwn(raw,name) && Object.keys(raw).length>=512))
                throw RangeError("Too many inline declarations");
            if (text.length>131072) throw RangeError("Inline value too large");
        }
        const next=text && priority ? text+" !important" : text;
        if (raw[name]===next) return;
        const old=mutations.active ? node[inlineText] : null;
        if (!text) delete raw[name];
        else (node[storeKey]??=Object.create(null))[name]=next;
        if (mutations.active) mutations.attributes(node,"style",old);
    }
    function assignInline(node,source) {
        if (!source || typeof source!=="object") {
            inlineChange(node,parseInline(String(source??"")));
            return;
        }
        // The embedded React reconciler supplies a style object and can
        // retain or freeze it between renders. Keep the node's copy local.
        const values=Object.create(null);
        let count=0;
        for (const [key,value] of Object.entries(source)) {
            if (value==null || value==="" || !isDeclaration(key)) continue;
            if (++count>512) throw RangeError("Too many inline declarations");
            values[jsName(key)]=String(value);
        }
        inlineChange(node,count ? values : null);
    }
)STYLE"
R"STYLE(    const declarationsByView=new WeakMap();
    const readOnlyStyles=new WeakSet();
    function cssColor(argb) {
        if (argb==null) return "";
        const alpha=argb>>>24;
        const channels=[argb>>16&255,argb>>8&255,argb&255];
        if (alpha!==255) channels.push(Math.round(alpha*1000/255)/1000);
        return (alpha===255 ? "rgb(" : "rgba(")+channels.join(", ")+")";
    }
    // Reuse the latest measured frame. No layout, Win32 call or timer is
    // started by a read. Detached and unpainted nodes have only inline CSS.
    function measuredValue(node,property) {
        const name=cssName(property), box=boxOf(node);
        if (!box?.style)
            return node[inlineKey][jsName(property)]?.replace(important,"") ?? "";
        if (name.startsWith("--")) return box.vars[name] ?? "";
        switch (name) {
        case "width": return box.w+"px";
        case "height": return box.h+"px";
        case "font-size": return box.fs+"px";
        case "font-weight": return String(box.weight);
        case "color": return cssColor(box.fg);
        case "background-color": return cssColor(box.background??0);
        case "visibility": return box.hidden ? "hidden" : "visible";
        case "opacity": return box.style.opacity ?? "1";
        default: return box.style[name] ?? "";
        }
    }
    function declarationNames(view) {
        const node=declarationsByView.get(view);
        const box=readOnlyStyles.has(view) && boxOf(node);
        if (!box?.style) return Object.keys(node[inlineKey]).map(cssName);
        const names=new Set(["width","height","font-size","font-weight","color","background-color","visibility","opacity"]);
        for (const key of Object.keys(box.style)) names.add(key);
        for (const key in box.vars) if (key.startsWith("--")) names.add(key);
        return [...names];
    }
    function readOnlyStyle() { throw TypeError("Computed styles are read-only"); }
    function getComputedStyle(node,pseudo) {
        if (!nodes.has(node) || node.nodeType!==1) throw TypeError("Expected a plugin-owned element");
        if (pseudo) throw TypeError("Computed pseudo-element styles are unavailable");
        return new CSSStyleDeclaration(node,true);
    }
    globalThis.getComputedStyle=window.getComputedStyle=getComputedStyle;
    // Feature detection is distinct from the declaration's set properties.
    const supportedStyle=new Set(("display visibility position top right bottom left width height minWidth minHeight "+
        "maxWidth maxHeight opacity transform transition transitionProperty transitionDuration transitionTimingFunction "+
        "transitionDelay color background backgroundColor backgroundImage backgroundSize backgroundPosition "+
        "backgroundPositionX backgroundPositionY border borderWidth borderRadius borderColor boxShadow "+
        "outline outlineColor outlineWidth outlineStyle outlineOffset "+
        "borderTopLeftRadius borderTopRightRadius borderBottomRightRadius borderBottomLeftRadius "+
        "padding paddingLeft paddingRight paddingTop paddingBottom margin marginLeft marginRight marginTop marginBottom "+
        "paddingBlock paddingInline paddingBlockStart paddingBlockEnd paddingInlineStart paddingInlineEnd "+
        "marginBlock marginInline marginBlockStart marginBlockEnd marginInlineStart marginInlineEnd "+
        "fontSize fontWeight lineHeight letterSpacing textAlign textTransform textOverflow overflow overflowX overflowY overscrollBehavior overscrollBehaviorY scrollbarWidth scrollbarColor pointerEvents zIndex flex flexDirection alignItems "+
        "justifyContent gap filter").split(" "));
    class CSSStyleDeclaration {
        constructor(node,computed=false) {
            const view=new Proxy(this,{
                has(target,key) {
                    if (Reflect.has(target,key)) return true;
                    if (typeof key!=="string") return false;
                    if (/^(?:0|[1-9]\d*)$/.test(key)) return +key<declarationNames(view).length;
                    return supportedStyle.has(jsName(key));
                },
                get(target,key,receiver) {
                    if (typeof key!=="string" || key in target) return Reflect.get(target,key,receiver);
                    if (/^(?:0|[1-9]\d*)$/.test(key)) return receiver.item(key) || undefined;
                    return receiver.getPropertyValue(key);
                },
                set(_target,key,value,receiver) {
                    if (computed) readOnlyStyle();
                    if (key==="cssText") assignInline(node,String(value??""));
                    else if (typeof key==="string") receiver.setProperty(key,value);
                    return true;
                },
                deleteProperty(_target,key) {
                    if (computed) readOnlyStyle();
                    if (typeof key==="string") setInline(node,jsName(key),"");
                    return true;
                },
                ownKeys() { return Object.keys(node[inlineKey]); },
                getOwnPropertyDescriptor(_target,key) {
                    if (Object.hasOwn(node[inlineKey],key))
                        return {configurable:true,enumerable:true,writable:true,value:node[inlineKey][key]};
                }
            });
            declarationsByView.set(view,node);
            if (computed) readOnlyStyles.add(view);
            return view;
        }
        get cssText() { return readOnlyStyles.has(this) ? "" : serializeInline(declarationsByView.get(this)[inlineKey]); }
        get length() { return declarationNames(this).length; }
        item(index) { return declarationNames(this)[Number(index)>>>0] ?? ""; }
        *[Symbol.iterator]() {
            yield* declarationNames(this);
        }
        getPropertyValue(name) {
            if (readOnlyStyles.has(this)) return measuredValue(declarationsByView.get(this),String(name));
            const value=declarationsByView.get(this)[inlineKey][jsName(String(name))];
            return value?.replace(important,"") ?? "";
        }
        getPropertyPriority(name) {
            if (readOnlyStyles.has(this)) return "";
            const value=declarationsByView.get(this)[inlineKey][jsName(String(name))];
            return important.test(value) ? "important" : "";
        }
        setProperty(name,value,priority="") {
            if (readOnlyStyles.has(this)) readOnlyStyle();
            setInline(declarationsByView.get(this),jsName(String(name)),value,priority);
        }
        removeProperty(name) {
            const old=this.getPropertyValue(name);
            this.setProperty(name,"");
            return old;
        }
    }
    globalThis.CSSStyleDeclaration=window.CSSStyleDeclaration=CSSStyleDeclaration;
    globalThis.CSSStyleProperties=window.CSSStyleProperties=CSSStyleDeclaration;
    Object.defineProperties(element,{
        [inlineKey]:{get() { return this[storeKey] ?? emptyStyle; }},
        [inlineText]:{get() { return this[storeKey] ? serializeInline(this[storeKey]) : null; }},
        style:{
            get() {
                let view=styleViews.get(this);
                if (!view) styleViews.set(this,view=new CSSStyleDeclaration(this));
                return view;
            },
            set(source) { assignInline(this,source); }
        }
    });
)STYLE"
