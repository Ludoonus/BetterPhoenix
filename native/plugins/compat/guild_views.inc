// SPDX-License-Identifier: Apache-2.0
// Index one declared snapshot in one worker. Keep the public views immutable,
// build indexes once, and drop them together if the connection changes.
R"VIEWS(
    const channelMethods = Object.freeze({
        getGuildId() { return this.guild_id; },
        isDM() { return this.type === 1; },
        isGroupDM() { return this.type === 3; },
        isPrivate() { return this.isDM() || this.isGroupDM(); },
        isGuildVocal() { return this.type === 2 || this.type === 13; },
        isGuildVoice() { return this.type === 2; },
        isThread() { return this.type >= 10 && this.type <= 12; },
        isForumLikeChannel() { return this.type === 15 || this.type === 16; },
        isNSFW() { return this.nsfw; },
        getRecipientId() { return this.isDM() ? this.recipients[0] : undefined; }
    });
    // Joined thread snapshots may omit the type. Keep the public type as
    // supplied and share a read-only specialization for those rows.
    const untypedThreadMethods = Object.freeze({ __proto__: channelMethods, isThread() { return true; } });
    function channelView(raw, guildId, thread) {
        const id = snowflake(raw.id);
        const type = raw.type;
        if (type != null && (!Number.isInteger(type) || type < 0 || type > 255))
            throw TypeError("Invalid channel type");
        if (guildId == null ? type !== 1 && type !== 3 : type === 1 || type === 3)
            throw TypeError("Mismatched channel scope");
        if (raw.guild_id != null && raw.guild_id !== guildId) throw TypeError("Mismatched guild");
        const recipients = guildId == null ? list(raw.recipients ?? [], 32)
            .map(v => snowflake(typeof v === "string" ? v : v.id)) : [];
        const data = {
            id, guild_id:guildId, type, name:text(raw.name, 128) ?? "",
            nsfw:raw.nsfw === true, parent_id:raw.parent_id == null ? null : snowflake(raw.parent_id),
            recipients:Object.freeze(recipients)
        };
        const methods = thread && type == null ? untypedThreadMethods : channelMethods;
        return Object.freeze(Object.assign(Object.create(methods), data));
    }
    function bits(value) {
        if (value == null) return undefined;
        if (typeof value === "number" && !Number.isSafeInteger(value))
            throw TypeError("Inexact permission value");
        if (!["string","bigint","number"].includes(typeof value) || !/^\d{1,20}$/.test(String(value)) ||
            BigInt(value) > 0xffffffffffffffffn) throw TypeError("Invalid permission value");
        return BigInt(value);
    }
    function roster(raw, limits) {
        const roles = Object.create(null), members = Object.create(null);
        for (const src of list(raw.roles ?? [], 512)) {
            const id = snowflake(src.id);
            if (++limits.roles > 4096 || roles[id]) throw RangeError("Invalid role list");
            const position = src.position ?? 0, color = src.color ?? 0;
            if (!Number.isSafeInteger(position) || !Number.isInteger(color) || color < 0 || color > 0xffffff)
                throw TypeError("Invalid role");
            roles[id] = Object.freeze({id, name:text(src.name, 128) ?? "", position, color,
                colorString:color ? "#" + color.toString(16).padStart(6,"0") : null,
                permissions:bits(src.permissions), managed:src.managed === true,
                hoist:src.hoist === true, mentionable:src.mentionable === true});
        }
        for (const src of list(raw.members ?? [])) {
            const userId = snowflake(src.userId ?? src.user?.id ?? src.user_id);
            if (++limits.members > 4096 || members[userId]) throw RangeError("Invalid member list");
            const assigned = list(src.roles ?? [], 512);
            limits.links += assigned.length;
            if (limits.links > 32768) throw RangeError("Too many assigned roles");
            members[userId] = Object.freeze({userId, guildId:raw.id, nick:text(src.nick, 128),
                roles:Object.freeze(assigned.map(snowflake)), pending:src.pending === true});
        }
        const sorted = Object.values(roles).sort((a,b) =>
            b.position - a.position || (BigInt(a.id) < BigInt(b.id) ? -1 : BigInt(a.id) > BigInt(b.id) ? 1 : 0));
        return { roles:Object.freeze(roles), sorted:Object.freeze(sorted), members,
            memberIds:Object.freeze(Object.keys(members)), allMembers:Object.freeze(Object.values(members)) };
    }
    function selection(state, event) {
        const id = event.channelId == null ? null : snowflake(event.channelId);
        const channel = id && state.byId.get(id);
        if (id && !channel) throw TypeError("Unknown selected channel");
        const guild = event.guildId == null ? channel?.guild_id ?? null : snowflake(event.guildId);
        if ((guild && !state.guilds[guild]) || (channel && guild !== channel.guild_id))
            throw TypeError("Unknown or mismatched selected guild");
        if (state.channel === id && state.guild === guild) return false;
        const changed = new Set(["SelectedChannelStore"]);
        if (state.guild !== guild) changed.add("SelectedGuildStore");
        state.channel = id;
        state.guild = guild;
        if (id) state.recent.set(guild, id);
        return changed;
    }
)VIEWS"
