// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include "source_import.hpp"

namespace bp::test {

// Run the locale and parser contracts in their own fresh runtimes. Native
// locale initialization and first React mount should not share a plugin
// startup deadline with the module registry checks below.
inline bool moduleFixture(HWND client,const fs::path& workspace,const wchar_t* id,const char* body,std::string_view imports={}) {
    const auto dir=workspace/id;
    if (!fs::create_directory(dir)) return false;
    std::ofstream(dir/L"index.ts",std::ios::binary)<<imports<<R"TS(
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

inline bool sharedStoreContracts(HWND client,const fs::path& workspace) {
    if (!moduleFixture(client,workspace,L"shared-stores",R"TS(
                const s = new BdApi("Shared").Webpack;
                verify(s.getByKeys("GUILD_TEXT","GUILD_VOICE") === ChannelTypes && ChannelTypes.GUILD_STAGE_VOICE === 13 &&
                    ChannelTypes.PUBLIC_THREAD === 11 && Object.isFrozen(ChannelTypes), "channel types");
                verify(s.Stores.ChannelStore === ChannelStore && api.getStore("GuildRoleStore") === GuildRoleStore &&
                    api.getByKeys("getChannel","hasChannel") === ChannelStore &&
                    api.getByKeys("getMember","getSelfMember") === GuildMemberStore &&
                    api.getByKeys("getChannelId","getVoiceChannelId") === SelectedChannelStore &&
                    !ChannelStore.hasChannel("10") && getCurrentChannel() == null && !getCurrentGuild(), "empty registry");
                const id = SnowflakeUtils.fromTimestamp(instant);
                const cdn="https://cdn.discordapp.com/", hash="abcdef0123456789abcdef0123456789";
                const profile=Object.freeze({id,avatar:"a_"+hash,icon:hash,size:40});
                const urls=api.getByKeys("getGuildIconURL","getUserAvatarURL");
                verify(urls===IconUtils && s.getById("icon-utils")===urls && Object.isFrozen(urls) &&
                    urls.getGuildIconURL(profile)===cdn+"icons/"+id+"/"+hash+".webp?size=64" &&
                    urls.getUserAvatarURL(profile,true,128)===cdn+"avatars/"+id+"/a_"+hash+".webp?size=128&animated=true" &&
                    urls.getGuildBannerURL({id,banner:hash})===cdn+"banners/"+id+"/"+hash+".webp" &&
                    urls.getChannelIconURL(profile)===cdn+"channel-icons/"+id+"/"+hash+".webp?size=64" &&
                    urls.getGuildMemberAvatarURLSimple({userId:id,guildId:"10",avatar:hash})===
                        cdn+"guilds/10/users/"+id+"/avatars/"+hash+".webp", "public image paths");
                verify(urls.getDefaultAvatarURL("20971520")===cdn+"embed/avatars/5.png" &&
                    urls.getUserAvatarURL({id,avatar:null,discriminator:"0124"})===cdn+"embed/avatars/4.png" &&
                    urls.getEmojiURL({id,animated:true,size:9999})===cdn+"emojis/"+id+".webp?size=4096&animated=true" &&
                    urls.getAvatarDecorationURL({avatarDecoration:{asset:hash},size:2})===
                        cdn+"avatar-decoration-presets/"+hash+".png?size=16", "public image options");
                verify(!urls.getUserAvatarURL(null) && !urls.getGuildIconURL({id}) &&
                    !urls.getEmojiURL({id:"18446744073709551616"}) && !urls.getChannelIconURL({id:"../",icon:hash}) &&
                    !urls.getUserBannerURL({id,banner:"../"+hash}) && !urls.getUserAvatarURL({id:123,avatar:hash}),
                    "unsafe or missing image values");
                verify(api.getByKeys("fromTimestamp","extractTimestamp") === SnowflakeUtils &&
                    SnowflakeUtils.extractTimestamp(String(BigInt(id) + 4194303n)) === instant &&
                    SnowflakeUtils.compare(id,String(BigInt(id)+1n)) === -1 &&
                    SnowflakeUtils.fromTimestamp(1420070400000) === "0", "lossless snowflakes");
                const original = {
                    type:"CONNECTION_OPEN", user:{id:"6",username:"rain",global_name:"Rain"},
                    channelId:"100", guilds:[{id:"10", name:"Workshop", permissions:"3072",
                        channels:[{id:"100",type:0,name:"craft",permissions:"1024"}, {id:"101",type:2}],
                        joinedThreads:[{id:"102",type:11,parent_id:"100"}],
                        roles:[{id:"41",position:1,name:"One"}, {id:"42",position:2,name:"Two",color:123,permissions:"2048"}],
                        members:[{userId:"6",roles:["42"],nick:"Guest"}]}],
                    privateChannels:[{id:"103",type:1,last_message_id:"200",recipients:[{id:"7"}]},
                        {id:"104",type:3,last_message_id:"201",recipients:["7","8"]}],
                    guildJoinRequests:[], relationships:[], presences:[], readStates:[]
                };
                let channels=0,guilds=0;
                const select=()=>channels++;
                SelectedChannelStore.addChangeListener(select);
                SelectedGuildStore.addChangeListener(()=>guilds++);
                FluxDispatcher.dispatch(original);
                const ch = getCurrentChannel();
                verify(ch?.name==="craft" && ch.getGuildId()==="10" && ch===ChannelStore.getGuildChannels()["100"] &&
                    ch===GuildChannelStore.getChannels("10").SELECTABLE[0].channel &&
                    getCurrentGuild().id==="10" && !ch.isPrivate() && Object.isFrozen(ch) &&
                    ChannelStore.getChannel("101").isGuildVocal() && ChannelStore.getChannel("102").isThread() &&
                    ChannelStore.getChannel("102").parent_id==="100", "channel index or helper");
                verify(UsernameUtils.getName(UserStore.getCurrentUser())==="Rain" &&
                    UsernameUtils.getName({username:"plain"})==="plain", "display names");
                const role=GuildRoleStore.getRole("10","42");
                const member=GuildMemberStore.getSelfMember("10");
                original.guilds[0].members[0].roles[0]="41";
                verify(Object.isFrozen(member.roles) && member.roles[0]==="42" && member.nick==="Guest" &&
                    GuildMemberStore.getNick("10","6")==="Guest" && GuildMemberStore.isMember("10","6") &&
                    GuildMemberStore.getMembers("10")[0]===member && GuildMemberStore.getMemberIds("10")[0]==="6" &&
                    GuildRoleStore.getRolesSnapshot("10")["42"]===role && GuildRoleStore.getSortedRoles("10")[0]===role &&
                    role.colorString==="#00007b" && role.permissions===PermissionsBits.SEND_MESSAGES, "member or role view");
                verify(PermissionStore.can(PermissionsBits.VIEW_CHANNEL,ch) &&
                    !PermissionStore.can(PermissionsBits.SEND_MESSAGES,{id:"100",permissions:"3072"}) &&
                    PermissionStore.can(PermissionsBits.SEND_MESSAGES,getCurrentGuild()) &&
                    !PermissionStore.can(PermissionsBits.VIEW_CHANNEL,ChannelStore.getChannel("101")), "display permission scope");
                FluxDispatcher.dispatch({type:"CHANNEL_SELECT",channelId:"101",guildId:"10"});
                FluxDispatcher.dispatch({type:"CHANNEL_SELECT",channelId:"101",guildId:"10"});
                verify(channels===2 && guilds===1 && SelectedChannelStore.getCurrentlySelectedChannelId()==="101",
                    "selection subscription");
                FluxDispatcher.dispatch({type:"CHANNEL_SELECT",channelId:"103"});
                verify(channels===3 && guilds===2 && !getCurrentGuild() && getCurrentChannel().isDM() &&
                    ChannelStore.getDMFromUserId("7")==="103" && ChannelStore.getDMChannelFromUserId("7")===getCurrentChannel() &&
                    ChannelStore.getSortedPrivateChannels()[0].isGroupDM() && SelectedChannelStore.getChannelId("10")==="101",
                    "private channel selection");
                SelectedChannelStore.removeChangeListener(select);
                FluxDispatcher.dispatch({type:"LOGOUT"});
                verify(channels===3 && guilds===3 && !ChannelStore.getChannel("103") && !getCurrentChannel() &&
                    !GuildMemberStore.getSelfMember("10") && !GuildRoleStore.getRole("10","42") &&
                    !PermissionStore.can(PermissionsBits.VIEW_CHANNEL,ch), "disconnect or retired subscription");
    )TS",R"TS(
        import { ChannelStore, GuildMemberStore, GuildRoleStore, SelectedChannelStore, SelectedGuildStore,
            GuildChannelStore, ChannelTypes, PermissionsBits, PermissionStore, SnowflakeUtils, UsernameUtils, IconUtils, UserStore, FluxDispatcher }
            from "@webpack/common";
        import { getCurrentChannel, getCurrentGuild } from "@utils/discord";
    )TS")) return false;
    std::puts("PASS shared BD and Vencord channel, selection, member, role, display permissions, name and snowflake APIs");
    return true;
}

inline bool formattingContracts(HWND client,const fs::path& workspace) {
    if (!moduleFixture(client,workspace,L"native-controls",R"TS(
                const dialogs=api.getByKeys("openModal","closeModal","isModalOpen");
                const controls=api.getByKeys("Button","TextInput","Checkbox","Anchor");
                verify(dialogs?.ConfirmModal===ConfirmModal && dialogs.openModal===openModal &&
                    !dialogs.isModalOpen("initially-closed"),"modal identity");
                verify(controls?.TextInput===TextInput && controls.Checkbox===Checkbox && controls.Anchor===Anchor &&
                    controls.Button===Button && controls.Text===Text && controls.Slider===Slider &&
                    controls.Tooltip===Tooltip, "shared component identity");
                let clicks=0;
                const link=(href,props={})=>Anchor.render({href,onClick:()=>clicks++,...props},null).props;
                verify(!link("https://user:pass@example.org/path").href && !link("file:///drive").href &&
                    !link("https://example.org/",{disabled:true}).onClick, "invalid or disabled link");
                const action=link("https://example.org/a?b=1");
                action.onClick({defaultPrevented:true});
                action.onClick({ctrlKey:true});
                verify(clicks===2 && action.href==="https://example.org/a?b=1", "cancelled link callback");
    )TS",R"TS(
        import { Anchor, Checkbox, ConfirmModal, TextInput, openModal, Text, Button, Tooltip, Slider } from "@webpack/common";
    )TS")) return false;
    std::puts("PASS both module registries expose the same dialogs, controls and link behavior");
    if (!moduleFixture(client,workspace,L"locale-formatting",R"TS(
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
                const fullMonth={month:"long",day:"numeric",year:"numeric",timeZone:"UTC"};
                const us = new Intl.DateTimeFormat("en-US",fullMonth);
                const de = new Intl.DateTimeFormat("de-DE",fullMonth);
                const clock=new Intl.DateTimeFormat("en-US",{hour:"2-digit",minute:"2-digit",hour12:false,timeZone:"UTC"});
                verify(us.format(instant)==="April 20, 2021" && de.format(instant)==="20. April 2021" &&
                    clock.format(instant)==="16:20" && us.resolvedOptions().month==="long" &&
                    new Intl.DateTimeFormat("en-US",{weekday:"long",timeZone:"UTC"}).format(instant)==="Tuesday" &&
                    new Intl.DateTimeFormat("en-US",{month:"2-digit",day:"2-digit",timeZone:"UTC"})
                        .format(Date.UTC(2021,3,8))==="04/08","calendar and clock fields");
                for (const invalid of [()=>new Intl.DateTimeFormat("en",{dateStyle:"huge"}),
                    ()=>new Intl.DateTimeFormat("en",{month:"forever"}),()=>new Intl.DateTimeFormat("en",{hourCycle:"h66"}),
                    ()=>new Intl.DateTimeFormat("en",{fractionalSecondDigits:6}),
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
    if (!moduleFixture(client,workspace,L"locale-rules",R"TS(
                const zones=Intl.supportedValuesOf("timeZone");
                const sample=zones.indexOf("America/New_York");
                verify(zones.length>200 && sample>=0 && zones.includes("Asia/Tokyo") &&
                    zones.every((v,i)=>!i || v>zones[i-1]),"distinct time zones");
                zones.splice(sample,1);
                verify(Intl.supportedValuesOf("timeZone").includes("America/New_York"),"independent lists");
                const clock=(zone)=>new Intl.DateTimeFormat("en-GB",{timeStyle:"short",timeZone:zone});
                const eastern=clock("america/new_york");
                verify(eastern.resolvedOptions().timeZone==="America/New_York" &&
                    eastern.format(Date.UTC(2024,2,10,6,59))==="01:59" &&
                    eastern.format(Date.UTC(2024,2,10,7))==="03:00" &&
                    clock("Asia/Tokyo").format(instant)==="01:20" &&
                    new Intl.DateTimeFormat("en-US",{hour:"2-digit",minute:"2-digit",hour12:false,
                        timeZone:"Asia/Tokyo"}).format(instant)==="01:20","IANA named date/time zones");
                verify(new Intl.DateTimeFormat("en",{timeZone:"Etc/UTC"}).resolvedOptions().timeZone==="UTC" &&
                    !!new Intl.DateTimeFormat().resolvedOptions().timeZone,"resolved time zones");
                const plurals=new Intl.PluralRules("ru-RU");
                verify([1,2,5,11,21,22,25,1.2,Infinity].map(n=>plurals.select(n)).join()===
                    "one,few,many,many,one,few,many,other,other" &&
                    plurals.resolvedOptions().pluralCategories.join()==="one,few,many,other","CLDR plurals");
                const ordinal=new Intl.PluralRules("en-US",{type:"ordinal"});
                verify([1,2,3,4,11,21].map(n=>ordinal.select(n)).join()==="one,two,few,other,other,one" &&
                    new Intl.PluralRules("en",{maximumFractionDigits:0}).select(.9)==="one" &&
                    new Intl.PluralRules("en",{minimumFractionDigits:2}).select(1)==="other","plural precision");
                verify(new Intl.DisplayNames("de",{type:"language"}).of("de")==="Deutsch" &&
                    new Intl.DisplayNames("en",{type:"region"}).of("CA")==="Canada" &&
                    new Intl.DisplayNames("en",{type:"script"}).of("Latn")==="Latin","language, region, script");
                for (const invalid of [()=>clock("Invalid/Zone"),()=>clock("UTC\0GMT"),()=>clock("../../local"),
                        ()=>new Intl.PluralRules("en",{type:"bad"}),()=>new Intl.PluralRules("en",{minimumFractionDigits:2,maximumFractionDigits:1}),
                        ()=>new Intl.DisplayNames("en",{type:"region"}).of("../")]) {
                    let threw=false;
                    try { invalid(); } catch(e) { threw=e instanceof RangeError; }
                    verify(threw,"invalid locale argument");
                }
    )TS")) return false;
    std::puts("PASS native time zones, daylight saving, cardinal and ordinal rules, regions and scripts");
    if (!moduleFixture(client,workspace,L"date-fields",R"TS(
                const input=instant+427;
                for (const formatter of [
                    new Intl.DateTimeFormat("en-US"),
                    new Intl.DateTimeFormat("de-DE",{timeZone:"Europe/Berlin",dateStyle:"long",timeStyle:"long"}),
                    new Intl.DateTimeFormat("ar-EG",{timeZone:"UTC",year:"numeric",month:"long",day:"numeric"}),
                    new Intl.DateTimeFormat("fr-FR",{timeZone:"Asia/Tokyo",timeZoneName:"short"}),
                    new Intl.DateTimeFormat("en-GB",{timeZone:"America/New_York",hour:"2-digit",minute:"2-digit",second:"2-digit",fractionalSecondDigits:3}),
                ]) {
                    const parts=formatter.formatToParts(input);
                    verify(parts.every(p=>p.value.length && p.type!=="unknown") &&
                        parts.map(p=>p.value).join("")===formatter.format(input),"parts round trip");
                }
                const time=new Intl.DateTimeFormat("en-US",{timeZone:"Asia/Tokyo",second:"2-digit",
                    minute:"2-digit",hour:"2-digit",hour12:false,timeZoneName:"short",fractionalSecondDigits:3});
                const parts=time.formatToParts(input);
                const field=key=>parts.find(p=>p.type===key)?.value;
                verify(field("hour")==="01" && field("minute")==="20" && field("second")==="30" &&
                    field("fractionalSecond")==="427" && field("timeZoneName") && field("literal"),"parts by type");
                parts.length=0;
                verify(time.formatToParts(input).length>3,"date parts escaped across requests");
                let threw=false;
                try { time.formatToParts(NaN); } catch(e) { threw=e instanceof RangeError; }
                verify(threw,"invalid date parts");
    )TS")) return false;
    std::puts("PASS locale date/time parts rejoin formatted text including time zone names");
    if (!moduleFixture(client,workspace,L"timestamp-rendering",R"TS(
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
    if (!moduleFixture(client,workspace,L"timestamp-boundaries",R"TS(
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
        import { React, ThemeStore, ClientThemesBackgroundStore, SortedGuildStore } from "@webpack/common";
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
                verify(SortedGuildStore === api.getStore("SortedGuildStore") &&
                    typeof SortedGuildStore.getGuildFolders === "function", "shared guild order");
                const palette = () => ThemeStore.getState().colors;
                const query = window.matchMedia("(prefers-color-scheme: light)");
                verify(ThemeStore === BdApi.Webpack.getStore("ThemeStore") && ThemeStore.theme === "light" &&
                    query.matches && getTheme() === Theme.Light && document.documentElement.classList.contains("theme-light") &&
                    palette().accent === 0x173ab9 && Object.isFrozen(palette()) &&
                    ClientThemesBackgroundStore.getLinearGradient() === "linear-gradient(red, blue)", "initial appearance");
                document.documentElement.classList.add("test-owned");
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
                const bound = new BdApi("Registry fixture").Webpack;
                const mappedOptions = Object.freeze({raw:true});
                const mappers = { render: api.Filters.byStrings("fixture function marker") };
                const lateProxy = bound.getProxy(api.Filters.byKeys("localExample"), {typeofIsObject:true});
                const lateMapped = api.getMangledProxy(api.Filters.byKeys("localExample"), mappers);
                const view = bound.modules;
                verify(!("fixture" in view) && !bound.getById("fixture") &&
                    !Object.keys(bound.getMangled("missing source", mappers)).length, "absent module");
                let missing = false;
                try { api.getById("absent", { fatal:true }); } catch { missing = true; }
                verify(missing, "fatal lookup");
                registry.set("fixture", {localExample:example, wrapped});
                const moduleObject = api.getById("fixture");
                const mapped = bound.getMangled(api.Filters.byKeys("localExample"), mappers, mappedOptions);
                verify(moduleObject === view.fixture.exports && view.fixture === api.getById("fixture", mappedOptions) &&
                    Object.keys(view).includes("fixture") && !Object.hasOwn(view, "__proto__") &&
                    lateProxy.localExample === example && lateMapped.render === example &&
                    mapped.render === example && !("wrapped" in mapped), "live module lookup or proxy");
                const undo = BdApi.Patcher.after("registry-test", mapped, "render", (_, args, value) => value + "!");
                verify(moduleObject.localExample() === "fixture function marker!" &&
                    lateMapped.render() === "fixture function marker!", "patch did not reach mapped owner");
                undo();
                verify(moduleObject.localExample === example, "mapped patch did not restore the source");
                registry.set(7452, { k:example });
                verify(api.getMangled(7452, mappers).render === example &&
                    api.getById("7452") === view[7452].exports, "numeric module identity");
                registry.delete(7452);
                const fakeSource = /fixture function marker/g;
                registry.set("test-exports", example);
                example.fn = example;
                try {
                    verify(api.getMangled([fakeSource,"function"], mappers).render === example &&
                        fakeSource.lastIndex === 0, "source filter array");
                } finally {
                    delete example.fn;
                    registry.delete("test-exports");
                }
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
                verify(!api.getById("fixture") && !("fixture" in view) && !Object.keys(view).includes("fixture") &&
                    !api.getByKeys("localExample") && !findByCode("fixture function marker"), "removed provider");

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
        if (runtime.debugRun("JSON.stringify(themeUpdates)")!=R"JSON([["midnight",0,null,true],[false,true,false]])JSON" ||
            runtime.debugRun("document.documentElement.matches('.platform-win.visual-refresh.theme-dark.theme-midnight.theme-amoled.test-owned')")!="true")
            return false;
        palette.mode=PanelAppearance::darker;
        palette.colors[4]=0;
        runtime.setPanelAppearance(palette);
        runtime.tick();
        if (runtime.debugRun("document.documentElement.matches('.theme-dark.theme-darker.test-owned:not(.theme-midnight):not(.theme-amoled)')")!="true")
            return false;
        palette.mode=PanelAppearance::light;
        runtime.setPanelAppearance(palette);
        runtime.tick();
        return runtime.debugRun("document.documentElement.matches('.theme-light.test-owned:not(.theme-dark):not(.theme-darker)')")=="true";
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
