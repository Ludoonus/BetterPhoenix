// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { installMenus, MenuGroup, MenuItem, MenuSeparator, selectedText, textActions } from "./menu-root";
import { createLocalDraft } from "./local-draft";

function Menu({ navId, children, onClose }) {
    return <div id={navId} role="menu" onClose={onClose} className="bp-menu">{children}</div>;
}

function buildItem(item) {
    if (!item || React.isValidElement(item)) return item;
    const { id, type, label, items, children } = item;
    if (type === "separator") return <MenuSeparator key={id} />;
    if (type === "group") return <MenuGroup key={id} label={label}>{(items ?? []).map(buildItem)}</MenuGroup>;
    if (!["text", "toggle", "radio", "default", "submenu", undefined].includes(type))
        throw Error("Unsupported menu item: " + type);
    const nested = type === "submenu" ? (items ?? children ?? []).map(buildItem) : undefined;
    return <MenuItem key={id} {...item} checked={item.checked || item.active}>{nested}</MenuItem>;
}

function pattern(id) {
    if (id instanceof RegExp) return new RegExp(id.source, id.flags);
    if (typeof id !== "string" || !id) throw TypeError("Expected a menu ID or pattern");
    const quote = part => part.replace(/[.*+?^$}{()|[\]\\]/g, "\\$&");
    return new RegExp("^" + id.split("*").map(quote).join(".*") + "$");
}

export function createMenus() {
    const host = { copyWithToast(text, message) {
        if (globalThis.BetterPhoenixUI.copy(text)) globalThis.BdApi.UI.showToast(message);
    } };
    installMenus(host);
    const actions = { default: textActions };
    const listeners = new Map();
    let committing = false, patched = false, draft;
    function update() {
        if (patched || listeners.size) {
            if (!draft) {
                if (globalThis.BetterPhoenixComposer || !globalThis.BetterPhoenixCommands?.registerDraft)
                    throw Error("Local text actions require a connected command window.");
                draft = createLocalDraft(host, {});
            }
        } else if (draft) {
            const former = draft;
            draft = undefined;
            try { host.clearMenus(); }
            finally { former.dispose(); }
        }
    }
    function subscribe(id, callback, remove) {
        if (typeof callback !== "function") throw TypeError("Expected a menu callback");
        const matcher = pattern(id);
        const key = String(matcher);
        if (!matcher.test("message")) {
            if (remove) return;
            throw Error("Phoenix menu unavailable: " + id + ". Only local text actions are connected.");
        }
        if (remove) {
            const group = listeners.get(key);
            if (!group?.delete(callback)) return;
            if (!group.size) listeners.delete(key);
            update();
            return;
        }
        const group = listeners.get(key) ?? new Set();
        group.add(callback);
        listeners.set(key, group);
        try { update(); }
        catch (error) { subscribe(id, callback, true); throw error; }
        return () => subscribe(id, callback, true);
    }
    host.selectionMenu = event => {
        const text = selectedText(event);
        if (!text) return;
        const props = { target:event.target };
        const owned = new Set();
        function release() {
            for (const target of owned) bridge.retire?.(target);
            owned.clear();
        }
        host.openContextMenu(event, ({ onClose }) => {
            const items = actions.default(text, host.copyWithToast);
            if (Array.isArray(items)) for (const child of items) {
                if (child?.props) owned.add(child.props);
            }
            const groups = [<MenuGroup key="text">{items}</MenuGroup>];
            const menu = <Menu navId="message" onClose={onClose}>{groups}</Menu>;
            for (const set of [...listeners.values()]) for (const callback of [...set]) {
                try { callback(menu, props, undefined); }
                catch (error) { console.error("ContextMenu", String(error)); }
            }
            return menu;
        }, { onClose:release });
    };
    const bridge = {
        module: ["text-actions", actions, textActions],
        api: {
            buildItem,
            buildMenu: items => props => <Menu {...props}>{items.map(buildItem)}</Menu>,
            open(event, render, options) {
                host.openContextMenu(event, render, options);
                if (!committing) host.flushMenu();
            },
            close() {
                host.closeContextMenu();
                if (!committing) host.flushMenu();
            },
            patch: (id, callback) => subscribe(id, callback, false),
            unpatch: (id, callback) => subscribe(id, callback, true)
        },
        change(target, key, active) {
            if (target !== actions || key !== "default" || patched === active) return;
            patched = active;
            update();
        },
        commit(action) {
            const nested = committing;
            committing = true;
            try { action(); }
            finally {
                committing = nested;
                if (!nested) host.flushMenu();
            }
        },
        dispose() {
            patched = false;
            listeners.clear();
            try { update(); }
            finally { host.clearMenus(); }
        }
    };
    return bridge;
}
