// SPDX-License-Identifier: Apache-2.0
import React from "react";
import { Modal, openModal, closeModal } from "./modals";
import { commit } from "./renderer";
import { TextArea } from "./inputs";
import { parse } from "./markup";
import { referenceIn, referenceAction, referenceMenus, referenceHint } from "./selection-context";

const limit = 2000;
const inputStyle = {
    width:"100%", height:100, fontSize:15, backgroundColor:"var(--input-background-default)"
};

// The local command window is an explicit editing surface. Its field and
// selection live only inside one addon's worker, for the lifetime of one
// dialog. No channel lookup, transport, persistence or clipboard reads.
export function createLocalDraft(host, { partial, edit, send }) {
    const FluxDispatcher = globalThis.BdApi.Webpack.getByKeys("dispatch", "subscribe");
    let session = 0, nextReply = 0;
    function notify(row) {
        FluxDispatcher.dispatch({ type:"DRAFT_CHANGE", channelId:row.channel.id, draftType:0 });
    }
    function owns(channelId) {
        return !!current?.field?.isConnected && current.channel.id === channelId;
    }
    function getDraft(channelId, type) {
        if (type !== 0 || !owns(channelId)) return "";
        // A context menu opens while the native field still owns its edits.
        // Only that field can supply an uncommitted draft, and only while active.
        if (current.caret && document.getSelection()?.anchorNode === current.field)
            return current.caret.text;
        return current.text;
    }
    function sendBotMessage(channelId, message) {
        if (!owns(channelId)) throw Error("This local draft has closed.");
        const { content, attachments, embeds } = message ?? {};
        if (typeof content !== "string" || !content || content.length > 4096 || attachments?.length || embeds?.length)
            throw Error("The local draft can display text replies only.");
        const row = current;
        const reply = { channel_id:channelId, id:"local-reply-" + ++nextReply, content, local:true };
        row.reply = content;
        row.redraw();
        return reply;
    }
    const bindings = {};
    let current;
    function bind(name, callback) {
        bindings[name] = callback;
        return () => { delete bindings[name]; };
    }
    function display(row) {
        if (row !== current || !row.field?.isConnected) return;
        const { channel, field, text, editorRef } = row;
        field.value = text;
        if (bindings.editor) {
            editorRef.current.state.focused = document.activeElement === field;
            bindings.editor({ channel, field, editorRef, container:row.extension, textValue:text });
        }
        if (bindings.buttons)
            bindings.buttons({ channel, type:{analyticsName:"normal"}, isEmpty:!text, disabled:false }, row.actions);
    }
    function change(row, text) {
        if (current !== row || row.text === text) return;
        row.text = text;
        row.reply = undefined;
        ++row.revision;
        row.result = row.error = undefined;
        row.pending = false;
        notify(row);
        row.redraw();
        display(row);
    }
    function insertText(value) {
        const row = current;
        if (!row?.field?.isConnected) throw Error("Open a local draft to insert text.");
        const { text, caret } = row;
        const [start, end] = caret?.text === text ? [caret.start, caret.end] : [text.length, text.length];
        const next = text.slice(0, start) + value + text.slice(end);
        if (next.length > limit) throw RangeError("There is not enough room in this draft.");
        row.caret = { text:next, start:start + value.length, end:start + value.length };
        change(row, next);
    }
    async function preview(row, asEdit = false) {
        if (current !== row || row.pending) return;
        const message = { content:row.text };
        const revision = ++row.revision;
        row.pending = true;
        row.result = row.error = undefined;
        row.redraw();
        let result, error;
        try {
            const cancelled = host.previewDraft ? await host.previewDraft(row, message) : asEdit
                ? await bindings.events.beforeEdit(row.channel.id, "local-edit", message)
                : await bindings.events.beforeSend(row.channel.id, message, {}, {});
            if (cancelled)
                error = "The plugin cancelled this draft.";
            else if (typeof message.content !== "string" || message.content.length > 4096)
                error = "The plugin returned an invalid or oversized draft.";
            else result = message.content;
        } catch {
            error = "The plugin could not preview these changes.";
        }
        if (current !== row || row.revision !== revision) return;
        commit(() => {
            row.pending = false;
            row.result = result;
            row.error = error;
            row.redraw();
        });
    }
    function Draft({ row, onClose }) {
        const [, redraw] = React.useReducer(n => n + 1, 0);
        row.redraw = redraw;
        // Removing the last field patch may leave a menu or a different
        // action registered. Retire that render even if the draft stays open.
        if (!host.renderFields && row.fields?.length) host.clearFields?.(row);
        const transform = !!(bindings.events || host.previewDraft);
        const output = transform ? row.result : row.text;
        const canReturn = row.review && output && output !== row.original && !row.pending;
        const singleLine = canReturn && output.length <= 2000 &&
            !/[\x00-\x1f\x7f-\x9f\u2028-\u202e\u2066-\u2069]/.test(output) && !!output.trim();
        function review() {
            if (!singleLine || row !== current || !row.review || row.pending ||
                output !== (transform ? row.result : row.text)) return;
            if (row.review(output)) {
                row.review = undefined;
                onClose();
            } else {
                row.error = "Could not start the review. Copy the result or select the text again.";
                row.redraw();
            }
        }
        // Pass the same actions as the footer. Upstream prepends its own controls to this row.
        const actions = row.actions = [];
        if (transform && edit) actions.push({ text:"Preview edit",
            variant:send ? "secondary" : undefined, disabled:row.pending, onClick:() => preview(row, true) });
        if (transform && (!edit || send)) actions.push({ text:row.pending ? "Previewing…" : "Preview changes",
            disabled:row.pending, onClick:() => preview(row) });
        const targets = host.referenceMenu ? referenceMenus.filter(host.referenceMenu) : [];
        const reference = targets.length && referenceIn(row.text);
        const action = reference && targets.includes(reference.navId) && referenceAction(reference);
        const textActions = !action && host.hasTextActions?.();
        if (textActions) {
            actions.push({ text:"Text actions", disabled:!row.text.trim(), onClick:event => {
                // Ask the native editor to select the actual current value.
                // A plugin reading window.getSelection() sees the same range
                // as it would after a manual selection and a context click.
                if (row === current && host.hasTextActions?.() && row.text.trim())
                    event.bpTextActions = row.field;
            } });
        } else if (action) {
            const reviewed = row.text;
            actions.push({ text:action, onClick:event => {
                if (current === row && reviewed === row.text && host.referenceMenu?.(reference.navId))
                    host.selectionMenu?.(event, row.channel, reviewed);
            } });
        }
        actions.push({ text:transform ? "Copy result" : "Copy draft", disabled:!output,
            variant:transform || action || textActions ? "secondary" : undefined,
            onClick:() => { if (row === current && output) host.copyWithToast(output, "Copied"); } });
        const refresh = () => display(row);
        const hint = referenceHint(targets);
        const subtitle = hint ? (partial ? "Local actions only. " + hint : hint) : textActions
            ? "Choose Text actions for the whole draft, or right-click a selection." : (host.selectionMenu
            ? "Select text and right-click for plugin actions. Ctrl + right-click opens Windows editing options."
            : partial
            ? "Local text only. This cannot change how Discord displays messages."
            : "Only this plugin sees your draft. Nothing is sent to Discord.");
        function bindField(node) {
            row.field = node;
            // Patching the wrapper can replace the textarea in an open
            // modal. Preserve the committed value and route future native
            // selections to its replacement. Keep live edits untouched.
            if (!node || row !== current) return;
            if (node.value == null) node.value = row.text;
            const preview = document.bpEditorPreview;
            if (preview?.owner === row) preview.field = node;
        }
        const field = <TextArea aria-label="Local draft" ref={bindField} value={row.text}
            placeholder="Write a message…" maxLength={limit} style={inputStyle}
            onContextMenu={host.selectionMenu && (event => host.selectionMenu(event, row.channel))}
            onChange={value => change(row, value)} onFocus={refresh} onBlur={refresh} />;
        return <Modal title="Local draft" subtitle={subtitle}
            actions={actions} onClose={onClose} notice={row.error && {type:"critical", message:row.error}}>
            {host.renderFields ? host.renderFields(row, field) : field}
            {bindings.editor && <div ref={node => { row.extension = node; }}
                style={{width:"100%",height:30,position:"relative"}} />}
            {bindings.buttons && <div ref={node => { row.buttons = node; }}
                style={{display:"flex",alignItems:"center",height:36}} />}
            {row.reply !== undefined && <div role="article" aria-label="Local reply"
                style={{ marginTop:12, padding:12, whiteSpace:"pre-wrap", lineHeight:"20px",
                    backgroundColor:"var(--background-base-low)" }}>
                {parse(row.reply)}
            </div>}
            {row.result !== undefined && <div style={{marginTop:12}}>
                <p>{row.text === row.result ? "No changes" : "Result"}</p>
                <TextArea aria-label="Preview result" readOnly value={row.result} style={inputStyle} />
            </div>}
            {row.review && <div style={{ display:"flex", alignItems:"center", gap:10, marginTop:12 }}>
                <span style={{ flex:1, fontSize:13, lineHeight:"17px" }}>
                    {canReturn && !singleLine ? "Use one line of up to 2,000 characters." :
                        "Review the change before replacing the selected text. Nothing is sent."}
                </span>
                <button className="bp-dialog-action" disabled={!singleLine} onClick={review}>Review edit</button>
            </div>}
        </Modal>;
    }
    function release(row) {
        if (current !== row) return;
        current = undefined;
        host.clearFields?.(row);
        row.review = row.original = undefined;
        row.text = "";
        row.result = row.caret = row.reply = undefined;
        notify(row);
        if (document.bpEditorPreview?.owner === row) delete document.bpEditorPreview;
        try { bindings.editor?.(); }
        finally {
            try { bindings.buttons?.(); }
            finally { bindings.root?.remove(); }
        }
    }
    function open(_, { channel, reviewedText = "", reviewDraft }) {
        if (current) throw Error("A local draft is already open.");
        const row = current = {
            review:reviewDraft, original:reviewDraft ? reviewedText : undefined,
            // A late callback from a closed dialog must never reach its replacement.
            channel:{ ...channel, id:channel.id + "-" + ++session }, text:reviewedText, revision:0,
            editorRef:{ current:{ props:{maxCharacterCount:limit}, state:{focused:false} } }
        };
        try {
            row.key = openModal(props => <Draft {...props} row={row} />, {
                onCloseCallback:() => release(row)
            });
            if (bindings.root) {
                bindings.root.style = { display:"flex" };
                row.buttons.appendChild(bindings.root);
            }
            display(row);
            if (reviewedText) notify(row);
            // Remember the native caret across a nested picker without
            // accepting edits until the original field commits.
            if (!bindings.editor) document.bpEditorPreview = {
                field:row.field, owner:row, update:() => false,
                selection(text, start, end) { row.caret = { text, start, end }; }
            };
        } catch (error) {
            if (row.key) closeModal(row.key);
            release(row);
            throw error;
        }
    }
    const remove = globalThis.BetterPhoenixCommands.registerDraft(open);
    const provider = {
        settings:{uiElements:{chatBarButtons:{}}},
        bindMessageEvents:events => bind("events", events),
        bindEditor:render => bind("editor", render),
        bindChatBar(render, root) {
            bindings.root = root;
            const stop = bind("buttons", render);
            return () => { stop(); delete bindings.root; };
        },
        insertText, owns, getDraft, sendBotMessage,
        refresh() { current?.redraw?.(); },
        dispose() {
            try { if (current) closeModal(current.key); }
            finally {
                remove();
                if (host.localDraft === provider) delete host.localDraft;
            }
        }
    };
    host.localDraft = provider;
    return provider;
}
