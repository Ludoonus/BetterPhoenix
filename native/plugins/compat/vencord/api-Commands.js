// SPDX-License-Identifier: Apache-2.0
// A command is active only while an actual composer owns its registration.
// The desktop host has no verified channel binding yet. Fail at activation
// instead of accepting a command that cannot be invoked.
const registered = new Map();
export const ApplicationCommandInputType = Object.freeze({ BUILT_IN: 0, BUILT_IN_TEXT: 1 });
export const ApplicationCommandOptionType = Object.freeze({ STRING: 3, INTEGER: 4, BOOLEAN: 5, NUMBER: 10 });
export const OptionalMessageOption = Object.freeze({
    name: "message", type: ApplicationCommandOptionType.STRING, required: false
});

export function composer() {
    const api = globalThis.BetterPhoenixComposer;
    if (!api) throw Error("Slash commands require a connected Phoenix composer. This client has no channel adapter.");
    return api;
}

export function findOption(options, name, fallback) {
    return options.find(option => option.name === name)?.value ?? fallback;
}

export function sendBotMessage(channelId, message) {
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
