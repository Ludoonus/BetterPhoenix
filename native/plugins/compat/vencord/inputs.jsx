// SPDX-License-Identifier: Apache-2.0
import React, { forwardRef, useLayoutEffect } from "react";
import { ChoiceList } from "./choice-list";

const css = [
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
    useLayoutEffect(() => { globalThis.VencordHost.enableStyle(css); }, []);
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
