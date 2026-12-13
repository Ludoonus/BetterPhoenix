// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include "source_import.hpp"

namespace bp::test {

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
        import { React } from "@webpack/common";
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
                const format = new Intl.NumberFormat("en-US", {minimumFractionDigits:2, maximumFractionDigits:2}).format;
                const date = new Intl.DateTimeFormat("en-US", {year:"numeric",month:"numeric",day:"numeric",timeZone:"UTC"});
                const names = new Intl.DisplayNames(["en"], {type:"language"});
                verify(Intl===window.Intl && format(-1234.995)==="-1,235.00" && format(9007199254740993n)==="9,007,199,254,740,993.00" &&
                    Intl.NumberFormat("de-DE").format(1234.5)==="1.234,5" && Intl.NumberFormat("en-US").format(2.5e-3)==="0.003" &&
                    /^0?1\/0?2\/2025$/.test(date.format(Date.UTC(2025,0,2))) &&
                    names.of("de")==="German" && names.of("fr-FR").includes("French"),"native formatting");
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
    compat::JsCompatRuntime runtime(client,{},script);
    if (!runtime.start() || !runtime.invokeLifecycle("start") || runtime.debugRun("checked")!="true" ||
        !runtime.invokeLifecycle("stop")) {
        std::printf("FAIL module subscriptions %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.stop();
    std::puts("PASS shared module lookup immediate deferred nested React component cancellation replacement disposal");
    return true;
}
} // namespace bp::test
