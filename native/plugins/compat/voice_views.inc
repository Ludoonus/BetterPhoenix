// SPDX-License-Identifier: Apache-2.0
// Read-only, worker-local voice presentation. A session identifier, access
// credential or stream endpoint must never be copied into a display record.
R"VOICE(
    function voiceView(state, updates, previous) {
        const users = new Map(previous?.users);
        const seen = new Set();
        for (const row of list(updates)) {
            const userId = snowflake(row.userId ?? row.user_id);
            if (seen.has(userId)) throw TypeError("Duplicate voice state");
            seen.add(userId);
            const id = row.channelId !== undefined ? row.channelId : row.channel_id;
            if (id === null) {
                users.delete(userId);
                continue;
            }
            const channelId = snowflake(id), channel = state.byId.get(channelId);
            if (!channel || !(channel.isGuildVocal() || channel.isDM() || channel.isGroupDM()))
                throw TypeError("Invalid voice channel");
            const guildId = channel.guild_id;
            const guild = row.guildId ?? row.guild_id;
            if (guild != null && guild !== guildId) throw TypeError("Unrelated voice channel");
            const value = {userId,channelId,guildId};
            for (const name of ["mute","deaf","selfMute","selfDeaf","selfVideo","selfStream","suppress"]) {
                const snake = name.replace(/[A-Z]/g, c => "_" + c.toLowerCase());
                const flag = row[name] ?? row[snake];
                if (flag !== undefined && typeof flag !== "boolean") throw TypeError("Invalid voice flag");
                value[name] = flag === true;
            }
            users.set(userId,Object.freeze(value));
            if (users.size > 4096) throw RangeError("Too many voice states");
        }
        const channels = new Map(), guilds = new Map();
        function index(map, id, record) {
            if (!map.has(id)) map.set(id,Object.create(null));
            map.get(id)[record.userId] = record;
        }
        for (const record of users.values()) {
            index(channels,record.channelId,record);
            if (record.guildId) index(guilds,record.guildId,record);
        }
        for (const group of channels.values()) Object.freeze(group);
        for (const group of guilds.values()) Object.freeze(group);
        return { users, channels, guilds };
    }
)VOICE"
