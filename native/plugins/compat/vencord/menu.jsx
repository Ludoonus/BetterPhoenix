// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { addContextMenuPatch, navPatches, globalPatches, _usePatchContextMenu } from "./api-ContextMenu";
import { MenuItem, MenuGroup, MenuSeparator, selectedText, textActions } from "./menu-root";
export { installMenus } from "./menu-root";

const host = () => globalThis.VencordHost;

function Menu(props) {
    const { navId, onClose, children } = (navPatches.has(props.navId) || globalPatches.size)
        ? _usePatchContextMenu(props) : props;
    return <div id={navId} role="menu" aria-label={props["aria-label"]} onClose={onClose}
        className="bp-menu">{children}</div>;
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

export const components = {
    Menu, MenuItem, MenuControlItem, MenuSliderControl, MenuSeparator, MenuGroup,
    MenuCheckboxItem: MenuItem, MenuRadioItem: MenuItem
};

function selectionMenu(event) {
    const text = selectedText(event);
    if (!text) return;
    const props = { target:event.target };
    host().openContextMenu(event, () => <Menu navId="message" contextMenuAPIArguments={[props]}>
        <MenuGroup>{textActions(text, host().copyWithToast)}</MenuGroup>
    </Menu>);
}

// An explicit provider owns its menus. A worker with local commands can
// also offer text actions on its own field without reading the client.
// Dynamic patches can also target the plugin's own Menu components.
export function registerMenus(declarations, disposers) {
    for (const [navId, callback] of Object.entries(declarations ?? {})) {
        const provider = globalThis.BetterPhoenixMenus;
        const api = host();
        if (!provider && navId === "message" && api.readsSelection && !api.usesMessageStore &&
            !globalThis.BetterPhoenixComposer && typeof globalThis.BetterPhoenixCommands?.registerDraft === "function") {
            addContextMenuPatch(navId, callback);
            api.selectionMenu = selectionMenu;
            disposers.push(() => { delete api.selectionMenu; });
            continue;
        }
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
