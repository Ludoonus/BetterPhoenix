// SPDX-License-Identifier: Apache-2.0
import React from "react";
import { Modal, openModal, closeModal } from "./modals";
import { commit } from "./renderer";
import { TextArea } from "./inputs";

const limit = 2000;
const inputStyle = {
    width:"100%", height:100, fontSize:15, backgroundColor:"var(--input-background-default)"
};

// The local command window is an explicit editing surface. Its field and
// selection live only inside one addon's worker, for the lifetime of one
// dialog. No channel lookup, transport, persistence or clipboard reads.
export function createLocalDraft(host) {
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
        ++row.revision;
        row.result = row.error = undefined;
        row.pending = false;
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
    async function preview(row) {
        if (current !== row || row.pending) return;
        const message = { content:row.text };
        const revision = ++row.revision;
        row.pending = true;
        row.result = row.error = undefined;
        row.redraw();
        let result, error;
        try {
            if (await bindings.events.beforeSend(row.channel.id, message, {}, {}))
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
        const transform = !!bindings.events;
        const output = transform ? row.result : row.text;
        // Pass the same actions as the footer. Upstream prepends its own controls to this row.
        const actions = row.actions = [];
        if (transform) actions.push({ text:row.pending ? "Previewing…" : "Preview changes",
            disabled:row.pending, onClick:() => preview(row) });
        actions.push({ text:transform ? "Copy result" : "Copy draft", disabled:!output,
            variant:transform ? "secondary" : undefined,
            onClick:() => { if (row === current && output) host.copyWithToast(output, "Copied"); } });
        const refresh = () => display(row);
        return <Modal title="Local draft" subtitle="Only this plugin sees your draft. Nothing is sent to Discord."
            actions={actions} onClose={onClose} notice={row.error && {type:"critical", message:row.error}}>
            <TextArea aria-label="Local draft" ref={node => { row.field = node; }} value={row.text}
                placeholder="Write a message…" maxLength={limit} style={inputStyle}
                onChange={value => change(row, value)} onFocus={refresh} onBlur={refresh} />
            {bindings.editor && <div ref={node => { row.extension = node; }}
                style={{width:"100%",height:30,position:"relative"}} />}
            {bindings.buttons && <div ref={node => { row.buttons = node; }}
                style={{display:"flex",alignItems:"center",height:36}} />}
            {row.result !== undefined && <div style={{marginTop:12}}>
                <p>{row.text === row.result ? "No changes" : "Result"}</p>
                <TextArea aria-label="Preview result" readOnly value={row.result} style={inputStyle} />
            </div>}
        </Modal>;
    }
    function release(row) {
        if (current !== row) return;
        current = undefined;
        row.text = "";
        row.result = row.caret = undefined;
        if (document.bpEditorPreview?.owner === row) delete document.bpEditorPreview;
        try { bindings.editor?.(); }
        finally {
            try { bindings.buttons?.(); }
            finally { bindings.root?.remove(); }
        }
    }
    function open(_, { channel }) {
        if (current) throw Error("A local draft is already open.");
        const row = current = {
            channel, text:"", revision:0,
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
        insertText,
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
