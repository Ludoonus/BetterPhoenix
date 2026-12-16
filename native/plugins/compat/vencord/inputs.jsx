// SPDX-License-Identifier: Apache-2.0
import React, { forwardRef, useLayoutEffect } from "react";
import { ChoiceList } from "./choice-list";

const css = [
    ".bp-tabs{display:flex;align-items:center;gap:10px}",
    ".bp-tab{font-size:14px;line-height:20px;font-weight:500;color:var(--text-subtle);padding:7px 4px;",
    "border-bottom:2px solid transparent}",
    ".bp-tab:hover{color:var(--text-strong);border-bottom-color:var(--interactive-icon-hover)}",
    ".bp-tab-selected,.bp-tab-selected:hover{color:var(--text-strong);border-bottom-color:var(--brand-500)}",
    ".bp-tabs-side{flex-direction:column;align-items:stretch;gap:2px}",
    ".bp-tabs-side .bp-tab{border-bottom:none;border-radius:4px;padding:6px 10px}",
    ".bp-tabs-side .bp-tab:hover{background:var(--background-mod-subtle,var(--background-mod-strong))}",
    ".bp-tabs-side .bp-tab-selected{background:var(--background-mod-strong)}",
    ".bp-tab:disabled{opacity:0.5}",
    ".bp-field{display:flex;flex-direction:column;gap:4px}",
    ".bp-field-entry{background:var(--input-background-default);color:var(--text-default);padding:8px 12px;",
    "border-radius:6px;min-height:36px;line-height:20px}",
    ".bp-field-pages{display:flex;align-items:center;gap:8px}",
    ".bp-field-entry:hover{background:var(--input-background-hover,color-mix(in srgb,var(--input-background-default) 90%,var(--text-default)))}",
    ".bp-field-entry:disabled{opacity:0.5}",
    ".bp-field-selected,.bp-field-selected:hover{background:var(--brand-500);color:#fff}",
    ".bp-field-note{font-size:12px;color:var(--text-subtle)}",
    ".bp-field-multiline{min-height:84px;max-height:200px}"
].join("");

function useFieldStyle() {
    useLayoutEffect(() => {
        if (globalThis.VencordHost) {
            globalThis.VencordHost.enableStyle(css);
            return;
        }
        const sheet = document.createElement("style");
        sheet.textContent = css;
        document.head.insertBefore(sheet, document.head.firstChild);
        return () => sheet.remove();
    }, []);
}

function TextEntry({ multiline, ref, innerRef, value, defaultValue, onChange, onClear, clearable,
    maxLength, placeholder, className = "", disabled, editable = true, readOnly, type = "text", ...props }) {
    useFieldStyle();
    const [draft, setDraft] = React.useState(() => defaultValue ?? "");
    const current = value === undefined ? draft : value;
    const locked = disabled || readOnly || !editable;
    const Tag = multiline ? "textarea" : "input";
    function change(next) {
        if (locked) return;
        if (value === undefined) setDraft(next);
        onChange?.(next);
    }
    const field = <Tag aria-label={placeholder} {...props} type={multiline ? undefined : type} ref={ref ?? innerRef}
        value={current} disabled={disabled} readOnly={readOnly || !editable} placeholder={placeholder}
        maxLength={maxLength} className={"bp-field-entry " + (multiline ? "bp-field-multiline " : "") + className}
        onChange={event => change(event.currentTarget.value)} />;
    if (!clearable) return field;
    return <div className="bp-field">
        {field}
        {!!current && <button className="bp-field-entry" aria-label={"Clear " + (props["aria-label"] ?? placeholder ?? "text")}
            disabled={locked} onClick={() => { change(""); onClear?.(); }}>Clear</button>}
    </div>;
}

export function TextInput(props) {
    return <TextEntry {...props} data-mana-component="text-input" />;
}
export function TextArea(props) {
    return <TextEntry {...props} multiline data-mana-component="text-area" />;
}

// A real checkbox keeps the native label, keyboard and accessibility
// actions on the same input. Vencord listeners receive (event, nextValue).
export const Checkbox = forwardRef(function Checkbox({
    value = false, disabled, readOnly, size = 20, onChange, children, className = "", style,
    "aria-label": label, ...props
}, ref) {
    const dim = Math.max(12, Math.min(Number(size) || 20, 48)) + "px";
    return <label className={"bp-checkbox " + className} style={{
        display: "flex", alignItems: "center", gap: "6px", opacity: disabled ? 0.5 : 1, ...style
    }}>
        <span style={{ position: "relative", width: dim, height: dim }}>
            <input {...props} type="checkbox" ref={ref} aria-label={label}
                disabled={disabled} readOnly={readOnly} checked={!!value}
                onChange={e => onChange?.(e, !!e.currentTarget.checked)}
                style={{ width: dim, height: dim, borderRadius: "5px",
                    backgroundColor: value ? "var(--brand-500)" : "var(--background-modifier-accent, #4e5058)" }} />
            {value && <span aria-hidden="true" style={{ position: "absolute", top: 0, left: 0,
                width: dim, height: dim, textAlign: "center", pointerEvents: "none", color: "#fff" }}>✓</span>}
        </span>
        {children}
    </label>;
});

// Older consumers pass isSelected/select. Controlled inputs supply the
// selection and a callback. Keep option values intact in both interfaces.
export function Select({ options = [], isSelected, isDisabled, disabled, select, placeholder, className = "",
    value, defaultValue, onChange, onSelectionChange, selectionMode, multiple, clearable, onClear, ref, innerRef,
    searchable, maxVisibleItems, filterOption, serialize, renderOptionLabel, renderOptionValue, closeOnSelect, style, "aria-label": label }) {
    useFieldStyle();
    const [draft, setDraft] = React.useState(defaultValue);
    const current = value === undefined ? draft : value;
    const locked = !!(disabled || isDisabled);
    const many = selectionMode === "multiple" || multiple === true;
    const predicate = isSelected ?? (many ? key => current instanceof Set ? current.has(key) :
        Array.isArray(current) && current.some(item => Object.is(item, key)) : key => Object.is(key, current));
    const list = many || (isSelected && closeOnSelect === false);
    const matches = list ? options.filter(o => predicate(o.value)) : options.find(o => predicate(o.value));
    const first = list ? matches[0] : matches;
    const name = label ?? placeholder ?? first?.label;
    const trigger = React.useRef(null);
    const notify = select ?? onSelectionChange ?? onChange;
    function update(next) {
        if (locked) return;
        if (value === undefined && !isSelected) setDraft(next);
        notify?.(next);
    }
    function choose(item) {
        if (!many || select) return update(item);
        const next = current instanceof Set ? new Set(current) : new Set(Array.isArray(current) ? current : []);
        if (next.has(item)) next.delete(item);
        else next.add(item);
        update(current instanceof Set ? next : Array.from(next));
    }
    function clear() {
        if (locked) return;
        update(many ? current instanceof Set ? new Set() : [] : null);
        onClear?.();
    }
    React.useImperativeHandle(ref ?? innerRef, () => ({
        clear, focus: () => trigger.current?.focus(), blur: () => trigger.current?.blur()
    }));
    const selection = <ChoiceList {...{ searchable, maxVisibleItems, filterOption, options, placeholder, serialize,
        renderOptionLabel, renderOptionValue, style }} data-mana-component="select"
        triggerRef={trigger} selected={matches} multiple={!!list} select={choose}
        closeOnSelect={closeOnSelect ?? !many} label={name}
        disabled={locked} className={"bp-field " + className} optionClass="bp-field-entry"
        selectedClass="bp-field-selected" noteClass="bp-field-note" />;
    if (!clearable) return selection;
    return <div className="bp-field">
        {selection}
        {first && <button className="bp-field-entry" aria-label={"Clear " + (name ?? "selection")}
            disabled={locked} onClick={clear}>Clear</button>}
    </div>;
}

export function SearchableSelect(props) {
    return <Select {...props} searchable />;
}

// Keep ids in their original type. Store-backed views can use numbers (including 0)
// and decide whether a selection should actually switch panes.
const Tabs = React.createContext(null);

export const TabBar = forwardRef(function TabBar({
    type = "top", look = "brand", selectedItem, onItemSelect, className = "", children, ...props
}, ref) {
    useFieldStyle();
    const vertical = type === "side";
    const [local, setLocal] = React.useState();
    const value = {
        selected: selectedItem === undefined ? local : selectedItem,
        select(id) {
            if (selectedItem === undefined) setLocal(id);
            onItemSelect?.(id);
        }
    };
    return <Tabs.Provider value={value}>
        <div {...props} ref={ref} role="tablist" aria-orientation={vertical ? "vertical" : "horizontal"}
            className={`bp-tabs bp-tabs-${type} bp-tabs-${look} ${className}`}>{children}</div>
    </Tabs.Provider>;
});

TabBar.Item = forwardRef(function TabBarItem({
    id, className = "", disabled, onClick, children, ...props
}, ref) {
    const tabs = React.useContext(Tabs);
    const selected = tabs?.selected === id;
    const inactive = disabled || String(props["aria-disabled"]) === "true";
    return <button {...props} ref={ref} role="tab" aria-selected={selected} disabled={!!inactive}
        tabIndex={selected ? 0 : -1} className={"bp-tab" + (selected ? " bp-tab-selected " : " ") + className}
        onClick={event => {
            if (inactive) return;
            onClick?.(event);
            if (!event.defaultPrevented) tabs?.select(id);
        }}>{children}</button>;
});
