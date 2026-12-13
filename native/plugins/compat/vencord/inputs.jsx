// SPDX-License-Identifier: Apache-2.0
import React, { forwardRef, useLayoutEffect } from "react";
import { ChoiceList } from "./choice-list";

const css = [
    ".bp-field{display:flex;flex-direction:column;gap:4px}",
    ".bp-field-entry{background:#18181d;color:var(--text-default);padding:8px 12px;",
    "border-radius:6px;min-height:36px;line-height:20px}",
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

export function Select({ options = [], isSelected, isDisabled, select, placeholder, className = "",
    serialize, renderOptionLabel, renderOptionValue, closeOnSelect, style, "aria-label": label }) {
    useFieldStyle();
    const selected = isSelected ? options.find(o => isSelected(o.value)) : undefined;
    return <ChoiceList {...{ options, selected, select, placeholder, serialize, renderOptionLabel,
        renderOptionValue, closeOnSelect, style }} label={label ?? placeholder ?? selected?.label}
        disabled={isDisabled} className={"bp-field " + className} optionClass="bp-field-entry"
        selectedClass="bp-field-selected" noteClass="bp-field-note" />;
}
