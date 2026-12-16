// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { draftMenuPlan, referenceMenus, referenceIn, referenceProps } from "./selection-context";
import { addContextMenuPatch, navPatches, globalPatches, _usePatchContextMenu } from "./api-ContextMenu";
import { MenuCheckboxItem, MenuRadioItem, MenuControlItem, MenuItem, MenuGroup, MenuSeparator, selectedText, textActions } from "./menu-root";
export { installMenus } from "./menu-root";

const host = () => globalThis.VencordHost;

function Menu(props) {
    const { navId, onClose, children } = (navPatches.has(props.navId) || globalPatches.size)
        ? _usePatchContextMenu(props, props.draftAlias) : props;
    return <div id={navId} role="menu" aria-label={props["aria-label"]} onClose={onClose}
        className="bp-menu">{children}</div>;
}

const MenuSliderControl = React.forwardRef(({ value, minValue = 0, maxValue = 100,
    onChange, disabled }, ref) => {
    const [draft, setDraft] = React.useState(value);
    // Commit a host value before the next pointer event. A delayed effect
    // can otherwise overwrite a drag in progress with the previous value.
    React.useLayoutEffect(() => setDraft(value), [value]);
    return <input ref={ref} type="range" min={minValue} max={maxValue} value={draft}
        disabled={disabled}
        onPointerCancel={() => setDraft(value)}
        onChange={event => {
            const next = event.currentTarget.valueAsNumber;
            // A captured drag previews the position. Commit once on release
            // or a keyboard step, including release at the last preview.
            if (next !== draft) setDraft(next);
            if (event.type !== "input" && next !== value) onChange?.(next);
        }} />;
});

// The popup owns keyboard focus. Only visible menu search boxes receive
// text from that window. The component remains controlled by its plugin.
const MenuSearchControl = React.forwardRef(function MenuSearchControl({
    query = "", placeholder = "Search", disabled, onChange, ...props
}, ref) {
    const text = String(query);
    const keyDown = event => {
        if (disabled || !onChange) return;
        const key = event.key;
        const next = key === "Backspace" ? Array.from(text).slice(0, -1).join("") :
            key === "Clear" ? "" : Array.from(key).length === 1 ? text + key : text;
        if (next !== text && next.length <= 256) onChange(next);
    };
    return <div ref={ref} role="searchbox" className="bp-menu-search" aria-label={props["aria-label"] ?? placeholder}
        aria-disabled={disabled || undefined} aria-valuetext={text}
        tabIndex={0} onClick={disabled ? undefined : () => {}} onKeyDown={keyDown}
        style={{borderRadius:5,height:30,padding:"6px 8px",backgroundColor:"var(--background-base-lower)",
            color:text ? "var(--text-default)" : "var(--text-muted)"}}>
        {text || placeholder}
    </div>;
});

export const components = {
    Menu, MenuItem, MenuControlItem, MenuSliderControl, MenuSearchControl, MenuSeparator, MenuGroup,
    MenuCheckboxItem, MenuRadioItem
};

function selectionMenu(event, channel, ids, reviewed) {
    const text = reviewed ?? selectedText(event);
    if (!text) return;
    const ref = referenceIn(text);
    const typed = ref && ids.includes(ref.navId);
    const [navId, draftAlias] = typed ? [ref.navId] :
        ids.filter(id => !referenceMenus.includes(id));
    if (!navId && reviewed !== undefined) return;
    const props = typed ? referenceProps(ref, event.target) : { target:event.target, channel };
    host().openContextMenu(event, () => <Menu navId={navId ?? "textarea-context"} draftAlias={draftAlias} contextMenuAPIArguments={[props]}>
        <MenuGroup>{textActions(text, host().copyWithToast, typed && ref.navId)}</MenuGroup>
    </Menu>);
}

// An explicit provider owns its menus. A worker with local commands can
// also offer text actions on its own field without reading the client.
// Dynamic patches can also target the plugin's own Menu components.
export function availableDraftMenus(declarations, referencesOnly) {
    if (globalThis.BetterPhoenixMenus || globalThis.BetterPhoenixComposer ||
        typeof globalThis.BetterPhoenixCommands?.registerDraft !== "function") return;
    return draftMenuPlan(declarations, host(), referencesOnly);
}

export function registerMenus(declarations, disposers) {
    const drafts = [];
    for (const [navId, callback] of Object.entries(declarations ?? {})) {
        const provider = globalThis.BetterPhoenixMenus;
        const api = host();
        const draftMenu = referenceMenus.includes(navId) || navId === "textarea-context" ||
            (navId === "message" && api.readsSelection);
        if (!provider && draftMenu && !api.usesMessageStore &&
            !globalThis.BetterPhoenixComposer && typeof globalThis.BetterPhoenixCommands?.registerDraft === "function") {
            addContextMenuPatch(navId, callback);
            drafts.push(navId);
            if (drafts.length > 1) continue;
            api.selectionMenu = (event, channel, reviewed) => selectionMenu(event, channel, drafts, reviewed);
            api.referenceMenu = id => drafts.includes(id);
            api.hasTextActions = () => drafts.includes("textarea-context") || drafts.includes("message");
            disposers.push(() => { delete api.selectionMenu; delete api.referenceMenu; delete api.hasTextActions; });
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
