// SPDX-License-Identifier: Apache-2.0
// Commands can target a local command window or a connected composer.
// Headless workers without either provider must report the missing surface.
const registered = new Map();
export const ApplicationCommandInputType = Object.freeze({
    BUILT_IN: 0, BUILT_IN_TEXT: 1, BUILT_IN_INTEGRATION: 2, BOT: 3, PLACEHOLDER: 4
});
export const ApplicationCommandOptionType = Object.freeze({
    SUB_COMMAND: 1, SUB_COMMAND_GROUP: 2, STRING: 3, INTEGER: 4, BOOLEAN: 5, USER: 6,
    CHANNEL: 7, ROLE: 8, MENTIONABLE: 9, NUMBER: 10, ATTACHMENT: 11
});
export const ApplicationCommandType = Object.freeze({
    CHAT_INPUT: 1, USER: 2, MESSAGE: 3, PRIMARY_ENTRY_POINT: 4
});
export const OptionalMessageOption = Object.freeze({
    name: "message", type: ApplicationCommandOptionType.STRING, required: false
});

export function composer() {
    const api = globalThis.BetterPhoenixComposer ?? globalThis.BetterPhoenixCommands;
    if (!api) throw Error("Slash commands require a connected Phoenix composer or the local command window.");
    return api;
}

export function findOption(options, name, fallback) {
    return options.find(option => option.name === name)?.value ?? fallback;
}

export function sendBotMessage(channelId, message) {
    const local = globalThis.VencordHost?.localDraft;
    if (!globalThis.BetterPhoenixComposer && local?.owns(channelId))
        return local.sendBotMessage(channelId, message);
    return composer().sendBotMessage(channelId, message);
}

export function registerCommand(command, plugin) {
    const name = command?.name;
    if (typeof name !== "string" || !name.trim() || name.length > 64 || typeof command.execute !== "function")
        throw TypeError("Expected a named command with an execute handler");
    if (registered.has(name)) throw Error("Duplicate command /" + name);
    if (registered.size >= 128) throw RangeError("Too many commands in this plugin");
    const remove = composer().register(command, plugin);
    if (typeof remove !== "function") throw Error("Composer did not register /" + name);
    registered.set(name, remove);
}

export function unregisterCommand(name) {
    const remove = registered.get(name);
    if (!remove) return false;
    registered.delete(name);
    remove();
    return true;
}

export function clearCommands() {
    let failure;
    for (const name of [...registered.keys()].reverse()) {
        try { unregisterCommand(name); } catch (error) { failure ??= error; }
    }
    if (failure) throw failure;
}
