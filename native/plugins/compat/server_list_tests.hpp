// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// Use disposable store data in an isolated worker. The picker imports the
// original sources. No Discord session, message body or outbound action.
inline bool originalServerList(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag")) return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (bool indicator : {true,false}) {
        const auto file=root/L"data/plugins"/(indicator ? L"vc-ServerListIndicators.vencord.js" : L"vc-ReadAllNotificationsButton.vencord.js");
        compat::JsCompatRuntime worker(client,{},file);
        worker.enableNativePanel();
        const auto fail=[&](const char* step) {
            std::printf("FAIL server list %s %s %ls %ls\n",indicator?"indicators":"button",step,
                        worker.error().c_str(),worker.lastError().c_str());
            return false;
        };
        if (!worker.start()) return fail("load");
        const auto snapshot=worker.debugRun(R"JS(
            globalThis.emitList = event => VencordHost.dispatch(event);
            globalThis.openList = () => emitList({
                type:"CONNECTION_OPEN",
                guildFolders:{folders:[{folderId:31,folderName:"Group",guildIds:["10"]}]},
                expandedGuildFolders:[31],
                guilds:[{id:"10",name:"Local",channels:[
                    {id:"100",type:0,last_message_id:"19"},
                    {id:"101",type:2,last_message_id:"21"},
                    {id:"102",type:0,last_message_id:"22"},
                    {id:"103",type:4,last_message_id:"24"}
                ],joinedThreads:[{id:"104",parent_id:"100",last_message_id:"26"}]}],
                readStates:["100","101","102","103","104"].map(id=>({id,last_message_id:id==="102"?"22":"8"})),
                guildJoinRequests:[{guild_id:"10"},{guild_id:"11"}],
                relationships:[{id:"1",type:1},{id:"2",type:1},{id:"3",type:2}],
                presences:[{user:{id:"1"},status:"idle"},{user:{id:"3"},status:"online"}]
            });
            globalThis.storeByName = key => BdApi.Webpack.getStore(key);
            globalThis.acks = [];
            BdApi.Webpack.getByKeys("dispatch","subscribe").subscribe("BULK_ACK",e=>acks.push(e.channels));
            globalThis.labels = () => ["vc-friendcount","vc-guildcount"].map(id=>
                document.querySelector("#"+id)?.childNodes.map(node=>node.textContent).join("")??"").join("|");
            openList();
            storeByName("GuildStore").isReady() &&
                storeByName("SortedGuildStore").getGuildFolders()[0].guildIds[0]==="10" &&
                storeByName("ExpandedGuildFolderStore").isFolderExpanded(31)
        )JS");
        if (snapshot!="true") {
            std::printf("FAIL server list fixture readiness %s\n",snapshot.c_str());
            return fail("connection snapshot");
        }
        if (!worker.invokeLifecycle("start")) return fail("start");
        worker.tick();
        const auto surface=[&](std::vector<uint8_t>& image,int rows=1) {
            int w{},h{};
            if (!worker.paintCompositorSurface(image,w,h) || w!=320 || h!=(indicator ? 16*rows+4 : 19))
                return false;
            // Count painted text, ignoring alpha-only hit regions. Each
            // full-width line must be centered and visible on both sides.
            for (int line=0;line<rows;++line) {
                int left=0,right=0;
                for (int y=16*line;y<16*(line+1);++y) for (int x=0;x<w;++x) {
                    if (image[4*(y*w+x)]<80) continue;
                    if (x<96 || x>=224) return false;
                    if (x<w/2) ++left;
                    else ++right;
                }
                if (left<8 || right<8) return false;
            }
            return true;
        };
        std::vector<uint8_t> before,after;
        if (worker.debugRun("document.body.firstChild?.slot")!="serverListAbove" || !surface(before))
            return fail("native surface");
        if (indicator) {
            const auto counts=[&](const char* expected) {
                worker.tick();
                const auto actual=worker.debugRun("labels()");
                if (actual==expected) return true;
                std::printf("FAIL indicator text '%s' expected '%s'\n",actual.c_str(),expected);
                return false;
            };
            if (!counts("1 online|")) return false;
            worker.debugRun("emitList({type:'PRESENCE_UPDATES',updates:[{user:{id:'2'},status:'dnd'}]})");
            if (!counts("2 online|") || !surface(after) || before==after) return fail("presence repaint");
            if (worker.editSettings(R"({"key":"mode","input":"2"})").empty() || !counts("2 online|2 servers") ||
                !surface(after,2)) return fail("mode or second line clipped");
            worker.debugRun("emitList({type:'RELATIONSHIP_REMOVE',id:'1'})");
            if (!counts("1 online|2 servers")) return false;
            worker.debugRun("emitList({type:'RELATIONSHIP_ADD',relationship:{id:'1',type:1}})");
            if (!counts("2 online|2 servers")) return false;
        } else {
            if (worker.debugRun("document.querySelector('button')?.textContent")!="Read All" ||
                !clickPanel(worker,client,20,8) || worker.debugRun(R"JS(
                    acks.length===1 && acks[0].map(x=>x.channelId+":"+x.messageId).join()==="100:19,101:21,104:26" &&
                    acks[0].every(x=>x.readStateType===0 && !storeByName("ReadStateStore").hasUnread(x.channelId)) &&
                    storeByName("ReadStateStore").hasUnread("103")
                )JS")!="true") return fail("button dispatch");
            if (!clickPanel(worker,client,20,8) || worker.debugRun("acks.length===2 && acks[1].length===0")!="true")
                return fail("duplicate acknowledgements");
        }
        worker.debugRun("emitList({type:'LOGOUT'})");
        worker.tick();
        if (worker.debugRun("!document.body.firstChild && !storeByName('GuildStore').isReady()")!="true")
            return fail("disconnect");
        worker.debugRun("openList()");
        worker.tick();
        if (worker.debugRun("document.body.childNodes.length===1")!="true" || !surface(after,indicator?2:1))
            return fail("reconnect");
        if (!worker.invokeLifecycle("stop") ||
            worker.debugRun("emitList({type:'LOGOUT'});openList();!document.body.firstChild && document.head.childNodes.length===0 && !VencordHost.serverList.renderAll(0).length")!="true")
            return fail("teardown");
        worker.stop();
    }
    std::puts("PASS original server list indicators and read button native pixels settings local dispatch reconnect and teardown");
    return true;
}
} // namespace bp::test
