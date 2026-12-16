// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { referenceMenus, referenceIn, referenceProps } from "./selection-context";
import { installMenus, MenuCheckboxItem, MenuRadioItem, MenuControlItem, MenuGroup, MenuItem, MenuSeparator, selectedText, textActions } from "./menu-root";
import { createLocalDraft } from "./local-draft";
import { copyTree } from "./api-ContextMenu";

function Surface({ navId, children, onClose }) {
    return <div id={navId} role="menu" onClose={onClose} className="bp-menu">{children}</div>;
}

function buildMenuChildren(items) {
    if (!Array.isArray(items)) return React.Children.toArray(items);
    return items.flatMap(item => Array.isArray(item) ? buildMenuChildren(item) : buildItem(item)).filter(Boolean);
}

function buildItem(item) {
    if (!item || React.isValidElement(item)) return item;
    const { type, label, items, render, children, active, onClick, danger, ...options } = item;
    if (type === "separator") return <MenuSeparator key={item.id} />;
    if (type === "group") {
        const entries = buildMenuChildren(items ?? children);
        return entries.length ? <MenuGroup key={item.id} label={label}>{entries}</MenuGroup> : null;
    }
    const id = item.id ?? (typeof label === "string" ? label.replace(/^[^a-z]+|[^\w-]+/gi, "-") : undefined);
    if (type === "control") return <MenuControlItem key={id} {...options} id={id} label={label} />;
    const Component = type === "toggle" ? MenuCheckboxItem : type === "radio" ? MenuRadioItem : MenuItem;
    if (!["text", "item", "button", "toggle", "radio", "default", "submenu", undefined].includes(type))
        throw Error("Unsupported menu item: " + type);
    const nested = type === "submenu" ? buildMenuChildren(children ?? render ?? items) : children;
    return <Component key={id} {...options} id={id} label={label}
        color={danger ? "danger" : options.color} action={options.action ?? onClick}
        checked={options.checked ?? active} toggleOnAction={type === "toggle"} extended>{nested}</Component>;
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
    // These exports render only this worker's local draft. Matching a
    // component by its public name never supplies a Discord account or room.
    const fields = {
        ChannelTextAreaContainer({ children }) {
            return <div className="channelTextArea" style={{ width:"100%" }}>{children}</div>;
        },
        ChannelTextAreaEditor({ field, textValue, onChange }) {
            return React.cloneElement(field, {
                value:textValue, onChange:value => onChange(null, value)
            });
        },
        ChannelTextAreaButtons() {
            return <div className="buttons" style={{ display:"flex", alignItems:"center" }}>{[]}</div>;
        },
        refreshTextArea() { draft?.refresh(); },
        ownsTextArea(id) { return !!draft?.owns(id); }
    };
    const patchedFields = new Set();
    // Method removal is synchronous. The replacement React tree may not
    // commit until a later tick, so invalidate its hooks at deregistration.
    let fieldVersion = 0;
    function clearFields(row) {
        for (const owner of row.fields ?? []) {
            bridge.retire?.(owner.props);
            bridge.retire?.(owner);
        }
        row.fields = [];
        row.container = undefined;
    }
    function renderFields(row, field) {
        clearFields(row);
        const revision = row.revision;
        const owners = row.fields;
        const version = fieldVersion;
        const active = () => version === fieldVersion && row.fields === owners && draft?.owns(row.channel.id);
        const common = { type:"normal", channel:row.channel, disabled:false, textValue:row.text };
        const render = (name, props) => {
            const owner = { props, forceUpdate() { if (active()) fields.refreshTextArea(); } };
            row.fields.push(owner);
            return fields[name].call(owner, props);
        };
        // A hook can normalize the input by calling onChange during render.
        // Commit at most one such edit per user revision, after this frame.
        let rendering = true;
        const editor = render("ChannelTextAreaEditor", {
            ...common, field, focused:row.field === document.activeElement,
            richValue:toRichValue(row.text),
            onChange(_, value) {
                if (typeof value !== "string" || value.length > field.props.maxLength || !active()) return;
                if (!rendering) return field.props.onChange(value);
                if (value === row.text || row.adjusted === revision) return;
                Promise.resolve().then(() => {
                    if (active() && revision === row.revision && row.adjusted !== revision) {
                        row.adjusted = revision + 1;
                        field.props.onChange(value);
                    }
                });
            }
        });
        const children = [editor];
        if (patchedFields.has("ChannelTextAreaButtons"))
            children.push(render("ChannelTextAreaButtons", { ...common }));
        const container = row.container = {
            ...common, children, onSubmit:input => input
        };
        const content = render("ChannelTextAreaContainer", container);
        rendering = false;
        return content;
    }
    async function previewDraft(row, message) {
        const result = await row.container?.onSubmit({ value:message.content });
        if (result == null || result.cancel) return true;
        message.content = result.value;
        return false;
    }
    function toRichValue(value) {
        return typeof value === "string" ? value.split("\n").map(text => ({ type:"paragraph", children:[{ text }] })) : null;
    }
    fields.toRichValue = toRichValue;
    const actions = { default: textActions };
    const listeners = new Map();
    let committing = false, patched = false, draft;
    function matches(group, id) {
        group.matcher.lastIndex = 0;
        return group.matcher.test(id);
    }
    function update() {
        const groups = [...listeners.values()];
        if (patched || patchedFields.size || groups.some(group => group.local)) {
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
        bridge.pending?.(groups.filter(group => !group.local && !group.release && !group.seen).length);
    }
    // A menu is patched once per render. Snapshot all matching callbacks
    // first: subscribing or unpatching inside a callback affects the next open.
    function apply(menu, props, owner, ids) {
        const selected = [...listeners.values()].filter(group => ids.some(id => matches(group, id)));
        const callbacks = selected.flatMap(group => [...group.callbacks]);
        let activated = false;
        for (const group of selected) {
            if (!group.seen && !group.local && !group.release) activated = true;
            group.seen = true;
        }
        if (activated) update();
        for (const callback of callbacks) {
            try { callback(menu, props, owner); }
            catch (error) { console.error("ContextMenu", String(error)); }
        }
        return menu;
    }
    function Menu(props) {
        const { navId, contextMenuAPIArguments: args, children } = props;
        if (!navId || !listeners.size) return <Surface {...props} />;
        const tree = copyTree(Array.isArray(children) ? children : [children]);
        const menu = <Surface {...props}>{tree}</Surface>;
        return apply(menu, args?.[0] ?? props, args?.[1], [navId]);
    }
    function subscribe(id, callback, remove) {
        if (typeof callback !== "function") throw TypeError("Expected a menu callback");
        const matcher = pattern(id);
        const key = String(matcher);
        let group = listeners.get(key);
        if (remove) {
            if (!group?.callbacks.delete(callback) || group.callbacks.size) return;
            listeners.delete(key);
            try { group.release?.(); }
            finally { update(); }
            return;
        }
        if (!group) {
            if (listeners.size >= 128) throw RangeError("Too many menu subscriptions");
            group = { matcher, callbacks:new Set() };
            const provider = globalThis.BetterPhoenixMenus;
            if (typeof provider?.register === "function" && typeof id === "string" && !id.includes("*")) {
                const own = group;
                const release = provider.register(id, (event, props) => {
                    if (listeners.get(key) !== own) return;
                    host.openContextMenu(event, ({ onClose }) => <Menu onClose={onClose} {...props} navId={id} />);
                    if (!committing) host.flushMenu();
                });
                if (typeof release === "function") group.release = release;
            }
            // An unbound patch can still target an add-on's own menu by
            // navId. Until one is rendered it counts as a pending component.
            group.local = !group.release && !globalThis.BetterPhoenixComposer &&
                (matches(group, "message") || matches(group, "textarea-context") ||
                    referenceMenus.some(id => matches(group, id))) &&
                typeof globalThis.BetterPhoenixCommands?.registerDraft === "function";
            listeners.set(key, group);
        }
        group.callbacks.add(callback);
        try { update(); }
        catch (error) { subscribe(id, callback, true); throw error; }
        return () => {
            if (listeners.get(key) === group) subscribe(id, callback, true);
        };
    }
    host.hasTextActions = () => patched || host.referenceMenu("message") || host.referenceMenu("textarea-context");
    host.referenceMenu = id => [...listeners.values()].some(group => group.local && matches(group, id));
    host.selectionMenu = (event, channel, reviewed) => {
        const text = reviewed ?? selectedText(event);
        if (!text) return;
        const ref = referenceIn(text);
        const typed = ref && host.referenceMenu(ref.navId);
        if (!typed && reviewed !== undefined) return;
        const props = typed ? referenceProps(ref, event.target) : { target:event.target, channel };
        const owned = new Set();
        function release() {
            for (const target of owned) bridge.retire?.(target);
            owned.clear();
        }
        host.openContextMenu(event, ({ onClose }) => {
            const items = typed ? textActions(text, host.copyWithToast, ref.navId) : actions.default(text, host.copyWithToast);
            if (Array.isArray(items)) for (const child of items) {
                if (child?.props) owned.add(child.props);
            }
            const groups = [<MenuGroup key="text">{items}</MenuGroup>];
            // This is editable text, never a fabricated account message.
            const ids = typed ? [ref.navId] : ["message", "textarea-context"];
            const message = patched || [...listeners.values()].some(group => matches(group, "message"));
            const navId = typed ? ref.navId : message ? "message" : "textarea-context";
            const menu = <Surface navId={navId} onClose={onClose}>{groups}</Surface>;
            return apply(menu, props, undefined, ids);
        }, { onClose:release });
    };
    const bridge = {
        module: ["text-actions", actions, textActions],
        fields: ["draft-components", fields, fields.ChannelTextAreaContainer],
        components: { Menu, MenuItem, MenuControlItem, MenuCheckboxItem, MenuRadioItem, MenuGroup, MenuSeparator },
        getDraft: (id, type) => draft?.getDraft(id, type),
        api: {
            Menu, Item: MenuItem, Separator: MenuSeparator, Group: MenuGroup,
            RadioItem: MenuRadioItem, CheckboxItem: MenuCheckboxItem, ControlItem: MenuControlItem,
            buildItem, buildMenuChildren,
            buildMenu: items => props => <Menu {...props}>{buildMenuChildren(items)}</Menu>,
            open(event, Component, options) {
                // Opening a component must provide a React context for its hooks.
                const render = React.isValidElement(Component) ? Component : props => <Component {...props} />;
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
            if (target === fields && /^ChannelTextArea(?:Container|Editor|Buttons)$/.test(key)) {
                ++fieldVersion;
                if (active) patchedFields.add(key);
                else patchedFields.delete(key);
                host.renderFields = patchedFields.size ? renderFields : undefined;
                host.clearFields = clearFields;
                host.previewDraft = patchedFields.has("ChannelTextAreaContainer") ? previewDraft : undefined;
                update();
                draft?.refresh();
                return;
            }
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
            ++fieldVersion;
            patchedFields.clear();
            const groups = [...listeners.values()];
            listeners.clear();
            for (const group of groups) {
                try { group.release?.(); }
                catch (error) { console.error("ContextMenu", String(error)); }
            }
            try { update(); }
            finally { host.clearMenus(); }
        }
    };
    return bridge;
}
