// SPDX-License-Identifier: Apache-2.0
// Each worker has its own dialog stack. Keep the covered React trees mounted:
// dismissing a nested dialog must not reset its caller's local state.
import React from "react";
import { mount } from "./renderer";

const sizes = { xs: 360, sm: 440, small: 440, md: 560, medium: 560, lg: 720, large: 720, xl: 860 };
const css = [
    ".bp-dialog{background:var(--modal-background,var(--background-base-low));color:var(--text-default);font-size:15px;border-radius:12px}",
    ".bp-dialog-header{display:flex;align-items:center;gap:12px;padding:18px 18px 14px 22px}",
    ".bp-dialog-title{font-size:20px;font-weight:600;line-height:26px;color:var(--text-strong)}",
    ".bp-dialog-subtitle{font-size:14px;line-height:20px;color:var(--interactive-icon-default)}",
    ".bp-dialog-close{width:30px;height:30px;border-radius:6px;font-size:22px;text-align:center;color:var(--interactive-icon-default)}",
    ".bp-dialog-close:hover{color:var(--interactive-icon-hover);background:var(--background-mod-strong)}",
    ".bp-dialog-input{padding:0 22px 14px 22px}",
    ".bp-dialog-body{padding:0 22px 22px 22px}",
    ".bp-dialog-notice{padding:10px 12px;margin-bottom:12px;border-radius:6px;background:var(--background-mod-strong)}",
    ".bp-dialog-critical{background:#d83c3e38;color:#ffb4b6}",
    ".bp-dialog-body p{line-height:21px;margin:0 0 8px 0}",
    ".bp-dialog-body pre{font-family:var(--font-code);font-size:13px;line-height:18px}",
    ".bp-dialog-body code{font-family:var(--font-code);font-size:13px}",
    ".bp-code-block{padding:10px;background:#00000038;border-radius:6px}",
    ".bp-dialog-footer{display:flex;align-items:center;gap:10px;padding:16px 20px;background:var(--modal-footer-background,#00000022)}",
    ".bp-dialog-action{height:36px;border-radius:7px;text-align:center;font-size:14px;font-weight:600;",
    "color:var(--control-primary-text-default);background:var(--control-primary-background-default)}",
    ".bp-dialog-action:hover{background:var(--control-primary-background-hover)}",
    ".bp-dialog-secondary{background:var(--control-secondary-background-default);color:var(--control-secondary-text-default)}",
    ".bp-dialog-secondary:hover{background:var(--control-secondary-background-hover)}",
    ".bp-dialog-danger{background:var(--control-critical-primary-background-default)}",
    ".bp-dialog-danger:hover{background:var(--control-critical-primary-background-hover)}",
    ".bp-dialog-disabled{opacity:0.5}"
].join("");
const Surface = React.createContext(null);
const dialogs = new Map();
let style, serial = 0, epoch = 0;

export function ModalRoot({ children, size = "md", className = "", style, ...props }) {
    const surface = React.useContext(Surface);
    React.useLayoutEffect(() => {
        if (surface) surface.dialogWidth = sizes[String(size).toLowerCase()] || sizes.md;
    }, [surface, size]);
    return <div role="dialog" aria-modal="true" aria-label={props["aria-label"]}
        className={"bp-dialog " + className} style={style}>{children}</div>;
}

export function ModalHeader({ className = "", ...props }) {
    return <div {...props} className={"bp-dialog-header " + className} />;
}
export function ModalContent({ className = "", ...props }) {
    return <div {...props} className={"bp-dialog-body " + className} />;
}
export function ModalFooter({ className = "", ...props }) {
    return <div {...props} className={"bp-dialog-footer " + className} />;
}
export function ModalCloseButton({ onClick, className = "", ...props }) {
    return <button aria-label="Close" {...props} onClick={onClick} className={"bp-dialog-close " + className}>×</button>;
}
export const modalComponents = { ModalRoot, ModalHeader, ModalContent, ModalFooter, ModalCloseButton };

function Action({ text, variant, onClick, disabled, loading, ...props }) {
    const tone = variant === "secondary" ? " bp-dialog-secondary" :
        variant === "critical-primary" || variant === "danger" ? " bp-dialog-danger" : "";
    const inactive = disabled || loading;
    return <button aria-label={props["aria-label"]} disabled={!!inactive} onClick={onClick}
        className={"bp-dialog-action" + tone + (inactive ? " bp-dialog-disabled" : "")}>{text}</button>;
}

export function Modal({ title, subtitle, input, actions, actionBarInput, notice, onClose, children, hideCloseButton, ...props }) {
    return <ModalRoot {...props}>
        <ModalHeader>
            <div>
                <div className="bp-dialog-title">{title}</div>
                {subtitle && <div className="bp-dialog-subtitle">{subtitle}</div>}
            </div>
            {!hideCloseButton && onClose && <ModalCloseButton onClick={onClose} />}
        </ModalHeader>
        {input != null && <div className="bp-dialog-input">{input}</div>}
        <ModalContent>
            {notice?.message && <div role="alert" className={"bp-dialog-notice" + (notice.type === "critical" ? " bp-dialog-critical" : "")}>
                {notice.message}
            </div>}
            {children}
        </ModalContent>
        {(actionBarInput != null || !!actions?.length) && <ModalFooter>
            {actionBarInput}
            {actions?.map((action, index) => action && <Action key={index} {...action} />)}
        </ModalFooter>}
    </ModalRoot>;
}

function detach(row, notify) {
    if (dialogs.get(row.key) !== row) return;
    dialogs.delete(row.key);
    if (document.bpDialog === row.surface) {
        const previous = [...dialogs.values()].at(-1);
        if (previous) document.bpDialog = previous.surface;
        else delete document.bpDialog;
    }
    try { row.unmount?.(); }
    finally {
        row.surface.remove();
        if (!dialogs.size) {
            style?.remove();
            style = undefined;
        }
        if (notify) row.options.onCloseCallback?.();
    }
}

export function isModalOpen(key) { return dialogs.has(key); }

export function closeModal(key) {
    const row = dialogs.get(key);
    if (row) detach(row, true);
}

function clear(notify) {
    ++epoch;
    let failure;
    for (const row of [...dialogs.values()].reverse()) {
        try { detach(row, notify); } catch (error) { failure ??= error; }
    }
    if (failure) throw failure;
}
export function closeAllModals() { clear(true); }
export function clearModals() { clear(false); }

export function openModal(Render, options = {}) {
    if (typeof Render !== "function") throw TypeError("Expected a modal renderer");
    const id = ++serial;
    const key = options.modalKey ?? "bp-dialog-" + id;
    if (dialogs.has(key)) return key;
    if (dialogs.size >= 8) throw RangeError("Too many active dialogs");
    const surface = document.createElement("div");
    const row = { key, surface, options };
    function close() { detach(row, true); }
    surface.dismiss = () => {
        if (document.bpDialog !== surface) return;
        if (options.onCloseRequest) options.onCloseRequest();
        else if (surface.cancelConfirmation) surface.cancelConfirmation();
        else close();
    };
    surface.dialogId = id;
    surface.dialogWidth = sizes.md;
    if (!style) {
        style = document.createElement("style");
        style.textContent = css;
        document.head.insertBefore(style, document.head.firstChild);
    }
    document.body.appendChild(surface);
    document.bpDialog = surface;
    dialogs.set(key, row);
    try {
        row.unmount = mount(<Surface.Provider value={surface}>
            <Render transitionState={1} onClose={close} />
        </Surface.Provider>, surface);
        if (dialogs.get(key) !== row) row.unmount();
    } catch (error) {
        detach(row, false);
        throw error;
    }
    return key;
}

export async function openModalLazy(factory, options) {
    const started = epoch;
    const Render = await factory();
    if (started === epoch) return openModal(Render, options);
}

// Export the same modal actions through both module registries. The caller's
// onClose owns the lifetime, including modals opened with a custom key.
export function ConfirmModal({ header, title, children, size = "small", onClose, onConfirm, onCancel,
    confirmText = "Okay", cancelText = "Cancel", confirmButtonColor, confirmButtonDisabled, submitting,
    danger, ...props }) {
    const surface = React.useContext(Surface);
    const settled = React.useRef(false);
    function finish(action) {
        if (settled.current) return;
        settled.current = true;
        try { action?.(); }
        finally { onClose?.(); }
    }
    const cancel = () => finish(onCancel);
    React.useLayoutEffect(() => {
        if (!surface || !onClose) return;
        surface.cancelConfirmation = cancel;
        return () => { if (surface.cancelConfirmation === cancel) delete surface.cancelConfirmation; };
    });
    return <Modal {...props} title={header ?? title} size={size} onClose={cancel} actions={[
        cancelText && { text:cancelText, variant:"secondary", onClick:cancel },
        confirmText && { text:confirmText, disabled:!!confirmButtonDisabled, loading:!!submitting,
            variant:danger || confirmButtonColor === "red" ? "danger" : "primary", onClick:() => finish(onConfirm) }
    ].filter(Boolean)}>
        {children}
    </Modal>;
}

export function modalBindings() {
    return { ...modalComponents, Modal, ConfirmModal, openModal, openModalLazy, closeModal, closeAllModals, isModalOpen };
}

export function showConfirmationModal(title, content, options = {}) {
    const { key, onClose, onConfirm, onCancel, confirmText = "Okay", cancelText = "Cancel",
        danger, size = "small" } = options;
    const items = Array.isArray(content) ? content : [content];
    let settled = false;
    function finish(callback, close) {
        if (settled) return;
        settled = true;
        try { callback?.(); } finally { close(); }
    }
    return openModal(({ onClose: close }) => {
        const cancel = () => finish(onCancel, close);
        return <Modal title={title} size={size} onClose={cancel} actions={[
            cancelText && { text: cancelText, variant: "secondary", onClick: cancel },
            confirmText && { text: confirmText, variant: danger ? "danger" : "primary",
                onClick: () => finish(onConfirm, close) }
        ].filter(Boolean)}>
            {items.map((child, index) => typeof child === "string"
                ? <p key={index}>{child}</p> : <React.Fragment key={index}>{child}</React.Fragment>)}
        </Modal>;
    }, { modalKey: key, onCloseCallback() {
        try { if (!settled) onCancel?.(); }
        finally { settled = true; onClose?.(); }
    } });
}

export function alert(title, content) {
    showConfirmationModal(title, content, { cancelText: null });
}
