// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool betterDiscordExports(HWND client,const fs::path& workspace) {
    const auto path=workspace/L"Multiple words.plugin.js";
    const std::string header=R"JS(/**
 * @description Inline @name NotTheName
 * continues here
 * @name Factory Example
 * @author Developer
 * @version 4.2.1
 * @source https://example.invalid/
 * @tag first
 * @tag second
 * @runAt idle
 */
)JS";
    const std::string prelude=R"JS("use strict";
        const privateBinding=42;
        if (exports!==module.exports || __filename!==module.filename ||
            __filename!=="Multiple words.plugin.js" || __dirname!=="plugins") throw Error("CommonJS scope");
        let unavailable=false;
        try {require("fs")} catch {unavailable=true}
        if (!unavailable) throw Error("unexpected module");
        const util=require("util");
        const query=BdApi.Webpack.Filters.byKeys("inspect","promisify");
        const [shared]=BdApi.Webpack.getBulk({filter:query});
        if (util!==module.require("node:util") || shared!==util || util!==BdApi.Webpack.getByKeys("inspect","promisify") ||
            require.resolve("node:util")!=="node:util")
            throw Error("worker utility module identity");
        let invoked=false;
        const sample={name:"example",get flag(){invoked=true;}};
        sample.self=sample;
        if (util.inspect(sample,{compact:true})!=="<ref *1> { name: 'example', flag: [Getter], self: [Circular *1] }" ||
            invoked || util.format("key=%s count=%d","list",3)!=="key=list count=3")
            throw Error("worker utility display");
        const signalFn=function(callback){callback(null,this);};
        const original=function(){};
        original[util.promisify.custom]=signalFn;
        if (util.promisify(original)!==signalFn) throw Error("async hook identity");
        const E=require("events");
        if (E!==require("node:events") || E.EventEmitter!==E) throw Error("events identity");
        class Changes extends E {}
        const bus=new Changes(), order=[], signal=Symbol("change");
        function after(value) { order.push("after"+value); }
        bus.on(signal,after).prependOnceListener(signal,function before(value) {
            if (this!==bus) throw Error("listener receiver");
            this.off(signal,after);
            order.push("first"+value);
            if (this.emit(signal,2)) throw Error("once reentry");
        });
        if (!bus.emit(signal,1) || order.join()!=="first1,after1" || bus.eventNames().length)
            throw Error("in-flight event changes");
        bus.on("x",after).once("x",after).removeListener("x",after);
        if (bus.listenerCount("x",after)!==1 || bus.rawListeners("x")[0]!==after) throw Error("duplicates");
        bus.removeAllListeners();
        let failure;
        try { bus.emit("error",new Error("test")); } catch (e) { failure=e.message; }
        if (failure!=="test") throw Error("unhandled error");
        globalThis.events=[];
        function verify(meta) {
            if (meta.name!=="Factory Example" || meta.id!==meta.name || meta.version!=="4.2.1" ||
                meta.filename!==__filename || meta.slug!=="Multiple-words" || meta.author!=="Developer" ||
                meta.description!=="Inline @name NotTheName continues here" ||
                meta.source!=="https://example.invalid/" || meta.tag.join()!=="first,second" ||
                meta.format!=="jsdoc" || meta.runAt!=="idle" || !(meta.modified>0 && meta.added>0))
                throw Error("incorrect metadata");
            globalThis.size=meta.size;
            events.push("init");
        }
        const methods={
            start(){this.started=true;events.push("start")},
            stop(){if (!this.started) throw Error("lost instance"); events.push("stop")}
        };
    )JS";
    for (const auto* declaration:{
        "module.exports=meta=>{verify(meta);return methods};return;",
        "exports.default=meta=>{verify(meta);return methods};",
        "module.exports=class {constructor(meta){verify(meta);Object.assign(this,methods)}};",
        "module.exports=function(meta){verify(meta);return methods};",
        "module.exports=()=>{throw Error('static export invoked')};Object.assign(module.exports,methods);events.push('init');"
    }) {
        const bool direct=std::string_view(declaration).find("static export")!=std::string_view::npos;
        auto bytes=header+prelude+declaration;
        std::ofstream(path,std::ios::binary)<<bytes;
        compat::JsCompatRuntime runtime(client,{},path);
        if (!runtime.start() || !runtime.hasLifecycle() ||
            runtime.debugRun("typeof privateBinding+':'+events.join()")!="undefined:init" ||
            (!direct && runtime.debugRun("String(globalThis.size)")!=std::to_string(bytes.size())) ||
            !runtime.invokeLifecycle("start") || !runtime.invokeLifecycle("stop") ||
            runtime.debugRun("events.join()")!="init,start,stop") {
            std::printf("FAIL BetterDiscord exports %s %ls %ls\n",declaration,runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        }
        runtime.stop();
    }
    for (const auto* bad:{
        "module.exports=()=>({start(){}});", "module.exports=class {stop(){}};",
        "module.exports=()=>{throw Error('failed factory')};", "module.exports=null;"
    }) {
        std::ofstream(path,std::ios::binary)<<header<<bad;
        compat::JsCompatRuntime runtime(client,{},path);
        if (runtime.start() || runtime.hasLifecycle() || runtime.error().empty()) return false;
    }
    std::puts("PASS BetterDiscord original source scope metadata classes factories default exports static lifecycle rollback");
    return true;
}

// The unmodified plugin discovers and patches methods during initialization.
// Supply only a local action surface. Nothing here contacts a Discord account.
inline bool originalReplyFactory(HWND client) {
    const auto folder=fs::canonical(fs::current_path());
    if (!folder.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(folder/L"portable.flag")) return false;
    const auto path=folder/L"data/plugins/NoReplyMention.plugin.js";
    const auto connect=[](compat::JsCompatRuntime& worker) {
        return worker.debugRun(R"JS(
            globalThis.replyActions={
                createPendingReply({channelId,shouldMention}) {
                    return {type:"CREATE_PENDING_REPLY",channelId,shouldMention};
                },
                deletePendingReply(channelId) { return {type:"DELETE_PENDING_REPLY",channelId}; }
            };
            globalThis.original=replyActions.createPendingReply;
            globalThis.VencordHost={modules:new Map([["reply",replyActions]])};
            globalThis.reply=()=>JSON.stringify(replyActions.createPendingReply({channelId:"local",shouldMention:true}));
            reply()
        )JS")==R"({"type":"CREATE_PENDING_REPLY","channelId":"local","shouldMention":true})";
    };
    compat::JsCompatRuntime runtime(client,{},path);
    if (!runtime.start(connect) || !runtime.hasLifecycle()) {
        std::printf("FAIL original reply factory init %ls\n",runtime.error().c_str());
        return false;
    }
    for (int n=0;n<2;++n) {
        if (!runtime.invokeLifecycle("start") ||
            runtime.debugRun("BdApi.Patcher.getPatchesByCaller('NoReplyMention').length")!="1" ||
            runtime.debugRun("reply()")!=R"({"type":"CREATE_PENDING_REPLY","channelId":"local","shouldMention":false})" ||
            runtime.debugRun("replyActions.deletePendingReply('local').channelId")!="local" ||
            !runtime.invokeLifecycle("stop") ||
            runtime.debugRun("replyActions.createPendingReply===original && BdApi.Patcher.getPatchesByCaller('NoReplyMention').length===0 && reply()")
                !=R"({"type":"CREATE_PENDING_REPLY","channelId":"local","shouldMention":true})") {
            std::printf("FAIL original reply patch %ls %s\n",runtime.lastError().c_str(),runtime.debugRun("reply()").c_str());
            return false;
        }
    }
    runtime.stop();
    compat::JsCompatRuntime disconnected(client,{},path);
    if (disconnected.start() && disconnected.invokeLifecycle("start")) return false;
    std::puts("PASS original NoReplyMention factory metadata local action patch restore repeat and unavailable target");
    return true;
}
} // namespace bp::test
