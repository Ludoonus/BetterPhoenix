// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include "../../desktop/command_view.hpp"

namespace bp::test {
inline bool localCommandApi(HWND client,const fs::path& workspace) {
    const auto script=workspace/L"Palette.plugin.js";
    std::ofstream(script)<<R"JS(
        /** @name Palette */
        const api = new BdApi("Palette");
        const {OptionTypes: T} = BdApi.Commands.Types;
        let calls=0,remove;
        module.exports = {
            start() {
                const command={
                    name:"greet", id:"sample", description:"Local reply",
                    options:[{name:"person",type:T.STRING,required:true},{name:"times",type:T.INTEGER,minValue:1,maxValue:6},
                        {name:"emphasis",type:T.BOOLEAN},{name:"style",type:T.STRING,choices:[{name:"Formal",value:"hello"}]}],
                    async execute(options,context) {
                        const [name,times,emphasis,style]=options.map(o=>o.value);
                        if (this!==command || typeof times!=="number" || context.guild || context.channel.id!=="local-draft")
                            throw Error("Callback context");
                        await Promise.resolve();
                        return {content:(++calls)+" "+style+" "+name.repeat(times)+(emphasis?"!":".")};
                    }
                };
                remove=api.Commands.register(command);
                let duplicates=0;
                try { api.Commands.register(command); } catch { ++duplicates; }
                try { BdApi.Commands.register("BetterDiscord",command); } catch { ++duplicates; }
                if (duplicates!==2 || api.Commands.getCommandsByCaller()[0]?.id!=="bd-Palette-sample" ||
                    BdApi.Commands.getCommandsByCaller("Palette")[0]?.applicationId!=="Palette")
                    throw Error("Unbound or duplicate commands");
                BdApi.Commands.register("Peer",{...command,id:"second",name:"other"});
                BdApi.Commands.unregister("Peer","second");
                api.Commands.register({id:"file",name:"file",options:[{type:T.ATTACHMENT,name:"file",required:true}],
                    execute(){ throw Error("Should not have executed"); }});
                api.Commands.register({id:"reject",name:"reject",async execute(){throw Error("Unsuccessful callback");}});
                api.Commands.register({id:"late",name:"late",execute(){return new Promise(()=>{});}});
                api.Commands.register({id:"long",name:"long",execute(){return {content:"x".repeat(8000)};}});
                api.Commands.register({id:"over",name:"over",execute(){return {content:"x".repeat(8001)};}});
            },
            stop() { remove(); remove(); api.Commands.unregisterAll(); }
        };
    )JS";
    const auto fail=[](const char* part) {std::printf("FAIL BetterDiscord local commands %s\n",part); return false;};
    for (int n=0;n<2;++n) {
        bool shown=false;
        compat::JsCompatRuntime runtime(client,{},script);
        runtime.setCommandWindow([&](bool visible,bool){shown=visible;});
        if (!runtime.loadStorage(workspace,L"command-test") || !runtime.start() ||
            !runtime.invokeLifecycle("start") || !shown) return fail("activation");
        if (runtime.commandView(R"({"openDraft":true})").find("available actions changed")==std::string::npos)
            return fail("draft action on a regular command list");
        commands::Screen picker;
        const auto result=[&](const std::string& request) {return picker.receive(runtime.commandView(request));};
        if (!result({}).empty() || picker.commands.size()!=6 || picker.commands[0].name!=L"/greet" ||
            !result(picker.choose(0)).empty() || picker.fields.size()!=4 || picker.description!=L"Local reply")
            return fail("catalog");
        picker.fields[0].input=L"雪";
        picker.fields[1].input=L"2.5";
        picker.fields[2].input=L"0";
        picker.fields[3].input=L"0";
        if (result(picker.run()).empty()) return fail("fractional count");
        picker.fields[1].input=L"7";
        if (result(picker.run()).empty()) return fail("range");
        picker.fields[1].input=L"2";
        const auto old=picker.run();
        if (!result(old).empty() || !picker.ran || picker.draft || picker.text!=L"1 hello 雪雪!")
            return fail("typed callback");
        if (!result(picker.choose(1)).empty() || picker.reason.empty() || result(old).empty())
            return fail("unsupported and stale input");
        if (!result(picker.choose(2)).empty() || result(picker.run())!=L"Unsuccessful callback")
            return fail("rejected promise");
        if (!result(picker.choose(3)).empty() || result(picker.run()).empty() ||
            !result(picker.choose(0)).empty()) return fail("stalled command recovery");
        if (!result(picker.choose(4)).empty() || !result(picker.run()).empty() || picker.text.size()!=8000)
            return fail("complete long reply");
        if (!result(picker.choose(5)).empty() || result(picker.run())!=L"The result is too long for a local draft.")
            return fail("oversized reply");
        if (!runtime.invokeLifecycle("stop") || shown || runtime.commandView({})!="{\"commands\":[]}")
            return fail("cleanup");
        runtime.stop();
    }
    std::puts("PASS BetterDiscord bound and global commands, validation, promises, stale selection, ownership and reload");
    return true;
}
} // namespace bp::test
