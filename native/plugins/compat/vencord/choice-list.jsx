// SPDX-License-Identifier: Apache-2.0
import React, { useState } from "react";

// Keep option values in the plugin realm. Only visible labels and control
// geometry reach the native renderer. Preserve non-string values and keys.
export function ChoiceList({ options = [], selected, radio, disabled, select, label, placeholder,
    serialize, className = "", optionClass, selectedClass, noteClass, style, renderOptionLabel,
    renderOptionValue, closeOnSelect = true }) {
    const [expanded, setExpanded] = useState(false);
    return <div className={className} style={style}>
        {!radio && <button className={optionClass} aria-label={label} disabled={disabled}
            aria-expanded={expanded} onClick={() => setExpanded(!expanded)}>
            {selected && renderOptionValue ? renderOptionValue([selected]) :
                selected?.label ?? placeholder ?? "Choose an option"}{"  ▾"}
        </button>}
        {(radio || expanded) && options.map((option, i) => <button
            key={serialize ? serialize(option.value) : i}
            className={optionClass + (selected === option ? " " + selectedClass : "")}
            aria-label={option.name ?? option.label} role={radio ? "radio" : "option"}
            aria-checked={radio ? selected === option : undefined} aria-selected={selected === option}
            disabled={disabled || option.disabled}
            onClick={() => { if (closeOnSelect) setExpanded(false); select(option.value); }}>
            <div>{renderOptionLabel ? renderOptionLabel(option) : option.name ?? option.label}</div>
            {option.description && <div className={noteClass}>{option.description}</div>}
        </button>)}
    </div>;
}
