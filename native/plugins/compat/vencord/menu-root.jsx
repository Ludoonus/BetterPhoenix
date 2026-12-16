// SPDX-License-Identifier: Apache-2.0
// The two add-on APIs render into the same native menu implementation.
import * as React from "react";
import { mount } from "./renderer";

export function MenuItem({ id, label, icon, leadingAccessory, disabled, action, dontCloseOnAction,
    checked, radio, subtext, color, children }) {
    const Icon = leadingAccessory?.icon || icon;
    const nested = React.Children.toArray(children).length > 0;
    const activate = event => {
        if (disabled) return;
        try { action?.(event); }
        finally { if (!dontCloseOnAction) document.popup?.requestClose?.(); }
    };
    return <div id={id} role="menuitem" className="bp-menu-item"
        data-bp-activate={nested && typeof action === "function" ? "true" : undefined}
        style={{ color: disabled ? "var(--interactive-muted,#85858e)" : color === "danger" ? "var(--text-danger,#ff838b)" : undefined }}
        aria-disabled={disabled || undefined} onClick={disabled ? undefined : activate}>
        {Icon && (React.isValidElement(Icon) ? Icon : <Icon style={{ height: "18px", width: "18px" }} />)}
        <div><div>{label}</div>{subtext && <div className="bp-menu-hint">{subtext}</div>}</div>
        {typeof checked === "boolean" && <span style={{width:"16px"}}>{radio ? checked ? "●" : "○" : checked ? "✓" : ""}</span>}
        {nested && <span style={{ width: "14px" }}>›</span>}
        {nested && <div role="menu" className="bp-menu">{children}</div>}
    </div>;
}

// React owns the state for toggles described by a JSON menu. Direct component
// users supply a controlled value and retain ownership of it.
export function MenuCheckboxItem({ checked = false, action, toggleOnAction, ...props }) {
    const [value, setValue] = React.useState(checked);
    React.useLayoutEffect(() => setValue(checked), [checked]);
    return <MenuItem {...props} checked={toggleOnAction ? value : checked} action={event => {
        action?.(event);
        if (toggleOnAction && !event.defaultPrevented) setValue(old => !old);
    }} />;
}

export function MenuRadioItem({ checked = false, ...props }) {
    return <MenuItem {...props} checked={checked} radio />;
}

export function MenuControlItem({ id, label, control, disabled }) {
    const ref = React.useRef(null);
    return <div id={id} className="bp-menu-control">
        <div>{label}</div>
        {control({ disabled }, ref)}
    </div>;
}

export const MenuSeparator = () => <div className="bp-menu-separator" />;
export const MenuGroup = ({ label, children }) => <div role="group">
    {label && <div className="bp-menu-hint">{label}</div>}{children}
</div>;

// There is no Discord message object for a local selection.
export function selectedText(event) {
    const selection = document.getSelection();
    if (!selection || selection.isCollapsed || selection.anchorNode !== event.target) return;
    const text = String(selection);
    return text.trim() ? text : undefined;
}

export function textActions(text, copy, reference = false) {
    if (reference === "image-context") return [<MenuItem key="copy" id="copy-native-link" label="Copy image link"
        action={() => copy(text.trim().replace(/^<|>$/g, ""), "Copied")} />];
    if (reference) return [<MenuItem key="copy" id="copy-reference" label="Copy reference"
        action={() => copy(text, "Copied")} />];
    return [
        <MenuItem key="search" id="search-google" label="Search with Google"
            action={() => open("https://www.google.com/search?q=" + encodeURIComponent(text.trim()), "_blank")} />,
        <MenuItem key="copy" id="copy-text" label="Copy" action={() => copy(text, "Copied")} />
    ];
}

// The popup has a separate React root. Never flush or unmount a root from
// inside another render or the plugin's event handler.
export function installMenus(host) {
    let pending, closing = false;
    function close() {
        const root = document.popup;
        if (!root || closing) return;
        if (!root.dispose) return root.close();
        closing = true;
        delete document.popup;
        try { root.dispose(); }
        finally { closing = false; }
    }
    host.openContextMenu = (event, render, config = {}) => {
        event?.preventDefault?.();
        // Context clicks already have a native screen point. Menus opened
        // by a button (including a keyboard click) need its layout anchor.
        const trigger = !config.owner && event?.type === "click" ? event.currentTarget ?? event.target : null;
        pending = { render, config, trigger };
    };
    host.cancelOwnedMenu = owner => {
        if (pending?.config?.owner === owner) pending = undefined;
        if (owner && document.popup?.owner === owner && !pending && !closing) pending = null;
    };
    host.closeContextMenu = () => {
        if (!closing && !pending) pending = null;
    };
    host.openImageModal = source => {
        const url = source?.url ?? source;
        if (url !== "betterphoenix:media/cover")
            throw Error("Only local media artwork is available");
        pending = { render: () => <div className="bp-menu" onClick={host.closeContextMenu}>
            <img src={url} style={{ height: "224px", width: "224px" }} />
        </div>, config: {} };
    };
    host.flushMenu = () => {
        if (pending === undefined) return;
        const request = pending;
        pending = undefined;
        close();
        if (!request) return;
        const { render, config, trigger } = request;
        const root = document.createElement("div");
        let unmount;
        try {
            const element = typeof render === "function" ? render({ onClose: host.closeContextMenu }) : render;
            unmount = mount(element, root);
        } catch (error) {
            config.onClose?.();
            throw error;
        }
        root.dispose = () => {
            const onClose = root.childNodes[0]?.childNodes[0]?.props?.onClose;
            try { (onClose ?? config.onRequestClose)?.(); }
            finally {
                try { unmount(); }
                finally { config.onClose?.(); }
            }
        };
        if (trigger?.isConnected) {
            const rect = trigger.getBoundingClientRect?.();
            if (rect && rect.width > 0 && rect.height > 0)
                root.bpAnchor = [rect.left, rect.bottom, 0];
        }
        if (config.owner) {
            root.owner = config.owner;
            const rect = config.target?.getBoundingClientRect?.();
            if (rect && config.position === "bottom")
                root.bpAnchor = [config.align === "right" ? rect.right : rect.left, rect.bottom,
                    config.align === "right" ? 1 : 0];
        }
        root.close = close;
        root.requestClose = host.closeContextMenu;
        document.popup = root;
    };
    host.clearMenus = () => { pending = undefined; close(); };
}
