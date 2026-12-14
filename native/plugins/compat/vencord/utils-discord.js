// @utils/discord shim: toast copy and image modal, host-backed.
import { composer } from "./api-Commands";
const host = globalThis.VencordHost;

export const Theme = Object.freeze({ Dark: 1, Light: 2 });
export function getTheme() {
    const theme = globalThis.BdApi.Webpack.getStore("ThemeStore").theme;
    return theme === "light" ? Theme.Light : Theme.Dark;
}

export function sendMessage(...args) {
    return composer().sendMessage(...args);
}
// Insertion changes the draft only. A local command window or a transport
// that can send messages does not supply a connected text editor.
export function insertTextIntoChatInputBox(text) {
    if (typeof text !== "string") throw TypeError("Expected draft text");
    const editor = globalThis.BetterPhoenixComposer;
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