// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool asyncLifecycle(HWND client, const fs::path& workspace) {
    const auto work = workspace / L"async-start";
    const auto source = work / L"source";
    fs::create_directories(source);
    const auto script = work / L"Example.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Example
 * @version 1.0.0
 * @author Test
 * @description Async lifecycle probe
 */
module.exports = class {
    async start() {
        localStorage.setItem("state", "opening");
        await new Promise(resolve => setTimeout(resolve, 3));
        if (!globalThis.allow) throw Error("Setup failed after timer");
        localStorage.setItem("state", "open");
    }
    async stop() {
        await Promise.resolve();
        throw Error("Cleanup failed after yield");
    }
};
)JS";
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() || app.invokeLifecycle("start") ||
            app.lastError().find(L"Setup failed after timer") == std::wstring::npos) return false;
    }
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() ||
            app.debugRun("globalThis.allow = true; localStorage.getItem('state') === null") != "true" ||
            !app.invokeLifecycle("start") || app.debugRun("localStorage.getItem('state')") != "open" ||
            !app.flushStorage(true) || app.invokeLifecycle("stop") ||
            app.lastError().find(L"Cleanup failed after yield") == std::wstring::npos) return false;
    }
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() ||
            app.debugRun("localStorage.getItem('state')") != "open") return false;
    }
    std::ofstream(source / L"index.ts") << R"TS(
        import definePlugin from "@utils/types";
        export default definePlugin({
            name: "SampleAsync",
            async start() {
                await Promise.resolve();
                if (!globalThis.ready) throw Error("Start denied");
            },
            async stop() {
                await Promise.resolve();
                globalThis.stops = (globalThis.stops ?? 0) + 1;
            }
        });
    )TS";
    PluginHost host(work, client);
    if (host.installScript(source) != L"SampleAsync") return false;
    compat::JsCompatRuntime app(client, {}, work / L"plugins/vc-SampleAsync.vencord.js");
    if (!app.start() || app.invokeLifecycle("start") || app.lastError().find(L"Start denied") == std::wstring::npos ||
        app.debugRun("globalThis.ready = true; globalThis.stops") != "1" ||
        !app.invokeLifecycle("start") || !app.invokeLifecycle("stop") ||
        app.debugRun("globalThis.stops") != "2") return false;

    // A permanently unresolved Promise must neither hang the manager nor
    // be reported as a successful activation.
    std::ofstream(script) << "module.exports = { start(){ return new Promise(() => {}); }, stop(){} };";
    compat::JsCompatRuntime stalled(client, {}, script);
    if (!stalled.start() || stalled.invokeLifecycle("start") ||
        stalled.lastError().find(L"unavailable event") == std::wstring::npos) return false;
    std::puts("PASS asynchronous BD and Vencord startup, rollback, retry and stop");
    return true;
}

inline bool webWorkers(HWND client, const fs::path& workspace) {
    const auto work = workspace / L"dedicated-workers";
    const auto source = work / L"typescript";
    fs::create_directories(source);
    const auto script = work / L"Tasks.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Tasks
 * @version 1.0.0
 * @author Test
 * @description Dedicated background work
 */
 const run = async () => {
    const assert = (ok, detail) => { if (!ok) throw Error(detail); };
    const rejected = (fn, name) => {
        try { fn(); }
        catch (e) { if (e.name === name) return; throw e; }
        throw Error("Expected " + name);
    };
    const scoped = new BdApi("Markup").DOM;
    const button = BdApi.DOM.parseHTML('<button id="go" class="action test" data-value="7" aria-label="Go" onclick="throw Error()">A &amp; B</button>');
    assert(button.tagName==="BUTTON" && button.id==="go" && button.classList.contains("test") &&
        button.dataset.value==="7" && button.getAttribute("aria-label")==="Go" &&
        !button.onclick && !button.isConnected && button.textContent==="A & B", "Detached parsed element");
    button.setAttribute("data-menu-item",3);
    assert(button.dataset.menuItem==="3" && button.matches('[data-menu-item="3"]'), "Dataset attribute");
    button.dataset.menuItem=4;
    const duplicate=button.cloneNode(true);
    delete button.dataset.menuItem;
    assert(!button.hasAttribute("data-menu-item") && duplicate.dataset.menuItem==="4", "Dataset clone");
    assert(DiscordNative===window.DiscordNative && Object.isFrozen(DiscordNative.clipboard) &&
        Object.keys(DiscordNative).join()==="clipboard" && Object.keys(DiscordNative.clipboard).join()==="copy" &&
        !navigator.clipboard.readText,"Write only");
    let denied=false;
    try { DiscordNative.clipboard.copy("Not a user gesture"); } catch (e) { denied=e.name==="NotAllowedError"; }
    assert(denied,"Unprompted copy denied");
    const parts = scoped.parseHTML("<b>1</b><b>2</b>");
    assert(parts.length===2 && parts.item(0).textContent==="1" && parts.item(2)===null, "Multiple markup nodes");
    const group = scoped.parseHTML('<span>A</span><strong title="&quot;">B</strong>',true);
    assert(group.nodeType===11 && !group.firstChild.parentElement && group.querySelector("strong").title==='"', "Fragment");
    const holder = document.createElement("div");
    holder.append(...parts,button);
    let clicks = 0;
    button.addEventListener("click", () => clicks++);
    assert(holder.insertBefore(group,button)===group && !group.firstChild &&
        holder.textContent==="12ABA & B" && holder.lastChild===button && button.parentElement===holder, "Ordered fragment insertion");
    button.click();
    assert(clicks===1 && holder.innerHTML.includes('title="&quot;"') &&
        holder.innerHTML.includes("A &amp; B") && !holder.innerHTML.includes("onclick"), "Safe serialization");
    holder.innerHTML = '<p>hello &lt;again&gt;</p>';
    rejected(()=>{ holder.innerHTML = "<div>".repeat(13); }, "RangeError");
    rejected(()=>{ holder.innerHTML = "<b></b>".repeat(257); }, "RangeError");
    rejected(()=>{ holder.innerHTML = "x".repeat(131073); }, "RangeError");
    assert(holder.innerHTML==="<p>hello &lt;again&gt;</p>" && !button.parentNode, "Atomic markup replacement");
    const inert = scoped.parseHTML('<div title="test" style="color:red"><img src="unavailable"><script>void 0</script></div>');
    assert(!inert.querySelector("img") && !inert.querySelector("script") && !inert.style.color, "Unknown markup stays text");
)JS"
    R"JS(    {
        const entry=document.createElement("input");
        assert(!entry.disabled && !entry.readOnly && !entry.required && !entry.multiple &&
            !entry.hasAttribute("disabled") && entry.matches(":enabled"),"Native form defaults");
        entry.setAttribute("DISABLED","false");
        entry.setAttribute("readonly","");
        entry.required=true;
        entry.setAttribute("multiple","multiple");
        assert(entry.disabled && entry.matches(":disabled[disabled=false]") && entry.readOnly &&
            entry.required && entry.multiple && entry.getAttribute("multiple")==="multiple" &&
            entry.hasAttribute("READONLY") && entry.getAttribute("required")==="","Boolean attributes use presence");
        const clone=entry.cloneNode();
        clone.disabled=false;
        clone.removeAttribute("readonly");
        assert(entry.disabled && !clone.disabled && !clone.readOnly && entry.readOnly && clone.required &&
            clone.toggleAttribute("disabled") && clone.disabled && !clone.toggleAttribute("disabled") &&
            !clone.disabled && clone.getAttribute("multiple")==="multiple","Cloned flags must be independent");
        const holder=document.createElement("div");
        holder.innerHTML='<fieldset disabled><legend><button>Allow</button></legend><button>Deny</button>'+
            '<legend><button>Also deny</button></legend><textarea required readonly></textarea></fieldset>';
        const group=holder.firstElementChild, buttons=group.querySelectorAll("button");
        let activations=0;
        for (const b of buttons) b.onclick=()=>++activations;
        for (const b of buttons) b.click();
        assert(group instanceof HTMLFieldSetElement && !buttons[1].disabled && buttons[1].matches(":disabled") &&
            buttons[0].matches(":enabled") && buttons[2].matches(":disabled") && activations===1 &&
            group.querySelectorAll(":enabled").length===1 && group.querySelector("textarea[readonly]").required,
            "Only the first legend is exempt from a disabled fieldset");
        group.disabled=false;
        buttons[1].click();
        assert(buttons[1].matches(":enabled") && activations===2 && !holder.matches(":enabled"),"Live fieldset change");
        const opt=document.createElement("optgroup");
        opt.innerHTML="<option>One</option>";
        opt.setAttribute("disabled","");
        assert(opt.firstElementChild.matches(":disabled") && !opt.firstElementChild.disabled,"Disabled option group");
    }
)JS"
    R"JS(    const template=document.createElement("template"), contents=template.content;
    template.innerHTML='<section><template><a href="https://invalid.example/" onclick="throw 1">Copy</a></template><b>One</b></section>';
    const section=contents.firstElementChild, inner=section.firstElementChild, anchor=inner.content.firstElementChild;
    assert(template instanceof HTMLTemplateElement && contents instanceof DocumentFragment &&
        template.content===contents && !template.childNodes.length && !template.querySelector("section") &&
        section.parentNode===contents && !template.contains(section) && !section.querySelector("a") &&
        anchor instanceof HTMLAnchorElement && !anchor.getAttribute("href") && !anchor.onclick, "Template content isolation");
    assert(template.innerHTML==="<section><template><a>Copy</a></template><b>One</b></section>", "Nested template serialization");
    rejected(()=>{ inner.content.appendChild(template); },"TypeError");
    rejected(()=>{ inner.content.replaceChildren(section); },"TypeError");
    rejected(()=>{ template.innerHTML="<template>".repeat(13); },"RangeError");
    const independent=template.cloneNode(true), empty=template.cloneNode();
    independent.content.querySelector("template").content.firstElementChild.textContent="Different";
    assert(!empty.content.firstChild && anchor.textContent==="Copy" && contents.firstElementChild===section &&
        independent.innerHTML.includes("Different"), "Atomic template parse and deep clone");
    document.body.append(template);
    assert(!section.isConnected && !anchor.isConnected,"Template contents are detached");
    const templateMount=document.createElement("div");
    document.body.append(templateMount);
    templateMount.appendChild(contents);
    assert(!template.content.firstChild && section.isConnected && !anchor.isConnected,"Move fragment into document");
    templateMount.remove();
    template.remove();
    {
        const host=document.createElement("plugin-controls");
        const root=host.attachShadow({mode:"closed"});
        const button=document.createElement("button");
        root.append(button);
        document.body.append(host);
        let target;
        host.addEventListener("click",event=>target=event.target);
        button.click();
        assert(host.shadowRoot===null && root instanceof ShadowRoot && root.host===host &&
            target===host && !host.contains(button) && button.getRootNode()===root &&
            button.getRootNode({composed:true})===document && button.isConnected,"Closed widget event and ancestry");
        host.remove();
        assert(!button.isConnected,"Shadow control still attached after removal");
        const a=new AbortController(), b=new AbortController();
        const signal=AbortSignal.any([a.signal,b.signal,a.signal]);
        let calls=0;
        signal.onabort=()=>++calls;
        b.abort("first");
        a.abort("late");
        assert(signal.aborted && signal.reason==="first" && calls===1,"Combined abort signal");
    }
    {
        const field=document.createElement("template");
        field.innerHTML='<div><input name="query" type="text" placeholder="Word" value="A &amp; B" maxlength="22" onclick="throw 3">'+
            '<input type="checkbox" checked><input type="file" value="">'+
            '<textarea readonly>Some &lt;text&gt;</textarea>'+
            '<select name="mode"><option value="slow">Slow</option><option value="fast" selected>Fast</option></select></div>';
        const div=field.content.firstElementChild;
        const [text,box,inertFile,memo,select]=div.children;
        assert(text.value==="A & B" && text.maxLength===22 && !text.onclick &&
            box.checked && inertFile.type==="hidden" && memo.value==="Some <text>" && memo.readOnly,"Safe form fields");
        const list=select.options;
        assert(select instanceof HTMLSelectElement && select.value==="fast" && list.length===2 &&
            list[1] instanceof HTMLOptionElement && select.selectedIndex===1,"Parsed option selection");
        const selections=select.selectedOptions;
        const defaults=new Option("Default","key",true);
        assert(defaults.defaultSelected && !defaults.selected && defaults.getAttribute("selected")==="","Default option attribute");
        const first=new Option("Start here","begin");
        select.add(first,0);
        select.value="begin";
        assert(list.length===3 && first.selected && first.index===0 && !list[2].selected &&
            selections.item(0)===first && selections.length===1,"Live options and setting value");
        select.selectedIndex=1;
        assert(select.value==="slow" && select.item(1).selected && !first.selected,"Selected index");
        const cloned=document.importNode(select,true);
        select.remove(1);
        assert(cloned.value==="slow" && cloned.length===3 && list.length===2 &&
            cloned.item(0)!==first && !select.contains(cloned.item(0)),"Clone selected value and options");
        select.value="absent";
        assert(!select.value && select.selectedIndex===-1 && !select.selectedOptions.length,"Absent choice clears selection");
        select.multiple=true;
        list[0].selected=list[1].selected=true;
        assert(select.selectedOptions.length===2 && select.value==="begin","Multiple selections");
        const literal=document.createElement("template");
        literal.innerHTML="<textarea><input onclick='run()'> &amp; <a>link</a></textarea><b>After</b>";
        assert(!literal.content.querySelector("input") && literal.content.firstElementChild.value.includes("<a>link</a>") &&
            literal.content.lastElementChild.textContent==="After","Textarea content is literal");
        rejected(()=>document.importNode({nodeType:1}),"TypeError");
        assert(field.innerHTML.includes("placeholder=\"Word\"") && !field.innerHTML.includes("onclick") &&
            field.innerHTML.includes("Some &lt;text&gt;"),"Inert form serialization");
    }
    const changes = [];
    const nest = document.createElement("section");
    scoped.onAdded(".attach", n=>changes.push(n.textContent));
    const cancel = BdApi.DOM.onAdded(".attach", ()=>changes.push("canceled"));
    nest.innerHTML = '<span class="attach">one</span>';
    await Promise.resolve();
    assert(!changes.length,"Detached changes do not fire");
    document.body.append(nest);
    cancel();
    await Promise.resolve();
    const watched = nest.firstChild;
    scoped.onAdded(".attach", el=>changes.push(el===watched ? "existing" : "wrong"));
    const cancelRemoval=scoped.onRemoved(watched,()=>changes.push("canceled remove"));
    scoped.onRemoved(watched,()=>changes.push("removed"));
    nest.remove();
    cancelRemoval();
    document.body.append(nest);
    nest.remove();
    await Promise.resolve();
    assert(changes.join()==="one,existing,removed","Scoped observer order, cancellation and parent removal");
    const highlighter = BdApi.Webpack.getByKeys("resolveLang", "getGrammar");
    assert(highlighter.resolveLang("tsx") === "typescript" &&
        highlighter.resolveLang("unknown") === null && await highlighter.getGrammar("unknown") === null, "Local languages");
    const grammar = await highlighter.getGrammar("js");
    rejected(() => grammar.highlightToHtml("a".repeat(16385)), "RangeError");
    const markup = grammar.highlightToHtml("/* a\nb */\nconst s = '<X>';").html;
    assert(markup.includes('a</span>\n<span class="hljs-comment">b'), "Multi-line colors");
    const target = document.createElement("div");
    const mount = BdApi.ReactDOM.createRoot(target);
    const content = html => mount.render(BdApi.React.createElement("div", {dangerouslySetInnerHTML:{__html:html}}));
    content(markup);
    assert(target.textContent === "/* a\nb */\nconst s = '<X>';" &&
        target.querySelectorAll(".hljs-comment").length === 2 && !target.querySelector("x"), "Escaped inline markup");
    content('<strong>A &amp; &#35;&#x1f642;</strong><img src="example"><script>void 0</script>');
    assert(target.querySelector("strong")?.textContent === "A & #\u{1f642}" &&
        !target.querySelector("img") && !target.querySelector("script") && !target.querySelector(".hljs-comment"), "Only inert markup");
    mount.render(BdApi.React.createElement("div", null, BdApi.React.createElement("span", null, "new text")));
    assert(target.textContent === "new text" && !target.querySelector("strong"), "Reset inline markup");
    mount.unmount();
    const input = Uint8Array.of(9, 65, 66, 67, 9);
    const binary = new Blob([input.subarray(1, 4), "-\u{1F60A}"], {type:"TEXT/PLAIN"});
    input.fill(0);
    const url = URL.createObjectURL(binary);
    const reply = await fetch(url);
    assert(binary.type === "text/plain" && binary.size === 8 && await reply.clone().text() === "ABC-\u{1F60A}", "Blob bytes");
    const file = new File([binary],"example.txt",{type:"text/plain",lastModified:12345});
    const reader = new FileReader(), history = [];
    for (const event of ["loadstart","load","abort","loadend"])
        reader.addEventListener(event, e=>history.push(e.type));
    reader.readAsText(file);
    assert(reader.readyState===FileReader.LOADING,"Reader turn");
    rejected(()=>reader.readAsText(file),"Error");
    reader.abort();
    await Promise.resolve();
    assert(reader.readyState===reader.DONE && !reader.result && history.join()==="abort,loadend","Reader abort");
    reader.readAsDataURL(file);
    await Promise.resolve();
    assert(history.join()==="abort,loadend,loadstart,load,loadend" && reader.result.startsWith("data:text/plain;base64,"),
        "Reader events");
    const decoded=await (await fetch(reader.result)).blob();
    assert(await decoded.text()===await file.text() && decoded.type==="text/plain","Local URL bytes");
    reader.readAsArrayBuffer(file);
    await Promise.resolve();
    new Uint8Array(reader.result).fill(42);
    assert(await file.text()===await binary.text(),"Reader result isolation");
    reader.readAsText(file);
    await Promise.resolve();
    assert(reader.result===await file.text(),"Reader text");
    const image=new Image();
    image.src="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=";
    await image.decode();
    assert(image.complete && image.naturalWidth===1 && image.naturalHeight===1,"Local image size");
    assert(image instanceof HTMLImageElement && image instanceof HTMLElement &&
        image instanceof Node && image.ownerDocument===document,"Image identity");
    const img=document.createElement("img");
    let loaded=0;
    img.addEventListener("load",event=>{ if (event.target===img) ++loaded; });
    const src=Object.getOwnPropertyDescriptor(HTMLImageElement.prototype,"src");
    const setter=Element.prototype.setAttribute;
    assert(src?.get && src?.set && setter===img.setAttribute,"Image properties");
    img.setAttribute("width","31");
    img.setAttribute("src",image.src);
    await img.decode();
    assert(loaded===1 && img.complete && img.width===31 && img.naturalWidth===1 &&
        src.get.call(img)===image.src && img.getAttribute("src")===image.src,"DOM image decode");
    const local=URL.createObjectURL(new Blob([Uint8Array.fromBase64(image.src.split(",")[1])],{type:"image/png"}));
    src.set.call(img,local);
    URL.revokeObjectURL(local);
    await img.decode();
    assert(loaded===2 && img.naturalHeight===1 && img.currentSrc===local,"Revoked image link");
    img.removeAttribute("src");
    assert(!img.hasAttribute("src") && img.complete && img.naturalWidth===0,"Cleared image");
    image.src="data:image/png;base64,SGVsbG8=";
    assert(await image.decode().then(()=>false,()=>true),"Invalid image must fail");
    image.src="https://example.invalid/icon.png";
    assert(await image.decode().then(()=>false,()=>true),"No remote image load");
    const buf = new Uint8Array(await reply.clone().arrayBuffer());
    const d = new TextDecoder();
    assert(d.decode(buf.subarray(1, 6), {stream:true}) === "BC-" && d.decode(buf.subarray(6)) === "\u{1F60A}", "Decoder stream");
    assert(await (await reply.blob()).slice(0, -5).text() === "ABC", "Blob slice");
    rejected(() => new TextDecoder("utf-8",{fatal:true}).decode(Uint8Array.of(0xff)), "TypeError");
    rejected(() => new Worker(url), "TypeError");
    URL.revokeObjectURL(url);
    assert(await fetch(url).then(() => false, () => true), "Revoked URL");
    rejected(() => new Worker("https://example.invalid/script.js"), "TypeError");
    const blob = new Blob(["onmessage = async e => {",
        "if (self !== globalThis || typeof BdApi !== 'undefined' || typeof window !== 'undefined' ||",
        " typeof require !== 'undefined' || typeof document !== 'undefined' || typeof fetch !== 'undefined') throw Error('scope');",
        "await Promise.resolve();",
        "if (e.data.self !== e.data || e.data.a !== e.data.b) throw Error('lost identity');",
        "e.data.a[0]++;",
        "setTimeout(() => postMessage({name: self.name, a: e.data.a, n: 2n ** 54n}), 3);",
        "};"
    ], {type:"text/javascript"});
    const uri = URL.createObjectURL(new Blob([blob],{type:blob.type}));
    rejected(() => new Worker(uri, {type:"module"}), "TypeError");
    const one = new Worker(uri, {name:"first"}), two = new Worker(uri, {name:"second"});
    rejected(() => new Worker(uri), "RangeError");
    URL.revokeObjectURL(uri);
    rejected(() => new Worker(uri), "TypeError");
    const big = new Uint8Array(1024 * 1024);
    rejected(() => one.postMessage(big, [big.buffer]), "RangeError");
    rejected(() => one.postMessage(() => {}, [big.buffer]), "DataCloneError");
    assert(big.buffer.byteLength === 1024 * 1024, "A failed send detached its input");
    const once = (worker, n, transfer) => new Promise((resolve, reject) => {
        const fail = () => reject(Error("removed listener fired"));
        worker.onerror = event => reject(event.error);
        worker.addEventListener("message", fail);
        worker.removeEventListener("message", fail);
        worker.addEventListener("message", e => resolve(e.data), {once:true});
        const bytes = Uint8Array.of(n);
        const data = {a:bytes,b:bytes}; data.self = data;
        worker.postMessage(data, transfer ? [bytes.buffer] : []);
        assert(bytes.length === (transfer ? 0 : 1), "Transfer ownership");
        if (!transfer) bytes[0] = 99;
    });
    const [first, second] = await Promise.all([once(one, 7, false), once(two, 91, true)]);
    assert(first.name === "first" && second.name === "second" && first.a[0] === 8 && second.a[0] === 92 &&
        first.n === 2n ** 54n, "Independent clones");
    one.terminate(); two.terminate(); two.terminate();
    const bad = URL.createObjectURL(new Blob(["throw Error('child failed')"]));
    const why = await new Promise(resolve => { new Worker(bad).onerror = e => resolve(e.message); });
    URL.revokeObjectURL(bad);
    assert(why.includes("child failed"), "Unreported child error");
    const late = URL.createObjectURL(new Blob(["postMessage(0)"]));
    const dead = new Worker(late);
    dead.onmessage = () => { globalThis.value = "late"; };
    dead.terminate();
    URL.revokeObjectURL(late);
    const final = URL.createObjectURL(new Blob(["postMessage('finished'); close();"]));
    const worker = new Worker(final);
    worker.onmessage = ({data}) => { globalThis.value = data; };
    URL.revokeObjectURL(final);
 };
 module.exports = { start:run, stop(){} };
)JS";
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.start() || !app.invokeLifecycle("start")) {
            std::printf("FAIL local worker: %ls %ls\n", app.error().c_str(), app.lastError().c_str()); return false;
        }
        const auto deadline = GetTickCount64() + 1000;
        while (app.debugRun("globalThis.value") != "finished" && GetTickCount64() < deadline) {
            app.tick();
            Sleep(2);
        }
        if (app.debugRun("globalThis.value") != "finished" || !app.invokeLifecycle("stop")) return false;
    }
    std::puts("PASS one-shot DOM insertion immediate existing parent removal and cancellation");
    std::puts("PASS shared markup fragments order click serialization and atomic limits");
    std::puts("PASS lazy grammars balanced syntax spans inert markup and React child transitions");
    std::puts("PASS Blob URLs, isolated worker messages, binary transfers, bounds, errors and cancellation");

    // Exercise the actual imported library against an independent responder.
    // This protocol lives in the test only. The runtime sees ordinary messages.
    std::ofstream(source / L"index.ts") << R"TS(
        import definePlugin from "@utils/types";
        import { WorkerClient } from "@vap/core/ipc";
        let connection: WorkerClient;
        export default definePlugin({
            name: "AsyncClient",
            async start() {
                if (!IS_DISCORD_DESKTOP || !IS_UPDATER_DISABLED || IS_DEV || IS_WEB || IS_EXTENSION ||
                    IS_REPORTER || IS_ANTI_CRASH_TEST || IS_STANDALONE || IS_USERSCRIPT || IS_VESKTOP)
                    throw Error("Wrong desktop build flags");
                const script = [
                    "self.addEventListener('message', ({data: {event, data}}) => {",
                    "if (event !== 'vapIpc:message') return;",
                    "postMessage({event, data: {name:data.name, source:self.name, destination:data.source,",
                    "nonce:data.nonce, data:data.data.reduce((a,b) => a+b,0)}});",
                    "});",
                    "postMessage({event:'vapIpc:handshake',data:{id:self.name,channelIds:[]}});"
                ].join("\n");
                connection = new WorkerClient("client", "calculator", new Blob([script]), {name:"calculator"});
                await connection.init();
                globalThis.answer = await connection.run("sum", 15, 19, 8);
            },
            stop() { connection?.destroy(); }
        });
    )TS";
    PluginHost host(work, client);
    if (host.installScript(source) != L"AsyncClient") return false;
    compat::JsCompatRuntime app(client, {}, work / L"plugins/vc-AsyncClient.vencord.js");
    if (!app.start() || !app.invokeLifecycle("start") || app.debugRun("globalThis.answer") != "42" ||
        !app.invokeLifecycle("stop")) {
        std::printf("FAIL compiled WorkerClient: %ls %ls\n",app.error().c_str(), app.lastError().c_str());
        return false;
    }
    std::puts("PASS original IPC WorkerClient handshake, request, response and destroy");
    return true;
}

// This test is only called by the opt-in, digest-checked Vencord archive
// harness. A successful compile must not hide a missing runtime resource.
inline bool originalAsyncFailure(HWND client) {
    const auto root = fs::current_path();
    const auto workspace = root / L"async-approval";
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root / L"portable.flag") ||
        !fs::create_directory(workspace)) return false;
    PluginArchive source(root / L"Vencord.zip");
    for (size_t i = 0; i < source.entries().size(); ++i) {
        if (source.entries()[i].label != "shikiCodeblocks.desktop") continue;
        PluginHost host(workspace, client);
        const auto id = host.installArchive(source, i);
        if (id != L"ShikiCodeblocks") return false;
        const auto plugins = host.scan();
        if (plugins.size() != 1 || plugins[0].enabled || plugins[0].running) return false;
        if (host.start(id) || host.status(id).find(L"unavailable offline") == std::wstring::npos) {
            std::printf("FAIL original async start: %ls\n", host.status(id).c_str());
            return false;
        }
        const auto after = host.scan();
        if (after.size() != 1 || after[0].enabled || after[0].running || after[0].jsRuntime) return false;
        std::puts("PASS original ShikiCodeblocks import and unavailable offline resource rollback");
        return true;
    }
    return false;
}

// No explicit terminate in the plugin. The host owns shutdown on both a
// normal disable and the abrupt close of the whole plugin realm.
inline bool workerReloads(HWND client, const fs::path& workspace) {
    const auto script = workspace / L"Repeated.plugin.js";
    std::ofstream(script) << R"JS(
        module.exports = {
            async start() {
                const source = new Blob(["postMessage(41); onmessage = e => postMessage(e.data + 1)"]);
                const url = URL.createObjectURL(source);
                const worker = new Worker(url);
                URL.revokeObjectURL(url);
                await new Promise((resolve, reject) => {
                    worker.onerror = e => reject(e.error);
                    worker.onmessage = ({data}) => {
                        if (data === 41) worker.postMessage(data);
                        else if (data === 42) resolve();
                        else reject(Error("wrong reply"));
                    };
                });
            },
            stop() {}
        };
    )JS";
    const auto cycle = [&](int index) {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.start() || !app.invokeLifecycle("start") || (index % 2 && !app.invokeLifecycle("stop"))) {
            std::printf("FAIL worker cycle %d: %ls %ls\n", index, app.error().c_str(), app.lastError().c_str());
            return false;
        }
        return true;
    };
    if (!cycle(0) || !cycle(1)) return false;
    DWORD before{}, after{};
    if (!GetProcessHandleCount(GetCurrentProcess(), &before)) return false;
    const auto start = GetTickCount64();
    for (int n = 0; n < 100; ++n) if (!cycle(n)) return false;
    if (!GetProcessHandleCount(GetCurrentProcess(), &after)) return false;
    std::printf("Worker reloads: %llu ms, handles %lu to %lu\n", GetTickCount64()-start, before, after);
    if (after > before + 2) return false;

    // Interrupt a busy child even when its owner dies before a reply.
    std::ofstream(script) << R"JS(
        module.exports = {
            async start() {
                const worker = new Worker(URL.createObjectURL(new Blob(["postMessage(1); for (;;) {}"])));
                await new Promise(resolve => worker.onmessage = resolve);
            }, stop() {}
        };
    )JS";
    const auto busy = GetTickCount64();
    if (!cycle(0) || GetTickCount64() - busy > 1500) return false;
    std::puts("PASS 100 worker reloads and busy child cancellation");
    return true;
}
} // namespace bp::test
