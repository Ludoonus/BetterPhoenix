// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool pluginMutations(HWND client, const fs::path& workspace) {
    const auto work = workspace/L"mutation-observers";
    fs::create_directories(work);
    const auto script = work/L"Observed.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Observed
 * @version 1.0.0
 * @author Test
 * @description Worker-local observer lifecycle
 */
globalThis.events = [];
globalThis.stale = 0;
globalThis.routes = [];
const bus=BdApi.Webpack.getByKeys("subscribe","dispatch");
const selected=BdApi.Webpack.getStore("SelectedChannelStore");
module.exports = class {
    onSwitch() {
        routes.push(arguments.length || !this.running ? "wrong receiver" : selected.getChannelId());
    }
    observer(record) {
        if (record.target === document.body && record.type === "childList")
            events.push(record.addedNodes.item(0)?.tagName ?? "removed");
        else events.push("unexpected");
    }
    async start() {
        events.length = routes.length = 0;
        this.running=true;
        bus.dispatch({type:"CONNECTION_OPEN",guilds:[{id:"10",joinedThreads:[],channels:[
            {id:"11",type:0},{id:"12",type:0}]}],guildJoinRequests:[],relationships:[],presences:[],readStates:[]});
        bus.dispatch({type:"CHANNEL_SELECT",channelId:"11"});
        bus.dispatch({type:"CHANNEL_SELECT",channelId:"11"});
        bus.dispatch({type:"CHANNEL_SELECT",channelId:"100"});
        bus.dispatch({type:"CHANNEL_SELECT",channelId:"12"});
        if (routes.join()!=="11,12") throw Error("selection callback order: "+routes);
        const card = document.createElement("section");
        card.textContent = "before";
        const observed = [];
        const subscription = new MutationObserver(function(records, owner) {
            if (owner !== this || owner !== subscription) throw Error("receiver");
            for (const r of records) if (r instanceof MutationRecord)
                observed.push(r.type + ":" + r.oldValue);
        });
        subscription.observe(document, {subtree:true, attributeFilter:["role","class","id"], attributeOldValue:true,
            characterDataOldValue:true});
        document.body.appendChild(card);
        card.setAttribute("role","note");
        card.className="primary";
        card.id="status";
        card.classList.replace("primary","selected");
        if (card.classList.toggle("selected",true)!==true || card.classList.item(0)!=="selected") throw Error("class tokens");
        card.setAttribute("skip","n");
        card.remove();
        card.removeAttribute("role");
        card.firstChild.data = "after";
        if (events.length || observed.length) throw Error("synchronous delivery");
        await Promise.resolve();
        card.firstChild.data = "detached";
        await Promise.resolve();
        if (events.join() !== "SECTION,removed" ||
            observed.join() !== "attributes:null,attributes:null,attributes:null,attributes:primary,attributes:note,characterData:before")
            throw Error("observer order or subtree lifetime: " + events + " / " + observed);
        subscription.disconnect();
        const retained = new MutationObserver(() => ++stale);
        retained.observe(document.body, {childList:true});
        if (stale) throw Error("surviving registration");
        const wrap = document.createElement("section");
        wrap.innerHTML = '<b class="first">0</b>';
        const found = wrap.getElementsByClassName("first");
        wrap.firstElementChild.insertAdjacentHTML("afterend", "<i>1</i>");
        const clone = found[0].cloneNode(true);
        wrap.lastElementChild.replaceWith("2",clone);
        if (found.length!==2 || found[1]!==clone || wrap.textContent!=="020" ||
            clone.getRootNode()!==wrap || clone.parentElement!==wrap) throw Error("live child views");
    }
    stop() {
        this.running=false;
        bus.dispatch({type:"CHANNEL_SELECT",channelId:"11"});
        if (routes.join()!=="11,12,12") throw Error("onSwitch survived stop");
        document.body.append("stop");
        document.body.replaceChildren();
    }
};
)JS";
    compat::JsCompatRuntime app(client, {}, script);
    if (!app.loadStorage(work,L"observed") || !app.start()) return false;
    for (unsigned run=0;run<4;run++) {
        if (app.wantsNavigation() || !app.invokeLifecycle("start") || !app.wantsNavigation()) return false;
        app.navigationChanged(nullptr);
        app.navigationChanged(HWND_MESSAGE);
        app.tick();
        if (app.debugRun("routes.join()")!="11,12") return false;
        app.navigationChanged(client);
        app.navigationChanged(client);
        app.tick();
        app.navigationChanged(client);  // pending when the plugin is disabled
        if (app.debugRun("routes.join()")!="11,12,12" ||
            !app.invokeLifecycle("stop") || app.wantsNavigation() ||
            app.debugRun("events.join()")!="SECTION,removed" || app.debugRun("String(stale)")!="0") {
            std::wprintf(L"FAIL lifecycle observers cycle %u: %ls\n",run,app.lastError().c_str());
            return false;
        }
    }
    std::puts("PASS native navigation coalesces callbacks, rejects stale windows and detaches before stop");
    std::puts("PASS BetterDiscord route changes use the committed channel, skip duplicates and detach before stop");
    std::puts("PASS BetterDiscord observer child records, scoped mutation batches, detached nodes and repeated teardown");
    return true;
}
} // namespace bp::test
