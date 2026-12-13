// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { addContextMenuPatch, navPatches, globalPatches, _usePatchContextMenu } from "./api-ContextMenu";
import { mount } from "./renderer";

const host = () => globalThis.VencordHost;

function Menu(props) {
    const { navId, onClose, children } = (navPatches.has(props.navId) || globalPatches.size)
        ? _usePatchContextMenu(props) : props;
    return <div id={navId} role="menu" aria-label={props["aria-label"]} onClose={onClose}
        className="bp-menu">{children}</div>;
}

function MenuItem({ id, label, icon, leadingAccessory, disabled, action, dontCloseOnAction,
    checked, subtext, color, children }) {
    const Icon = leadingAccessory?.icon || icon;
    const nested = React.Children.toArray(children).length > 0;
    const activate = event => {
        if (disabled) return;
        try { action?.(event); }
        finally { if (!dontCloseOnAction) host().closeContextMenu(); }
    };
    return <div id={id} role="menuitem" className="bp-menu-item"
        style={{ color: disabled ? "#85858e" : color === "danger" ? "#ff838b" : undefined }}
        aria-disabled={disabled || undefined} onClick={disabled ? undefined : activate}>
        {Icon && <Icon style={{ height: "18px", width: "18px" }} />}
        <div><div>{label}</div>{subtext && <div className="bp-menu-hint">{subtext}</div>}</div>
        {checked && <span style={{width:"16px"}}>✓</span>}
        {nested && <span style={{ width: "14px" }}>›</span>}
        {nested && <div role="menu" className="bp-menu">{children}</div>}
    </div>;
}

function MenuControlItem({ id, label, control, disabled }) {
    const ref = React.useRef(null);
    return <div id={id} className="bp-menu-control">
        <div>{label}</div>
        {control({ disabled }, ref)}
    </div>;
}

const MenuSliderControl = React.forwardRef(({ value, minValue = 0, maxValue = 100,
    onChange, disabled }, ref) => {
    const [draft, setDraft] = React.useState(value);
    // Commit a host value before the next pointer event. A delayed effect
    // can otherwise overwrite a drag in progress with the previous value.
    React.useLayoutEffect(() => setDraft(value), [value]);
    return <input ref={ref} type="range" min={minValue} max={maxValue} value={draft}
        disabled={disabled} onChange={event => {
            const next = event.currentTarget.valueAsNumber;
            if (next === draft) return;
            setDraft(next);
            onChange?.(next);
        }} />;
});

const MenuSeparator = () => <div className="bp-menu-separator" />;
const MenuGroup = ({ label, children }) => <div role="group">
    {label && <div className="bp-menu-hint">{label}</div>}{children}
</div>;

export const components = {
    Menu, MenuItem, MenuControlItem, MenuSliderControl, MenuSeparator, MenuGroup,
    MenuCheckboxItem: MenuItem, MenuRadioItem: MenuItem
};

// Declared Discord menu patches require a provider for the named surface.
// Dynamic patches can also target the plugin's own Menu components.
export function registerMenus(declarations, disposers) {
    for (const [navId, callback] of Object.entries(declarations ?? {})) {
        const provider = globalThis.BetterPhoenixMenus;
        if (typeof provider?.register !== "function")
            throw Error("Phoenix menu unavailable: " + navId + ". This plugin needs a Discord menu connection.");
        addContextMenuPatch(navId, callback);
        let active = false;
        const release = provider.register(navId, (event, props) => {
            if (!active) return;
            host().openContextMenu(event, () => <Menu {...props} navId={navId} />);
            host().flushMenu();
        });
        if (typeof release !== "function") throw Error("Phoenix menu unavailable: " + navId);
        active = true;
        disposers.push(() => {
            active = false;
            release();
        });
    }
}

export function clearPatches() {
    navPatches.clear();
    globalPatches.clear();
}

// The popup has a separate React root. Never flush or unmount a root from
// inside another render or the plugin's event handler.
export function installMenus(host) {
    let pending, closing = false;
    function close() {
        const root = document.popup;
        if (!root || closing) return;
        closing = true;
        delete document.popup;
        try { root.dispose(); }
        finally { closing = false; }
    }
    host.openContextMenu = (event, render, config = {}) => {
        event?.preventDefault?.();
        pending = { render, config };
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
        const { render, config } = request;
        const root = document.createElement("div");
        const element = typeof render === "function" ? render({ onClose: host.closeContextMenu }) : render;
        const unmount = mount(element, root);
        root.dispose = () => {
            const onClose = root.childNodes[0]?.childNodes[0]?.props?.onClose;
            try { onClose?.(); }
            finally {
                try { unmount(); }
                finally { config.onClose?.(); }
            }
        };
        root.close = close;
        document.popup = root;
    };
    host.clearMenus = () => { pending = undefined; close(); };
}
