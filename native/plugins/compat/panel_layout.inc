// SPDX-License-Identifier: Apache-2.0
// Evaluated once per styled document. Only the runtime holds this closure.
R"panel(((nativeColor,wrappedHeight,nativeFamily,localImage,nativeFilter,shadowFor) => {
    let defaults = {
        "--background-base-low": "#242429", "--background-base-lower": "#1c1c1f", "--brand-500": "#5865f2",
        "--text-strong": "#f2f3f5", "--text-default": "#dbdee1",
        "--text-voice-connected": "var(--text-positive,var(--status-positive,#46a46d))",
        "--text-subtle": "#b5bac1", "--primary-400": "#80848e",
        // Local defaults for theme variables normally supplied by the host.
        "--radius-none": "0px", "--radius-xxs": "2px", "--radius-xs": "4px", "--radius-sm": "8px",
        "--radius-md": "12px", "--radius-lg": "16px", "--radius-xl": "24px", "--radius-round": "4096px",
        "--card-background-default": "#303036", "--card-secondary-bg": "#ffffff0d",
        "--interactive-icon-default": "#b5bac1", "--interactive-icon-hover": "#fff",
        "--status-danger": "#f23f43", "--interactive-icon-active": "#f2f3f5", "--background-mod-strong": "#ffffff26",
        "--input-background-default": "#1a1a1e", "--border-subtle": "#ffffff14", "--font-code": "monospace"
    };
    // Native dark defaults. Plugin and user CSS variables override these.
    for (const [name, base, over, text] of [
        ["primary","#5865f2","#4752c4","#fff"],
        ["secondary","#4e5058","#6d6f78","#fff"],
        ["critical-primary","#da373c","#a12828","#fff"],
        ["critical-secondary","#4e5058","#a12828","#ff7d82"],
        ["overlay-primary","#fff","#e3e5e8","#232428"],
        ["connected","#248046","#1a6334","#fff"]
    ]) {
        const prefix="--control-"+name;
        defaults[prefix+"-background-default"]=base;
        defaults[prefix+"-background-hover"]=over;
        defaults[prefix+"-text-default"]=defaults[prefix+"-text-hover"]=text;
    }
    // The resolved native palette is below plugin CSS in the cascade. Retire
    // the complete set on reset, including aliases no longer supplied.
    // Discord themes and plugin modules can use names from different
    // versions. A declaration supplies its counterpart in this scope only
    // when that name was not also declared. Preserve spelling and priority.
    const colorPeer=Object.create(null);
    for (const [older,current] of [
        ["--interactive-normal","--interactive-icon-default"],
        ["--interactive-hover","--interactive-icon-hover"],
        ["--interactive-active","--interactive-icon-active"],
        ["--text-normal","--text-default"],
        ["--header-primary","--text-strong"],
        ["--text-muted","--text-subtle"],
        ["--background-primary","--background-base-low"],
        ["--background-secondary","--background-base-lower"],
        ["--background-tertiary","--background-base-lowest"],
        ["--background-floating","--background-surface-high"],
        ["--brand-experiment","--brand-500"],
        ["--input-background","--input-background-default"],
        ["--background-modifier-hover","--background-mod-subtle"],
        ["--background-modifier-active","--background-mod-normal"],
        ["--background-modifier-selected","--background-mod-strong"],
        ["--button-filled-brand-background","--control-primary-background-default"],
        ["--button-filled-brand-background-hover","--control-primary-background-hover"],
        ["--button-secondary-background","--control-secondary-background-default"],
        ["--button-secondary-background-hover","--control-secondary-background-hover"]
    ]) {
        colorPeer[older]=current;
        colorPeer[current]=older;
    }
    function mirrorPalette(tokens) {
        for (const name of Object.keys(tokens)) {
            const peer=colorPeer[name];
            if (peer && !Object.hasOwn(tokens,peer)) tokens[peer]=tokens[name];
        }
    }
    mirrorPalette(defaults);
    const baseDefaults = defaults;
    const paletteKey = Symbol.for("betterphoenix.palette");
    const overridesKey = Symbol.for("betterphoenix.paletteOverrides");
    let lastPalette, colorOverrides;
    function refreshPalette() {
        const palette = document[paletteKey];
        // A reset can leave the base palette untouched.
        colorOverrides = document[overridesKey];
        if (palette === lastPalette) return;
        lastPalette = palette;
        defaults = Object.create(baseDefaults);
        if (!palette) return;
        Object.assign(defaults, palette);
        const alias = (token, ...names) => {
            if (palette[token]) for (const name of names) defaults[name] = palette[token];
        };
        alias("--text-default", "--text-strong", "--interactive-icon-active", "--interactive-icon-hover");
        alias("--text-muted", "--text-subtle", "--interactive-icon-default", "--primary-400");
        alias("--background-floating", "--card-background-default", "--control-secondary-background-default");
        alias("--brand-500", "--control-primary-background-default", "--text-link");
        const brand = palette["--brand-500"];
        if (brand) {
            const rgb = brand.slice(1,7).match(/../g).map(hex => parseInt(hex,16));
            const light = rgb[0]*299 + rgb[1]*587 + rgb[2]*114 > 145000;
            defaults["--control-primary-background-hover"] = "color-mix(in srgb," + brand + " 86%,black)";
            defaults["--control-primary-text-default"] = defaults["--control-primary-text-hover"] =
                light ? "#111214" : "#ffffff";
        }
        mirrorPalette(defaults);
    }
    let sheet, userSheet, rules, scrollbarRules, hoverSelectors, hits = [], hover, popupRoot, styleRoot;
    // The open path holds the parent menu items, never plugin actions.
    const menuViewport={left:false,below:2048,width:2048,height:2048};
    let menuPath=[], column=0, columnWidth=0, selectedRange=0;
    // Keep each column's scroll offset with the actual menu node. A new
    // branch gets a fresh offset. The owner of a long list can still reach
    // every item by keyboard even while it is outside the painted region.
    const menuOffsets=new WeakMap(), menuBoxes=[];
    function menuHeight(item) {
        return Math.min(item.outerH,Math.max(48,Math.min(640,menuViewport.height-12)));
    }
    function drawMenu(item,x,y,w,ops,path) {
        const h=menuHeight(item), limit=Math.max(0,item.outerH-h);
        const offset=Math.min(limit,menuOffsets.get(item.node)??0);
        menuBoxes[column]={node:item.node,x,y,w,h,limit,offset};
        if (limit) ops.push([9,x,y,w,h]);
        draw(item,x,y-offset,ops,path);
        if (limit) {
            ops.push([10]);
            drawScrollbars({width:w,page:h,limit,top:offset,wheel:true},x,y,item,ops,3);
        } else menuOffsets.delete(item.node);
        return h;
    }
    function menuRegion(hit) {
        const box=menuBoxes[hit.column];
        if (!box?.limit) return hit;
        const rect=visiblePart(box,hit.x,hit.y,hit.w,hit.h);
        return rect && {...hit,...rect};
    }
    function menuSelect(hit) {
        if (!hit) return;
        setHover(hit.path);
        const box=menuBoxes[hit.column];
        if (!box?.limit) return;
        const delta=hit.y<box.y+4 ? hit.y-box.y-4 :
            Math.max(0,hit.y+hit.h-(box.y+box.h)+4);
        if (delta) {
            menuOffsets.set(box.node,Math.max(0,Math.min(box.limit,box.offset+delta)));
            paint(columnWidth,true,userSheet,frameTime,true);
        }
    }
    const inlineStyleKey=Symbol.for("betterphoenix.inline");
    const recordBox=globalThis.document?.[Symbol.for("betterphoenix.box")];
    const finishLayout=globalThis.document?.[Symbol.for("betterphoenix.layout")];
    const surface={revision:0,dx:0,dy:0,root:null};
    let dropTargets=[];
    function translate(ops,dx,dy) {
        for (const op of ops) {
            if (op[0]===4 || op[0]===5 || op[0]===10) continue; // no coordinates
            op[1]+=dx;
            op[2]+=dy;
        }
        for (const hit of hits) { hit.x+=dx; hit.y+=dy; }
        for (const area of dropTargets) { area.x+=dx; area.y+=dy; }
        surface.dx+=dx;
        surface.dy+=dy;
    }
    function setHover(path) {
        if (selectedRange && path?.length && controlIds.get(path[0])!==selectedRange) selectedRange=0;
        hover=path;
        document.hoveredElements=path ? new WeakSet(path) : undefined;
    }
    const activeKey=Symbol.for("betterphoenix.active");
    let pressedNodes, activeRules=false;
    function setPressed(id) {
        const path=id ? hits.find(h=>h.pointerId===id)?.path : undefined;
        if (!path && !pressedNodes) return false;
        if (document[activeKey]===pressedNodes) delete document[activeKey];
        pressedNodes=path ? new WeakSet(path) : undefined;
        if (pressedNodes) document[activeKey]=pressedNodes;
        return activeRules;
    }
    const controlIds = new WeakMap();
    let nextControlId = 1, focused = null;
    const menuCss = [
        ".bp-menu{background:var(--background-floating,var(--background-base-low));padding:8px;border-radius:10px;color:var(--text-strong);font-size:14px;}",
        ".bp-menu-item{display:flex;gap:10px;align-items:center;padding:8px 10px;border-radius:5px;}",
        ".bp-menu-item:hover{background:var(--background-mod-subtle,#3b3b43);color:var(--interactive-icon-hover);}",
        ".bp-menu-hint{font-size:12px;color:var(--text-subtle);}",
        ".bp-menu-control{padding:8px 10px 4px;}",
        ".bp-menu-separator{height:1px;background:var(--background-modifier-accent,var(--border-subtle));margin:4px 6px;}"
    ].join("\n");
    const sides = ["top", "right", "bottom", "left"];
)panel"
#include "panel_lengths.inc"
#include "panel_border.inc"
#include "panel_shadow.inc"
#include "panel_background.inc"
R"panel(    // Horizontal writing mode. A logical rule and a physical rule must
    // compete for the same longhand, even across !important and inline CSS.
    // Only declarations using the inline axis need a second expansion.
    function axisEdges(axis,rtl) {
        return axis==="block" ? [0,2] : rtl ? [1,3] : [3,1];
    }
    function splitEdges(raw,count) {
        if (!raw) return [];
        const words=sideLengths(raw);
        if (!words.length || words.length>count) return [];
        const [t,r=t,b=t,l=r]=words;
        return [t,r,b,l];
    }
    function setOffsets(style,name,value,rtl) {
        const match=/^(margin|padding|inset)(?:-(inline|block)(?:-(start|end))?)?$/.exec(name);
        if (!match) return false;
        const [,type,axis,part]=match;
        const edges=axis ? axisEdges(axis,rtl) : [0,1,2,3];
        const count=part ? 1 : edges.length;
        // var(--gap) may expand to a complete pair/list. Reserve the cascade
        // slot for each side before resolving that element's variables.
        const defer=count>1 && value.includes("var(");
        const words=defer ? null : splitEdges(value,count);
        for (let i=0;i<edges.length;i++) {
            if (part && i!==+(part==="end")) continue;
            const key=(type==="inset" ? "" : type+"-")+sides[edges[i]];
            if (defer) style[key]={offsets:value,count,i};
            else if (words.length) style[key]=words[part ? 0 : i];
        }
        return true;
    }
    function declarations(entries,rtl=false) {
        const normal=Object.create(null), important=Object.create(null);
        let directional=false;
        for (let [name, value] of entries) {
            if (value == null) continue;
            name = name.trim();
            if (value === "" && !name.startsWith("--")) continue;
            if (!name.startsWith("--")) name=name.replace(/[A-Z]/g, c => "-" + c.toLowerCase());
            value = String(value).trim();
            const result=/!important$/i.test(value) ? important : normal;
            value=value.replace(/\s*!important$/i,"");
            if (name==="overflow" && !value.includes("var(")) {
                const [x,y=x]=value.split(/\s+/,2);
                result["overflow-x"]=x;
                result["overflow-y"]=y;
            }
            if (name==="overscroll-behavior" && !value.includes("var(")) {
                const [x,y=x]=value.split(/\s+/,2);
                result["overscroll-behavior-y"]=y;
            }
            if (name.endsWith("-size")) {
                const size=/^((?:min-|max-)?)(inline|block)-size$/.exec(name);
                if (size) name=size[1]+(size[2]==="inline" ? "width" : "height");
            }
            if (name.includes("-inline") || name.startsWith("border-start-") || name.startsWith("border-end-"))
                directional=true;
            if ((name.startsWith("border") || name.startsWith("outline")) && setBorder(result,name,value,rtl)) continue;
            if ((name==="box-shadow" || name==="text-shadow") && !value.includes("var(") &&
                !shadowParts(value,name==="text-shadow")) continue;
            if (name==="flex" && !value.includes("var(")) { flexDeclaration(result,value); continue; }
            // white-space and text-wrap set the same wrapping longhand.
            // Resolve their order before inheritance, including !important.
            if (name==="white-space" || name==="text-wrap") {
                const mode=value==="nowrap" || value==="pre" ? "nowrap" :
                    /^(?:normal|wrap|pre-wrap|pre-line|break-spaces)$/.test(value) ? "wrap" : undefined;
                if (mode) result["text-wrap-mode"]=mode;
            }
            if (name==="background") {
                result["background-clip"]="border-box";
                // Reserve each longhand's cascade slot before resolving var().
                // A later declaration can still override just the size or tint.
                if (value.includes("var(")) {
                    const deferred={background:value};
                    for (const key of backgroundKeys) result[key]=deferred;
                } else Object.assign(result,backgroundParts(value));
                continue;
            }
            if ((name.startsWith("margin") || name.startsWith("padding") || name.startsWith("inset")) &&
                setOffsets(result,name,value,rtl)) continue;
            if (name==="gap") {
                const lengths=sideLengths(value);
                if (!lengths.length || lengths.length>2) continue;
                const [row,col=row]=lengths;
                result["row-gap"]=row;
                result["column-gap"]=col;
            } else result[name] = value;
        }
        const props={normal, important:Reflect.ownKeys(important).length ? important : null};
        if (!rtl && directional) props.rtl=declarations(entries,true);
        return props;
    }
)panel"
#include "media_queries.inc"
#include "selectors.inc"
#include "panel_grid.inc"
#include "panel_flex.inc"
R"panel(    const matcher=createSelectorEngine(()=>styleRoot,()=>focused,node=>hover?.includes(node),true,
        node=>pressedNodes?.has(node));
    // Pseudo-elements only participate in the stylesheet cascade.
    function styleRule(raw) {
        const suffix=/(::(?:placeholder|-moz-placeholder|-webkit-input-placeholder)|::?(before|after)|::-webkit-scrollbar(?:-(thumb|track-piece|track|corner))?(?::(vertical|horizontal))?)$/.exec(raw);
        if (!suffix) return matcher.compile(raw);
        const subject=raw.slice(0,suffix.index);
        const origin=matcher.compile(!subject || /[\s>+~]$/.test(subject) ? subject+"*" : subject);
        if (suffix[1].startsWith("::-webkit-scrollbar"))
            return origin && {...origin,score:origin.score+1+(suffix[4]?1024:0),bar:suffix[3]||"bar",axis:suffix[4]};
        return origin && {...origin,score:origin.score+1,side:suffix[2],placeholder:!suffix[2]};
    }
    function parse(css,limit=512,previous) {
        const result = [], cache = new Map();
        // A plugin may add or remove a style element on each tab change.
        // Retain just this sheet's static selectors and declaration blocks.
        // Rebuild the cascade and media conditions, including all limits.
        const blocks=previous && new Map();
        if (previous) result.reuse={selectors:cache,blocks};
        function selector(raw) {
            if (!cache.has(raw)) cache.set(raw,previous?.selectors?.has(raw) ?
                previous.selectors.get(raw) : styleRule(raw));
            return cache.get(raw);
        }
        let definition=null, offsets=null;
        function emit(selectors, body) {
            if (definition) {
                if (offsets && body.length) addFrame(definition,offsets,body);
                return;
            }
            if (!selectors.length || !body.length) return;
            const key=blocks && JSON.stringify(body);
            let props=blocks && (blocks.get(key) ?? previous.blocks?.get(key));
            if (!props) props=declarations(body.filter(d => d.includes(":")).map(d => {
                const i = d.indexOf(":");
                return [d.slice(0,i), d.slice(i+1)];
            }));
            if (blocks) blocks.set(key,props);
            for (const raw of selectors) {
                if (result.length >= limit) throw Error("Too many panel selectors");
                const rule=selector(raw);
                if (rule) result.push({...rule,props,media});
            }
        }
        // Keep declarations before and after nested rules in source order.
        // Grouped parents contribute their strongest specificity. An unknown
        // at-rule never promotes its descendants into the surrounding panel.
        const stack = [], roots=new Map();
        let selectors = [], body = [], start = 0, expanded = 0, media=null, depth=0, tests=0;
        css = css.replace(/\/\*[\s\S]*?\*\//g,"");
        const tokens = /"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|url\([^\s"'(){}]*\)|[{};]/gi;
        for (const token of css.matchAll(tokens)) {
            const ch=token[0];
            if (ch.length!==1) continue;
            const part=css.slice(start,token.index).trim();
            start=token.index+1;
            if (ch!=="{" && part) body.push(part);
            if (ch===";") continue;
            emit(selectors,body);
            body=[];
            if (ch==="}") {
                ({selectors, media, depth, definition, offsets}=stack.pop() ?? {selectors:[],media:null,depth:0});
                continue;
            }
            if (stack.length>=16) throw Error("Panel CSS nesting is too deep");
            stack.push({selectors,media,depth,definition,offsets});
            if (definition) {
                offsets=offsets ? [] : frameOffsets(part);
                continue;
            }
            const frameName=depth===0 && /^@(?:-webkit-)?keyframes\s+([-_a-z][-\w]{0,127})$/i.exec(part);
            if (frameName) {
                definition={name:frameName[1],media,count:0,tracks:Object.create(null)};
                const frames=result.frames??=[];
                if (frames.length<128) frames.push(definition);
                continue;
            }
            if (/^@media(?:\s|\()/i.test(part)) {
                // Desktop compilation preserves order by wrapping individual
                // rules. Do not charge the same condition as a selector.
                const outer=media, groups=outer ? (outer.children??=new Map()) : roots;
                if (!groups.has(part)) {
                    if (++tests>limit) throw Error("Too many panel conditions");
                    const query=compileMediaQuery(part.slice(6).trim());
                    groups.set(part,outer ? {
                        needs:outer.needs|query.needs,
                        matches:(w,h,light,r)=>outer.matches(w,h,light,r) && query.matches(w,h,light,r)
                    } : query);
                }
                media=groups.get(part);
                continue;
            }
            const next=[];
            const nested=depth++>0;
            const scope=selectors.length>1 ? ":is("+selectors.join(",")+")" : selectors[0];
            if (!nested || (scope && depth<=7)) for (const raw of matcher.list(part)) {
                const child=raw.trim();
                if (!child || child.startsWith("@") || (nested && /^&[\w-]/.test(child))) {
                    next.length=0;
                    break;
                }
                const full=!nested ? child : child.startsWith("&") ? scope+child.slice(1) : scope+" "+child;
                if (++expanded>limit || full.length>2048) throw Error("Too many or oversized panel selectors");
                if (nested && !selector(full)) { next.length=0; break; }
                next.push(full);
            }
            selectors=next;
        }
        for (const definition of result.frames??[]) {
            definition.keys=Object.keys(definition.tracks);
            for (const key of definition.keys)
                definition.tracks[key]=Array.from(definition.tracks[key]).sort((a,b)=>a[0]-b[0]);
        }
        return result;
    }
    const invalid=Symbol("invalid custom property");
    function resolve(s, value, property) {
        if (!value?.includes("var(")) return value;
        const path=new Set(property ? [property] : []);
        let remaining=64, cycle;
        // Keep malformed syntax and budget failures distinct from a
        // missing or cyclic custom property, which can use a fallback.
        function expand(input,depth) {
            if (depth>24 || input.length>2048) return null;
            let out="", pos=0;
            while (true) {
                const start=input.indexOf("var(",pos);
                if (start<0) break;
                if (--remaining<0) return null;
                let end=start+4, level=1;
                for (;end<input.length;end++) {
                    if (input[end]==="(") level++;
                    if (input[end]===")" && !--level) break;
                }
                if (end===input.length) return null;
                const body=input.slice(start+4,end), comma=body.indexOf(",");
                let name=(comma<0 ? body : body.slice(0,comma)).trim();
                if (!/^--[\w-]+$/.test(name)) return null;
                // Also cover var() in the declaring element, before child
                // inheritance. Keep a reference to an inherited peer valid.
                const peer=colorPeer[name];
                if (peer && !Object.hasOwn(s,name) && Object.hasOwn(s,peer) && !path.has(peer)) name=peer;
                let replacement=invalid;
                if (s[name]!=null) {
                    if (path.has(name)) {
                        cycle=name;
                        return invalid;
                    }
                    path.add(name);
                    replacement=expand(s[name],depth+1);
                    path.delete(name);
                }
                if (replacement===invalid) {
                    if (cycle && cycle!==name) return invalid;
                    cycle=undefined;
                    if (comma<0) return invalid;
                    replacement=expand(body.slice(comma+1).trim(),depth+1);
                    if (replacement===invalid) return invalid;
                }
                if (replacement==null) return null;
                out+=input.slice(pos,start)+replacement;
                if (out.length>2048) return null;
                pos=end+1;
            }
            out+=input.slice(pos);
            return out.length<=2048 ? out : null;
        }
        const result=expand(value,0);
        return result===invalid ? "" : result ?? "";
    }
    function pixels(v, em, basis, fallback=0) {
        // Most panel edges and constraints are unspecified. Avoid parsing
        // defaults and common fixed sizes in every layout pass.
        if (v==null || v==="" || v==="auto") return fallback;
        if (typeof v !== "string")
            return Number.isFinite(v) ? Math.max(-4096,Math.min(4096,v)) : fallback;
        if (v==="0" || v==="0px") return 0;
        if (v.endsWith("px")) {
            const n=parseFloat(v);
            return Number.isFinite(n) ? Math.max(-4096,Math.min(4096,n)) : fallback;
        }
        if (v.includes("(")) return mathPixels(v,em,basis) ?? fallback;
        const n=parseFloat(v);
        if (!Number.isFinite(n)) return fallback;
        const unit=v.endsWith("%") ? "%" : v.endsWith("rem") ? "rem" :
            v.endsWith("vmax") || v.endsWith("vmin") ? v.slice(-4) : v.slice(-2);
        const value=lengthUnit(n,unit,em,basis);
        return Math.max(-4096,Math.min(4096,value));
    }
    // Cache repeated labels across animation frames. Limit new font work per frame.
    const scrollPositions=new WeakMap();
    let dialog, scroll, revealFocus;
    function scrollKey(key,x,y) {
        const page=Math.max(24,scroll.page-32);
        const target=key==="PageUp" ? scroll.top-page : key==="PageDown" ? scroll.top+page :
            key==="WheelUp" ? scroll.top-54 : key==="WheelDown" ? scroll.top+54 : null;
        if (target===null) return;
        revealFocus=false;
        if (!scrollList(key,x-surface.dx,y-surface.dy))
            scroll.top=Math.max(0,Math.min(scroll.limit,target));
        setHover(undefined);
        return true;
    }
    const families=new Map();
    let lookups=0;
    function faceOf(value) {
        if (!value || value.length>512) return "";
        if (value==="monospace" || value==="ui-monospace") return "monospace";
        if (families.has(value)) return families.get(value);
        if (++lookups>12 || !nativeFamily) return "";
        const name=nativeFamily(value)||"";
        if (families.size>=64) families.delete(families.keys().next().value);
        families.set(value,name);
        return name;
    }
    function typeface(style,vars,tag,parent) {
        const declared=style["font-family"];
        if (declared && declared!=="inherit" && declared!=="unset") return faceOf(declared);
        if (!declared && (tag==="CODE" || tag==="PRE")) return faceOf(vars["--font-code"]||"monospace");
        if (!declared && /^H[1-6]$/.test(tag) && vars["--font-display"]) return faceOf(vars["--font-display"]);
        return parent?.face ?? faceOf(vars["--font-primary"]);
    }
    const textHeights=new Map();
    let measures=0;
    function wrap(item,text,width,intrinsic=false) {
        // Request the advance without the per-run ink margin. All ASCII
        // tokens of the same font share one measurement rounded up by GDI+.
        if (item.mono && !item.tracking && /^[\x20-\x7e]+$/.test(text)) {
            const sample=measureRun(item,"M".repeat(16),2048,true,true);
            if (sample>0) {
                const natural=sample*text.length/16;
                if (intrinsic) return natural;
                if (natural<=width) return;
            }
        }
        return measureRun(item,text,width,intrinsic);
    }
    function measureRun(item,text,width,intrinsic,advance=false) {
        const key=[!!dialog,intrinsic,advance,width,item.fs,item.weight,item.face,item.mono,item.italic,item.tracking,text].join("|");
        if (textHeights.has(key)) return textHeights.get(key);
        if (++measures>32) return;
        const height=wrappedHeight(text,width,item.fs,item.mono,item.weight>=600,intrinsic,!!dialog,advance,item.face,item.italic,item.tracking??0);
        if (textHeights.size>=64) textHeights.delete(textHeights.keys().next().value);
        textHeights.set(key,height);
        return height;
    }
    const colors=new Map();
    function color(v) {
        if (!v || v.length>512) return;
        if (v==="transparent") return 0;
        if (colors.has(v)) return colors.get(v);
        let result;
        if (v[0]==="#") {
            if (!/^#(?:[\da-f]{3,4}|[\da-f]{6}|[\da-f]{8})$/i.test(v)) return;
            const hex = v.length<=5 ? v.slice(1).replace(/./g,"$&$&") : v.slice(1);
            result=parseInt((hex.slice(6)||"ff")+hex.slice(0,6),16);
        } else result=/^(?:[a-z]{3,20}$|(?:rgba?|hsla?|oklab|oklch|color-mix)\()/i.test(v) ? nativeColor(v) : undefined;
        if (colors.size>=256) colors.clear();
        colors.set(v,result);
        return result;
    }
)panel"
#include "panel_motion.inc"
#include "panel_keyframes.inc"
#include "panel_date.inc"
#include "panel_generated.inc"
R"panel(    const hostText=new Set(["color","font-family","font-size","font-weight","font-style","line-height","letter-spacing","text-align","text-transform","text-shadow"]);
    // Only rules that match through the virtual host class are restricted
    // to inherited styling. Preserve the plugin's own layout and inline CSS.
    // Host backgrounds are already painted once by the native base below.
    function assignRule(target,source,host) {
        if (!host) return Object.assign(target,source);
        for (const key of Object.keys(source))
            if (key.startsWith("--") || hostText.has(key)) target[key]=source[key];
    }
    function textStyle(to,style,vars,tag,parent) {
        const base=parent?.fs ?? 16;
        const face=typeface(style,vars,tag,parent);
        to.fs=Math.max(1,Math.min(128,pixels(style["font-size"],base,base,base)));
        // Relative spacing inherits as a computed length, even if a child
        // changes its own font size. Keep ordinary runs on the GDI+ path.
        const gap=style["letter-spacing"];
        if (gap==null || gap==="inherit" || gap==="unset") {
            if (parent?.tracking) to.tracking=parent.tracking;
        } else if (gap!=="normal" && !gap.includes("%")) {
            to.tracking=Math.max(-64,Math.min(64,pixels(gap,to.fs,0)));
        }
        // A unitless line height is inherited as a factor. Percentages
        // and relative lengths resolve once, against the declaring font.
        const height=style["line-height"];
        if (height==null || height==="inherit" || height==="unset") {
            if (parent?.lineScale!=null) to.lineScale=parent.lineScale;
            else if (parent?.lineSize!=null) to.lineSize=parent.lineSize;
        } else if (/^(?:\d*\.)?\d+$/.test(height)) {
            const factor=Number(height);
            if (factor<=16) to.lineScale=factor;
        } else if (/(?:px|rem|em|%|vw|vh|vmin|vmax|\))$/.test(height)) {
            const length=pixels(height,to.fs,to.fs,-1);
            if (length>=0) to.lineSize=length;
        }
        to.fg=color(style.color) ?? parent?.fg ?? color(defaults["--text-default"]);
        if (style["text-shadow"] || parent?.textShadows)
            to.textShadows=textShadows(style["text-shadow"],to.fs,parent);
        to.weight=Number(style["font-weight"]) || (style["font-weight"]==="normal" ? 400 :
            style["font-weight"]==="bold" || tag==="B" || tag==="STRONG" ? 700 : parent?.weight||400);
        to.face=face;
        to.mono=face==="monospace";
        to.italic=style["font-style"]!=="normal" && (style["font-style"]==="italic" ||
            style["font-style"]==="oblique" || tag==="EM" || tag==="I" || !!parent?.italic);
        to.underline=style["text-decoration"]==="underline"||parent?.underline;
    }
    function hintText(parent,normal,priority) {
        const style=Object.assign(Object.create(parent.vars),normal,priority);
        for (const k of Object.keys(style)) if (!k.startsWith("--")) style[k]=computedValue(style,k);
        const hint={};
        textStyle(hint,style,parent.vars,"",parent);
        if (style.opacity) {
            const n=Number.parseFloat(style.opacity)/(style.opacity.endsWith("%")?100:1);
            if (Number.isFinite(n))
                hint.fg=(hint.fg&0xffffff)+Math.round((hint.fg>>>24)*Math.min(1,Math.max(0,n)))*16777216;
        }
        return hint;
    }
    // React owns its internal visibility flag independently of HTML props.
    function hiddenNode(node) {
        return node.hidden || node.props?.hidden || node.tagName==="AUDIO" || node.tagName==="TEMPLATE" || node.tagName==="STYLE" ||
            (node.tagName==="INPUT" && (node.props?.type??node.type)==="hidden");
    }
    function hasHint(node) {
        const field=node.props||node;
        return dialog && (node.tagName==="INPUT" || node.tagName==="TEXTAREA") &&
            field.placeholder && !String(field.value??node.value??field.defaultValue??"");
    }
    let imageFrame;
    const imageFit=["fill","contain","cover","none","scale-down"];
    // Percentages use the space left over after object-fit (negative for
    // a crop). The renderer knows the intrinsic dimensions of media covers.
    function imagePosition(raw,fs,background=false) {
        if (!raw || raw.length>512) return;
        const parts=raw.trim().toLowerCase().split(/\s+/);
        const x=v=>v==="left" || v==="right", y=v=>v==="top" || v==="bottom";
        const offset=v=>/^(?:0|-?(?:\d+\.?\d*|\.\d+)(?:%|px|em|rem))$/.test(v) && Math.abs(parseFloat(v))<=4096;
        const pair=(v,reverse=false)=>{
            const anchor=reverse ? 1 : 0, dir=reverse ? -1 : 1;
            return v.endsWith("%") ? [anchor+dir*parseFloat(v)/100,0] : [anchor,dir*pixels(v,fs,0)];
        };
        let [a,b,c,d]=parts;
        if (background && parts.length===3) {
            const axis=(keyword,delta)=>keyword==="center" && delta==null ? [.5,0] :
                (x(keyword) || y(keyword)) && (delta==null || offset(delta)) ?
                    pair(delta??"0",keyword==="right" || keyword==="bottom") : null;
            const first=offset(b), other=first ? c : b;
            const p=axis(a,first ? b : null), q=axis(other,first ? null : c);
            if (!p || !q || x(a) && x(other) || y(a) && y(other)) return;
            return y(a) || x(other) ? [...q,...p] : [...p,...q];
        }
        if (parts.length===4) {
            if (y(a) && x(c)) [a,b,c,d]=[c,d,a,b];
            if (x(a) && y(c) && offset(b) && offset(d)) return [...pair(b,a==="right"),...pair(d,c==="bottom")];
            return;
        }
        if (parts.length>2) return;
        b??="center";
        if ((a==="center" || y(a)) && (b==="center" || x(b))) [a,b]=[b,a];
        if (!(x(a) || a==="center" || offset(a)) || !(y(b) || b==="center" || offset(b))) return;
        const axis=v=>v==="center" ? [.5,0] : x(v) || y(v) ? [+(v==="right" || v==="bottom"),0] : pair(v);
        return [...axis(a),...axis(b)];
    }
    // Transform only the display run. Both intrinsic measurement and
    // painting must see the same glyphs without changing plugin DOM text.
    function displayRun(text,transform) {
        if (!text || !transform || transform==="none") return text;
        if (transform==="uppercase") return text.toUpperCase().slice(0,2048);
        if (transform==="lowercase") return text.toLowerCase().slice(0,2048);
        if (transform==="capitalize") return text.replace(/(\p{L})[\p{L}\p{M}\p{N}'’]*/gu,
            (word,first)=>first.toUpperCase()+word.slice(first.length)).slice(0,2048);
        return text;
    }
)panel"
R"panel(    function tree(node, parent, depth, budget, generated,flowDirection) {
        if (depth>48 || --budget.nodes<0) throw Error("Panel tree limit");
        if (hiddenNode(node)) return;
        const style = generated ?? Object.create(parent?.vars ?? defaults);
        const dir=node.props?.dir ?? node.dir;
        const inheritedRTL=!!parent?.rtl;
        const defaultRTL=dir==="rtl" || (dir!=="ltr" && inheritedRTL);
        const useRTL=flowDirection ?? defaultRTL;
        let directional=false;
        if (node.tagName==="SVG" || node.tagName==="IMG" || node.tagName==="CANVAS") for (const dim of ["width","height"]) {
            const value=node.tagName==="CANVAS" ? node[dim] : node.props?.[dim] ?? (node.tagName==="IMG" ? node[Symbol.for("betterphoenix.imageAttribute")]?.(dim) : null);
            if (value!=null) style[dim]=String(value);
        }
        if (node.props?.opacity!=null && ["SVG","PATH","G","RECT","CIRCLE"].includes(node.tagName))
            style.opacity=String(node.props.opacity);
        const showHint=hasHint(node);
        let priority,hint,hintPriority,leading,trailing;
        const slot=(node.slot==="accountPanel" || node.slot==="voiceStatus") && node.parentNode===styleRoot;
        if (slot && node.slot==="voiceStatus") {
            // A status line normally inherits the surrounding compact text.
            // The original component owns its contents and text color.
            style["font-size"]="13px";
            style["line-height"]="16px";
            style["padding-left"]=style["padding-right"]="12px";
            style["padding-top"]=style["padding-bottom"]="3px";
        }
        const scope=parent?.childScope;
        if (!generated) for (const r of (scope?.rules??rules)(node)) if ((!r.placeholder || showHint) && r.test(node)) {
            if (r.side) {
                if (node.nodeType!==1 || replaced.has(node.tagName) || (slot && !matcher.withoutSlot(r,node))) continue;
                if (r.side==="before") leading=addDecoration(leading,r.props);
                else trailing=addDecoration(trailing,r.props);
                continue;
            }
            if (r.placeholder) {
                Object.assign(hint ??= Object.create(null),r.props.normal);
                if (r.props.important) Object.assign(hintPriority ??= Object.create(null),r.props.important);
                continue;
            }
            const host=slot && !matcher.withoutSlot(r,node);
            const props=useRTL && r.props.rtl || r.props;
            if (r.props.rtl) directional=true;
            assignRule(style,props.normal,host);
            if (props.important) assignRule(priority ??= Object.create(null),props.important,host);
        }
        const entries=Object.entries(node[inlineStyleKey]??node.style??{});
        if (entries.length) {
            const props=declarations(entries);
            const inline=useRTL && props.rtl || props;
            if (props.rtl) directional=true;
            Object.assign(style,inline.normal,priority,inline.important);
        } else if (priority) Object.assign(style,priority);
        // A personal choice wins on the root only. Local variables on
        // descendants still belong to the original theme or component.
        if (!parent && colorOverrides) Object.assign(style,colorOverrides);
        if (style.display==="none") return;
        // Unchanged inherited variables share their parent's read-only
        // lookup chain. Only a local declaration needs a fresh scope.
        const inherited=parent?.vars ?? defaults;
        let vars=inherited;
        for (const k of Object.keys(style)) {
            if (k.startsWith("--")) {
                if (vars===inherited) vars=Object.create(inherited);
                const value=vars[k]=resolve(style,style[k],k) || null;
                const peer=colorPeer[k];
                if (peer && !Object.hasOwn(style,peer)) vars[peer]=value;
            } else style[k] = computedValue(style,k);
        }
        const rtl=style.direction==="rtl" || (style.direction!=="ltr" &&
            (style.direction==="inherit" ? inheritedRTL : defaultRTL));
        // A local override can follow the very property that depends on
        // it. Reapply only this node, once, before creating any children.
        if (directional && rtl!==useRTL && flowDirection==null) {
            budget.nodes++;
            return tree(node,parent,depth,budget,generated,rtl);
        }
        const alignText=style["text-align"] ?? parent?.alignText ?? "start";
        const item = {node,style,vars,rtl,alignText,tag:node.tagName,props:node.props||node,children:[],order:-budget.nodes,
            pointer:style["pointer-events"] ?? parent?.pointer,
            cursor:style.cursor ?? parent?.cursor,
            accent:style["accent-color"] ?? parent?.accent,
            scrollbarColor:style["scrollbar-color"] ?? parent?.scrollbarColor,
            wrapMode:style["text-wrap-mode"] ?? parent?.wrapMode,
            hidden:style.visibility==="hidden" || (style.visibility!=="visible" && parent?.hidden),
            inert:parent?.inert || !!(node.props||node).inert,
            align:alignText==="center" ? 1 : alignText==="right" ? 2 :
                alignText==="left" ? 0 : (alignText==="start")===rtl ? 2 : 0};
        if (scope) item.scope=item.childScope=scope;
        textStyle(item,style,vars,item.tag,parent);
        item.transform=style["text-transform"] ?? parent?.transform;
        inheritVector(item,parent?.vector);
        if (hint) item.hint=hintText(item,hint,hintPriority);
        applyMotion(item,parent);
        if (style.animation || style["animation-name"] || animationStates.has(node)) animateItem(item);
        item.border=borders(item);
        if (item.tag==="CANVAS" && !item.hidden && localImage) item.image=localImage(node,imageFrame??={});
        if (item.tag==="IMG" && !item.hidden) {
            const src=item.props.src ?? node.src;
            if (src==="betterphoenix:media/cover") item.cover=true;
            else if (localImage && typeof src==="string" && /^(?:blob:null\/|data:image\/)/i.test(src)) {
                item.image=localImage(src,imageFrame??={});
            }
        }
        if (item.tag==="SELECT" && node.options) {
            if ((budget.nodes-=node.options.length)<0) throw Error("Panel option limit");
            item.run=(Array.from(node.selectedOptions,option=>option.label).join(", ").slice(0,512)||" ")+"  \u25be";
            item.run=displayRun(item.run,item.transform);
            item.choice=true;
            return item;
        }
        // A label such as {count} followed by a literal is a single text
        // run. Keep the DOM intact for queries and React reconciliation.
        if (generated) { item.run=displayRun(node.textContent,item.transform); return item; }
        const shadow=shadowFor?.(node);
        const children=shadow ? shadow.childNodes : node.childNodes;
        if (shadow) item.childScope=shadowStyles(shadow,budget);
        const before=leading && decoration(item,"before",leading,depth,budget);
        const after=trailing && decoration(item,"after",trailing,depth,budget);
        if (before) item.children.push(before);
        // Only in-flow decorations turn the label into an anonymous inline
        // box. An absolute badge must not change the original text metrics.
        const split=(before && before.style.position!=="absolute") || (after && after.style.position!=="absolute");
        if (!split && children?.length && children.every(c=>c.nodeType===3)) {
            if ((budget.nodes-=children.length)<0) throw Error("Panel tree limit");
            item.run="";
            for (const child of children) {
                item.run+=String(child.textContent??"").slice(0,2048-item.run.length);
                if (item.run.length===2048) break;
            }
            item.run=displayRun(item.run,item.transform);
            if (after) item.children.push(after);
            return item;
        }
        // Only leaves paint their own text. Reading a container's public
        // textContent would measure every descendant again at each ancestor.
        item.run=shadow || children?.length ? "" : String(node.textContent??"").slice(0,2048);
        if (split && item.run) {
            // Some plugin element implementations store a label directly.
            const label=tree({nodeType:3,textContent:item.run},item,depth+1,budget);
            item.run="";
            if (label) item.children.push(label);
        }
        for (const child of children||[]) {
            if (popupRoot && item.props.role==="menuitem" && (child.props||child).role==="menu") {
                item.branch=true;
                if (menuPath.includes(node)) item.submenu=tree(child,item,depth+1,budget);
                continue;
            }
            // Whitespace between flex items generates no anonymous box.
            if (child.nodeType===3 && (style.display==="inline-flex" || style.display==="flex") &&
                !/[^\t\n\f\r ]/.test(child.textContent)) {
                if (--budget.nodes<0) throw Error("Panel tree limit");
                continue;
            }
            const c=tree(child,item,depth+1,budget);
            if (c) item.children.push(c);
        }
        item.run=displayRun(item.run,item.transform);
        if (after) item.children.push(after);
        // This is a private list of boxes. Keep the DOM, tab sequence, child
        // selectors and reconciliation in the plugin's original source order.
        orderItems(item);
        return item;
    }
    const inlineTags=new Set(["A","B","CODE","EM","I","KBD","S","SMALL","SPAN","STRONG","U"]);
    function inlineChild(item) {
        return item.node.nodeType===3 || (item.style.display
            ? ["inline","inline-block","inline-flex","inline-grid"].includes(item.style.display) : inlineTags.has(item.tag));
    }
    // A run can be nested under inline wrappers (for example a link
    // containing a strong label and an icon). Measure those children as
    // a group. Unknown block or flex widths keep the normal sizing path.
    function inlineWidth(item, available, depth=0, block=false) {
        if (depth>6 || (!block && !inlineChild(item))) return -1;
        const {style:s,fs}=item;
        // An inline flex row participates in its parent's text line. Size
        // its contents with the same bounded pass used for flex bases.
        if (s.display==="inline-flex" && !s.width && !s["flex-direction"]?.startsWith("column") &&
            item.children.length && item.children.every(c=>!c.style.width?.includes("%") &&
                !((c.tag==="IMG" || c.tag==="SVG" || c.tag==="CANVAS") && !c.style.width))) {
            const width=naturalWidth(item,available,false,depth);
            if (width>0) return Math.min(available,width);
        }
        const horizontal=key=>pixels(s[key+"-left"],fs,available)+pixels(s[key+"-right"],fs,available);
        let width=reservedWidth(item,available);
        if (width<0) {
            if (item.run) {
                const text=String(item.run).slice(0,2048);
                // Intrinsic measurements never wrap. A narrow text node
                // can appear at hundreds of different absolute insets.
                // Reuse its natural width and clamp it to available below.
                const basis=block && text.length<=16 && available>0 ? 2048 : available;
                width=wrap(item,text,basis,true) ?? -1;
            }
            else if (item.children.length && !["inline-flex","inline-grid"].includes(s.display)) {
                width=0;
                for (const child of item.children) {
                    if (child.style.position==="absolute") continue;
                    const childWidth=inlineWidth(child,available,depth+1);
                    if (childWidth<0) return -1;
                    width+=childWidth;
                }
            }
            // A marker or an empty highlighted parameter list contributes
            // no advance. An unknown width would force a whole new line.
            if (!item.run && !item.children.length && inlineTags.has(item.tag) &&
                (!s.display || s.display==="inline")) width=0;
            if (width<0) return -1;
            width+=horizontal("padding")+(item.border?.x??0);
        }
        return Math.min(available,width+horizontal("margin"));
    }
)panel"
R"panel(    // Resolve the grid once per table. Fixed and intrinsic columns reserve their
    // width across all sections. Percentage columns share the remaining space.
    // Leave merged cells and explicit flex/grid layouts to the normal flow.
    function tableColumns(table, inside) {
        if (!wrappedHeight || !inside) return;
        const rows=[];
        for (const child of table.children) {
            if (child.tag==="TR") rows.push(child);
            else if (["THEAD","TBODY","TFOOT"].includes(child.tag))
                for (const row of child.children) if (row.tag==="TR") rows.push(row);
        }
        const count=rows[0]?.children.length;
        if (!count || count>32) return;
        const widths=Array(count).fill(0), percent=Array(count).fill(0);
        for (const r of rows) {
            if (r.children.length!==count || (r.style.display && r.style.display!=="table-row")) return;
            for (let i=0;i<count;i++) {
                const c=r.children[i], cs=c.style;
                if ((c.tag!=="TD" && c.tag!=="TH") || cs.position==="absolute" ||
                    Number(c.props.colSpan??1)!==1 || Number(c.props.rowSpan??1)!==1) return;
                if (cs.width?.endsWith("%")) {
                    percent[i]=Math.max(percent[i],reservedWidth(c,inside));
                    continue;
                }
                const natural=inlineWidth(c,inside,0,true);
                if (natural<0) percent[i]=Math.max(percent[i],inside/count);
                else widths[i]=Math.max(widths[i],natural);
            }
        }
        const fixed=widths.reduce((a,b)=>a+b,0), fluid=percent.reduce((a,b)=>a+b,0);
        const remaining=Math.max(0,inside-fixed);
        for (let i=0;i<count;i++) {
            if (fixed>inside) widths[i]*=inside/fixed;
            else widths[i]+=remaining*(fluid ? percent[i]/fluid : 1/count);
        }
        for (const r of rows) r.columns=widths;
    }
)panel"
R"panel(    function layout(item, width, height, stretch, cellWidth) {
        const {node,tag,style:s,fs,children,props}=item;
        const px=(v,basis=width,fallback=0)=>pixels(v,fs,basis,fallback);
        const [mt,mr,mb,ml]=sides.map(k=>px(s["margin-"+k]));
        item.insets=sides.map((k,i)=>px(s["padding-"+k])+(item.border?.sizes[i]??0));
        const [pt,pr,pb,pl]=item.insets;
        const flex=s.display==="flex" || s.display==="inline-flex";
        const grid=s.display==="grid" || s.display==="inline-grid";
        const direction=s["flex-direction"];
        const reversed=flex && (direction==="row-reverse" || direction==="column-reverse");
        const row=flex ? direction!=="column" && direction!=="column-reverse" :
            !grid && (!!item.columns || (children.length>0 && children.every(inlineChild)));
        const reverse=reversed!==(row && item.rtl);
        const gap=px(s[row?"column-gap":"row-gap"]??s.gap??props.gap?.toString());
        let text=item.run;
        const img=tag==="IMG"||tag==="SVG"||tag==="CANVAS";
        const range=tag==="INPUT"&&props.type==="range";
        const radio=tag==="INPUT"&&props.type==="radio";
        const dateKind=dialog && tag==="INPUT" && dateKinds.get(props.type);
        if (dateKind) {
            const value=String(props.value??node.value??props.defaultValue??"");
            const valid=Number.isFinite(fieldNumber(dateKind,value));
            const hasSeconds=dateKind!==1 && (props.step==="any" || (Number(props.step)>0 && Number(props.step)%60!==0) ||
                (valid && value.length>(dateKind===2?5:16)));
            item.dateKind=dateKind;
            item.seconds=hasSeconds;
            const clock=hasSeconds ? "hh:mm:ss" : "hh:mm";
            text=valid ? value.replace("T"," ") : dateKind===1?"yyyy-mm-dd":dateKind===2?clock:"yyyy-mm-dd "+clock;
            if (!props.readOnly && (!value || valid)) item.field=value;
        } else if (dialog && (tag==="TEXTAREA" || (tag==="INPUT" && ["text","search","url","tel","email","number","hotkey"].includes(props.type??"text")))) {
            const value=String(props.value??item.node.value??props.defaultValue??"");
            text=(value||props.placeholder||"").slice(0,2048);
            if (!props.readOnly && props.maxLength!==0 && value.length<=4096) item.field=value;
        }
        if (dialog && tag==="INPUT" && props.type==="file" && props.onChange) {
            item.file=true;
            text=String(props.placeholder||"Choose a file…").slice(0,120);
        }
        const content=s["box-sizing"]==="content-box";
        const addW=content ? pl+pr : 0, addH=content ? pt+pb : 0;
        let h=boxLength(s.height,fs,height,addH,stretch??(radio ? 18 : 0));
        let w=cellWidth ?? boxLength(s.width,fs,width,addW,radio ? 18 : img&&h ? h : width-ml-mr);
        if (item.image) {
            const [nw,nh]=item.image;
            const intrinsic=h ? Math.max(0,h-pt-pb)*nw/nh : nw;
            if (cellWidth==null && (s.width==null || s.width==="auto"))
                w=Math.min(width-ml-mr,intrinsic+pl+pr);
        } else if (img && !h) h=w;
        w=Math.max(addW,boxLength(s["min-width"],fs,width,addW),
            Math.min(w,boxLength(s["max-width"],fs,width,addW,Infinity)));
        if (item.border) w=Math.max(w,pl+pr);
        if (item.image && !h && (s.height==null || s.height==="auto"))
            h=Math.max(0,w-pl-pr)*item.image[1]/item.image[0]+pt+pb;
        // Intrinsic sizing for a flex row of labels and fixed-width icons.
        if (row && s.width==="fit-content" && children.length && wrappedHeight) {
            let natural=pl+pr+gap*(children.length-1);
            for (const c of children) {
                const fixedWidth=reservedWidth(c,w);
                if (fixedWidth>=0) natural+=fixedWidth;
                else if (c.run) natural+=(wrap(c,c.run,w,true) ?? w)+(c.border?.x??0);
                else { natural=w; break; }
            }
            w=Math.min(w,natural);
        }
        const inside=Math.max(0,w-pl-pr);
        const flow=children.filter(c=>c.style.position!=="absolute");
        if (tag==="TABLE" && !grid && !flex) tableColumns(item,inside);
        const fixed=item.columns ?? flow.map(c=>{
            const cs=c.style;
            const size=reservedWidth(c,inside);
            if (size>=0) return size+pixels(cs["margin-left"],c.fs,inside)+pixels(cs["margin-right"],c.fs,inside);
            // Adjacent text nodes and inline marks take their measured width.
            // Keep flex children on their own sizing path.
            if (row && !flex && wrappedHeight) {
                const measured=inlineWidth(c,inside);
                if (measured>=0) return measured;
            }
            // A neutral wrapper around a fixed-size child has that
            // child's intrinsic width. Leave the rest for adjacent text.
            if (c.children.length===1 && !c.run && !cs.flex && !cs["flex-grow"]) {
                const child=c.children[0],style=child.style;
                if (style.position!=="absolute" && style.width && !style.width.includes("%")) {
                    const fixed=reservedWidth(child,inside);
                    if (fixed>=0) return fixed+(c.border?.x??0)+["left","right"].reduce((n,side)=>n+
                        pixels(cs["padding-"+side],c.fs,inside)+pixels(style["margin-"+side],child.fs,inside),0);
                }
            }
            if (c.image) {
                const fixedHeight=pixels(cs.height,c.fs,h,-1);
                return fixedHeight<0 ? Math.min(inside,c.image[0]) : fixedHeight*c.image[0]/c.image[1];
            }
            if (c.tag==="IMG"||c.tag==="SVG"||c.tag==="CANVAS") return pixels(cs.height,c.fs,h,-1);
            return -1;
        });
        const total=fixed.reduce((a,b)=>a+Math.max(0,b),0)+Math.max(0,flow.length-1)*gap;
        const space=Math.max(0,inside-total);
        const auto=fixed.filter(x=>x<0).length;
        let offset=0, stepGap=gap;
        if (row && !auto && flow.length) {
            const spacePair=distributeSpace(mainAxis(s,reversed),space,flow.length);
            offset=spacePair[0];
            stepGap+=spacePair[1];
        }
        const glyph=item.hint||item;
        const lineHeight=glyph.lineScale!=null ? Math.ceil(glyph.fs*glyph.lineScale) : glyph.lineSize;
        let used=text ? lineHeight??Math.ceil(glyph.fs*1.3) : range ? 24 : 0;
        if (text && !h && (lineHeight!=null || item.inlineRun || item.wrapMode==="wrap") &&
            s["text-overflow"]!=="ellipsis" && item.wrapMode!=="nowrap" && wrappedHeight) {
            const measured=wrap(item.hint||item,text,inside);
            if (measured) {
                item.wrap=true;
                used=Math.max(lineHeight??0,measured);
            }
        }
        // A flex container's direct text is an anonymous flex item. Its
        // position follows the main axis even when text-align is start.
        if (flex && row && text && !flow.length) {
            const alignment=mainAxis(s,reversed);
            if (alignment==="center") item.align=1;
            else if (reverse!==["end","flex-end"].includes(alignment)) item.align=2;
            else if (item.rtl) item.align=0;
        }
        const wrapInline=row && !flex && !item.columns && item.wrapMode!=="nowrap";
        let lineTop=0;
        const insideHeight=Math.max(0,h-addH);
        const gridHeight=grid ? gridLayout(item,flow,inside,insideHeight,pl,pt) : undefined;
        if (row && s.display==="inline-flex") item.flexIntrinsic=true;
        const lines=flex && row ? flexRows(item,flow,fixed,inside,insideHeight,pl,gap) : undefined;
        if (lines) used=lines.used;
        else if (gridHeight!=null) used=gridHeight;
        else if (!img) for (let i=0;i<flow.length;i++) {
            const c=flow[i];
            // Percentage widths use the containing block as their basis,
            // not the already resolved width from the sizing pass.
            const basis=c.style.width?.endsWith("%") || c.style["box-sizing"]==="content-box" ? inside : fixed[i];
            if (wrapInline && (fixed[i]>=inside || fixed[i]<0)) c.inlineRun=true;
            layout(c,row ? (fixed[i]<0 ? (wrapInline?inside:space/auto) : basis) : inside,insideHeight,undefined,item.columns?.[i]);
            if (wrapInline && offset>0 && offset+c.outerW>inside) {
                lineTop=used;
                offset=0;
            }
            const self=c.style["align-self"];
            const align=self && self!=="auto" ? self : s["align-items"];
            // Keep physical margins and relative translations on their own
            // side. Only mirror the space allocated for the outer box.
            if (reverse && !row) c.flowOffset=c.y;
            const remain=inside-c.outerW;
            const cross=row ? null : autoOffset(c.style["margin-left"],c.style["margin-right"],remain);
            c.x+=pl+(row ? (reverse ? remain-offset : offset) : cross ?? (align==="center" ? remain/2 :
                (align==="flex-end" || align==="end")!==item.rtl ? remain : 0));
            c.y+=pt+(row?lineTop:offset);
            if (row) {
                used=Math.max(used,lineTop+c.outerH);
                offset+=c.outerW+stepGap;
            } else {
                offset+=c.outerH+gap;
                used=offset-gap;
            }
        }
        if (item.columns) h=Math.max(h,used+pt+pb);
        if (!h && px(s.height,height,-1)!==0) h=used+pt+pb;
        h=Math.max(addH,boxLength(s["min-height"],fs,height,addH),
            Math.min(h,boxLength(s["max-height"],fs,height,addH,Infinity)));
        if (item.border) h=Math.max(h,pt+pb);
        if (gridHeight==null && !flex && !row && flow.length && flow.at(-1).style["margin-top"]==="auto")
            flow.at(-1).y+=Math.max(0,h-pt-pb-used);
        if (lines) lines.place(pt,h-pt-pb);
        else if (row) for (const c of flow) alignRow(c,s,h-pt-pb);
        else if (flex && flow.length) {
            const free=h-pt-pb-used;
            const count=flow.reduce((n,c)=>n + +(c.style["margin-top"]==="auto") +
                +(c.style["margin-bottom"]==="auto"),0);
            if (count && free>0) {
                let extra=0;
                for (const c of flow) {
                    if (c.style[reverse ? "margin-bottom" : "margin-top"]==="auto") extra+=free/count;
                    c.y+=extra;
                    if (c.style[reverse ? "margin-top" : "margin-bottom"]==="auto") extra+=free/count;
                }
            } else {
                const [start,extra]=distributeSpace(mainAxis(s,reverse),free,flow.length);
                if (start || extra) for (const [index,c] of flow.entries()) c.y+=start+index*extra;
            }
        }
        if (reverse && !row) for (const c of flow)
            c.y=h-pb-c.outerH-(c.y-pt-c.flowOffset)+c.flowOffset;
        for(const c of children) if(c.style.position==="absolute") {
            const cs=c.style;
            const inset=(name,span)=>cs[name]==null || cs[name]==="auto" ? null : pixels(cs[name],c.fs,span);
            // Absolute insets use the padding box, independent of any padding
            // reserved for the parent's in-flow children.
            const boxWidth=Math.max(0,w-(item.border?.x??0));
            const boxHeight=Math.max(0,h-(item.border?.y??0));
            const left=inset("left",boxWidth),right=inset("right",boxWidth);
            const top=inset("top",boxHeight),bottom=inset("bottom",boxHeight);
            const autoWidth=!cs.width || cs.width==="auto";
            const fillWidth=left!=null && right!=null && autoWidth;
            const stretch=top!=null && bottom!=null ? Math.max(0,boxHeight-top-bottom) : undefined;
            let extent=boxWidth;
            if (fillWidth) extent=Math.max(0,boxWidth-left-right);
            else if (autoWidth && wrappedHeight && (!cs.display || cs.display==="block" || inlineChild(c))) {
                // An unconstrained text group takes the width of its inline
                // runs. Aligning just the outer block leaves spans behind.
                const available=Math.max(0,boxWidth-(left??0)-(right??0));
                const measured=inlineWidth(c,available,0,true);
                if (measured>=0) extent=measured;
            }
            layout(c,extent,boxHeight,stretch);
            c.x+=(item.border?.sizes[3]??0)+positioned(left,right,boxWidth,c.outerW,
                cs["margin-left"],cs["margin-right"],item.rtl);
            c.y+=(item.border?.sizes[0]??0)+positioned(top,bottom,boxHeight,c.outerH,
                cs["margin-top"],cs["margin-bottom"]);
            if (cs.transform?.includes("translate(-50%")) {
                if (!c.shift) { c.x-=c.w/2; c.y-=c.h/2; }
                c.align=1;
            }
        }
        if ((text||item.image||item.cover) && (pl||pt||pr||pb)) item.content=[pl,pt,inside,Math.max(0,h-pt-pb)];
        const shift=item.shift;
        let dx=shifted(shift,0,w);
        let dy=shifted(shift,2,h);
        if (s.position==="relative") {
            const fromRight=s.right!=null && s.right!=="auto" && (s.left==null || s.left==="auto" || item.rtl);
            dx+=fromRight ? -px(s.right,width) : px(s.left,width);
            dy+=s.top!=null && s.top!=="auto" ? px(s.top,height) : -px(s.bottom,height);
        }
        Object.assign(item,{x:ml+dx,y:mt+dy,w,h,outerW:w+ml+mr,outerH:h+mt+mb,range,text});
        measureViewport(item,used);
    }
)panel"
#include "panel_svg.inc"
#include "panel_scroll.inc"
#include "panel_clip.inc"
R"panel(    function orderedChildren({children,style}) {
        // Stack the laid-out boxes for painting and hit testing together.
        if (children.length<2 || !children.some(c=>c.style["z-index"]!=null)) return children;
        const stackable=["flex","grid","inline-flex","inline-grid"].includes(style.display);
        function level(c) {
            if (!stackable && (!c.style.position || c.style.position==="static")) return 0;
            const n=Number(c.style["z-index"]);
            return Number.isSafeInteger(n) ? n : 0;
        }
        return children.slice().sort((a,b)=>level(a)-level(b));
    }
    function blend(ops,group,opacity) {
        if(opacity===0) {
            if (ops.length>group) ops.faded=true;
            ops.length=group;
        }
        else if(ops.length>group) {
            const first=ops[group];
            // A stroked path has two paint passes. Apply opacity to the combined result.
            if(ops.length===group+1 && first[0]<=2 && !(first[0]===2 && first[13])) {
                first[5]=(first[5]&0xffffff)+Math.round((first[5]>>>24)*opacity)*16777216;
            } else {
                ops.splice(group,0,[4,Math.round(opacity*255)]);
                ops.push([5]);
            }
        }
    }
    // HTML title defaults to an empty string. Only a tooltip we can
    // actually show should give an otherwise passive node a hit area.
    function hasTooltip(props) {
        const label=props.title;
        return typeof label==="string" && !!label.trim();
    }
    // A radio name is local to a form. Use object keys, never concatenate
    // the name into a selector. Keep only this layout's group identities.
    let radioGroups;
    function radioRoot(name,ancestors) {
        if (!name) return;
        const form=ancestors.find(n=>n.tagName==="FORM") || document;
        const fields=radioGroups??=new Map();
        if (!fields.has(form)) fields.set(form,new Map());
        const groups=fields.get(form);
        if (!groups.has(name)) groups.set(name,{});
        return groups.get(name);
    }
    function draw(item,left,top,ops,ancestors,legend,dragId=0,dropParent=false,clip=null) {
        const {node,tag,style:s,props,fs,children,text,w,h}=item;
        if (!(w>0&&h>0)) return;
        const group=item.opacity<1 ? ops.length : -1;
        const x=left+item.x,y=top+item.y;
        const rect=[x,y,w,h], path=[node,...ancestors];
        const background=item.background ?? surfaceColor(s["background-color"],item.fg);
        useViewport(item);
        if (recordBox && node.nodeType===1) recordBox(node,surface,x,y,w,h,item,background,clip);
        if (item.hidden) {
            // Invisible boxes still participate in measurement. A child can
            // explicitly restore visibility and receive pointer events.
            drawChildren(item,x,y,ops,path,legend,dragId,dropParent,clip);
            return;
        }
        const radius=cornerRadii(s,fs,w,h);
        drawBox(item,rect,radius,background,ops);
        const field=item.field!==undefined || item.file;
        const radio=tag==="INPUT" && props.type==="radio";
        const inputCheck=radio || (tag==="INPUT" && props.type==="checkbox");
        const action=!!(props.onClick||node.onclick||node.listeners?.click?.length||item.range||field||item.choice||
            (inputCheck && !props.readOnly));
        const context=!!(props.onContextMenu||node.oncontextmenu||node.listeners?.contextmenu?.length);
        const tab=Number(props.tabIndex??0);
        const enabled=!formDisabled(node) && String(props["aria-disabled"])!=="true";
        const container=props.role==="tab" ? "tablist" : props.role==="radio" ? "radiogroup" : null;
        const groupRoot=radio ? radioRoot(props.name,ancestors) :
            container && ancestors.find(n=>(n.props||n).role===container);
        const focusable=!popupRoot && enabled && (tab>=0 || groupRoot) &&
            (action||context||tag==="BUTTON"||props.tabIndex!=null) &&
            !path.some(n => { const p=n.props||n; return p.inert || String(p["aria-hidden"])==="true"; });
        // An explicit empty title suppresses an inherited label. A missing
        // property still exposes the empty prototype default on HTML nodes.
        const hint=!popupRoot && (hasTooltip(props) ||
            (props.title!=null && Object.hasOwn(props,"title") && ancestors.some(n=>hasTooltip(n.props||n))) ||
            props.onMouseEnter || props.onMouseLeave ||
            node.onmouseenter || node.onmouseleave || node.listeners?.mouseenter?.length || node.listeners?.mouseleave?.length);
        const dragSource=!popupRoot && enabled && !item.range && (props.draggable===true || props.draggable==="true");
        const dropArea=!popupRoot && enabled && !item.inert && item.pointer!=="none" &&
            (dropParent || props.onDragOver || props.onDrop || props.onDragEnter || props.onDragLeave ||
             node.ondragover || node.ondrop || node.ondragenter || node.ondragleave ||
             node.listeners?.dragover?.length || node.listeners?.drop?.length ||
             node.listeners?.dragenter?.length || node.listeners?.dragleave?.length);
        const visible=clip ? visiblePart(clip,x,y,w,h) : undefined;
        const exposed=!clip || !!visible;
        if (exposed && dropArea && node.nodeType===1)
            dropTargets.push(visible ? {node,...visible,path} : {node,x,y,w,h,path});
        // A nested label or icon can have its own hit region. Keep the nearest
        // draggable ancestor as the source until a new handle or a field.
        if (item.range || field || !enabled) dragId=0;
        const interactive = !item.inert && enabled && (action||context||focusable||dragSource||
            (item.scope?.hover??hoverSelectors)(node).some(test=>test(node)));
        // Keep offscreen rows in tab order only. They must not capture a click,
        // a pointer gesture or an accessibility action through the viewport.
        const offscreen=!exposed && clip?.scroll && focusable;
        if ((exposed || offscreen) && !item.inert && item.pointer!=="none" && (hint||interactive)) {
            // Preserve a pointer identity even for an unfocusable, styled
            // target. Only focusable items join the accessibility tree.
            if (!controlIds.has(node)) controlIds.set(node,nextControlId++);
            if (dragSource) dragId=controlIds.get(node);
            const id=focusable ? controlIds.get(node) : 0;
            const check=inputCheck || props.role==="switch" || props.role==="checkbox" || props.role==="radio";
            const expanded=props["aria-expanded"]!=null;
            const role=item.file ? "file" : field ? (props.type==="hotkey" || node.bpKeyInput ? "hotkey" : "textbox") :
                item.range ? "slider" : inputCheck ? props.type : check ? props.role : props.role==="tab" ? "tab" :
                props.role==="link" || tag==="A" ? "link" : expanded ? "disclosure" : "button";
            const value=field ? item.field??"" : item.range ? String(props["aria-valuetext"]??props.value??props.min??0).slice(0,128)
                : check ? String(inputCheck ? !!(props.checked??node.checked??props.defaultChecked) : props["aria-checked"]??false).slice(0,8)
                : props.role==="tab" ? String(props["aria-selected"]??false).slice(0,5)
                : expanded ? String(props["aria-expanded"]).slice(0,5) : "";
            const label=id ? (item.dateKind ?
                String(props["aria-label"]||props.title||legend?.text||dateLabels[item.dateKind]).slice(0,256) :
                controlName(item)||legend?.text||"") : "";
            const hit={x,y,w,h,node,path,column,choice:item.choice,order:item.order,branch:item.branch,submenu:item.submenu,
                activateBranch:item.branch && props["data-bp-activate"]==="true",action:enabled&&action,context:enabled&&context,tab,groupRoot,id,role,value,
                dragId,pointerId:enabled ? controlIds.get(node) : 0,
                hand:enabled && item.cursor!=="default" && (action || dragSource || item.cursor==="pointer"),label,inputCheck,range:enabled&&item.range?controlIds.get(node):0};
            if (clip?.scroll) hit.whole={x,y,w,h};
            if (visible) {
                Object.assign(hit,visible);
                if (hit.range) {
                    hit.rangeOffset=x-hit.x;
                    hit.rangeWidth=w;
                }
            }
            if (hit.range && !popupRoot && typeof props.renderValueHint==="function") {
                hit.preview=props.renderValueHint;
                hit.previewVars=item.vars;
            }
            if (item.dateKind) { hit.dateKind=item.dateKind; hit.seconds=item.seconds; }
            if (role==="textbox") hit.font=[fs,item.face,item.weight,item.italic?1:0,item.underline?1:0];
            if (!offscreen && inputCheck && hit.action && legend && !legend.target) {
                legend.target=hit;
                // An enclosing label shares the checkbox's pointer action
                // without creating a duplicate tab stop or accessible item.
                hits.splice(legend.start,0,{...legend.box,forward:hit,action:true,hand:true,id:0,range:0});
            }
            if (offscreen) { hit.offscreen=true; clippedControls.push(hit); }
            else hits.push(hit);
        }
        if (radio && s.appearance!=="none") {
            const d=Math.min(w,h),cx=x+w/2,cy=y+h/2;
            const checked=!!(props.checked??node.checked??props.defaultChecked);
            const ring=checked ? color(item.accent) ?? color(item.vars["--brand-500"]) ?? color("#5865f2") :
                color(item.vars["--text-muted"]) ?? color("#9a9da5");
            const middle=color(item.vars["--background-secondary"]) ?? color("#26272b");
            for (const [part,ink] of [[1,ring],[.77,middle],[.5,checked ? ring : null]]) {
                const r=part*d/2;
                if (ink!=null) ops.push([0,cx-r,cy-r,2*r,2*r,ink,r]);
            }
        } else if (tag==="SVG") {
            const scale=Math.min(8,Math.max(0,Number(s.scale??1)));
            const bounds=Number.isFinite(scale) && scale!==1 ?
                [x+w*(1-scale)/2,y+h*(1-scale)/2,w*scale,h*scale] : rect;
            svg(item,bounds,ops);
        } else if (tag==="IMG" || tag==="CANVAS") {
            if (item.cover || item.image) {
                const [dx,dy,width,height]=item.content ?? [0,0,w,h];
                const inner=insetRadii(radius,dy,w-width-dx,h-height-dy,dx);
                const fit=Math.max(0,imageFit.indexOf(s["object-fit"]));
                ops.push([item.cover?3:8,x+dx,y+dy,width,height,0,inner,item.imageFilter,fit,item.image,
                    imagePosition(s["object-position"],fs)]);
            }
        } else if (item.range && s.appearance!=="none") {
            const min=Number(props.min??0),max=Number(props.max??100);
            // A native range needs a visible thumb at both limits. Sliders
            // with a plugin-owned track opt out with appearance: none.
            const value=Number(props.value??min);
            const fraction=max>min && Number.isFinite(value) ?
                Math.min(1,Math.max(0,(value-min)/(max-min))) : 0;
            const bar=y+h/2-1.5;
            const active=color(item.accent) ?? color(item.vars["--interactive-icon-active"]) ?? color("#f2f3f5");
            ops.push([0,x,bar,w,3,color("#ffffff33"),1.5]);
            if (fraction>0) ops.push([0,x,bar,w*fraction,3,active,1.5]);
            const tw=Math.min(w,popupRoot?10:14),th=Math.min(h,popupRoot?13:14);
            if (tw>0 && th>0) {
                const pos=Math.min(w-tw,Math.max(0,w*fraction-tw/2));
                ops.push([0,x+pos,y+(h-th)/2,tw,th,popupRoot?color("#ffffff"):active,
                    popupRoot?4:Math.min(tw,th)/2]);
            }
        } else {
            if (text) {
                const box=item.content;
                const bounds=box ? [x+box[0],y+box[1],box[2],box[3]] : rect;
                const glyph=item.hint||item;
                if (bounds[2]>0 && bounds[3]>0) {
                    const op=[1,...bounds,glyph.fg,text,glyph.fs,glyph.weight,glyph.mono?1:0,item.align||0,
                        glyph.underline?1:0,item.wrap?1:0,glyph.face,glyph.italic?1:0,(item.shift?.[4]||0)%360];
                    if (glyph.tracking) op[17]=glyph.tracking;
                    if (s["text-overflow"]==="clip") op[18]=1;
                    if (glyph.textShadows) shadeText(op,glyph.textShadows);
                    ops.push(op);
                }
            }
            if (exposed && tag==="LABEL" && !item.inert && item.pointer!=="none" && !action)
                legend={text:controlName(item),start:hits.length,box:{x,y,w,h,...visible,node,path,column,role:"",value:"",label:""}};
            drawChildren(item,x,y,ops,path,legend,dragId,!!dropArea,clip);
        }
        if (s[outlineMark]) drawOutline(item,rect,radius,ops);
        // Opacity alone does not remove an element from pointer hit testing.
        if (group>=0) blend(ops,group,item.opacity);
        if(ops.length>4096) throw Error("Panel paint limit");
    }
    // Measure each opacity group's painted area after scrolling. A child can
    // overflow its parent, so use draw commands rather than element boxes.
)panel"
R"panel(    // The native painter rotates around the text box center. Include
    // the corners in clipping and in any parent opacity group.
    function inkRect(op) {
        const x=op[1], y=op[2], w=op[3], h=op[4];
        if (op[0]===11 && !op[11]) {
            // Allow for the renderer's complete blur kernel when cropping
            // a passive frame or fading a whole subtree.
            const pad=op[10]+(op[9] ? 2*op[9]+3 : 0);
            return [x+op[7]-pad,y+op[8]-pad,x+op[7]+w+pad,y+op[8]+h+pad];
        }
        if (op[0]!==12 && (op[0]!==1 || !op[15])) return [x,y,x+w,y+h];
        const a=op[15]*Math.PI/180, c=Math.abs(Math.cos(a)), s=Math.abs(Math.sin(a));
        const dx=(c*w+s*h-w)/2, dy=(s*w+c*h-h)/2;
        if (op[0]===12) return shadowBounds(op,x-dx,y-dy,x+w+dx,y+h+dy);
        return [x-dx,y-dy,x+w+dx,y+h+dy];
    }
    // Use the same nested clip rectangles for passive upload and opacity
    // backing-store bounds. A hidden child can extend across the desktop.
    function visibleInk(op,clips) {
        if (op[0]===9) { clips.push(op); return; }
        if (op[0]===10) { clips.pop(); return; }
        const box=inkRect(op);
        if (!clips.length) return box;
        const [,x,y,w,h]=clips[clips.length-1];
        box[0]=Math.max(box[0],x);   box[1]=Math.max(box[1],y);
        box[2]=Math.min(box[2],x+w); box[3]=Math.min(box[3],y+h);
        if (box[0]<box[2] && box[1]<box[3]) return box;
    }
    // Quantize the edges so normal motion doesn't recreate the DIB on
    // every frame. The independent client clip never grows outside the
    // viewport, even when a child begins its animation offscreen.
    function cropPassive(ops,w,h) {
        let x=w, y=h, right=0, bottom=0;
        const clips=[];
        for (const op of ops) {
            if (op[0]===4 || op[0]===5) continue;
            const visible=visibleInk(op,clips);
            if (!visible) continue;
            const [l,t,r,b]=visible;
            if (r<=0 || b<=0 || l>=w || t>=h) continue;
            x=Math.min(x,l); y=Math.min(y,t);
            right=Math.max(right,r); bottom=Math.max(bottom,b);
        }
        if (x>=right || y>=bottom) {
            // Keep the motion clock alive until the next visible frame.
            ops.length=0;
            if (moving) ops.push([0,0,0,1,1,0,0]);
            return [1,0,0,1];
        }
        const grid=64;
        x=Math.max(0,Math.floor((x-1)/grid)*grid);
        y=Math.max(0,Math.floor((y-1)/grid)*grid);
        right=Math.min(w,Math.ceil((right+1)/grid)*grid);
        bottom=Math.min(h,Math.ceil((bottom+1)/grid)*grid);
        translate(ops,-x,-y);
        return [right-x,x,y,bottom-y];
    }
    function boundGroups(ops) {
        const stack=[], clips=[];
        for (let index=0;index<ops.length;++index) {
            const op=ops[index];
            if (op[0]===4) {
                op.push(Infinity,Infinity,-Infinity,-Infinity);
                stack.push(op);
                continue;
            }
            const end=op[0]===5 ? stack.pop() : undefined;
            if (end) {
                end.push(index);
                if (end[2]>=end[4] || end[3]>=end[5]) {
                    end.fill(0,2,6);
                    continue;
                }
            }
            const parent=stack[stack.length-1];
            if (!parent && op[0]!==9 && op[0]!==10) continue;
            const rect=end ? end.slice(2,6) : visibleInk(op,clips);
            if (!parent || !rect) continue;
            for (let axis=0;axis<2;++axis) {
                parent[2+axis]=Math.min(parent[2+axis],rect[axis]);
                parent[4+axis]=Math.max(parent[4+axis],rect[2+axis]);
            }
        }
    }
    let hoverPoint;
    // Host-only style portal. The original component provides all display
    // text. CSS sees the shared role, never an injected plugin DOM node.
    function rangeColors(vars) {
        const n={nodeType:1,tagName:"DIV",className:"bp-tooltip bp-tooltipGrey",
            parentNode:styleRoot,childNodes:[]};
        const style=Object.create(vars);
        let priority;
        for (const r of rules(n)) if (!r.placeholder && r.test(n)) {
            Object.assign(style,r.props.normal);
            if (r.props.important) Object.assign(priority??=Object.create(null),r.props.important);
        }
        Object.assign(style,priority);
        const read=key=>color(style[key] && computedValue(style,key)) ?? 0;
        return [read("color"),read("background-color")];
    }
    function rangeHint(hit) {
        if (!hoverPoint || !hit.preview) return;
        const {x,y}=hoverPoint;
        if (x<hit.x || x>=hit.x+hit.w || y<hit.y || y>=hit.y+hit.h) return;
        const value=rangeValue(hit,x,"hover");
        if (value===undefined) return;
        try {
            const render=hit.preview;
            const label=render(value);
            if ((typeof label!=="string" && typeof label!=="number") || !String(label).trim()) return;
            hit.tint??=rangeColors(hit.previewVars);
            return [x,hit.y,1,hit.h,String(label).slice(0,1024),"top","primary",0,0,...hit.tint];
        } catch { return; }
    }
    function tooltip() {
        if (popupRoot) return;
        const tip=document.panelTooltip;
        if (!tip && hoverPoint && hover?.[0]) {
            const range=hits.find(h=>h.node===hover[0] && h.preview);
            if (range) return rangeHint(range);
        }
        const target=tip?.node ?? hover?.find(n=>{
            const p=n.props||n;
            return p.title!=null && Object.hasOwn(p,"title");
        });
        if (!target) return;
        const label=tip ? tip.label : (target.props||target).title;
        if (typeof label!=="string" || !label.trim()) return;
        const area=hits.find(h=>h.node===target);
        if (!area) return;
        const requested=(target.props||target)["data-tooltip-position"];
        const side=["left","right","bottom","top"].includes(requested) ? requested : "top";
        return [area.x,area.y,area.w,area.h,label.slice(0,1024),tip?.side??side,
            tip?.style??"primary",tip?.preventFlip?1:0,tip?0:1];
    }
    // The host can prepare an approved sheet before starting the frame.
    // Keep selector closures local to this renderer (hover, focus, root).
    // Built-in keyboard semantics apply to plain HTML and both module
    // APIs. Keep the plugin's entire CSS budget and its cascade order.
    const keyRules=parse("@keyframes bp-loading{0%,100%{opacity:.25}50%{opacity:1}}"+
        ".bp-scrollerBase,.bp-thin,.bp-scrollAuto,.bp-scrollNone{overflow:hidden auto}"+
        ".bp-scrollbarGutterStable{padding-inline-end:8px}.bp-thin{scrollbar-width:thin}"+
        ".bp-scrollNone,.bp-scrollFade:not(:hover){scrollbar-width:none}"+
        ".bp-key-combo{display:inline-flex;align-items:center;gap:4px}"+
        "kbd,.bp-keycap{padding:2px 5px;border-radius:4px;background-color:#ffffff1a;"+
        "color:var(--text-default);font-size:12px;font-weight:600;line-height:16px;white-space:nowrap}");
    let preparedCss="", preparedRules=[], frameDefinitions=[], animationRevision=0;
    function indexStyles(sorted) {
        const parts=sorted.filter(r=>r.bar);
        return {
            scrollbars:parts.length ? matcher.index(parts) : null,
            rules:matcher.index(parts.length ? sorted.filter(r=>!r.bar) : sorted),
            active:sorted.some(r=>r.active),
            hover:matcher.index([...new Set(sorted.flatMap(r=>r.hovers))])
        };
    }
    // A shadow tree inherits the host's variables and text. Its local
    // selectors never enter the document or another widget's stylesheet.
    const shadowSheets=new WeakMap();
    function shadowStyles(root,budget) {
        let css="";
        for (const child of root.childNodes) if (child.tagName==="STYLE") {
            css+=child.textContent+"\n";
            if (css.length>131072) throw Error("Stylesheet too large");
        }
        budget.shadowBytes=(budget.shadowBytes??0)+css.length;
        if (budget.shadowBytes>131072) throw Error("Stylesheet too large");
        let entry=shadowSheets.get(root);
        if (!entry || entry.css!==css) {
            const parsed=parse(css).sort((a,b)=>a.score-b.score);
            entry={css,parsed,media:parsed.some(r=>r.media)};
            shadowSheets.set(root,entry);
        }
        budget.shadowSelectors=(budget.shadowSelectors??0)+entry.parsed.length;
        if (budget.shadowSelectors>512) throw Error("Too many shadow selectors");
        const light=!!document.documentElement?.classList?.contains("theme-light");
        const key=entry.media ? [window.innerWidth,window.innerHeight,light,reduceMotion].join("/") : "";
        if (entry.key!==key) {
            entry.index=indexStyles(entry.parsed.filter(r=>!r.media ||
                r.media.matches(window.innerWidth,window.innerHeight,light,reduceMotion)));
            entry.key=key;
        }
        if (entry.index.active) activeRules=true;
        return entry.index;
    }
    let pluginRules, compiled=[], conditions=[], mediaNeeds=0, mediaW,mediaH,mediaLight,mediaReduced;
    function useRules(css,overrides,reduced) {
        const changed=css!==sheet || overrides!==userSheet;
        if (changed) {
            prepare(overrides);
            if (css!==sheet || !pluginRules) pluginRules=parse(css,512,pluginRules?.reuse ?? {});
            compiled=keyRules.concat(pluginRules,preparedRules).sort((a,b)=>a.score-b.score);
            frameDefinitions=[...keyRules.frames,...(pluginRules.frames??[]),...(preparedRules.frames??[])];
            const seen=new Set();
            for (const rule of compiled) if (rule.media) seen.add(rule.media);
            for (const rule of frameDefinitions) if (rule.media) seen.add(rule.media);
            conditions=Array.from(seen);
            mediaNeeds=0;
            for (const condition of conditions) mediaNeeds|=condition.needs;
            sheet=css;
            userSheet=overrides;
        }
        if (!changed && !mediaNeeds) return;
        const size=mediaNeeds&mediaSize, motion=mediaNeeds&mediaMotion, theme=mediaNeeds&mediaScheme;
        const light=!!theme && !!document.documentElement?.classList?.contains("theme-light");
        if (!changed && !(size && (mediaW!==window.innerWidth || mediaH!==window.innerHeight)) &&
            !(motion && mediaReduced!==reduced) && !(theme && mediaLight!==light)) return;
        if (size) { mediaW=window.innerWidth; mediaH=window.innerHeight; }
        mediaLight=light;
        mediaReduced=reduced;
        let update=changed;
        for (const condition of conditions) {
            const active=condition.matches(mediaW,mediaH,light,reduced);
            if (condition.active!==active) update=true;
            condition.active=active;
        }
        if (!update) return;
        animations.clear();
        ++animationRevision;
        for (const def of frameDefinitions)
            if (!def.media || def.media.active) animations.set(def.name,def);
        const sorted=conditions.length ? compiled.filter(r=>!r.media || r.media.active) : compiled;
        // Keep part rules out of the host cascade, including tooltips. Only
        // compute them when an actual scrollbar is about to be painted.
        const index=indexStyles(sorted);
        scrollbarRules=index.scrollbars;
        rules=index.rules;
        activeRules=index.active;
        colors.clear();
        hoverSelectors=index.hover;
    }
    function prepare(css) {
        if (css===preparedCss) return;
        const next=css ? parse(css,1024) : [];
        preparedRules=next;
        preparedCss=css;
    }
)panel"
R"panel(    function paint(width, popup = false, overrides = "", now = 0, reduced = false, detached, maxHeight = 2048, clockOnly = false) {
        refreshPalette();
        measures=0;
        lookups=0;
        frameTime=now;
        imageFrame=undefined;
        moving=false;
        reduceMotion=reduced || popup || !!detached;
        hits=[];
        ports.length=clippedControls.length=0;
        radioGroups=undefined;
        dropTargets=[];
        matcher.beginPass();
        ++surface.revision;
        surface.dx=surface.dy=0;
        if(popup && popupRoot!==document.popup) { popupRoot=document.popup; menuPath=[]; selectedRange=0; setHover(undefined); setPressed(0); }
        const css=(detached?detached.baseCss:popup?menuCss:"")+document.head.childNodes.filter(n=>n.tagName==="STYLE").map(n=>n.textContent).join("\n");
        if(css.length>131072) throw Error("Stylesheet too large");
        useRules(css,overrides,reduced);
        const next=(!popup && !detached) ? document.bpDialog : undefined;
        if (next!==dialog) {
            if (scroll) scroll.focus=focused;
            setHover(undefined);
            setPressed(0);
            dialog=next;
            scroll=undefined;
            if (dialog) {
                scroll=scrollPositions.get(dialog) || {top:0};
                scrollPositions.set(dialog,scroll);
                if (scroll.focus?.isConnected && dialog.contains(scroll.focus)) {
                    focused=scroll.focus;
                    document.activeElement=focused;
                    revealFocus=true;
                }
            }
        }
        styleRoot=detached || (popup?popupRoot:dialog||document.body);
        surface.root=styleRoot;
        const retained=clockOnly && !reduceMotion && !dialog ? advancePassive() : undefined;
        if (!retained) passiveFrame=undefined;
        let root=retained ?? tree(styleRoot,null,0,{nodes:2048,decorations:0});
        if (!root) { finishLayout?.(surface,0,0); return [0,[],[],0]; }
        // A single viewport-anchored surface only needs a bitmap of its own size.
        // Keep mixed content, named slots and positioned ancestors in normal layout.
        let passive=!!retained, placement=retained ? [window.innerWidth,0,0] : undefined;
        if (!retained && !popup && !detached && !dialog) for (let parent=root; parent.children.length===1; ) {
            const child=parent.children[0], s=child.style;
            if (child.node.slot) break;
            // A fixed decoration with no intrinsic size may consist solely
            // of out-of-flow children. Resolve those against the viewport
            // without reserving a normal panel slot or capturing input.
            if (s.position==="fixed" && child.pointer==="none" && !s.width && !s.height &&
                !s.left && !s.right && !s.top && !s.bottom && !child.run &&
                child.children.length && child.children.every(c=>c.style.position==="absolute" && c.pointer==="none")) {
                const w=window.innerWidth,h=window.innerHeight;
                root=child;
                layout(root,w,h,h);
                placement=[w,0,0];
                passive=true;
                break;
            }
            const provided=value=>value && value!=="auto";
            if ((s.position==="absolute" || s.position==="fixed") &&
                (provided(s.left) || provided(s.right)) && (provided(s.top) || provided(s.bottom))) {
                const w=window.innerWidth, h=window.innerHeight;
                root=child;
                const inset=(value,span)=>provided(value) ? pixels(value,root.fs,span) : null;
                const left=inset(s.left,w),right=inset(s.right,w);
                const top=inset(s.top,h),bottom=inset(s.bottom,h);
                const width=left!=null && right!=null && (!s.width || s.width==="auto")
                    ? Math.max(0,w-left-right) : w;
                const height=top!=null && bottom!=null ? Math.max(0,h-top-bottom) : undefined;
                layout(root,width,h,height);
                // Use the rounded bitmap extent for right and bottom anchors.
                const boxWidth=Math.ceil(root.outerW), boxHeight=Math.ceil(root.outerH);
                const x=positioned(left,right,w,boxWidth,s["margin-left"],s["margin-right"],root.rtl);
                const y=positioned(top,bottom,h,boxHeight,s["margin-top"],s["margin-bottom"]);
                placement=[boxWidth,Math.round(x),Math.round(y)];
                break;
            }
            if (s.position || s["background-color"] || s["background-image"] || child.run || child.props.onClick) break;
            parent=child;
        }
        if (!placement) layout(root,width,0);
        const ops=[];
        const account=root.children.find(item=>item.node.slot==="accountPanel" || item.node.slot==="voiceStatus");
        if (account) {
            // A worker window has no inherited client backdrop. Paint the
            // sidebar first so translucent themes never show list text
            // through the controls. The plugin paints its own content last.
            const vars=account.vars;
            const base=color(vars["--background-base-lower"]) ?? color(baseDefaults["--background-base-lower"]);
            const panel=color(vars["--bp-account-surface"]) ?? color(vars["--background-secondary-alt"]);
            ops.push([0,0,0,width,root.outerH,(base|0xff000000)>>>0,0]);
            if (panel) ops.push([0,0,0,width,root.outerH,panel,0]);
        }
        column=0;
        let surfaceHeight=root.outerH;
        if (!popup) draw(root,0,0,ops,[]);
        else {
            menuBoxes.length=0;
            surfaceHeight=drawMenu(root,0,0,width,ops,[]);
            columnWidth=width;
            const rise=surfaceHeight>menuViewport.below ? Math.ceil(surfaceHeight) : 0;
            const bottom=Math.min(2048,menuViewport.below+rise);
            let top=0,total=width;
            for (const parent of menuPath) {
                const anchor=hits.find(h=>h.column===column && h.node===parent && h.action && h.submenu);
                if (!anchor) break;
                // Only the active branches pay for text measurement. Size a
                // child independently so its parent stays under the pointer.
                const room=menuViewport.width-total;
                const remaining=menuPath.length-column;
                const limit=Math.min(384,Math.max(Math.floor(room/remaining),room-(remaining-1)*width));
                if (limit<80) break;
                const size=Math.min(limit,Math.max(width,Math.ceil(naturalWidth(anchor.submenu,384,false))+4));
                layout(anchor.submenu,size,0);
                const y=Math.floor(Math.min(anchor.y,bottom-menuHeight(anchor.submenu)));
                top=Math.min(top,y);
                const x=menuViewport.left ? width-total-size : total;
                total+=size;
                ++column;
                const height=drawMenu(anchor.submenu,x,y,size,ops,anchor.path);
                surfaceHeight=Math.max(surfaceHeight,y+height);
            }
            menuPath.length=column;
            // Preserve the root's screen position when the bitmap grows
            // left or up. Opacity group delimiters contain no coordinates.
            const dx=menuViewport.left ? total-width : 0;
            if (dx || top) {
                translate(ops,dx,-top);
                for (const box of menuBoxes) { box.x+=dx; box.y-=top; }
                surfaceHeight-=top;
            }
            if (column || rise) placement=[total,dx,rise-top];
        }
        if (!popup && focused) {
            const target=hits.find(h=>h.id && h.node===focused);
            if (!target && !clippedControls.some(h=>h.node===focused)) {
                // Do not call back into a removed plugin component during paint.
                focused=null;
                document.activeElement=document.body;
            }
            else if (target) {
                const {x,y,w,h}=target;
                const ink=color(target.node.style?.outlineColor)||color("#93beff");
                for (const box of [[x,y,w,2],[x,y+h-2,w,2],[x,y,2,h],[x+w-2,y,2,h]])
                    ops.push([0,...box,ink,0]);
            }
        }
        if (dialog) {
            // Transform drawing and input together. Only the viewport is
            // rasterized, even for a long document on a high-DPI display.
            scroll.page=Math.min(surfaceHeight,Math.max(1,Math.floor(maxHeight)));
            scroll.limit=Math.max(0,Math.ceil(surfaceHeight-scroll.page));
            if (revealFocus && focused) {
                const target=hits.find(h=>h.node===focused);
                if (target) {
                    if (target.y<scroll.top+6) scroll.top=target.y-6;
                    else if (target.y+target.h>scroll.top+scroll.page-6)
                        scroll.top=target.y+target.h-scroll.page+6;
                }
            }
            revealFocus=false;
            scroll.top=Math.max(0,Math.min(scroll.limit,Math.round(scroll.top)));
            if (scroll.top) {
                translate(ops,0,-scroll.top);
            }
            if (scroll.limit) drawScrollbars({width,page:scroll.page,limit:scroll.limit,
                top:scroll.top,wheel:true},0,0,root,ops,4,"#ffffff52");
            surfaceHeight=scroll.page;
        }
        // A panel can start or end a fade with no visible ink. Preserve
        // its measured region and the scheduled frame through zero opacity.
        if (!passive && !ops.length && ops.faded) ops.push([0,0,0,1,1,0,0]);
        if (passive && !hits.length) {
            if (!moving) passiveFrame=undefined;
            else if (!retained) retainPassive(root);
            const [w,x,y,h]=cropPassive(ops,window.innerWidth,window.innerHeight);
            placement=[w,x,y];
            surfaceHeight=h;
        }
        if (ops.some(op=>op[0]===4)) boundGroups(ops);
        finishLayout?.(surface,placement?.[0] ?? width,surfaceHeight);
        const visibleHits=popup && menuBoxes.some(box=>box.limit) ? hits.map(menuRegion).filter(Boolean) : hits;
        return [Math.ceil(surfaceHeight),ops,visibleHits.map(r=>[r.x,r.y,r.x+r.w,r.y+r.h,r.range,
            r.id,r.label,r.role,r.value,focused===r.node?1:0,r.hand?1:0,r.dragId||0,r.preview?1:0,
            r.forward?.pointerId??r.pointerId]),moving?1:0,tooltip(),placement,dialog && scroll.limit>0 ? 1 : 0,
            passive && !hits.length && ops.every(op=>op[0]===1) ? 1 : 0,passive && !hits.length ? 1 : 0,ops.radials || 0];
    }
)panel"
#include "panel_drag.inc"
R"panel(    function send(node,prop,value) {
        if(typeof node.props?.[prop]==="function") {
            if(globalThis.VencordHost?.event) return VencordHost.event(node,prop,value);
            if(document.commitEvent) return document.commitEvent(node,prop,value);
            node.props[prop](value);
        } else {
            node["on"+value.type]?.(value);
            for(const fn of [...(node.listeners?.[value.type]||[])]) fn.call(node,value);
        }
        return true;
    }
)panel"
#include "panel_choices.inc"
R"panel(    function clickCheck(node, event) {
        const props=node.props||node;
        if (!node.isConnected || formDisabled(node) || props.readOnly) return false;
        const previous=!!(props.checked??node.checked??props.defaultChecked);
        const radio=props.type==="radio",changed=!radio || !previous;
        const others=[];
        if (radio && props.name && changed) {
            const form=node.closest("form");
            for (const peer of (form || document).querySelectorAll("input")) {
                const data=peer.props||peer;
                if (peer!==node && data.type==="radio" && data.name===props.name && peer.closest("form")===form &&
                    (data.checked??peer.checked??data.defaultChecked)) others.push(peer);
            }
        }
        const cancel=()=>{
            node.checked=previous;
            for (const peer of others) peer.checked=true;
            return true;
        };
        for (const peer of others) peer.checked=false;
        node.checked=radio || !previous;
        try {
            if (!node.props) {
                const action=new Event("click",{bubbles:true,cancelable:true});
                for (const key of ["button","clientX","clientY","detail"]) action[key]=event[key];
                if (!node.dispatchEvent(action)) return cancel();
                if (!changed) return true;
                if (node.isConnected) node.dispatchEvent(new Event("input",{bubbles:true}));
                if (node.isConnected) node.dispatchEvent(new Event("change",{bubbles:true}));
                return true;
            }
            send(node,"onClick",event);
            if (event.defaultPrevented) return cancel();
            if (!changed) return true;
            if (node.isConnected) send(node,"onInput",{...event,type:"input"});
            if (node.isConnected) send(node,"onChange",{...event,type:"change"});
            return true;
        } finally {
            // Controlled React inputs get their final value back from props.
            if (node.props?.checked!=null) node.checked=!!node.props.checked;
            for (const peer of others) if (peer.props?.checked!=null) peer.checked=!!peer.props.checked;
        }
    }
    const isField=hit=>hit.role==="textbox" || hit.role==="hotkey" || hit.role==="file";
    const canSelect = hit => {
        if (!hit || hit.role!=="textbox" || hit.node!==document.activeElement ||
            !hit.node.isConnected || !dialog?.contains(hit.node)) return false;
        const p=hit.node.props||hit.node;
        return !formDisabled(hit.node) && !p.readOnly && (hit.node.tagName==="TEXTAREA" ||
            ["","text","search","url","tel"].includes(String(p.type??"").toLowerCase()));
    };
    function fieldSelection(id, start, text, draftEnd) {
        const hit=id && hits.find(h=>h.id===id);
        if (id && (!hit || hit.node!==document.activeElement)) return false;
        const observed=!!(document.listeners?.selectionchange?.length || document.onselectionchange);
        const preview=document.bpEditorPreview;
        if (!canSelect(hit)) {
            const restored=preview?.field===document.getSelection()?.anchorNode && preview?.update();
            return (document.bpFieldSelection(null) && observed) || !!restored;
        }
        const node=hit.node;
        const draft=draftEnd!==undefined;
        const changed=draft && preview?.field===node && preview.update(text);
        if (draft) {
            if (preview?.field===node) preview.selection?.(text,start,draftEnd);
            text=text.slice(start,draftEnd);
        }
        if (!document.bpFieldSelection(node,start,text,id)) return !!changed;
        if (text && canSelect(hit) && (node.props?.onSelect || node.onselect || node.listeners?.select?.length))
            return send(node,"onSelect",{type:"select",target:node,currentTarget:node});
        return observed || !!changed;
    }
    // A click on the draft action can request its own field's native
    // context menu. Consume the request in this dispatch only.
    function activate(node,context,event) {
        const handled=send(node,context?"onContextMenu":"onClick",event);
        if (!context && dialog && Object.hasOwn(event,"bpTextActions") && event.bpTextActions) {
            const field=hits.find(h=>h.node===event.bpTextActions && h.role==="textbox" && h.context);
            if (field && dialog.contains(field.node) && field.node.tagName==="TEXTAREA")
                return beginEdit(field,true);
        }
        return handled;
    }
    function beginEdit(hit,menu=false) {
        const {node}=hit;
        const props=node.props||node;
        if (!dialog || !hit.id || formDisabled(node) || props.readOnly || !node.isConnected) return false;
        focus(node);
        if (hit.y<0 || hit.y+hit.h>scroll.page) { revealFocus=true; return true; }
        if (hit.role==="file") {
            if (props.bpPaths) return [hit.id,0,props.multiple?1:0,String(props.accept??"").slice(0,512)];
            node.click();
            return true;
        }
        if (hit.dateKind) return [hit.id,19,0,0,hit.font,hit.dateKind,hit.seconds?1:0,props.required?1:0];
        const selection=canSelect(hit) ? (document.bpEditorPreview?.field===node ? 2 : 1) : 0;
        const mode = selection && hit.context ? selection | 4 | (menu ? 8 : 0) : selection;
        return [hit.id,Math.min(4096,Math.max(1,Number(props.maxLength)||4096)),node.tagName==="TEXTAREA"?1:0,mode,hit.font];
    }
    function finishFiles(id,paths,failed) {
        const hit=hits.find(h=>h.id===id && h.role==="file");
        if (!hit || !dialog || !hit.node.isConnected || !dialog.contains(hit.node)) return false;
        const {node}=hit, p=node.props||node;
        if (formDisabled(node) || p.type!=="file" || !p.bpPaths) return false;
        return send(node,"onChange",{type:"change",target:node,currentTarget:node,paths,failed});
    }
    function finishEdit(id,value,shortcut) {
        const hit=hits.find(h=>h.id===id && isField(h));
        if (!hit || !dialog || !hit.node.isConnected || !dialog.contains(hit.node)) return false;
        const {node}=hit, p=node.props||node;
        if (formDisabled(node) || p.readOnly || hit.role==="file") return false;
        if (node.bpKeyInput && shortcut) {
            const event=document.bpShortcutEvent(shortcut);
            event.target=event.currentTarget=node;
            if (node.onkeydown?.(event)===false || event.defaultPrevented || !node.isConnected) return true;
        }
        if (hit.dateKind && (hit.dateKind!==dateKinds.get(p.type) || !validDateInput(hit.dateKind,value,p)))
            return false;
        // A valid unchanged edit still consumes Tab, without firing change callbacks.
        if (value===hit.value) return true;
        if (hit.dateKind) {
            node.valueAsNumber=fieldNumber(hit.dateKind,value);
            node.valueAsDate=hit.dateKind===3 || !value ? null : new Date(node.valueAsNumber);
        }
        node.value=value;
        if (p.type==="number") node.valueAsNumber=value.trim() ? Number(value) : NaN;
        send(node,"onInput",{type:"input",target:node,currentTarget:node});
        if (node.isConnected) {
            const change={type:"change",target:node,currentTarget:node};
            // Preserve numeric key codes as well as the localized caption.
            if (p.type==="hotkey" && shortcut) change.shortcut=document.bpShortcutEvent(shortcut);
            send(node,"onChange",change);
        }
        // Controlled list edits can insert controls above the same field.
        // Follow its new position after layout unless the callback moved focus.
        if (node===focused && node.isConnected) revealFocus=true;
        return true;
    }
    function rangeValue(hit,x,type) {
        const {node}=hit, p=node.props||node;
        const min=Number(p.min??0), max=Number(p.max??100);
        const step=p.step==="any"?0:Number(p.step??1);
        if(![min,max,step].every(Number.isFinite)||max<=min||step<0) return;
        let amount=min+(max-min)*(x-hit.x-(hit.rangeOffset??0))/(hit.rangeWidth??hit.w);
        if(type==="left" || type==="right")
            amount=Number(p.value??min)+(type==="left"?-1:1)*(step||1);
        if (Array.isArray(p.snapPoints) && p.snapPoints.length) {
            const current=Number(p.value??min), stops=p.snapPoints;
            if (type==="right") amount=stops.find(v=>v>current)??max;
            else if (type==="left") amount=stops.findLast(v=>v<current)??min;
            else amount=stops.reduce((a,b)=>Math.abs(b-amount)<Math.abs(a-amount)?b:a);
        } else if(step) amount=min+Math.round((amount-min)/step)*step;
        if(!Number.isFinite(amount)) return;
        return Math.max(min,Math.min(max,Number(amount.toPrecision(14))));
    }
    function moveRange(hit,x,type) {
        if (type==="cancelRange") return send(hit.node,"onPointerCancel",
            {type:"pointercancel",target:hit.node,currentTarget:hit.node});
        const amount=rangeValue(hit,x,type);
        if (amount===undefined) return false;
        if (popupRoot && type!=="drag") selectedRange=hit.range;
        const {node}=hit;
        node.valueAsNumber=amount;
        node.value=String(node.valueAsNumber);
        const value={type:"input",target:node,currentTarget:node};
        send(node,"onInput",value);
        if(type!=="drag" || node.props?.onChange)
            send(node,"onChange",{...value,type:type==="drag"?"input":"change"});
        return true;
    }
    function controlName(item, depth=0) {
        const {props,text}=item;
        if (depth && String(props["aria-hidden"])==="true") return "";
        const name=props["aria-label"] || props.alt || props.title || text;
        if (name) return String(name).slice(0,256);
        if (depth<6) for (const child of item.children) {
            const value=controlName(child, depth+1);
            if (value) return value;
        }
        return "";
    }
    function focus(node) {
        if (dialog) revealInLists(node);
        if (node===focused) return false;
        const previous=focused;
        revealFocus=!!dialog && !!node;
        focused=node;
        document.activeElement=node || document.body;
        if (previous) send(previous,"onBlur",{type:"blur",target:previous,currentTarget:previous,relatedTarget:node});
        if (node) send(node,"onFocus",{type:"focus",target:node,currentTarget:node,relatedTarget:previous});
        return true;
    }
)panel"
R"panel(    function keyboard(key,id,pointerX,pointerY) {
        if (key==="blur") {
            // Windows may deactivate the dialog while its owner is still
            // visible. Keep a control id, never a detached component.
            if (scroll && focused) scroll.returnId=controlIds.get(focused);
            return focus(null);
        }
        if (dialog) {
            if (dialog!==document.bpDialog) return false;
            if (key==="Escape") { dialog.dismiss(); return true; }
            if (scrollKey(key,pointerX,pointerY)) return true;
        }
        // Keep every enabled option addressable by accessibility clients.
        // A tab strip or radio group consumes just one sequential focus stop.
        const rows=clippedControls.length ? hits.concat(clippedControls) : hits;
        const controls=rows.filter(h=>h.id && h.node.isConnected && !formDisabled(h.node));
        const hit=controls.find(h=>id ? h.id===id : h.node===focused);
        const groups=new Map();
        for (const h of controls) if (h.groupRoot) {
            let group=groups.get(h.groupRoot);
            if (!group) groups.set(h.groupRoot,group=[]);
            group.push(h);
        }
        const stops=new Set();
        for (const group of groups.values()) {
            group.sort((a,b)=>a.order-b.order);
            stops.add(group.find(h=>h.value==="true") || group.find(h=>h.tab>=0) || group[0]);
        }
        const choices=controls.filter(h=>!h.groupRoot || stops.has(h))
            .sort((a,b)=>(a.tab>0?a.tab:Infinity)-(b.tab>0?b.tab:Infinity) || a.order-b.order);
        if (id && (!hit || hit.offscreen)) return false;
        if (dialog && hit && (key==="Enter" || key===" " || key==="ContextMenu") &&
            (hit.offscreen || hit.y<0 || hit.y+hit.h>scroll.page)) {
            // First reveal a control scrolled out of sight. Do not activate
            // a hidden action on the user's first keypress.
            focus(hit.node);
            revealFocus=true;
            return true;
        }
        if (!choices.length) return focus(null);
        if (key==="focus") {
            // Explicit accessibility focus wins. Only restore a control
            // that still participates in this dialog's current tab order.
            const previous=scroll?.returnId;
            if (scroll) scroll.returnId=0;
            const resume=previous && choices.find(h=>h.id===previous);
            return focus((hit||resume||choices[0]).node);
        }
        const node=hit?.node;
        const backwards=key==="BackTab";
        const e={type:"keydown",key:backwards?"Tab":key,shiftKey:backwards,target:node,currentTarget:node,
            defaultPrevented:false,preventDefault(){this.defaultPrevented=true;},stopPropagation(){}};
        if (node && !id && !node.bpKeyInput) {
            send(node,"onKeyDown",e);
            if (e.defaultPrevented || !node.isConnected || formDisabled(node)) return true;
        }
        if (hit?.choice && !id && ["Home","End","ArrowDown","ArrowUp","ArrowLeft","ArrowRight"].includes(key))
            return choiceKey(node,key);
        if (hit?.groupRoot && !id) {
            const group=groups.get(hit.groupRoot), list=hit.groupRoot.props||hit.groupRoot;
            const vertical=list["aria-orientation"]==="vertical";
            const radio=hit.role==="radio";
            const previous=((vertical || radio) && key==="ArrowUp") || ((!vertical || radio) && key==="ArrowLeft");
            const next=((vertical || radio) && key==="ArrowDown") || ((!vertical || radio) && key==="ArrowRight");
            if (previous || next || key==="Home" || key==="End") {
                const index=key==="Home" ? 0 : key==="End" ? group.length-1 :
                    (group.indexOf(hit)+(previous?-1:1)+group.length)%group.length;
                const target=group[index], node=target.node;
                focus(node);
                if (node.isConnected && target.action && !formDisabled(node) && target.value!=="true") {
                    const click={...e,type:"click",target:node,currentTarget:node,button:0,detail:0,
                        clientX:target.x+target.w/2,clientY:target.y+target.h/2};
                    if (target.inputCheck) return clickCheck(node,click);
                    send(node,"onClick",click);
                }
                return true;
            }
        }
        if (key==="Tab" || backwards) {
            const at=hit?.groupRoot ? choices.findIndex(h=>h.groupRoot===hit.groupRoot) : choices.indexOf(hit);
            const next=!backwards ? at+1 : at<=0 ? choices.length-1 : at-1;
            return focus(choices[next%choices.length].node);
        }
        if (!hit) return false;
        if (hit.range && ["ArrowLeft","ArrowDown","ArrowRight","ArrowUp","Home","End"].includes(key)) {
            if (key==="Home"||key==="End") {
                    const left=hit.x+(hit.rangeOffset??0);
                    return moveRange(hit,key==="Home"?left:left+(hit.rangeWidth??hit.w),"click");
                }
            return moveRange(hit,0,key==="ArrowLeft"||key==="ArrowDown"?"left":"right");
        }
        const context=key==="ContextMenu";
        if (context ? !hit.context : !hit.action || hit.range || (key!=="Enter"&&key!==" ")) return true;
        if (!context && isField(hit)) return beginEdit(hit);
        const x=hit.x+hit.w/2, y=hit.y+hit.h/2;
        if (!context && hit.choice) return openChoice(node,{...e,type:"click",button:0,clientX:x,clientY:y,detail:0});
        if (!context && hit.inputCheck) return clickCheck(node,{...e,type:"click",button:0,clientX:x,clientY:y,detail:0});
        const result=activate(node,context,{...e,type:context?"contextmenu":"click",
            button:context?2:0,clientX:x,clientY:y,detail:0});
        return context ? [x,y] : Array.isArray(result) ? result : true;
    }
    function openBranch(hit) {
        menuPath.length=hit.column;
        if (hit.branch && hit.action && hit.column<3) menuPath.push(hit.node);
    }
    function enterBranch(hit) {
        if (hit.column>=3) return false;
        openBranch(hit);
        // More key presses can already be queued for this frame. Resolve
        // the new hit areas before handling those events.
        paint(columnWidth,true,userSheet,frameTime,true);
        const first=hits.find(h=>h.column===hit.column+1 && h.action);
        if (first) menuSelect(first);
        else setHover(hit.path);
        return true;
    }
    function event(x,y,type,rangeId=0,draftEnd) {
        if (type==="press") return setPressed(rangeId);
        if (type.startsWith("key:")) return keyboard(type.slice(4),rangeId,x,y);
        if (type==="dragcancel") return finishDrag(x,y,false);
        if (!popupRoot && dialog!==document.bpDialog) return finishDrag(x,y,false);
        if (type==="dragstart" || type==="dragover" || type==="drop") return dragEventAt(x,y,type,rangeId);
        if (type==="files") return finishFiles(rangeId,x,y);
        if (type==="selection") return fieldSelection(rangeId,y,x,draftEnd);
        if (type==="fieldmenu") {
            const hit=hits.find(h=>h.id===rangeId && h.context);
            if (!canSelect(hit) || document.getSelection()?.anchorNode!==hit.node ||
                document.getSelection().isCollapsed) return false;
            send(hit.node,"onContextMenu",{type:"contextmenu",target:hit.node,currentTarget:hit.node,
                button:2,clientX:x,clientY:y,detail:0,preventDefault() {}});
            return !!document.popup;
        }
        if (type==="edit") return finishEdit(rangeId,x,y);
        if (popupRoot && (type==="wheelUp" || type==="wheelDown")) {
            const level=menuBoxes.findIndex(b=>b.limit && x>=b.x && x<b.x+b.w && y>=b.y && y<b.y+b.h);
            if (level<0) return false;
            const box=menuBoxes[level];
            const delta=(type==="wheelUp" ? -1 : 1)*Math.max(1,Math.min(300,Math.round(rangeId*.6)));
            const offset=Math.max(0,Math.min(box.limit,(menuOffsets.get(box.node)??0)+delta));
            menuOffsets.set(box.node,offset);
            selectedRange=0;
            menuPath.length=level;
            setHover(undefined);
            return true;
        }
        if (popupRoot && type==="space") {
            const selected=hits.find(h=>h.node===hover?.[0]);
            type=selected?.node.props?.role==="searchbox" ? "character" : "enter";
            rangeId=type==="character" ? 32 : 0;
        }
        if (popupRoot && type==="character") {
            const active=hits.find(h=>h.node===hover?.[0]);
            const level=active?.column ?? menuPath.length;
            const matches=hits.filter(h=>h.action && h.column===level && h.node.props?.role==="searchbox");
            const field=matches.length===1 ? matches[0] : matches.find(h=>h===active);
            if (!field || !popupRoot.contains(field.node) || !field.node.props.onKeyDown) return false;
            const key=rangeId===8 ? "Backspace" : rangeId===21 ? "Clear" :
                rangeId>=32 && rangeId!==127 && rangeId<=0x10ffff && (rangeId<0xd800 || rangeId>0xdfff)
                    ? String.fromCodePoint(rangeId) : "";
            if (!key) return false;
            menuPath.length=level;
            setHover(field.path);
            return send(field.node,"onKeyDown",{type:"keydown",key,target:field.node,currentTarget:field.node});
        }
        if(rangeId) {
            const active=hits.find(h=>h.range===rangeId);
            return !!active && (popupRoot ?? document.body).contains(active.node) && moveRange(active,x,type);
        }
        let hit=hits.findLast(h=>{
            if (type!=="hover" && !(type==="context" ? h.context : h.action)) return false;
            const r=popupRoot ? menuRegion(h) : h;
            return r && x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h;
        });
        if(type==="hover") {
            hoverPoint=hit?.preview ? {x,y} : undefined;
            // A move inside the same slider needs a tooltip change only.
            if(hover?.[0]===hit?.node) return hit?.preview ? (tooltip() ?? []) : false;
            const old=hover||[], next=hit?.path||[];
            if (popupRoot && hit) openBranch(hit);
            setHover(hit?.path);
            const notify=(node,enter,relatedTarget)=>{
                const type=enter?"mouseenter":"mouseleave";
                const prop=enter?"onMouseEnter":"onMouseLeave";
                if (node.props?.[prop] || node["on"+type] || node.listeners?.[type]?.length)
                    send(node,prop,{type,target:node,currentTarget:node,relatedTarget:relatedTarget??null,clientX:x,clientY:y});
            };
            for (const node of old) if (!next.includes(node)) notify(node,false,next[0]);
            for (let i=next.length-1;i>=0;i--) if (!old.includes(next[i])) notify(next[i],true,old[0]);
            return true;
        }
        // WM_MOUSELEAVE clears the hover style, but a released slider still
        // owns arrow input until selection changes or its control disappears.
        if (popupRoot && selectedRange && !hover?.length && (type==="left" || type==="right")) {
            const previous=hits.find(h=>h.range===selectedRange && h.column===menuPath.length);
            if (previous && menuRegion(previous) && popupRoot.contains(previous.node)) setHover(previous.path);
            else selectedRange=0;
        }
        const jump=type==="first" || type==="last" || type==="pageUp" || type==="pageDown";
        if(jump || type==="up" || type==="down" || type==="enter" || type==="left" || type==="right") {
            const active=hits.find(h=>h.node===hover?.[0]);
            const level=active?.column ?? menuPath.length;
            if (type==="left" && menuPath.length && !active?.range) {
                const parent=menuPath.pop();
                setHover(hits.find(h=>h.node===parent)?.path);
                return true;
            }
            const choices=hits.filter(h=>h.action && h.column===level);
            if(!choices.length) return false;
            const selected=choices.findIndex(h=>h.node===hover?.[0]);
            if(jump || type==="up" || type==="down") {
                const last=choices.length-1;
                let next=type==="down" ? (selected+1)%choices.length : selected<=0 ? last : selected-1;
                if (jump) {
                    const page=Math.max(1,Math.floor(menuBoxes[level].h/Math.max(1,active?.h ?? 35))-1);
                    next=type==="first" ? 0 : type==="last" ? last : type==="pageUp" ?
                        Math.max(0,selected-page) : Math.min(last,selected+page);
                }
                menuPath.length=level;
                menuSelect(choices[next]);
                return true;
            }
            hit=choices[selected];
            if (type==="right" && hit?.branch) return enterBranch(hit);
            if(!hit || (type!=="enter" && !hit.range)) return false;
        }
        if(!hit) return false;
        if(hit.forward) hit=hit.forward;
        const {node}=hit;
        const context=type==="context";
        if (hit.branch && (type==="enter" || type==="click") &&
            (!hit.activateBranch || (type==="click" && x>=hit.x+hit.w-24))) return enterBranch(hit);
        if (!context && type==="click" && hit.groupRoot) focus(node);
        if (!context && type==="click" && isField(hit)) return beginEdit(hit);
        if(!context && hit.range) return type!=="enter" && moveRange(hit,x,type);
        if(type==="drag") return false;
        if (!context && hit.choice) return openChoice(node,{type:"click",target:node,currentTarget:node,button:0,
            clientX:x,clientY:y,detail:1,preventDefault(){this.defaultPrevented=true;},stopPropagation(){}});
        if(!context && hit.inputCheck) return clickCheck(node,{type:"click",target:node,currentTarget:node,
            button:0,clientX:x,clientY:y,preventDefault(){this.defaultPrevented=true;},stopPropagation(){}});
        return activate(node,context,
            {type:context?"contextmenu":"click",target:node,currentTarget:node,button:context?2:0,
             clientX:x,clientY:y,preventDefault(){this.defaultPrevented=true;},stopPropagation(){}});
    }
)panel"
R"panel(    // Reuse the compiled user rules on demand. Count selector matches in
    // the mounted document, not declarations that win the final cascade.
    // Never copy element text, draft values or plugin data out of the worker.
    function inspect(css) {
        if (!styleRoot || !css || userSheet!==css || preparedCss!==css ||
            styleRoot!==(document.bpDialog || document.body) || !preparedRules.length) return null;
        const counts=new Uint16Array(preparedRules.length);
        const ids=new Map(preparedRules.map((rule,n)=>[rule,n]));
        const candidates=matcher.index(preparedRules.filter(r=>!r.media || r.media.active));
        matcher.beginPass();
        // This extra pass is optional. Refuse a partial total rather than
        // spending a worker turn on a large, entirely unindexed product.
        let remaining=2048, checks=65536;
        function visit(node,depth) {
            if (depth>48 || --remaining<0) return false;
            if (node.nodeType===3 || hiddenNode(node)) return true;
            const hint=hasHint(node), rules=candidates(node);
            if ((checks-=rules.length)<0) return false;
            for (const rule of rules) {
                if ((!rule.placeholder || hint) && rule.test(node)) ++counts[ids.get(rule)];
            }
            for (const child of node.childNodes||[]) if (!visit(child,depth+1)) return false;
            return true;
        }
        return visit(styleRoot,0) ? counts.buffer : null;
    }
    return {paint,event,menuViewport,prepare,inspect,get preparedCss(){return preparedCss;}};
}))panel"
