// SPDX-License-Identifier: Apache-2.0
import { commit, createRendererRoot } from "./renderer";

// The provider owns the channel, input state and lifetime of the native
// composer. A plugin must never attach to an arbitrary editable control.
export function connectComposer(plugin, host, disposers) {
    const buttons = host.chatButtons;
    const events = host.messageEvents;
    const button = plugin.chatBarButton;
    if (!button && !events && !plugin.onBeforeMessageSend && !plugin.onBeforeMessageEdit) return;
    const provider = globalThis.BetterPhoenixComposer;
    if (!provider) throw Error("No Phoenix composer connection. Chat buttons and message events are unavailable.");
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
    root.slot = "chatBar";
    document.body.appendChild(root);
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
    });
    track(release);
    track(() => { connected = false; });
}
