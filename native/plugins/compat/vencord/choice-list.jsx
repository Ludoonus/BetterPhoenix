// SPDX-License-Identifier: Apache-2.0
import React, { useState } from "react";

// Keep option values in the plugin realm. Only visible labels and control
// geometry reach the native renderer. Preserve non-string values and keys.
export function ChoiceList({ options = [], selected, multiple = false, radio, disabled, select, label, placeholder,
    serialize, className = "", optionClass, selectedClass, noteClass, style, renderOptionLabel,
    renderOptionValue, closeOnSelect = true, searchable = false, maxVisibleItems, filterOption,
    triggerRef, "data-mana-component": component }) {
    const [expanded, setExpanded] = useState(false);
    const [filter, setFilter] = useState("");
    const [start, setStart] = useState(0);
    const listing = radio || expanded;
    const choices = multiple ? selected : selected ? [selected] : [];
    const matchesSelection = option => choices.includes(option);
    const display = choices.length ? (renderOptionValue ? renderOptionValue(choices) :
        multiple ? choices.map(o => o.label ?? o.name ?? String(o.value)).join(", ") :
        selected.label ?? selected.name ?? placeholder) : placeholder;
    const search = searchable && listing;
    const limit = search ? Math.max(1, Math.min(20, Number(maxVisibleItems) | 0 || 5)) : options.length;
    const needle = search && filter.trim().toLowerCase();
    const matches = needle ? options.filter(option => {
        if (filterOption) return filterOption(option, filter);
        return [option.name, option.label, option.value].some(text =>
            (typeof text === "string" || typeof text === "number") && String(text).toLowerCase().includes(needle));
    }) : options;
    const offset = search && matches.length ? Math.min(start, Math.floor((matches.length - 1) / limit) * limit) : 0;
    const visible = search ? matches.slice(offset, offset + limit) : matches;
    function toggle(open) {
        setExpanded(open);
        if (!open && searchable) { setFilter(""); setStart(0); }
    }
    return <div className={className} style={style}>
        {!radio && <button className={optionClass} aria-label={label} disabled={disabled}
            ref={triggerRef} data-mana-component={component} aria-haspopup="listbox"
            aria-expanded={expanded} onClick={() => toggle(!expanded)}>
            {display ?? "Choose an option"}{"  ▾"}
        </button>}
        {search && <input type="text" className={optionClass} aria-label="Search options"
            placeholder="Search options" disabled={disabled} maxLength={256} value={filter}
            onChange={event => { setFilter(event.currentTarget.value); setStart(0); }} />}
        {search && !visible.length && <div className={noteClass} role="status">No matches</div>}
        {listing && visible.map((option, i) => <button
            key={serialize ? serialize(option.value) : offset + i}
            className={optionClass + (matchesSelection(option) ? " " + selectedClass : "")}
            aria-label={option.name ?? option.label} role={radio ? "radio" : "option"}
            aria-checked={radio ? matchesSelection(option) : undefined} aria-selected={matchesSelection(option)}
            disabled={disabled || option.disabled}
            onClick={() => { if (closeOnSelect) toggle(false); select(option.value); }}>
            <div>{renderOptionLabel ? renderOptionLabel(option) : option.name ?? option.label}</div>
            {option.description && <div className={noteClass}>{option.description}</div>}
        </button>)}
        {search && matches.length > limit && <div className="bp-field-pages">
            <button className={optionClass} aria-label="Previous page" disabled={disabled || !offset}
                onClick={() => setStart(offset - limit)}>Previous</button>
            <div role="status">{offset + 1}–{offset + visible.length} of {matches.length}</div>
            <button className={optionClass} aria-label="Next page" disabled={disabled || offset + limit >= matches.length}
                onClick={() => setStart(offset + limit)}>Next</button>
        </div>}
    </div>;
}
