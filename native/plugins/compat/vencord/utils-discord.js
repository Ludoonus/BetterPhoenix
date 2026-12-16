// @utils/discord shim: toast copy and image modal, host-backed.
import { composer } from "./api-Commands";
import { showConfirmationModal } from "./modals";

// Local UI strings shared by installed modules. Unknown message keys keep
// Vencord's original fallback, so a missing translation never breaks a menu.
const labels = Object.freeze({
    ADD:"Add", CANCEL:"Cancel", CLOSE:"Close", CONFIRM:"Confirm", COPY:"Copy", DELETE:"Delete",
    DOWNLOAD:"Download", EDIT:"Edit", REMOVE:"Remove", RESET:"Reset", SAVE:"Save", SEARCH:"Search",
    CHANNEL_ACTIONS_MENU_LABEL:"Channel Actions", COPY_ID_AUTHOR:"Copy User ID", COPY_ID_ROLE:"Copy Role ID",
    JUMP_TO_TOP:"Jump to Top", MESSAGE_EDITED:"edited", MESSAGE_UTILITIES_A11Y_LABEL:"Message Actions",
    SERVERS:"Servers", USER_SETTINGS:"User Settings", SEVERAL_USERS_TYPING:"Several people are typing…",
    ONE_USER_TYPING:"{a} is typing…", TWO_USERS_TYPING:"{a} and {b} are typing…",
    THREE_USERS_TYPING:"{a}, {b}, and {c} are typing…",
    GUILD_INVITE_DISABLE_ACTION_SHEET_DESCRIPTION:"Pause invites to this server.",
    GUILD_ENABLE_COMMUNICATION_TIME_REMAINING:"{username} is timed out for {countdown}."
});
export function getIntlMessage(key, values) {
    if (typeof key !== "string") return "";
    if (!Object.hasOwn(labels, key)) return key;
    const template = labels[key];
    if (values == null || !template.includes("{")) return template;
    // React values supplied by a caller must survive formatting. Coerce
    // ordinary strings and numbers only, never interpolate them as markup.
    try {
        const parts = template.split(/(\{\w+\})/g).map((part, index) => {
            if (!(index % 2)) return part;
            const name = part.slice(1, -1);
            if (!Object.hasOwn(values, name)) return part;
            const value = values[name];
            return typeof value === "function" ? value([]) : value;
        });
        return parts.every(x => typeof x === "string" || typeof x === "number") ? parts.join("") : parts;
    } catch { return key; }
}

export function getIntlMessageFromHash(_hash, values, originalKey) {
    // Phoenix has no Discord web message catalog to look up an opaque hash.
    return originalKey == null ? "" : getIntlMessage(originalKey, values);
}
const host = globalThis.VencordHost;

// Complete the caller's promise only after its selected action finishes.
// A closing callback can run while an asynchronous confirmation is saving.
export function confirmAction({ title, subtitle, variant, confirmText, cancelText, onConfirm, onCancel, onCloseCallback }) {
    return new Promise(resolve => {
        let decision;
        const choose = (action, accepted) => {
            decision ??= Promise.resolve().then(() => action?.()).then(() => accepted);
        };
        showConfirmationModal(title, subtitle, {
            confirmText, cancelText, danger: variant === "danger" || variant === "destructive",
            onConfirm: () => choose(onConfirm, true),
            onCancel: () => choose(onCancel, false),
            onClose() {
                const closed = Promise.resolve().then(() => onCloseCallback?.());
                resolve(Promise.all([decision, closed]).then(([yes]) => yes === true));
            }
        });
    });
}

export const Theme = Object.freeze({ Dark: 1, Light: 2 });
export function getCurrentChannel() {
    const stores = globalThis.BdApi.Webpack.Stores;
    return stores.ChannelStore.getChannel(stores.SelectedChannelStore.getChannelId());
}
export function getCurrentGuild() {
    const stores = globalThis.BdApi.Webpack.Stores;
    const id = stores.SelectedGuildStore.getGuildId();
    return id ? stores.GuildStore.getGuild(id) : undefined;
}
export function getTheme() {
    const theme = globalThis.BdApi.Webpack.getStore("ThemeStore").theme;
    return theme === "light" ? Theme.Light : Theme.Dark;
}

// Return only a worker-local snapshot. An absent profile follows the
// original asynchronous failure path and cannot trigger a network request.
export async function fetchUserProfile(id) {
    const store = globalThis.BdApi.Webpack.getStore("UserProfileStore");
    const cached = store?.getUserProfile(id);
    if (cached) return cached;
    throw Error("A Discord profile is unavailable in this worker.");
}

export function sendMessage(...args) {
    return composer().sendMessage(...args);
}
// Insertion changes the draft only. A local command window or a transport
// that can send messages does not supply a connected text editor.
export function insertTextIntoChatInputBox(text) {
    if (typeof text !== "string") throw TypeError("Expected draft text");
    const editor = globalThis.BetterPhoenixComposer ?? host.localDraft;
    if (typeof editor?.insertText !== "function")
        throw Error("No Phoenix composer connection for draft insertion.");
    return editor.insertText(text);
}
export function copyWithToast(text, toast) {
    host.copyWithToast(text, toast);
}
export function openImageModal(url, title, artists) {
    host.openImageModal(url, title, artists);
}