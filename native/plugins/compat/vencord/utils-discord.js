// @utils/discord shim: toast copy and image modal, host-backed.
import { composer } from "./api-Commands";
import { showConfirmationModal } from "./modals";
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