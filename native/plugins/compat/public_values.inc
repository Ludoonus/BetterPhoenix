// SPDX-License-Identifier: Apache-2.0
// Public Discord value types. Keep IDs as strings across the JS boundary and
// do arithmetic on BigInts so the low bits of a snowflake are never rounded.
// https://docs.discord.com/developers/reference#snowflakes
R"PUBLIC(
        function snowflakeId(id) {
            if (typeof id !== "string" || !/^\d{1,20}$/.test(id) || BigInt(id) > 0xffffffffffffffffn)
                throw TypeError("Expected a Discord ID");
            return BigInt(id);
        }
        const snowflakes = Object.freeze({
            extractTimestamp: id => Number(snowflakeId(id) >> 22n) + 1420070400000,
            fromTimestamp(value) {
                const time = value instanceof Date ? value.valueOf() : value;
                if (!Number.isSafeInteger(time) || time < 1420070400000 || time >= 1420070400000 + 2**42)
                    throw RangeError("Timestamp outside the snowflake range");
                return String(BigInt(time - 1420070400000) << 22n);
            },
            compare(a, b) {
                const left = snowflakeId(a), right = snowflakeId(b);
                return left === right ? 0 : left < right ? -1 : 1;
            }
        });
        const usernames = Object.freeze({
            getGlobalName: user => user?.globalName ?? user?.global_name ?? null,
            getName: user => user?.globalName || user?.global_name || user?.username || ""
        });
        // Channel kinds are shared by the worker's channel views and both
        // import formats. Keep legacy names as aliases of their public values.
        // https://docs.discord.com/developers/resources/channel#channel-object-channel-types
        const channelTypes = Object.freeze({
            GUILD_TEXT: 0, DM: 1, GUILD_VOICE: 2, GROUP_DM: 3, GUILD_CATEGORY: 4,
            GUILD_ANNOUNCEMENT: 5, GUILD_NEWS: 5, GUILD_STORE: 6,
            ANNOUNCEMENT_THREAD: 10, GUILD_NEWS_THREAD: 10,
            PUBLIC_THREAD: 11, GUILD_PUBLIC_THREAD: 11, PRIVATE_THREAD: 12, GUILD_PRIVATE_THREAD: 12,
            GUILD_STAGE_VOICE: 13, GUILD_DIRECTORY: 14, GUILD_FORUM: 15, GUILD_MEDIA: 16
        });
        // These public bit values only describe a supplied display snapshot.
        // https://docs.discord.com/developers/topics/permissions#permissions-bitwise-permission-flags
        const permissionBits = Object.freeze({
            CREATE_INSTANT_INVITE: 1n << 0n,
            KICK_MEMBERS: 1n << 1n,
            BAN_MEMBERS: 1n << 2n,
            ADMINISTRATOR: 1n << 3n,
            MANAGE_CHANNELS: 1n << 4n,
            MANAGE_GUILD: 1n << 5n,
            ADD_REACTIONS: 1n << 6n,
            VIEW_AUDIT_LOG: 1n << 7n,
            PRIORITY_SPEAKER: 1n << 8n,
            STREAM: 1n << 9n,
            VIEW_CHANNEL: 1n << 10n,
            SEND_MESSAGES: 1n << 11n,
            SEND_TTS_MESSAGES: 1n << 12n,
            MANAGE_MESSAGES: 1n << 13n,
            EMBED_LINKS: 1n << 14n,
            ATTACH_FILES: 1n << 15n,
            READ_MESSAGE_HISTORY: 1n << 16n,
            MENTION_EVERYONE: 1n << 17n,
            USE_EXTERNAL_EMOJIS: 1n << 18n,
            VIEW_GUILD_INSIGHTS: 1n << 19n,
            CONNECT: 1n << 20n,
            SPEAK: 1n << 21n,
            MUTE_MEMBERS: 1n << 22n,
            DEAFEN_MEMBERS: 1n << 23n,
            MOVE_MEMBERS: 1n << 24n,
            USE_VAD: 1n << 25n,
            CHANGE_NICKNAME: 1n << 26n,
            MANAGE_NICKNAMES: 1n << 27n,
            MANAGE_ROLES: 1n << 28n,
            MANAGE_WEBHOOKS: 1n << 29n,
            MANAGE_GUILD_EXPRESSIONS: 1n << 30n,
            USE_APPLICATION_COMMANDS: 1n << 31n,
            REQUEST_TO_SPEAK: 1n << 32n,
            MANAGE_EVENTS: 1n << 33n,
            MANAGE_THREADS: 1n << 34n,
            CREATE_PUBLIC_THREADS: 1n << 35n,
            CREATE_PRIVATE_THREADS: 1n << 36n,
            USE_EXTERNAL_STICKERS: 1n << 37n,
            SEND_MESSAGES_IN_THREADS: 1n << 38n,
            USE_EMBEDDED_ACTIVITIES: 1n << 39n,
            MODERATE_MEMBERS: 1n << 40n,
            VIEW_CREATOR_MONETIZATION_ANALYTICS: 1n << 41n,
            USE_SOUNDBOARD: 1n << 42n,
            CREATE_GUILD_EXPRESSIONS: 1n << 43n,
            CREATE_EVENTS: 1n << 44n,
            USE_EXTERNAL_SOUNDS: 1n << 45n,
            SEND_VOICE_MESSAGES: 1n << 46n,
            SET_VOICE_CHANNEL_STATUS: 1n << 48n,
            SEND_POLLS: 1n << 49n,
            USE_EXTERNAL_APPS: 1n << 50n,
            PIN_MESSAGES: 1n << 51n,
            BYPASS_SLOWMODE: 1n << 52n
        });
)PUBLIC"
