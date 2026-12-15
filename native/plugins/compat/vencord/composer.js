// SPDX-License-Identifier: Apache-2.0
import { createElement } from "react";
import { commit, createRendererRoot } from "./renderer";
import { createLocalDraft } from "./local-draft";

// Only a connected adapter may supply the editor, its text and a dedicated
// child container. The renderer cannot search for or read a Discord field.
function connectEditor(binding, provider, track) {
    if (typeof provider.bindEditor !== "function")
        throw Error("The connected composer cannot host editor components.");
    let connected = true, root, render;
    function clear() {
        const previous = render;
        delete document.bpEditorPreview;
        root = render = undefined;
        previous?.(null);
    }
    track(() => { connected = false; clear(); });
    const release = provider.bindEditor(state => {
        if (!connected) return;
        const current = state?.editorRef?.current;
        const limit = current?.props?.maxCharacterCount;
        if (!state?.channel?.id || !state.container?.isConnected || !document.body.contains(state.container) ||
            typeof state.textValue !== "string" || typeof current?.state?.focused !== "boolean" ||
            !Number.isSafeInteger(limit) || limit <= 0) {
            clear();
            return;
        }
        if (state.container !== root) {
            clear();
            if (state.container.firstChild) throw Error("An empty editor extension container is required.");
            root = state.container;
            render = createRendererRoot(root);
        }
        const field = state.field;
        let previous;
        const update = (text = state.textValue) => {
            if (!connected || state.container !== root || !root.isConnected || previous === text) return false;
            previous = text;
            render(createElement(binding.component, binding.props({ editorRef: state.editorRef, textValue: text })));
            return true;
        };
        // Only a provider's explicitly attached worker-local field opts into
        // live draft updates. Other inputs still deliver one committed edit.
        if (field?.isConnected && document.body.contains(field)) document.bpEditorPreview = { field, update };
        else delete document.bpEditorPreview;
        update();
    });
    track(release);
    track(() => { connected = false; });
}

// The provider owns the channel, input state and lifetime of the native
// composer. A plugin must never attach to an arbitrary editable control.
export function canOpenDraft(plugin, host, editor) {
    if (globalThis.BetterPhoenixComposer || typeof globalThis.BetterPhoenixCommands?.registerDraft !== "function")
        return false;
    return !!(editor || host.selectionMenu || plugin.onBeforeMessageSend || plugin.onBeforeMessageEdit ||
        (plugin.chatBarButton && (host.messageEvents || host.usesDraftStore)));
}

export function connectComposer(plugin, host, disposers, editor, partial = false) {
    const buttons = host.chatButtons;
    const events = host.messageEvents;
    const button = plugin.chatBarButton;
    if (!button && !editor && !events && !host.selectionMenu && !plugin.onBeforeMessageSend && !plugin.onBeforeMessageEdit) return;
    let provider = globalThis.BetterPhoenixComposer;
    const local = canOpenDraft(plugin, host, editor);
    if (local) {
        provider = createLocalDraft(host, { partial, edit: !!plugin.onBeforeMessageEdit, send: !!plugin.onBeforeMessageSend });
        track(provider.dispose);
    }
    if (!provider) throw Error(editor
        ? "No Phoenix composer connection. This plugin needs a supported message editor."
        : "No Phoenix composer connection. Chat buttons and message events are unavailable.");
    function track(dispose) {
        if (typeof dispose !== "function") throw Error("Missing composer cleanup function");
        disposers.push(dispose);
    }
    if (events || plugin.onBeforeMessageSend || plugin.onBeforeMessageEdit) {
        if (!events || typeof provider.bindMessageEvents !== "function")
            throw Error("Message events require the original repository API and a connected composer.");
        for (const [fn, add, remove] of [
            [plugin.onBeforeMessageSend, events.addMessagePreSendListener, events.removeMessagePreSendListener],
            [plugin.onBeforeMessageEdit, events.addMessagePreEditListener, events.removeMessagePreEditListener]
        ]) {
            if (fn == null) continue;
            const listener = fn.bind(plugin);
            add(listener);
            track(() => remove(listener));
        }
        // Listener state changes must install their new effects before the
        // composer accepts the next submission. Keep the original promise.
        const dispatch = callback => (...args) => {
            let result;
            commit(() => { result = callback(...args); });
            return result;
        };
        track(provider.bindMessageEvents({
            beforeSend: dispatch(events._handlePreSend), beforeEdit: dispatch(events._handlePreEdit)
        }));
    }
    if (editor) connectEditor(editor, provider, track);
    if (!button) return;
    if (!buttons || typeof provider.bindChatBar !== "function" || typeof button.render !== "function")
        throw Error("Chat buttons require the original repository API and an active chat bar.");
    const css = ".bp-input-button-container {display:flex;align-items:center;justify-content:center;width:32px;height:32px}" +
        ".bp-input-button,.bp-button-wrapper {display:flex;align-items:center;justify-content:center;width:32px;height:32px;cursor:pointer}";
    host.enableStyle(css);
    track(() => host.disableStyle(css));
    buttons.addChatBarButton(plugin.name, button.render, button.icon);
    track(() => buttons.removeChatBarButton(plugin.name));
    const root = document.createElement("div");
    if (!local) {
        root.slot = "chatBar";
        document.body.appendChild(root);
    }
    const render = createRendererRoot(root);
    track(() => {
        try { render(null); }
        finally { if (root.parentNode) root.parentNode.removeChild(root); }
    });
    let connected = true;
    const release = provider.bindChatBar((props, existing) => {
        if (!connected) return;
        if (!props?.channel?.id || !props.type?.analyticsName || !Array.isArray(existing)) {
            render(null);
            return;
        }
        // Upstream prepends its own tree. The native controls remain in place.
        const row = existing.slice();
        buttons._injectButtons(row, props);
        render(row.slice(0, row.length - existing.length));
    }, root);
    track(release);
    track(() => { connected = false; });
}
