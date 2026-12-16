// SPDX-License-Identifier: Apache-2.0
// The shared surface owns only presentation and lifetime. Vencord's original
// Notices module owns its queue, renders the children and handles the actions.
import { mount } from "./renderer";

const colors = {
    DEFAULT: "#3c45a5", INFO: "#4a8fe1", WARNING: "#faa81a",
    DANGER: "#ed4245", SUCCESS: "#3ba55d"
};
const kinds = { info: "INFO", warning: "WARNING", error: "DANGER", success: "SUCCESS" };
const css = [
    ".bp-notice{display:flex;align-items:center;height:36px;gap:10px;padding:0 6px 0 12px;",
    "font-size:14px;font-weight:500;color:#fff;background:var(--color);text-align:center}",
    ".bp-notice-action{height:24px;background:#ffffff26;border-radius:3px}",
    ".bp-notice-action:hover{background:#fff;color:var(--color)}",
    ".bp-notice-close{width:30px;height:32px;font-size:19px;opacity:0.7}",
    ".bp-notice-close:hover{opacity:1}"
].join("");

function Notice({ color, className = "", children }) {
    return <div className={"bp-notice " + className} style={{ "--color": color || colors.DEFAULT }}>
        {children}
    </div>;
}
function NoticeButton({ className = "", children, onClick }) {
    const width = Math.min(180, Math.max(60, String(children).length * 8 + 24));
    return <button className={"bp-notice-action " + className} style={{ width: width + "px" }}
        onClick={onClick}>{children}</button>;
}
function NoticeCloseButton({ className = "", onClick }) {
    return <button aria-label="Close" className={"bp-notice-close " + className} onClick={onClick}>×</button>;
}

export const noticeComponents = { Notice, NoticeButton, NoticeCloseButton, _NoticeColors: colors };

let surface, style;
const rows = new Set();
function attach(element) {
    if (rows.size >= 16) throw RangeError("Too many active notices");
    if (!surface) {
        surface = document.createElement("div");
        surface.slot = "notice";
        surface.id = "bd-notices";
        style = document.createElement("style");
        style.textContent = css;
        document.head.insertBefore(style, document.head.firstChild);
        document.body.appendChild(surface);
    }
    let unmount;
    function remove() {
        if (!rows.delete(remove)) return;
        try { unmount?.(); }
        finally {
            if (!rows.size) {
                surface.remove();
                style.remove();
                surface = style = undefined;
            }
        }
    }
    rows.add(remove);
    try { unmount = mount(element, surface); }
    catch (error) { remove(); throw error; }
    return remove;
}

const pending = new Set();
export function showNotice(content, { type, buttons = [], timeout = 0, onClose } = {}) {
    let closed = false, timer;
    function remove() {
        clearTimeout(timer);
        pending.delete(remove);
        detach();
    }
    function close(immediate = false) {
        if (closed) { if (immediate) remove(); return; }
        closed = true;
        clearTimeout(timer);
        try { onClose?.(); }
        finally {
            if (immediate) remove();
            else {
                try { timer = setTimeout(remove, 300); }
                catch (error) { remove(); throw error; }
            }
        }
    }
    const actions = buttons.filter(b => b?.label && typeof b.onClick === "function");
    const detach = attach(
        <Notice color={colors[kinds[type]]} className={"bd-notice" + (type ? " bd-notice-" + type : "")}>
            <span className="bd-notice-content">{String(content)}</span>
            {actions.map((button, i) => <NoticeButton key={i} className="bd-notice-button"
                onClick={() => button.onClick(close)}>{button.label}</NoticeButton>)}
            <NoticeCloseButton className="bd-notice-close" onClick={() => close()} />
        </Notice>);
    pending.add(remove);
    if (timeout > 0) {
        try { timer = setTimeout(close, timeout); }
        catch (error) { remove(); throw error; }
    }
    return close;
}

const notifications = new Map();
export function showNotification({ id, title, content, type = "info", duration = 5000,
    icon: Icon, onClick, onClose, actions = [] } = {}) {
    const key = id ?? Symbol();
    notifications.get(key)?.close();
    const color = colors[kinds[type]] ?? colors.DEFAULT;
    let timer, closed = false;
    function remove() {
        if (closed) return;
        closed = true;
        clearTimeout(timer);
        pending.delete(remove);
        if (notifications.get(key) === handle) notifications.delete(key);
        detach();
    }
    function close() {
        if (closed) return;
        remove();
        onClose?.();
    }
    const handle = { close, isVisible: () => !closed };
    const buttons = Array.isArray(actions) ? actions.filter(a => a?.label && typeof a.onClick === "function") : [];
    const detach = attach(
        <div className={"bd-notification bd-notification-" + type} role="status"
            style={{ display:"flex", alignItems:"center", gap:"8px", padding:"10px",
                background:"var(--background-floating,#25272e)", color:"var(--text-default)",
                borderLeft:"3px solid " + color, borderRadius:"6px", "--color":color }}>
            {typeof Icon === "function" && <Icon width={20} height={20} color={color} />}
            <div className="bd-notification-content" onClick={typeof onClick === "function" ? onClick : undefined}
                style={{ flex:"1", display:"flex", flexDirection:"column", gap:"4px" }}>
                {title && <strong style={{ fontWeight:600 }}>{title}</strong>}
                {content}
                {buttons.map((action, i) => <NoticeButton key={i} onClick={e => {
                    e.stopPropagation();
                    action.onClick(close);
                }}>{action.label}</NoticeButton>)}
            </div>
            <NoticeCloseButton className="bd-notification-close" onClick={close} />
        </div>);
    notifications.set(key, handle);
    pending.add(remove);
    if (Number.isFinite(duration) && duration > 0) {
        try { timer = setTimeout(close, Math.min(duration, 60000)); }
        catch (error) { remove(); throw error; }
    }
    return handle;
}

export function clearNotices() {
    for (const remove of [...pending]) remove();
}

export function connectNotices(api, dispatcher, disposers) {
    if (!api) return;
    let current, remove;
    function sync() {
        if (current === api.currentNotice) return;
        remove?.();
        current = api.currentNotice;
        remove = current && attach(api._renderNotice(current));
    }
    // The original API spreads the full notice into its dismissal action,
    // including the notice's own type. Re-read its state after either event.
    const events = new Set(["NOTICE_SHOW", "NOTICE_DISMISS", api.VENCORD_NOTICE_TYPE]);
    for (const type of events) dispatcher.subscribe(type, sync);
    disposers.push(() => {
        for (const type of events) dispatcher.unsubscribe(type, sync);
        remove?.();
    });
    sync();
}
