// SPDX-License-Identifier: Apache-2.0
import React, { useRef, useState } from "react";

const kinds = new Set(["string", "boolean", "switch", "array", "dropdown", "multiselect"]);
function fields(columns) {
    const entries = Array.isArray(columns) ? columns :
        Object.entries(columns ?? {}).map(([id, field]) => ({ ...field, id }));
    const ids = new Set();
    for (const column of entries) {
        if (!column?.id || !kinds.has(column.type) || ids.has(column.id) ||
            ((column.type === "dropdown" || column.type === "multiselect") && !Array.isArray(column.options)))
            return null;
        ids.add(column.id);
    }
    return entries.length ? entries : null;
}

function initial(column) {
    if (column.default !== undefined)
        return Array.isArray(column.default) ? column.default.slice() : column.default;
    if (column.type === "multiselect" || column.type === "array") return [];
    if (column.type === "dropdown") return column.options[0]?.value ?? "";
    return column.type === "string" ? "" : false;
}

function Tags({ value, disabled, column, label, change }) {
    const list = Array.isArray(value) ? value : typeof value === "string" ?
        value.split(",").map(part => part.trim()).filter(Boolean) : [];
    function remove(index) {
        if (!disabled) change(list.filter((_, i) => i !== index));
    }
    function append(text) {
        if (disabled) return;
        const existing = new Set(list);
        const next = [...list];
        for (const token of text.split(/[\s,]+/)) {
            if (token && !existing.has(token)) { existing.add(token); next.push(token); }
        }
        if (next.length !== list.length) change(next);
    }
    return <div className="bd-table-tags">
        {list.map((text, index) => <button key={index} disabled={disabled}
            className={"bd-setting-control bd-table-tag" + (column.validate && !column.validate(text) ? " is-invalid" : "")}
            aria-label={"Remove " + text + " from " + label} onClick={() => remove(index)}>{text} ×</button>)}
        <input aria-label={label} type="text" className="bd-setting-control" value=""
            placeholder={list.length ? column.placeholderFilled ?? "Add" : column.placeholder}
            disabled={disabled} onChange={event => {
                // Native edits commit on Enter, Tab or a focus change. Escape cancels.
                const text = event.currentTarget.value;
                event.currentTarget.value = "";
                append(text);
            }} />
    </div>;
}

export function SettingsTable({ rows, item, disabled, change, Field }) {
    const data = Array.isArray(rows) ? rows : [];
    const columns = fields(item.columns);
    // Row identities belong to this view, never to a plugin's saved data.
    const serial = useRef(0);
    const keys = useRef([]);
    const drag = useRef(null);
    const [start, setStart] = useState(0);
    if (!columns) return <div role="alert" className="bd-setting-note">Check the table column names and types.</div>;
    const count = data.length;
    const pageSize = Math.max(1, Math.min(5, Math.floor(16 / columns.length)));
    const first = Math.min(start, Math.floor(Math.max(0, count - 1) / pageSize) * pageSize);
    const last = Math.min(first + pageSize, count);
    keys.current.length = Math.min(keys.current.length, count);
    while (keys.current.length < count) keys.current.push(++serial.current);
    function show(index) { setStart(Math.floor(Math.max(0, index) / pageSize) * pageSize); }
    function add(after) {
        if (disabled) return;
        const next = data.slice();
        const copy = after == null ? Object.fromEntries(columns.map(c => [c.id, initial(c)])) :
            Object.fromEntries(Object.entries(data[after]).map(([id, cell]) => [id, Array.isArray(cell) ? cell.slice() : cell]));
        const at = after == null ? count : after + 1;
        next.splice(at, 0, copy);
        keys.current.splice(at, 0, ++serial.current);
        change(next);
        show(at);
    }
    function move(from, to) {
        if (disabled || !Number.isInteger(from) || from < 0 || from >= count || to < 0 || to >= count || from === to) return;
        const next = data.slice();
        next.splice(to, 0, next.splice(from, 1)[0]);
        keys.current.splice(to, 0, keys.current.splice(from, 1)[0]);
        change(next);
        show(to);
    }
    const itemName = Array.isArray(item.itemName) ? item.itemName[count === 1 ? 0 : 1] : item.itemName;
    return <div className={"bd-table " + (item.className ?? "")}>
        <div role="table" aria-label={item.name} aria-rowcount={count}>
            {data.slice(first, last).map((row, offset) => {
                const index = first + offset;
                const rowName = "row " + (index + 1);
                return <div key={keys.current[index]} role="row" className="bd-table-row"
                    aria-rowindex={index + 1} onDragOver={e => { if (drag.current != null) e.preventDefault(); }}
                    onDrop={e => { e.preventDefault(); move(drag.current, index); drag.current = null; }}>
                    <div className="bd-setting-row bd-table-actions">
                        <button className="bd-setting-control bd-step" aria-label={"Move " + rowName}
                            disabled={disabled} draggable={!disabled} onDragStart={() => { drag.current = index; }}
                            onDragEnd={() => { drag.current = null; }}
                            onKeyDown={e => {
                                if (e.key !== "ArrowUp" && e.key !== "ArrowDown") return;
                                e.preventDefault();
                                move(index, index + (e.key === "ArrowUp" ? -1 : 1));
                            }}>⠿</button>
                        <div>{index + 1}</div>
                        <button className="bd-setting-control bd-step" aria-label={"Move " + rowName + " up"}
                            disabled={disabled || !index} onClick={() => move(index, index - 1)}>↑</button>
                        <button className="bd-setting-control bd-step" aria-label={"Move " + rowName + " down"}
                            disabled={disabled || index + 1 === count} onClick={() => move(index, index + 1)}>↓</button>
                        <button className="bd-setting-control" aria-label={"Duplicate " + rowName}
                            disabled={disabled} onClick={() => add(index)}>Duplicate</button>
                        <button className="bd-setting-control" aria-label={"Delete " + rowName} disabled={disabled}
                            onClick={() => {
                                if (disabled) return;
                                keys.current.splice(index, 1);
                                change(data.filter((_, i) => i !== index));
                            }}>Delete</button>
                    </div>
                    {columns.map(column => {
                        const { id, type } = column;
                        const caption = column.label ?? id;
                        const label = caption + ", " + rowName;
                        const locked = disabled || !!column.disabled || !!column.enableWith && row[column.enableWith] !== true;
                        function update(next) {
                            if (locked) return;
                            const updated = data.slice();
                            updated[index] = { ...row, [id]: next };
                            change(updated);
                        }
                        return <div key={id} role="cell" className="bd-setting-row bd-table-cell">
                            <div className="bd-table-heading">{caption}</div>
                            <div className="bd-setting-options">{type === "array"
                                ? <Tags column={column} label={label} value={row[id]} disabled={locked} change={update} />
                                : <Field bare item={{ ...column, label: undefined, name: label,
                                    type: type === "string" ? "text" : type === "boolean" ? "checkbox" : type }}
                                    value={row[id]} change={update} disabled={locked} />}</div>
                        </div>;
                    })}
                </div>;
            })}
        </div>
        <div className="bd-setting-row bd-table-footer">
            <button className="bd-setting-control" aria-label={item.addLabel || "Add"} disabled={disabled} onClick={() => add()}>
                {item.addLabel || "Add"}</button>
            <div className="bd-table-count">{count} {itemName || (count === 1 ? "item" : "items")}</div>
            {count > pageSize && <>
                <button className="bd-setting-control" disabled={!first} onClick={() => show(first - 1)}>Previous</button>
                <div>{first + 1}–{last}</div>
                <button className="bd-setting-control" disabled={last === count} onClick={() => show(last)}>Next</button>
            </>}
        </div>
    </div>;
}
