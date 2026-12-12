// @utils/discord shim: toast copy and image modal, host-backed.
import { composer } from "./api-Commands";
const host = globalThis.VencordHost;

export function sendMessage(...args) {
    return composer().sendMessage(...args);
}
export function copyWithToast(text, toast) {
    host.copyWithToast(text, toast);
}
export function openImageModal(url, title, artists) {
    host.openImageModal(url, title, artists);
}