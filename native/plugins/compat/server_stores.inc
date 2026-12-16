// SPDX-License-Identifier: Apache-2.0
// A worker only knows the server list supplied to its own dispatcher.
// Never infer a connection or a zero count from an absent snapshot.
R"SERVERLIST(
(() => {
    function list(value, limit=4096) {
        if (!Array.isArray(value) || value.length>limit) throw RangeError("Invalid server list collection");
        return value;
    }
    function snowflake(value) {
        if (typeof value!=="string" || !/^[0-9]{1,20}$/.test(value)) throw TypeError("Invalid Discord ID");
        return value;
    }
    function setPresence(map, item) {
        const id=snowflake(item.user?.id??item.userId);
        const status=item.status;
        if (status==="offline" || status==="invisible") map.delete(id);
        else if (["online","idle","dnd","streaming"].includes(status)) map.set(id,status);
        else throw TypeError("Invalid presence");
        if (map.size>4096) throw RangeError("Too many presences");
    }
    // A provider or the worker's own test fixture can supply display data.
    // Only copy presentation fields. Never retain the source account object.
    function text(value, limit) {
        if (value==null) return null;
        if (typeof value!=="string" || value.length>limit) throw TypeError("Invalid profile text");
        return value;
    }
    function displayUser(raw, previous) {
        const id=snowflake(raw.id);
        const username=raw.username===undefined ? previous?.username : text(raw.username,128);
        const name=raw.globalName!==undefined ? raw.globalName : raw.global_name;
        const globalName=name===undefined ? previous?.globalName : text(name,128);
        const bot=raw.bot===undefined ? previous?.bot : !!raw.bot;
        return Object.freeze({id,username,globalName,bot});
    }
    function displayProfile(id, guildId, data) {
        const userId=snowflake(id);
        if (guildId!=null) snowflake(guildId);
        const colors=data.themeColors ?? data.theme_colors;
        let themeColors=null;
        if (colors!=null) {
            const valid=n=>Number.isInteger(n) && n>=0 && n<=0xffffff;
            if (!Array.isArray(colors) || colors.length!==2 || !valid(colors[0]) || !valid(colors[1]))
                throw TypeError("Invalid profile colors");
            themeColors=Object.freeze([colors[0],colors[1]]);
        }
        return Object.freeze({userId,guildId:guildId??null,themeColors,
            bio:text(data.bio,4096),pronouns:text(data.pronouns,128)});
    }
    function putProfile(cache, profile, replace) {
        const key=profile.userId+":"+(profile.guildId??"");
        const old=cache.entries.get(key);
        if (!replace && old) throw TypeError("Duplicate profile");
        const chars=cache.chars+(profile.bio?.length??0)-(old?.bio?.length??0);
        if (chars>131072 || (!old && cache.entries.size>=256)) throw RangeError("Too many profiles");
        cache.entries.set(key,profile);
        cache.chars=chars;
    }
    function displayData(event) {
        const users=new Map(), profiles={entries:new Map(),chars:0};
        for (const user of list(event.users??[],512)) {
            const value=displayUser(user);
            if (users.has(value.id)) throw TypeError("Duplicate user");
            users.set(value.id,value);
        }
        let current=null;
        if (event.user!=null) {
            const value=displayUser(event.user);
            current=value.id;
            users.set(current,value);
        }
        for (const item of list(event.profiles??[],256))
            putProfile(profiles,displayProfile(item.userId,item.guildId,item),false);
        return {users,profiles,current};
    }
    function friendIds(types) {
        return Object.freeze(Array.from(types.keys()).filter(id=>types.get(id)===1));
    }
    // Build the next snapshot separately. A listener must never observe
    // a new guild list together with the previous account's read states.
)SERVERLIST"
#include "guild_views.inc"
#include "voice_views.inc"
R"SERVERLIST(
    function snapshotList(event) {
        const guilds=Object.create(null), channels=new Map(), threads=new Map(), rosters=new Map();
        const last=new Map(), read=new Map(), types=new Map(), presence=new Map();
        const byId=new Map(), dms=new Map(), guildChannels=Object.create(null);
        const limits={members:0,roles:0,links:0}, channelBits=new Map(), guildBits=new Map();
        function channelRecord(raw,guildId,thread=false) {
            const channel=channelView(raw,guildId,thread), id=channel.id;
            if (byId.has(id) || byId.size>=8192) throw RangeError("Invalid channel list");
            byId.set(id,channel);
            if (raw.permissions!=null) channelBits.set(id,bits(raw.permissions));
            if (guildId) guildChannels[id]=channel;
            if (raw.last_message_id!=null) last.set(id,snowflake(raw.last_message_id));
            return Object.freeze({channel});
        }
        for (const guild of list(event.guilds,512)) {
            const id=snowflake(guild.id);
            if (guilds[id]) throw TypeError("Duplicate guild");
            guilds[id]=Object.freeze({id,name:typeof guild.name==="string" ? guild.name.slice(0,128) : ""});
            rosters.set(id,roster(guild,limits));
            if (guild.permissions!=null) guildBits.set(id,bits(guild.permissions));
            const SELECTABLE=[], VOCAL=[], groups=Object.create(null);
            for (const raw of list(guild.channels)) {
                const row=channelRecord(raw,id);
                if ([0,5,15,16].includes(raw.type)) SELECTABLE.push(row);
                else if ([2,13].includes(raw.type)) VOCAL.push(row);
            }
            for (const raw of list(guild.joinedThreads)) {
                const parent=snowflake(raw.parent_id);
                const row=channelRecord(raw,id,true);
                (groups[parent]??=Object.create(null))[row.channel.id]=row;
            }
            for (const group of Object.values(groups)) Object.freeze(group);
            channels.set(id,Object.freeze({SELECTABLE:Object.freeze(SELECTABLE),VOCAL:Object.freeze(VOCAL)}));
            threads.set(id,Object.freeze(groups));
        }
        const privateChannels=list(event.privateChannels ?? []).map(raw=>{
            const {channel}=channelRecord(raw,null);
            if (channel.isDM() && channel.getRecipientId()) dms.set(channel.getRecipientId(),channel);
            return channel;
        }).sort((a,b)=>{
            const x=BigInt(last.get(a.id) ?? a.id),y=BigInt(last.get(b.id) ?? b.id);
            return x===y ? 0 : x>y ? -1 : 1;
        });
        const requests=Object.freeze(list(event.guildJoinRequests,512).map(r=>snowflake(r.guild_id)));
        for (const r of list(event.relationships)) {
            if (!Number.isInteger(r.type)) throw TypeError("Invalid relationship");
            types.set(snowflake(r.id),r.type);
        }
        for (const item of list(event.presences)) setPresence(presence,item);
        for (const item of list(event.readStates,8192)) {
            const id=snowflake(item.id);
            if (last.has(id)) read.set(id,snowflake(item.last_message_id??"0"));
        }
        const state={...displayData(event),guilds:Object.freeze(guilds),count:event.guilds.length,
            guildList:Object.freeze(Object.values(guilds)),channels,threads,last,read,byId,rosters,dms,
            guildChannels:Object.freeze(guildChannels),privateChannels:Object.freeze(privateChannels),
            guild:null,channel:null,recent:new Map(),guildBits,channelBits,
            requests,types,friends:friendIds(types),presence};
        if (event.voiceStates!=null) state.voice=voiceView(state,event.voiceStates);
        selection(state,event);
        return state;
    }
    function reduce(account,type,event) {
        if (type==="CHANNEL_SELECT") return selection(account,event);
        if (type==="VOICE_STATE_UPDATES" || type==="VOICE_STATE_UPDATE") {
            const rows=type==="VOICE_STATE_UPDATES" ? event.voiceStates : [event.voiceState??event];
            const next=voiceView(account,rows,account.voice);
            const changed=new Set(["VoiceStateStore"]);
            if (next.users.get(account.current)?.channelId!==account.voice?.users.get(account.current)?.channelId)
                changed.add("SelectedChannelStore");
            account.voice=next;
            return changed;
        }
        if (type==="USER_UPDATE") {
            const id=snowflake(event.user.id), previous=account.users.get(id);
            if (!previous && account.users.size>=513) throw RangeError("Too many users");
            const user=displayUser(event.user,previous);
            account.users.set(id,user);
            return new Set(["UserStore"]);
        }
        if (type==="USER_PROFILE_FETCH_SUCCESS" || type==="GUILD_MEMBER_PROFILE_UPDATE") {
            const member=type==="GUILD_MEMBER_PROFILE_UPDATE";
            const data=member ? event.guildMemberProfile : event.user_profile;
            const id=event.user?.id ?? event.userId;
            const row=displayProfile(id,member ? snowflake(event.guildId) : null,data);
            putProfile(account.profiles,row,true);
            return new Set(["UserProfileStore"]);
        }
        if (type==="PRESENCE_UPDATES") {
            const next=new Map(account.presence);
            for (const item of list(event.updates)) setPresence(next,item);
            account.presence=next;
            return new Set(["PresenceStore"]);
        }
        if (type==="RELATIONSHIP_ADD" || type==="RELATIONSHIP_REMOVE") {
            const types=account.types;
            if (type==="RELATIONSHIP_ADD") {
                const id=snowflake(event.relationship.id), value=event.relationship.type;
                if (!Number.isInteger(value) || (!types.has(id) && types.size>=4096))
                    throw TypeError("Invalid relationship");
                types.set(id,value);
            } else types.delete(snowflake(event.id));
            account.friends=friendIds(types);
            return new Set(["RelationshipStore"]);
        }
        if (type==="BULK_ACK") {
            // An acknowledgement is local to this worker. Ignore unknown
            // channels, stale IDs and non-channel read-state types.
            const next=new Map(account.read);
            let changed=false;
            for (const item of list(event.channels,8192)) {
                if (item.readStateType!==0) continue;
                const id=snowflake(item.channelId), message=snowflake(item.messageId);
                if (!next.has(id) || account.last.get(id)!==message || BigInt(next.get(id))>=BigInt(message)) continue;
                next.set(id,message);
                changed=true;
            }
            if (!changed) return false;
            account.read=next;
            return new Set(["ReadStateStore"]);
        }
        return false;
    }
    return {snapshotList,reduce};
})()
)SERVERLIST"
