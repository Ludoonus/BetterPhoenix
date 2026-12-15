// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include "source_import.hpp"

namespace bp::test {

// Run the locale and parser contracts in their own fresh runtimes. Native
// locale initialization and first React mount should not share a plugin
// startup deadline with the module registry checks below.
inline bool formattingFixture(HWND client,const fs::path& workspace,const wchar_t* id,const char* body) {
    const auto dir=workspace/id;
    if (!fs::create_directory(dir)) return false;
    std::ofstream(dir/L"index.ts",std::ios::binary)<<R"TS(
        import definePlugin from "@utils/types";
        import { React, Parser, moment } from "@webpack/common";
        export default definePlugin({
            name: "FormattingFixture",
            start() {
                const api=BdApi.Webpack;
                const verify=(ok,msg)=>{ if (!ok) throw Error(msg); };
                const instant=Date.UTC(2021,3,20,16,20,30);
    )TS"<<body<<R"TS(
                globalThis.checked=true;
            },
            stop() {}
        });
    )TS";
    const auto script=dir/L"format.vencord.js";
    const auto compiled=vencord::compile(dir);
    std::ofstream(script,std::ios::binary)<<compiled.script;
    compat::JsCompatRuntime runtime(client,{},script);
    const auto started=GetTickCount64();
    if (!runtime.start() || !runtime.invokeLifecycle("start") || runtime.debugRun("checked")!="true" ||
        !runtime.invokeLifecycle("stop")) {
        std::printf("FAIL %ls after %llu ms %ls %ls\n",id,GetTickCount64()-started,
            runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.stop();
    return true;
}

inline bool formattingContracts(HWND client,const fs::path& workspace) {
    if (!formattingFixture(client,workspace,L"locale-formatting",R"TS(
                const format = new Intl.NumberFormat("en-US", {minimumFractionDigits:2, maximumFractionDigits:2}).format;
                const date = new Intl.DateTimeFormat("en-US", {year:"numeric",month:"numeric",day:"numeric",timeZone:"UTC"});
                const names = new Intl.DisplayNames(["en"], {type:"language"});
                const combined=new Intl.DateTimeFormat("en-US",{dateStyle:"full",timeStyle:"medium",timeZone:"UTC"});
                const relative=new Intl.RelativeTimeFormat("en-US",{numeric:"auto"});
                verify(combined.format(instant).includes("Tuesday") && combined.format(instant).includes("4:20:30") &&
                    new Intl.DateTimeFormat("de-DE",{timeStyle:"short",timeZone:"UTC"}).format(instant)==="16:20" &&
                    combined.resolvedOptions().timeStyle==="medium" && relative.format(-1,"day")==="yesterday" &&
                    relative.format(2,"hours")==="in 2 hours" &&
                    new Intl.RelativeTimeFormat("en").format(-1,"day")==="1 day ago","native date styles");
                for (const invalid of [()=>new Intl.DateTimeFormat("en",{dateStyle:"huge"}),
                    ()=>combined.format(NaN),()=>relative.format(Infinity,"day"),()=>relative.format(1,"millennium")]) {
                    let threw=false;
                    try { invalid(); } catch(e) { threw=e instanceof RangeError; }
                    verify(threw,"invalid date input");
                }
                verify(Intl===window.Intl && format(-1234.995)==="-1,235.00" && format(9007199254740993n)==="9,007,199,254,740,993.00" &&
                    Intl.NumberFormat("de-DE").format(1234.5)==="1.234,5" && Intl.NumberFormat("en-US").format(2.5e-3)==="0.003" &&
                    /^0?1\/0?2\/2025$/.test(date.format(Date.UTC(2025,0,2))) &&
                    names.of("de")==="German" && names.of("fr-FR").includes("French"),"native formatting");
    )TS")) return false;
    std::puts("PASS independent locale formatting, display names, date styles and invalid inputs");
    if (!formattingFixture(client,workspace,L"timestamp-rendering",R"TS(
                {
                    const container=document.body.appendChild(document.createElement("div"));
                    const root=BdApi.ReactDOM.createRoot(container);
                    const render=text=>root.render(React.createElement("div",null,...Parser.parse(text)));
                    const after=globalThis.setTimeout, cancel=globalThis.clearTimeout, pending=new Set();
                    globalThis.setTimeout=(fn, ms)=>{
                        const id=after(fn,ms);
                        if (ms>100) pending.add(id);
                        return id;
                    };
                    globalThis.clearTimeout=id=>{pending.delete(id);return cancel(id);};
                    try {
                        const sec=instant/1000;
                        verify(api.getByKeys("parse","defaultRules")===Parser,"shared parser export");
                        render(["t","T","d","D","s","S","f","F"].map(c=>"<t:"+sec+":"+c+">").join(" ")+" <t:"+sec+">");
                        const labels=Array.from(container.querySelectorAll("time"));
                        verify(labels.length===9 && labels[0].textContent===new Intl.DateTimeFormat(undefined,{timeStyle:"short"}).format(instant)
                            && labels[6].textContent===labels[8].textContent && labels.every(el=>el.textContent)
                            && !pending.size,"absolute timestamps without timers");
                        render("`<t:1:t>` <t:1:z> <t:999999999999> \\<t:1:d> <@1234>");
                        verify(!container.querySelector("time") && container.querySelector("code")?.textContent==="<t:1:t>" &&
                            container.textContent==="<t:1:t> <t:1:z> <t:999999999999> <t:1:d> <@1234>","literal and unsupported markup");
                        render("<t:"+sec+":R> <t:"+(sec+86400)+":R>");
                        verify(pending.size===1 && container.querySelectorAll("time").length===2,"single shared relative timer");
                        render("plain text");
                        verify(!pending.size,"relative timer left running after replacement");
                        render("<t:100:R>");
                        verify(pending.size===1,"restarted relative timer");
                    } finally {
                        root.unmount();
                        globalThis.setTimeout=after;
                        globalThis.clearTimeout=cancel;
                        container.remove();
                    }
                    verify(!pending.size,"relative timer left running after removal");
                }
    )TS")) return false;
    std::puts("PASS independent timestamp parser, absolute labels, shared relative timer and disposal");
    if (!formattingFixture(client,workspace,L"timestamp-boundaries",R"TS(
        const source=api.getByKeys("relativeTimeRounding");
        verify(source === moment && moment.relativeTimeRounding() === Math.round,"default rounding");
        verify(!moment.relativeTimeRounding(null) && !moment.relativeTimeRounding(x => x) &&
            moment.relativeTimeRounding() === Math.round,"reject nonportable rounding");
        const where=document.body.appendChild(document.createElement("div"));
        const view=BdApi.ReactDOM.createRoot(where);
        const after=setTimeout, cancel=clearTimeout, clock=Date.now, active=new Map();
        try {
            Date.now=()=>instant;
            globalThis.setTimeout=(fn,delay)=>{
                const id=after(fn,delay);
                if (delay>100) active.set(id,delay);
                return id;
            };
            globalThis.clearTimeout=id=>{ active.delete(id); return cancel(id); };
            const draw=(past,future)=>{
                const token=offset=>"<t:"+(instant/1000+offset)+":R>";
                view.render(React.createElement("div",null,...Parser.parse(token(-past)+" "+token(future))));
            };
            const check=(expected,seconds)=>{
                const format=new Intl.RelativeTimeFormat();
                const tags=where.querySelectorAll("time");
                verify(tags.length===2 && tags[0].textContent===format.format(-expected,"hour") &&
                    tags[1].textContent===format.format(expected,"hour"),"relative labels "+expected+" got ["+where.textContent+"]");
                verify(active.size===1 && Math.abs([...active.values()][0]-seconds*1000)<100,
                    "one timer at the first boundary "+seconds+" "+[...active.values()]);
            };
            draw(27360,27360);
            check(8,360);
            verify(moment.relativeTimeRounding(Math.floor),"set floor");
            check(7,1440);
            const id=[...active.keys()][0];
            verify(moment.relativeTimeRounding(Math.floor) && active.has(id),"duplicate reset the timer");
            verify(moment.relativeTimeRounding(Math.ceil),"set ceil");
            check(8,1440);
            verify(moment.relativeTimeRounding(Math.trunc),"set trunc");
            check(7,1440);
            verify(moment.relativeTimeRounding(Math.round),"restore");
            // 23h50m grows into a day before it would round up again.
            draw(85800,85800);
            check(24,600);
        } finally {
            view.unmount();
            Date.now=clock;
            globalThis.clearTimeout=cancel;
            globalThis.setTimeout=after;
            where.remove();
        }
        verify(!active.size && moment.relativeTimeRounding(Math.ceil) &&
            !active.size && moment.relativeTimeRounding(Math.round),"stale rounding subscriber");
    )TS")) return false;
    std::puts("PASS relative timestamps share one timer across forward, backward and unit boundaries");
    return true;
}

// Use locally owned functions so the registry never needs a web client or
// a module from a user's live account. Exercise both APIs in the same realm.
inline bool moduleSubscriptions(HWND client,const fs::path& workspace) {
    const auto dir=workspace/L"module-subscriptions";
    if (!fs::create_directory(dir)) return false;
    std::ofstream(dir/L"index.ts",std::ios::binary)<<R"TS(
        import definePlugin from "@utils/types";
        import { findByCode, findByCodeLazy, findComponentByCode, findComponentByCodeLazy,
            findExportedComponentLazy, waitFor, onceReady, publishModule, wreq, extractAndLoadChunks,
            extractAndLoadChunksLazy } from "@webpack";
        import { React, ThemeStore, ClientThemesBackgroundStore } from "@webpack/common";
        import { Theme, getTheme } from "@utils/discord";
        const local = findByCodeLazy("fixture function marker");
        const component = findComponentByCodeLazy("fixture render marker");
        const exported = findExportedComponentLazy("wrapped");
        function example() { return "fixture function marker"; }
        const wrapped = React.memo(React.forwardRef(function Label(props, ref) {
            return "fixture render marker";
        }));
        export default definePlugin({
            name: "ModuleSubscriptionTest",
            async start() {
                await onceReady;
                const registry = globalThis.VencordHost.modules;
                const api = BdApi.Webpack;
                const verify = (ok, msg) => { if (!ok) throw Error(msg); };
                const palette = () => ThemeStore.getState().colors;
                const query = window.matchMedia("(prefers-color-scheme: light)");
                verify(ThemeStore === BdApi.Webpack.getStore("ThemeStore") && ThemeStore.theme === "light" &&
                    query.matches && getTheme() === Theme.Light && document.documentElement.classList.contains("theme-light") &&
                    palette().accent === 0x173ab9 && Object.isFrozen(palette()) &&
                    ClientThemesBackgroundStore.getLinearGradient() === "linear-gradient(red, blue)", "initial appearance");
                globalThis.themeUpdates = [];
                ThemeStore.addChangeListener(() => themeUpdates.push([ThemeStore.theme, palette().accent,
                    ClientThemesBackgroundStore.getLinearGradient(), getTheme() === Theme.Dark]));
                query.addEventListener("change", e => themeUpdates.push([e.matches,
                    document.documentElement.classList.contains("theme-midnight"),
                    document.documentElement.classList.contains("theme-light")]));
                const chunk = extractAndLoadChunksLazy(["test section", /asset part/g]);
                const remove = publishModule("test-renderer", {example}, ["test section","asset part"]);
                const resolved = chunk();
                verify(await resolved && chunk()===resolved && wreq("test-renderer").example===example,
                    "deferred native provider, cache or identity");
                verify(!(await extractAndLoadChunks(["test section"], /unknown/)) &&
                    !(await extractAndLoadChunks(["test section","not present"])) &&
                    !(await extractAndLoadChunks([])), "missing webpack chunk or custom matcher accepted");
                remove();
                verify(!(await extractAndLoadChunks(["test section"])), "removed native provider remained visible");
                let hits = 0;
                waitFor(["localExample"], (facade, id) => {
                    verify(id==="fixture" && facade.localExample === example, "late module");
                    hits++;
                });
                const pending = api.waitForModule(api.Filters.byStrings("fixture function marker"), { searchExports: true });
                const first = new AbortController();
                const second = new AbortController();
                let cancels = 0;
                const never = api.waitForModule(api.Filters.byKeys("missing"), { signal: first.signal });
                const fatal = api.waitForModule(() => false, { signal: first.signal, fatal: true })
                    .then(() => "resolved", () => "rejected");
                first.signal.onabort = () => cancels++;
                first.signal.addEventListener("abort", e => { if (e.target===first.signal) cancels++; }, { once: true });
                first.abort("stopped");
                first.abort("duplicate");
                verify(first !== second && first.signal instanceof AbortSignal && !second.signal.aborted &&
                    first.signal.reason==="stopped" && cancels===2 && await never === undefined && await fatal==="rejected",
                    "abort isolation");
                registry.set("fixture", {localExample:example, wrapped});
                verify(hits===1 && await pending===example && local()==="fixture function marker", "deferred resolution");
                const pattern = /fixture function marker/g;
                verify(findByCode(pattern)===example && findByCode(pattern)===example && pattern.lastIndex===0 &&
                    findComponentByCode("fixture render marker")===wrapped &&
                    component({}).type===wrapped && exported({}).type===wrapped, "nested component");
                const options={ searchExports:true };
                verify(api.getByStrings("fixture function marker",options)===example &&
                    api.getByRegex(pattern,options)===example && api.getAllByRegex(pattern,options).length===1 &&
                    api.getAllByStrings("fixture function marker",options).length===1, "BD filters");
                waitFor("localExample", (value,id) => { if (value.localExample === example && id==="fixture") hits++; });
                verify(hits===2, "immediate callback");
                registry.set("fixture",{localExample:React.createElement});
                verify(hits===2 && api.getByKeys("localExample").localExample===React.createElement &&
                    !registry.listeners.size, "retired subscription");
                registry.delete("fixture");
                verify(!api.getByKeys("localExample") && !findByCode("fixture function marker"), "removed provider");

                const button=document.createElement("button");
                let clicks=0, motion=0, keys=0;
                const signal=second.signal;
                button.addEventListener("click",()=>clicks++,{once:true});
                button.addEventListener("click",()=>clicks++,{signal});
                document.addEventListener("mousemove",()=>motion++,{signal});
                window.addEventListener("mousemove",()=>motion++,{once:true});
                window.addEventListener("keydown",()=>keys++,{signal});
                const fire=()=>{
                    button.dispatchEvent(new Event("click"));
                    document.dispatchEvent(new Event("mousemove",{bubbles:true}));
                    window.dispatchEvent(new Event("keydown"));
                };
                fire();
                second.abort();
                button.addEventListener("click",()=>clicks++,{signal});
                fire();
                verify(clicks===2 && motion===2 && keys===1,"event disposal");
                globalThis.checked=true;
            },
            stop() {}
        });
    )TS";
    const auto script=dir/L"lookup.vencord.js";
    const auto compiled=vencord::compile(dir);
    std::ofstream(script,std::ios::binary)<<compiled.script;
    std::vector<unsigned> waits;
    compat::JsCompatRuntime runtime(client,{},script);
    runtime.setPendingModules([&](unsigned count) { waits.push_back(count); });
    PanelAppearance palette;
    palette.mode=PanelAppearance::light;
    palette.hasColors=1;
    palette.colors[4]=0x173ab9;
    constexpr std::string_view gradient="linear-gradient(red, blue)";
    std::copy(gradient.begin(),gradient.end(),palette.gradient.begin());
    runtime.setPanelAppearance(palette);
    auto verifyAppearance=[&] {
        palette.mode=PanelAppearance::dark;
        runtime.setPanelAppearance(palette);
        palette.mode=PanelAppearance::midnight;
        palette.colors[4]=0;
        palette.gradient={};
        runtime.setPanelAppearance(palette);
        if (runtime.debugRun("themeUpdates.length")!="0") return false;
        runtime.tick();
        runtime.setPanelAppearance(palette);
        palette.colors[4]=0x01000000;
        runtime.setPanelAppearance(palette); // Invalid packet must be ignored.
        runtime.tick();
        return runtime.debugRun("JSON.stringify(themeUpdates)")==R"JSON([["midnight",0,null,true],[false,true,false]])JSON";
    };
    if (!runtime.start() || !runtime.invokeLifecycle("start") || runtime.debugRun("checked")!="true" ||
        !verifyAppearance() || !runtime.invokeLifecycle("stop")) {
        std::printf("FAIL module subscriptions %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.stop();
    if (waits!=std::vector<unsigned>{1,2,3,2,1,0}) {
        std::puts("FAIL pending module registry lifecycle");
        return false;
    }
    std::puts("PASS pending modules notify on registration, cancellation and deferred resolution");
    std::puts("PASS local appearance palette and gradient initial mode coalesced changes store and media listeners");
    std::puts("PASS shared module lookup immediate deferred nested React component cancellation replacement disposal");
    return true;
}
} // namespace bp::test
