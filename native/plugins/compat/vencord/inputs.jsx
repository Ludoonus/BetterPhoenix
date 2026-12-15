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
    ".bp-tabs-side .bp-tab:hover,.bp-tabs-side .bp-tab-selected{background:var(--background-mod-strong)}",
    ".bp-tab:disabled{opacity:0.5}",
    ".bp-field{display:flex;flex-direction:column;gap:4px}",
    ".bp-field-entry{background:#18181d;color:var(--text-default);padding:8px 12px;",
    "border-radius:6px;min-height:36px;line-height:20px}",
    ".bp-field-pages{display:flex;align-items:center;gap:8px}",
    ".bp-field-entry:hover{background:#303036}",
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

function textEntry(multiline) {
    const Tag = multiline ? "textarea" : "input";
    return forwardRef(({ onChange, placeholder, className = "", disabled, editable = true, readOnly, type = "text", ...props }, ref) => {
        useFieldStyle();
        return <Tag aria-label={placeholder} {...props} type={multiline ? undefined : type} ref={ref}
            disabled={disabled} readOnly={readOnly || !editable} placeholder={placeholder}
            className={"bp-field-entry " + (multiline ? "bp-field-multiline " : "") + className}
            onChange={event => onChange?.(event.currentTarget.value)} />;
    });
}

export const TextInput = textEntry(false);
export const TextArea = textEntry(true);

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

export function Select({ options = [], isSelected, isDisabled, select, placeholder, className = "",
    searchable, maxVisibleItems, filterOption, serialize, renderOptionLabel, renderOptionValue, closeOnSelect, style, "aria-label": label }) {
    useFieldStyle();
    const selected = isSelected ? options.find(o => isSelected(o.value)) : undefined;
    return <ChoiceList {...{ searchable, maxVisibleItems, filterOption, options, selected, select, placeholder, serialize, renderOptionLabel,
        renderOptionValue, closeOnSelect, style }} label={label ?? placeholder ?? selected?.label}
        disabled={isDisabled} className={"bp-field " + className} optionClass="bp-field-entry"
        selectedClass="bp-field-selected" noteClass="bp-field-note" />;
}

export function SearchableSelect({ value, onChange, isDisabled, disabled, ...props }) {
    return <Select {...props} searchable isSelected={item => Object.is(item, value)}
        isDisabled={isDisabled || disabled} select={item => onChange?.(item)} />;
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
