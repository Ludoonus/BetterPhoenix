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
    function friendIds(types) {
        return Object.freeze(Array.from(types.keys()).filter(id=>types.get(id)===1));
    }
    // Build the next snapshot separately. A listener must never observe
    // a new guild list together with the previous account's read states.
    function snapshotList(event) {
        const guilds=Object.create(null), channels=new Map(), threads=new Map();
        const last=new Map(), read=new Map(), types=new Map(), presence=new Map();
        const seen=new Set();
        function channelRecord(raw,guildId) {
            const id=snowflake(raw.id);
            if (seen.has(id) || seen.size>=8192) throw RangeError("Invalid channel list");
            seen.add(id);
            if (raw.last_message_id!=null) last.set(id,snowflake(raw.last_message_id));
            return Object.freeze({channel:Object.freeze({id,guild_id:guildId,type:raw.type})});
        }
        for (const guild of list(event.guilds,512)) {
            const id=snowflake(guild.id);
            if (guilds[id]) throw TypeError("Duplicate guild");
            guilds[id]=Object.freeze({id,name:typeof guild.name==="string" ? guild.name.slice(0,128) : ""});
            const SELECTABLE=[], VOCAL=[], groups=Object.create(null);
            for (const raw of list(guild.channels)) {
                const row=channelRecord(raw,id);
                if ([0,5,15,16].includes(raw.type)) SELECTABLE.push(row);
                else if ([2,13].includes(raw.type)) VOCAL.push(row);
            }
            for (const raw of list(guild.joinedThreads)) {
                const parent=snowflake(raw.parent_id);
                const row=channelRecord(raw,id);
                (groups[parent]??=Object.create(null))[row.channel.id]=row;
            }
            for (const group of Object.values(groups)) Object.freeze(group);
            channels.set(id,Object.freeze({SELECTABLE:Object.freeze(SELECTABLE),VOCAL:Object.freeze(VOCAL)}));
            threads.set(id,Object.freeze(groups));
        }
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
        return {guilds:Object.freeze(guilds),count:event.guilds.length,channels,threads,last,read,
            requests,types,friends:friendIds(types),presence};
    }
    function reduce(account,type,event) {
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
