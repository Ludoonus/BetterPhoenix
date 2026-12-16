// SPDX-License-Identifier: Apache-2.0
// Only an exact, explicitly selected reference is a context target. We
// never query an account, invent a message or turn free text into an ID.
export const referenceMenus = ["user-context", "expression-picker", "guild-context", "channel-context", "guild-settings-role-context", "image-context"];

function snowflake(s) {
    return /^[1-9]\d{14,19}$/.test(s) && (s.length < 20 || s <= "18446744073709551615");
}

export function referenceIn(text) {
    if (typeof text !== "string" || text.length > 2000) return;
    let value = text.trim();
    // Image menu arguments describe a single reviewed URL. Never download
    // the image or try to infer the type by contacting an arbitrary host.
    const url = value.startsWith("<") && value.endsWith(">") ? value.slice(1, -1) : value;
    if (/^https:\/\/[^\s<>"/?#\\][^\s<>"\\]*$/i.test(url) && !/[\u0000-\u001f\u007f]/.test(url) &&
        /\.(?:png|gif|webp|avif|jpe?g|apng|bmp)(?:[?#]|$)/i.test(url)) {
        try {
            const parsed = new URL(url);
            if (parsed.protocol === "https:" && parsed.hostname && !parsed.username && !parsed.password &&
                !url.slice(8).split("/", 1)[0].includes("@") &&
                /\.(?:png|gif|webp|avif|jpe?g|apng|bmp)$/i.test(parsed.pathname))
                return { navId:"image-context", src:url };
        } catch {}
    }
    if (text.length > 256) return;
    // An explicit Markdown label can provide a display name for local
    // forms. Never derive a username from an ID or resolve a profile.
    const named = /^\[@([a-zA-Z0-9_.]{1,32})\]\(https:\/\/(?:(?:ptb|canary)\.)?discord\.com\/users\/(\d+)\/?\)$/.exec(value);
    if (named && snowflake(named[2]))
        return { navId:"user-context", id:named[2], username:named[1] };
    const user = /^<@!?(\d+)>$/.exec(value);
    if (user && snowflake(user[1])) return { navId:"user-context", id:user[1] };
    const role = /^<@&(\d+)>$/.exec(value);
    if (role && snowflake(role[1])) return { navId:"guild-settings-role-context", id:role[1] };
    const channel = /^<#(\d+)>$/.exec(value);
    if (channel && snowflake(channel[1])) return { navId:"channel-context", id:channel[1] };
    const emoji = /^<(a?):([a-zA-Z0-9_]{2,32}):(\d+)>$/.exec(value);
    if (emoji && snowflake(emoji[3]))
        return { navId:"expression-picker", id:emoji[3], name:emoji[2], animated:!!emoji[1] };
    if (value.startsWith("<") && value.endsWith(">")) value = value.slice(1, -1);
    const link = /^https:\/\/(?:(?:ptb|canary)\.)?discord\.com\/(users|channels)\/(@me|\d+)(?:\/(\d+)(?:\/(\d+))?)?\/?$/.exec(value);
    if (!link) return;
    const [, scope, parent, id, message] = link;
    if (scope === "users") {
        if (!id && snowflake(parent)) return { navId:"user-context", id:parent };
        return;
    }
    if (parent !== "@me" && !snowflake(parent)) return;
    if (!id) {
        if (parent !== "@me") return { navId:"guild-context", id:parent };
        return;
    }
    if (!snowflake(id) || (message && !snowflake(message))) return;
    return parent === "@me" ? { navId:"channel-context", id } : { navId:"channel-context", id, guildId:parent };
}

export function referenceProps(ref, target) {
    const { navId, id, guildId } = ref;
    if (navId === "image-context") {
        // The isolated worker DOM cannot fetch remote image sources.
        const image = document.createElement("img");
        image.src = ref.src;
        return { target:image, src:ref.src };
    }
    if (navId === "user-context")
        return { target, user:ref.username ? { id, username:ref.username } : { id } };
    if (navId === "guild-settings-role-context") return { target, role:{ id } };
    if (navId === "guild-context") return { target, guild:{ id }, guildId:id };
    if (navId === "channel-context")
        return guildId ? { target, channel:{ id, guild_id:guildId }, guildId } : { target, channel:{ id } };
    if (navId === "expression-picker") {
        // An unmounted worker element carries the selected emoji's metadata.
        // The worker's image implementation only decodes local blobs and data.
        const token = document.createElement("span");
        token.setAttribute("data-type", "emoji");
        token.setAttribute("data-id", id);
        token.setAttribute("data-name", ref.name);
        const image = document.createElement("img");
        image.src = "https://cdn.discordapp.com/emojis/" + id + (ref.animated ? ".gif" : ".png");
        token.appendChild(image);
        return { target:token, emoji:{ id, name:ref.name, animated:ref.animated } };
    }
}

export function referenceHint(targets) {
    const types = [];
    if (targets.includes("user-context")) types.push("a user mention or profile link");
    if (targets.includes("guild-settings-role-context")) types.push("a role mention");
    if (targets.includes("expression-picker")) types.push("a custom emoji code");
    if (targets.includes("guild-context")) types.push("a server link");
    if (targets.includes("channel-context")) types.push("a channel mention or link");
    if (targets.includes("image-context")) types.push("an HTTPS image link");
    if (!types.length) return;
    const last = types.pop();
    const what = types.length ? types.join(", ") + (types.length > 1 ? ", or " : " or ") + last : last;
    return "Paste " + what + ". In longer drafts, select it and right-click.";
}

export function referenceAction(ref) {
    switch (ref?.navId) {
        case "user-context": return "User actions";
        case "guild-context": return "Server actions";
        case "guild-settings-role-context": return "Role actions";
        case "channel-context": return "Channel actions";
        case "expression-picker": return "Emoji actions";
        case "image-context": return "Image actions";
    }
}

// Message and reference callbacks can be declared independently. Never
// supply a fabricated message to reach an image or mention handler.
export function draftMenuPlan(declarations, api, referencesOnly = false) {
    if (!declarations || api.usesMessageStore) return;
    const entries = Object.entries(declarations);
    if (!entries.length || entries.some(([id, fn]) => !id || typeof fn !== "function")) return;
    const typed = entries.filter(([name]) => referenceMenus.includes(name));
    const text = entries.filter(([name]) =>
        name === "textarea-context" || (name === "message" && api.readsSelection));
    // A selection cannot stand in for a missing message or composer patch.
    // An exact typed reference has its own arguments. Its callback remains
    // useful even when a different menu (e.g. a profile popout) is absent.
    if (referencesOnly && (!typed.length || text.length)) return;
    const size = typed.length + text.length;
    if (!size || (size !== entries.length && !typed.length)) return;
    if (size === entries.length) return { menus:declarations, partial:false };
    return { menus:Object.fromEntries([...typed, ...text]), partial:true };
}
