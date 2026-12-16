// SPDX-License-Identifier: Apache-2.0
// Lazily evaluated in one plugin realm. The caller never provides a Discord
// target. A result is text for the local command window, with no network API.
R"JS(
((connected, presence, propose) => {
    "use strict";
    const commands = new Map(), callers = new Map(), drafts = new WeakSet();
    const types = Object.freeze({
        CommandTypes: Object.freeze({CHAT_INPUT:1, USER:2, MESSAGE:3}),
        InputTypes: Object.freeze({BUILT_IN:0, TEXT:1, SEARCH:2, BOT:3, PLACEHOLDER:4}),
        OptionTypes: Object.freeze({
            SUB_COMMAND:1, SUB_COMMAND_GROUP:2, STRING:3, INTEGER:4, BOOLEAN:5, USER:6,
            CHANNEL:7, ROLE:8, MENTIONABLE:9, NUMBER:10, ATTACHMENT:11
        }),
        MessageEmbedTypes: Object.freeze(Object.fromEntries([
            "image","video","link","article","tweet","rich","gifv","application_news",
            "auto_moderation_message","auto_moderation_notification","text","post_preview",
            "gift","safety_policy_notice","safety_system_notification","voice_channel","gaming_profile"
        ].map(kind => [kind.toUpperCase(), kind])))
    });
    const T = types.OptionTypes;
    const local = Object.freeze({ id: "local-draft", name: "Local draft" });
    const json = JSON.stringify, parse = JSON.parse;
    const clean = (value, size) => String(value ?? "").replace(/[\0-\x1f\x7f]/g, " ").slice(0, size);
    let serial = 0, selection, active;

    // Only a host-registered action can advertise a direct draft. A plugin
    // command named "draft" and mixed lists always require the command picker.
    function draftOnly() {
        return commands.size === 1 && drafts.has(commands.values().next().value.command);
    }

    function register(command, owner) {
        if (!connected) throw Error("Open this plugin in BetterPhoenix to run local commands.");
        if (!command || typeof command.execute !== "function" || typeof command.name !== "string" ||
            !command.name.trim() || command.name.length > 64) throw TypeError("Invalid command name or handler.");
        if (commands.size >= 128) throw RangeError("A plugin can register at most 128 commands.");
        const key = ++serial;
        commands.set(key, { command, owner: clean(owner, 64) });
        presence(true, draftOnly());
        return () => {
            if (!commands.delete(key)) return;
            if (selection?.key === key) selection = undefined;
            presence(commands.size > 0, draftOnly());
        };
    }

    // A host action shares the command picker without impersonating a
    // plugin command. Only a local worker with a connected picker can open it.
    function registerDraft(execute) {
        const draft = { name:"draft", description:"Edit a local draft. Nothing is sent to Discord.", execute };
        drafts.add(draft);
        return register(draft, "BetterPhoenix");
    }

    function unregister(owner, id, expected) {
        const set = callers.get(owner);
        const current = set?.get(id);
        if (!current || (expected && expected !== current)) return;
        set.delete(id);
        if (!set.size) callers.delete(owner);
        current.remove();
    }

    function add(owner, command) {
        if (owner === "BetterDiscord") throw Error("This command owner is reserved.");
        if (typeof owner !== "string" || !command?.id || !command.name || !command.execute) return;
        const id = String(command.id);
        const set = callers.get(owner) ?? new Map();
        if (set.has(id)) throw Error("Command ID already registered for " + owner);
        const full = "bd-" + owner + "-" + id;
        const info = {
            id:full, __registerId:full, integrationType:0, integrationTitle:owner, applicationId:owner,
            target:types.CommandTypes.CHAT_INPUT, inputType:types.InputTypes.BUILT_IN, isBD:true,
            get name() { return command.name; },
            get displayName() { return command.name; },
            get description() { return command.description || ""; },
            get displayDescription() { return this.description; },
            get options() { return command.options ?? []; },
            execute(...args) { return command.execute(...args); }
        };
        const item = { info, remove:register(command, owner) };
        set.set(id, item);
        callers.set(owner, set);
        return () => unregister(owner, id, item);
    }

    function scope(bound) {
        const api = {
            Types: types,
            register: add,
            unregister: (owner, id) => unregister(owner, id),
            unregisterAll(owner) {
                const set = callers.get(owner);
                if (set) for (const id of set.keys()) unregister(owner, id);
            },
            getCommandsByCaller(owner) {
                return Array.from(callers.get(owner)?.values() ?? [], item => item.info);
            }
        };
        if (bound !== undefined) {
            for (const name of Object.keys(api))
                if (typeof api[name] === "function") api[name] = api[name].bind(null, bound);
        }
        return Object.freeze(api);
    }

    // Flatten only the picker labels. Each invocation recreates the API's
    // nested option arrays, retaining the original value types and order.
    function entries() {
        const list = [];
        function collect(key, command, owner, path, node, id) {
            if (list.length >= 256) throw RangeError("Too many command variants.");
            const options = node.options ?? [];
            if (!Array.isArray(options) || options.length > 25) throw Error("Invalid command options.");
            if (path.length < 2 && options.some(o => o.type === T.SUB_COMMAND || o.type === T.SUB_COMMAND_GROUP)) {
                options.forEach((o, i) => collect(key, command, owner, [...path, o], o, id + "." + i));
                return;
            }
            const name = drafts.has(command) ? "Local draft" : "/" + [command, ...path].map(o => clean(o.name, 64)).join(" ");
            list.push({id, key, owner, name, command, node, path, options});
        }
        for (const [key, {command, owner}] of commands)
            collect(key, command, owner, [], command, String(key));
        return list;
    }

    function describe(entry) {
        const fields = [];
        let reason = "";
        for (const option of entry.options) {
            const {type, required, choices} = option;
            const label = clean(option.name, 64);
            if (option.autocomplete && !choices?.length) {
                reason = "This option requires live suggestions from Discord.";
                break;
            }
            if (![T.STRING, T.BOOLEAN, T.INTEGER, T.NUMBER].includes(type)) {
                if (!required) continue;
                reason = "The option “" + label + "” needs a live Discord channel or attachment.";
                break;
            }
            if (choices && (!Array.isArray(choices) || choices.length > 25))
                throw Error("Unexpected number of choices.");
            const values = choices?.length ? choices.map(c => ({name:clean(c.name, 96), value:c.value})) :
                type === T.BOOLEAN ? [{name:"Yes",value:true},{name:"No",value:false}] : [];
            fields.push({option, label, values});
        }
        const revision = ++serial;
        selection = {...entry, revision, fields, reason};
        return { revision, reason, title:entry.name, description:clean(entry.node.description, 240),
            fields:fields.map(({option:o, label, values}) => ({
                name:label, hint:clean(o.description, 128), required:!!o.required, type:o.type,
                choices:values.map(choice => choice.name)
            })) };
    }

    function argument({option, label, values}, input) {
        if (typeof input !== "string" || input.length > 4000) throw Error("Invalid input for " + label);
        if (input === "") {
            if (option.required) throw Error("Enter a value for " + label + ".");
            return;
        }
        let value = input;
        if (values.length) {
            if (!/^\d+$/.test(input) || Number(input) >= values.length) throw Error("Choose " + label + ".");
            value = values[Number(input)].value;
        }
        if (option.type === T.NUMBER || option.type === T.INTEGER) {
            if (!(typeof value === "number" || typeof value === "string" &&
                /^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i.test(value.trim())))
                throw Error("Enter a number for " + label + ".");
            value = Number(value);
            if (!Number.isFinite(value) || (option.type === T.INTEGER && !Number.isSafeInteger(value)) ||
                value < (option.minValue ?? option.min_value) || value > (option.maxValue ?? option.max_value))
                throw Error("Check the number for " + label + ".");
        }
        if (option.type === T.STRING && (typeof value !== "string" ||
            value.length < (option.minLength ?? option.min_length) ||
            value.length > (option.maxLength ?? option.max_length)))
            throw Error("Check the length of " + label + ".");
        if (option.type === T.BOOLEAN && typeof value !== "boolean") throw Error("Choose Yes or No for " + label + ".");
        return { name:option.name, type:option.type, value };
    }

    function preview(data) {
        const parts = [];
        let length = 0;
        function take(text) {
            if (typeof text !== "string" || !text) return;
            length += text.length + (parts.length ? 1 : 0);
            if (length > 8000) throw Error("The result is too long for a local draft.");
            parts.push(text);
        }
        if (typeof data === "string") take(data);
        else if (data && typeof data === "object") {
            take(data.content);
            if (Array.isArray(data.embeds) && data.embeds.length > 10)
                throw Error("The result has too many embeds for a local draft.");
            if (Array.isArray(data.embeds)) for (const embed of data.embeds) {
                take(embed?.title); take(embed?.description);
                if (Array.isArray(embed?.fields) && embed.fields.length > 25)
                    throw Error("The result has too many fields for a local draft.");
                if (Array.isArray(embed?.fields)) for (const field of embed.fields) {
                    take(field?.name); take(field?.value);
                }
            }
        }
        return parts.join("\n");
    }

    function output(channelId, data, draft) {
        if (!active || channelId !== local.id) throw Error("No active local draft for this command.");
        if (active.results.length >= 8) throw Error("Too many replies to one command.");
        const text = preview(data);
        if (!text) throw Error("The local command window can show text only.");
        const message = {channel_id:local.id, content:text, local:true};
        active.results.push({ draft, message });
        return message;
    }

    const composer = Object.freeze({
        register,
        registerDraft: connected ? registerDraft : undefined,
        getPendingReply: () => undefined,
        getSendMessageOptionsForReply: () => ({}),
        sendMessage: (id, data) => output(id, data, true),
        sendBotMessage: (id, data) => output(id, data, false)
    });

    async function invoke({revision, values}, reviewedText, ticket) {
        const entry = selection;
        if (active || !entry || !commands.has(entry.key) || revision !== entry.revision)
            throw Error("The command changed. Select it again.");
        if (entry.reason) throw Error(entry.reason);
        if (!Array.isArray(values) || values.length !== entry.fields.length)
            throw Error("The command options changed. Select it again.");
        let args = entry.fields.map((field, index) => argument(field, values[index])).filter(Boolean);
        for (let i = entry.path.length - 1; i >= 0; --i) {
            const {name, type} = entry.path[i];
            args = [{ name, type, options:args }];
        }
        const state = active = {results:[]};
        const previousDialog = globalThis.document?.bpDialog;
        try {
            const context = {channel:local, guild:undefined, command:entry.command};
            // A reviewed selection travels only with this particular opening.
            // Commands, suggestions and later drafts never inherit its text.
            if (reviewedText !== undefined) {
                if (!drafts.has(entry.command)) throw Error("Choose a local draft.");
                context.reviewedText = reviewedText;
                if (ticket) context.reviewDraft = value => propose(ticket, value);
            }
            const result = await entry.command.execute(args, context);
            if (!state.results.length) {
                const text = preview(result);
                if (text) output(local.id, text, false);
            }
            const text = state.results.map(r => r.message.content).join("\n\n");
            if (text.length > 8000) throw Error("The result is too long for a local draft.");
            const modal = globalThis.document?.bpDialog;
            return {text, draft:state.results.some(r => r.draft), dialog:!!modal && previousDialog !== modal};
        } finally {
            if (active === state) active = undefined;
        }
    }

    async function view(text) {
        try {
            if (!text) {
                return json({commands:entries().map(({id, name, owner, command}) => ({
                    id, name, owner, localDraft:drafts.has(command) || undefined
                }))});
            }
            const request = parse(text);
            const reviewed = Object.hasOwn(request, "reviewedText");
            const ticket = Object.hasOwn(request, "reviewTicket") ? request.reviewTicket : undefined;
            if (ticket !== undefined && (!reviewed || !Number.isSafeInteger(ticket) || ticket < 1 || ticket > 0xffffffff))
                throw Error("The selection expired. Select the text again.");
            if (reviewed) {
                const text = request.reviewedText;
                if (request.openDraft !== true || Object.keys(request).length !== (ticket ? 3 : 2) || typeof text !== "string" ||
                    !text.trim() || text.length > 2000 || /[\0-\x08\x0b-\x1f\x7f-\x9f\u202a-\u202e\u2066-\u2069]/.test(text))
                    throw Error("Select up to 2,000 characters of plain text.");
            }
            if (request.openDraft === true) {
                if (!draftOnly()) throw Error("The available actions changed. Choose a command again.");
                if (active || globalThis.document?.bpDialog) throw Error("Close the current dialog first.");
                const info = describe(entries()[0]);
                return json(await invoke({ revision:info.revision, values:[] }, reviewed ? request.reviewedText : undefined, ticket));
            }
            if (request.revision !== undefined) return json(await invoke(request));
            selection = undefined;
            const entry = entries().find(item => item.id === request.id);
            if (!entry) throw Error("This command is no longer available.");
            return json(describe(entry));
        } catch (error) {
            return json({error:clean(error?.message || error, 240)});
        }
    }

    return { composer, scope, view,
        cancel() { active = undefined; },
        dispose() {
            selection = active = undefined;
            if (commands.size) presence(false, false);
            commands.clear(); callers.clear();
        }
    };
})
)JS"
