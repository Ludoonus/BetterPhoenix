// SPDX-License-Identifier: Apache-2.0
// BetterDiscord builders return ordinary React elements. The original plugin
// owns the values it persists and all callbacks, even for nested controls.
import React, { useLayoutEffect, useState } from "react";
import { readForm } from "./bd-html";
import { ChoiceList } from "./choice-list";
import { SettingsTable } from "./bd-table";
import { Modal, openModal, closeModal, isModalOpen } from "./modals";

const css = [
    ".bd-changelog-title{font-size:16px;font-weight:600;line-height:22px;margin:10px 0 5px}",
    ".bd-changelog-added{color:#63d99e}.bd-changelog-improved{color:#a9baff}",
    ".bd-changelog-progress{color:#ebc57e}.bd-changelog-fixed{color:#ff969e}",
    ".bd-changelog-entry{line-height:20px;margin:0 0 6px 0}",
    ".bd-settings-group{margin:10px 0 0}",
    ".bd-settings-title{display:flex;align-items:center;gap:12px;min-height:40px;padding:9px 12px;",
    "background:var(--background-mod-strong);border-radius:7px;font-size:16px;font-weight:600}",
    ".bd-settings-caret{width:20px;text-align:center}",
    ".bd-setting-item{padding:14px 4px;border-bottom:1px solid var(--border-subtle)}",
    ".bd-setting-disabled{opacity:0.5}",
    ".bd-setting-row{display:flex;align-items:center;gap:12px}",
    ".bd-setting-name{font-weight:600;line-height:21px}",
    ".bd-setting-note{color:var(--interactive-icon-default);font-size:14px;line-height:19px;margin:4px 0 0}",
    ".bd-setting-control{color:var(--text-default);background:var(--input-background-default);font-size:14px;",
    "border-radius:7px;padding:8px 12px;min-height:34px;line-height:18px}",
    ".bd-setting-control:hover{background:var(--input-background-hover,color-mix(in srgb,var(--input-background-default) 90%,var(--text-default)))}",
    ".bd-settings-title:hover{background:var(--background-mod-subtle,var(--background-mod-strong))}",
    ".bd-setting-selected,.bd-setting-selected:hover{background:var(--control-primary-background-default);",
    "color:var(--control-primary-text-default)}",
    ".bd-setting-options{display:flex;flex-direction:column;gap:4px;margin:6px 0 0}",
    ".bd-radio-option{display:flex;align-items:center;gap:10px;min-height:36px;padding:8px 12px;",
    "background:var(--background-base-lowest);color:var(--text-default);border-radius:6px}",
    ".bd-radio-option:hover{background:var(--background-mod-subtle,var(--background-mod-strong))}",
    ".bd-radio-selected{background:var(--background-mod-strong);color:var(--text-strong)}",
    ".bd-radio-ring{height:18px;width:18px;padding:3px;border-radius:9px;border:2px solid var(--text-subtle)}",
    ".bd-radio-selected .bd-radio-ring{border-color:var(--text-strong)}",
    ".bd-radio-dot{height:8px;width:8px;border-radius:4px;background:var(--text-strong)}",
    ".bd-setting-input{width:200px}.bd-setting-options>.bd-setting-input{width:100%}",
    ".bd-setting-area{min-height:84px;max-height:200px}",
    ".bd-switch{display:flex;align-items:center;width:44px;height:24px;border-radius:12px;",
    "padding:3px;background:#72767d}",
    ".bd-switch-checked{justify-content:flex-end;background:var(--switch-color,var(--status-positive,#248751))}",
    ".bd-switch-handle{width:18px;height:18px;background:white;border-radius:9px}",
    ".bd-setting-action{width:116px;text-align:center}",
    ".bd-setting-unit{width:80px;text-align:right}",
    ".bd-setting-range{margin:8px 0 0;height:20px}",
    ".bd-setting-swatch{width:38px;height:34px;border-radius:5px}",
    ".bd-step{width:36px;text-align:center;padding:7px 4px}",
    ".bd-table-row{padding:10px 8px;margin-top:8px;border-radius:8px;background:var(--background-mod-subtle)}",
    ".bd-table-cell,.bd-table-footer{margin-top:6px}.bd-table-cell>.bd-setting-options{flex:1}",
    ".bd-table-heading{width:128px}.bd-table-tag.is-invalid{color:var(--text-danger)}"
].join("");

let sheet;
let users = 0;
function useStyle() {
    useLayoutEffect(() => {
        if (!users++) {
            sheet = document.createElement("style");
            sheet.textContent = css;
            document.head.insertBefore(sheet, document.head.firstChild);
        }
        return () => {
            if (!--users) { sheet.remove(); sheet = undefined; }
        };
    }, []);
}

function Changelog({ blurb, changes, footer }) {
    useStyle();
    return <div className="bd-changelog">
        {blurb && <p>{blurb}</p>}
        {changes.map(({ type, title, items }, i) => <div key={i}>
            <div className={"bd-changelog-title bd-changelog-" + type}>{title}</div>
            {items.map((item, j) => <div className="bd-changelog-entry" key={j}>{"• "}{item}</div>)}
        </div>)}
        {footer && <div>{footer}</div>}
    </div>;
}

// A disabled plugin may enqueue release notes during construction. A
// settings-only worker has no startup surface to return to on dismiss.
const changelogs = new Set();
export function showChangelogModal({ title, subtitle, changes = [], ...rest }) {
    if (!Array.isArray(changes) || changes.some(change => !Array.isArray(change?.items)))
        throw TypeError("Expected a list of changelog sections");
    const key = openModal(({ onClose }) => <Modal title={title} subtitle={subtitle} onClose={onClose}>
        <Changelog {...rest} changes={changes} />
    </Modal>, { onCloseCallback: () => changelogs.delete(key) });
    changelogs.add(key);
    return key;
}

const settingsKey = Symbol("settings");
function ElementPanel({ node, sheet }) {
    const container = React.useRef(null);
    useLayoutEffect(() => {
        const parent = container.current;
        const style = sheet ? document.createElement("style") : null;
        if (style) { style.textContent = sheet; document.head.appendChild(style); }
        parent.appendChild(node);
        return () => {
            style?.remove();
            if (node.parentNode === parent) parent.removeChild(node);
        };
    }, [node, sheet]);
    return <div ref={container} />;
}

// A server picker can be optional in an otherwise local form. The worker
// asks permission to enumerate zero choices only during this editor's life.
// Never fabricate a selected server or claim that a connection exists.
let currentEditor;
export function unavailableGuildChoices() {
    const editor = currentEditor;
    if (!editor || (!editor.opening && !isModalOpen(settingsKey))) return false;
    if (!editor.missing) {
        editor.missing = true;
        // The first read can happen inside a child component's render.
        // Notify after that commit, never update its parent during render.
        Promise.resolve().then(() => editor.notify?.());
    }
    return true;
}

function SettingsDialog({ editor, title, onClose, children }) {
    const missing = React.useSyncExternalStore(editor.subscribe, editor.snapshot);
    const notice = missing ? { message: "Server choices are unavailable in this panel." } : undefined;
    return <Modal title={title} subtitle="Settings" onClose={onClose} notice={notice}>{children}</Modal>;
}

function settingsContent(plugin) {
    // Ask once, outside React reconciliation. In particular, React must not
    // retry this plugin callback when a component or the getter throws.
    const content = plugin.getSettingsPanel();
    let panel;
    if (typeof content === "string") panel = <ElementPanel {...readForm(content)} />;
    else if (React.isValidElement(content)) panel = content;
    else if (typeof content === "function" || content?.$$typeof === Symbol.for("react.memo") ||
        content?.$$typeof === Symbol.for("react.forward_ref")) panel = React.createElement(content);
    else if (content?.nodeType === 1 && content.ownerDocument === document && !content.isConnected)
        panel = <ElementPanel node={content} />;
    else throw TypeError("This plugin needs a settings format that Phoenix cannot display yet.");
    return panel;
}

export function openSettings(plugin, name, settingsOnly = false) {
    if (isModalOpen(settingsKey)) return settingsKey;
    if (settingsOnly) {
        for (const key of changelogs) closeModal(key);
        changelogs.clear();
    }
    if (currentEditor?.opening) throw Error("Already opening plugin settings");
    const editor = {
        opening: true,
        missing: false,
        snapshot: () => editor.missing,
        subscribe(notify) {
            editor.notify = notify;
            return () => { editor.notify = undefined; };
        }
    };
    currentEditor = editor;
    try {
        const panel = settingsContent(plugin);
        const title = typeof plugin.meta?.name === "string" ? plugin.meta.name : name;
        return openModal(({ onClose }) => <SettingsDialog editor={editor} title={title} onClose={onClose}>
            {panel}
        </SettingsDialog>, { modalKey: settingsKey, onCloseCallback: () => {
            if (currentEditor === editor) currentEditor = undefined;
        } });
    } finally {
        editor.opening = false;
        if (currentEditor === editor && !isModalOpen(settingsKey)) currentEditor = undefined;
    }
}

// Plugins sometimes reuse an id in the same group. The id belongs to
// their callback protocol. Give each occurrence independent UI state.
function fieldKeys(items) {
    const counts = new Map();
    return items.map(({ id }) => {
        const count = counts.get(id) ?? 0;
        counts.set(id, count + 1);
        return JSON.stringify([typeof id, String(id), count]);
    });
}

// Avoid converting option values to text. An option can hold an object,
// including two different objects with the same string representation.
function Group({ items, category, onChange, onDrawerToggle, getDrawerState, children: extra }) {
    const keys = fieldKeys(items);
    const [values, setValues] = useState(() => new Map());
    const current = i => values.has(keys[i]) ? values.get(keys[i]) : items[i].value;
    const enabled = id => {
        const index = items.findIndex(item => item.id === id && item.type === "switch");
        return index >= 0 && !!current(index);
    };
    const [open, setOpen] = useState(() => {
        if (!category) return true;
        const initial = category.shown ?? true;
        return getDrawerState?.(category.id, initial) ?? initial;
    });
    function toggle() {
        setOpen(!open);
        onDrawerToggle?.(category.id, !open);
    }
    function change(item, index, next) {
        item.onChange?.(next);
        onChange?.(category?.id ?? null, item.id, next);
        setValues(previous => new Map(previous).set(keys[index], next));
    }
    const children = items.map((item, index) => {
        if (item.hidden) return null;
        if (item.type === "category") return <Group key={keys[index]} category={item} items={item.settings}
            onChange={onChange} onDrawerToggle={onDrawerToggle} getDrawerState={getDrawerState} />;
        let disabled = !!item.disabled;
        // The pinned SettingsBuilderUI interprets group dependencies in
        // the opposite direction from the root. Only switches participate.
        if (item.enableWith) disabled = category ? enabled(item.enableWith) : !enabled(item.enableWith);
        if (item.disableWith) disabled = category ? !enabled(item.disableWith) : enabled(item.disableWith);
        return <Setting key={keys[index]} item={item} disabled={disabled}
            value={current(index)} change={next => change(item, index, next)} />;
    });
    if (!category) return <div className="bd-settings-panel">{children}</div>;
    const expandable = category.collapsible !== false;
    return <div className="bd-settings-group">
        {expandable ? <button className="bd-settings-title" onClick={toggle}
            aria-label={category.name} aria-expanded={open}>
            <div>{category.name}</div><div className="bd-settings-caret">{open ? "−" : "+"}</div>
        </button> : <div className="bd-settings-title">{category.name}</div>}
        {(!expandable || open) && <>{children}{extra}</>}
    </div>;
}

function Panel({ settings, ...options }) {
    useStyle();
    return <Group items={settings} {...options} />;
}
export function buildSettingsPanel({ settings, onChange, onDrawerToggle, getDrawerState }) {
    if (!Array.isArray(settings) || !settings.length) throw TypeError("No settings provided");
    return <Panel settings={settings} onChange={onChange} onDrawerToggle={onDrawerToggle}
        getDrawerState={getDrawerState} />;
}

function Single({ item }) {
    useStyle();
    const [value, setValue] = useState(() => item.value);
    return <Setting item={item} value={value} disabled={!!item.disabled}
        change={next => { item.onChange?.(next); setValue(() => next); }} />;
}
export function buildSettingItem(item) {
    if (!item?.type) throw TypeError("A setting type is required");
    return <Single item={item} />;
}

function Choices({ item, value, disabled, change }) {
    const multiple = !!item.multiple || item.type === "multiselect";
    const values = multiple && Array.isArray(value) ? value : [];
    const selected = multiple ? item.options.filter(o => values.some(key => Object.is(o.value, key))) :
        item.options.find(o => Object.is(o.value, value));
    const select = next => {
        if (!multiple) return change(next);
        const match = key => Object.is(key, next);
        change(values.some(match) ? values.filter(key => !match(key)) : [...values, next]);
    };
    return <ChoiceList options={item.options} selected={selected} multiple={multiple}
        radio={item.type === "radio"} label={item.name} placeholder={item.placeholder}
        disabled={disabled} select={select} closeOnSelect={item.closeOnSelect ?? !multiple}
        searchable={item.searchable} maxVisibleItems={item.maxVisibleItems}
        className={"bd-setting-options " + (item.className ?? "")} optionClass="bd-setting-control"
        selectedClass="bd-setting-selected" noteClass="bd-setting-note" />;
}

function NumberField({ item, value, disabled, change, invalid }) {
    const { name, min = -Infinity, max = Infinity, step = 1 } = item;
    const interval = Number(step) > 0 ? Number(step) : 1;
    function accept(next) {
        if (!Number.isFinite(next)) return invalid("Enter a number.");
        if (next < min) return invalid("Enter at least " + min + ".");
        if (next > max) return invalid("Enter at most " + max + ".");
        change(next);
    }
    function advance(direction) {
        const next = Number(value ?? 0) + direction * interval;
        accept(Math.min(max, Math.max(min, Number(next.toPrecision(14)))));
    }
    return <div className="bd-setting-row bd-setting-input">
        <button className="bd-setting-control bd-step" aria-label={"Decrease " + name}
            disabled={disabled || value <= min} onClick={() => advance(-1)}>−</button>
        <input className="bd-setting-control" aria-label={name} type="number" value={value}
            disabled={disabled} min={min} max={max} step={interval}
            onChange={event => accept(event.target.valueAsNumber)} />
        <button className="bd-setting-control bd-step" aria-label={"Increase " + name}
            disabled={disabled || value >= max} onClick={() => advance(1)}>+</button>
    </div>;
}

function hex(value) {
    if (Number.isInteger(value) && value >= 0 && value <= 0xffffff)
        return "#" + value.toString(16).padStart(6, "0");
    if (typeof value !== "string") return;
    if (/^#?[0-9a-f]{6}$/i.test(value)) return "#" + value.slice(-6).toLowerCase();
    if (/^#?[0-9a-f]{3}$/i.test(value)) return "#" + value.slice(-3).toLowerCase().replace(/./g, c => c + c);
}

function swatchText(ink) {
    const [r, g, b] = ink.slice(1).match(/../g).map(part => parseInt(part, 16));
    return r * 299 + g * 587 + b * 114 > 145000 ? "#111214" : "#ffffff";
}

function Swatches({ colors, current, disabled, accept }) {
    if (!Array.isArray(colors)) return null;
    const inks = colors.map(hex).filter(Boolean);
    const rows = [];
    const columns = Math.min(10, Math.ceil(inks.length / Math.max(1, Math.ceil(inks.length / 10))));
    for (let start = 0; start < inks.length; start += columns) {
        rows.push(<div key={start} className="bd-setting-row">
            {inks.slice(start, start + columns).map((ink, i) =>
                <button key={i} className="bd-setting-control" aria-label={ink}
                    aria-pressed={ink === current} style={{ backgroundColor: ink, color: swatchText(ink) }}
                    disabled={disabled} onClick={() => accept(ink)}>{ink === current ? "✓" : null}</button>)}
        </div>);
    }
    return rows;
}

// The shared Discord component returns a number. A nested editor keeps draft
// input private until the user saves, including when opened over another modal.
// JSX labels can wrap their text in several components. Read the supplied
// children only. Calling a component here would run its hooks twice.
function colorLabel(label) {
    let text = "", budget = 64;
    function visit(node, depth) {
        if (--budget < 0 || depth > 6 || text.length >= 128) return;
        if (typeof node === "string" || typeof node === "number") {
            text += String(node).slice(0, 128 - text.length);
        } else if (Array.isArray(node)) {
            for (let i = 0; i < node.length && budget > 0; ++i) visit(node[i], depth + 1);
        } else if (React.isValidElement(node)) {
            const props = node.props;
            if (props["aria-hidden"] === true || props["aria-hidden"] === "true") return;
            visit(props["aria-label"] || props.children, depth + 1);
        }
    }
    visit(label, 0);
    return text.replace(/\s+/g, " ").trim();
}

export function ColorPicker({ color, label, className = "", suggestedColors, disabled, onChange, ...props }) {
    useStyle();
    const ink = hex(color) ?? "#000000";
    const name = props["aria-label"] || colorLabel(label) || "Choose color";
    function choose() {
        if (disabled) return;
        openModal(function Editor({ onClose }) {
            const [draft, setDraft] = useState(parseInt(ink.slice(1), 16));
            const [error, setError] = useState("");
            return <Modal title={name} onClose={onClose}
                actions={[
                    { text: "Cancel", variant: "secondary", onClick: onClose },
                    { text: "Save color", disabled: !!error, onClick() {
                        if (!error && draft !== color) onChange?.(draft);
                        onClose();
                    } }
                ]}>
                <ColorField item={{ name: "Hex color", colors: suggestedColors }} value={draft}
                    expandedInitially change={next => { setDraft(next); setError(""); }} invalid={setError} />
                {error && <div role="alert" className="bd-setting-note">{error}</div>}
            </Modal>;
        });
    }
    return <div className={className}>
        <button aria-label={name} aria-haspopup="dialog" className="bd-setting-control bd-setting-swatch"
            style={{ backgroundColor: ink }} disabled={disabled} onClick={choose} />
        {label}
    </div>;
}

function ColorField({ item, value, disabled, change, invalid, expandedInitially = false }) {
    const [expanded, setExpanded] = useState(expandedInitially);
    const color = hex(value) ?? "#000000";
    function accept(text) {
        const next = hex(text.trim());
        if (!next) return invalid("Use a hex color such as #5865f2.");
        change(typeof value === "number" ? parseInt(next.slice(1), 16) : next);
    }
    return <div className="bd-setting-options">
        <div className="bd-setting-row">
            <button className="bd-setting-control bd-setting-swatch" aria-label={"Choose " + item.name}
                aria-expanded={expanded} style={{ backgroundColor: color }} disabled={disabled}
                onClick={() => setExpanded(!expanded)} />
            <input className="bd-setting-control" type="text" aria-label={item.name} value={color}
                maxLength={7} disabled={disabled} onChange={event => accept(event.target.value)} />
            {hex(item.defaultColor) && <button className="bd-setting-control bd-setting-action"
                disabled={disabled} onClick={() => accept(hex(item.defaultColor))}>Default</button>}
        </div>
        {expanded && <>
            {["Red", "Green", "Blue"].map((name, index) => {
                const start = 1 + index * 2;
                const current = parseInt(color.slice(start, start + 2), 16);
                return <div className="bd-setting-row" key={name}>
                    <div className="bd-setting-action">{name} {current}</div>
                    <input type="range" min={0} max={255} step={1} value={current} aria-label={name}
                        disabled={disabled} onChange={event => accept(color.slice(0, start) +
                            event.target.valueAsNumber.toString(16).padStart(2, "0") + color.slice(start + 2))} />
                </div>;
            })}
            <Swatches colors={item.colors} current={color} disabled={disabled} accept={accept} />
        </>}
    </div>;
}

function TextField({ item, value, disabled, change }) {
    const multiline = item.multiline || item.type === "textarea";
    const Tag = multiline ? "textarea" : "input";
    return <Tag type={multiline ? undefined : "text"}
        className={"bd-setting-control " + (multiline ? "bd-setting-area " : "bd-setting-input ") + (item.className ?? "")}
        aria-label={item.name} style={item.style} readOnly={item.readOnly}
        placeholder={item.placeholder} value={value ?? ""} maxLength={item.maxLength} disabled={disabled}
        onChange={event => change(event.target.value)} />;
}

// Standalone inputs keep React's controlled vs defaultValue distinction.
// Using the same controls in both builders avoids a second settings store.
// The public RadioInput sends a scalar. A handler written for a Discord
// radio group may instead consume the full option object. Never replay a
// failed callback automatically. Keep any explicit choice on this field.
export function RadioInput(props) {
    useStyle();
    const { options = [], disabled, onChange, title, className = "" } = props;
    const [internal, setInternal] = useState(() => props.defaultValue);
    const [problem, setProblem] = useState(null);
    const [fullOption, useFullOption] = useState(false);
    const controlled = Object.hasOwn(props, "value");
    const current = controlled ? props.value : internal;
    function select(option, full) {
        if (disabled || option.disabled) return;
        try {
            onChange?.(full ? option : option.value);
            if (!controlled) setInternal(() => option.value);
            if (full) useFullOption(true);
            setProblem(null);
        } catch (error) {
            setProblem({ value:option.value, retry:!full && error instanceof TypeError,
                message:String(error?.message ?? error).slice(0, 160) });
        }
    }
    return <div className={"bd-setting-options bd-radio-group " + className} role="radiogroup"
        aria-label={props["aria-label"] ?? props.name ?? title}>
        {title && <div className="bd-setting-name">{title}</div>}
        {options.map((option, index) => {
            const checked = Object.is(option.value, current);
            const label = option.name ?? option.label;
            const locked = disabled || option.disabled;
            return <React.Fragment key={index}>
                <button role="radio" aria-checked={checked} aria-label={label} disabled={locked}
                    className={"bd-radio-option" + (checked ? " bd-radio-selected" : "")}
                    onClick={() => select(option, fullOption)}>
                    <div className="bd-radio-ring">{checked && <div className="bd-radio-dot" />}</div>
                    <div><div>{label}</div>
                        {option.description && <div className="bd-setting-note">{option.description}</div>}
                    </div>
                </button>
                {problem && Object.is(problem.value, option.value) && <div role="alert">
                    <div className="bd-setting-note">{problem.retry
                        ? "The plugin could not read this value. It may need the option name too."
                        : problem.message}</div>
                    {problem.retry && <button className="bd-setting-control" aria-label="Try full option"
                        disabled={locked} onClick={() => select(option, true)}>Try full option</button>}
                </div>}
            </React.Fragment>;
        })}
    </div>;
}

export function input(type) {
    return function Input(props) {
        useStyle();
        const [internal, set] = useState(() => props.defaultValue);
        const controlled = Object.hasOwn(props, "value");
        const item = { ...props, type, name: props["aria-label"] ?? props.name ?? props.label ?? props.title ?? props.placeholder };
        const value = controlled ? props.value : internal;
        const field = <Setting item={item} value={value} disabled={!!props.disabled} bare
            change={next => {
                props.onChange?.(next);
                if (!controlled) set(() => next);
            }} />;
        return props.title && (type === "text" || type === "textarea")
            ? <div className="bd-setting-options"><div className="bd-setting-name">{props.title}</div>{field}</div>
            : field;
    };
}

export function SettingGroup({ settings = [], children, onChange, onDrawerToggle, ...category }) {
    useStyle();
    return <Group category={category} items={settings}
        onChange={(_, id, value) => category.id ? onChange?.(category.id, id, value) : onChange?.(id, value)}
        onDrawerToggle={(_, open) => onDrawerToggle?.(open)}>{children}</Group>;
}

export function SettingItem({ name, note, id, children, inline = true, disabled, className = "", ...props }) {
    useStyle();
    return <div {...props} data-setting-id={id} inert={disabled || undefined}
        className={"bd-setting-item " + className + (disabled ? " bd-setting-disabled" : "")}>
        <div className="bd-setting-row">
            <div>
                {name && <div className="bd-setting-name">{name}</div>}
                {note && <div className="bd-setting-note">{note}</div>}
            </div>
            {inline && children}
        </div>
        {!inline && children}
    </div>;
}

function Setting({ item, value, disabled, change, bare }) {
    const [error, setError] = useState("");
    const { type, name, note, id, min, max, step, units } = item;
    let right, below;
    function update(next) {
        if (disabled) return;
        try {
            setError("");
            change(next);
        } catch (e) { setError(String(e.message || e).slice(0, 160)); }
    }
    if (type === "checkbox") {
        right = <button role="checkbox" aria-checked={!!value} aria-label={name}
            className={"bd-setting-row bd-checkbox " + (item.className ?? "")}
            disabled={disabled} onClick={() => update(!value)}>
            <div className={"bd-step bd-setting-control" + (value ? " bd-setting-selected" : "")}>
                {value ? "✓" : ""}
            </div>
            {(item.label || item.children) && <div>{item.label ?? item.children}</div>}
        </button>;
    } else if (type === "switch") {
        right = <button className={"bd-switch" + (value ? " bd-switch-checked" : "") + (item.className ? " " + item.className : "")}
            role="switch" aria-label={name} aria-checked={!!value}
            ref={item.innerRef} id={bare ? id : undefined} aria-describedby={item["aria-describedby"]}
            disabled={disabled} onClick={() => update(!value)}>
            <div className="bd-switch-handle" aria-hidden="true"
                style={item.showIcon ? {color:"#17181a",fontSize:"12px",textAlign:"center"} : undefined}>
                {item.showIcon && (value ? "✓" : "×")}
            </div>
        </button>;
    } else if (type === "slider") {
        right = <div className="bd-setting-unit">{value}{units}</div>;
        below = <input type="range" className="bd-setting-range" aria-label={name}
            value={value} disabled={disabled} min={min} max={max} step={step}
            onChange={event => update(event.target.valueAsNumber)} />;
    } else if (type === "file") {
        const paths = Array.isArray(value) ? value : value ? [value] : [];
        below = <div className="bd-setting-options">
            <div className="bd-setting-row">
                <input className="bd-setting-control" type="file" bpPaths aria-label={name}
                    accept={item.accept} multiple={!!item.multiple} disabled={disabled}
                    placeholder={item.multiple ? "Choose files…" : "Choose a file…"}
                    onChange={event => {
                        if (event.failed) setError("Could not select these files. Try fewer or shorter paths.");
                        else update(item.multiple ? event.paths : event.paths[0]);
                    }} />
                {item.clearable && <button aria-label={"Clear " + name} className="bd-setting-control bd-setting-action"
                    disabled={disabled || !paths.length} onClick={() => update(item.multiple ? [] : "")}>Clear</button>}
            </div>
            {!!paths.length && <div className="bd-setting-note">
                {paths.map(path => String(path).split(/[\\/]/).pop()).join(", ")}
            </div>}
        </div>;
    } else if (type === "keybind") {
        const labels = item.numericKeys ? value?.map(key => {
            const modifier = {16:"Shift", 17:"Control", 18:"Alt", 91:"Meta"}[key];
            if (modifier) return modifier;
            const {code} = document.bpShortcutEvent(key);
            return code === "Unidentified" ? String(key) : code.replace(/^(?:Digit|Key)/, "");
        }) : value;
        right = <div className="bd-setting-input bd-setting-row">
            <input type="hotkey" aria-label={name} className="bd-setting-control"
                value={labels?.join(" + ") ?? ""} disabled={disabled} placeholder="Set shortcut"
                onChange={event => {
                    const chord = event.shortcut;
                    if (item.numericKeys && !chord) return setError("Choose a key combination.");
                    const keys = item.numericKeys ? [
                        chord.ctrlKey && 17, chord.altKey && 18, chord.shiftKey && 16, chord.keyCode
                    ].filter(Boolean) : event.target.value.split(" + ");
                    const max = item.max ?? 4;
                    if (keys.length > max) setError("Choose at most " + max + " keys.");
                    else update(keys);
                }} />
            {item.clearable && <button aria-label={"Clear " + name}
                className="bd-setting-control bd-step" disabled={disabled} onClick={() => update([])}>×</button>}
        </div>;
    } else if (type === "textarea" || (type === "text" && item.multiline)) {
        below = <TextField item={item} value={value} disabled={disabled} change={update} />;
    } else if (type === "text") {
        right = <TextField item={item} value={value} disabled={disabled} change={update} />;
    } else if (type === "number") {
        right = <NumberField item={item} value={value} disabled={disabled} change={update} invalid={setError} />;
    } else if (type === "color") {
        below = <ColorField item={item} value={value} disabled={disabled} change={update} invalid={setError} />;
    } else if (type === "table") {
        below = <SettingsTable item={item} rows={value} disabled={disabled} change={update} Field={Setting} />;
    } else if (type === "radio" || type === "dropdown" || type === "multiselect") {
        below = <Choices item={item} value={value} disabled={disabled} change={update} />;
    } else if (type === "button") {
        right = <button className="bd-setting-control bd-setting-action"
            aria-label={name} onClick={item.onClick} disabled={disabled}>{item.children ?? item.label ?? name}</button>;
    } else if (type === "custom") {
        below = item.children;
    } else {
        below = <div className="bd-setting-note">This {type} control is unavailable in Phoenix.</div>;
    }
    if (bare) return <>
        {right}{below}
        {error && <div className="bd-changelog-fixed">{error}</div>}
    </>;
    return <div className={"bd-setting-item" + (disabled ? " bd-setting-disabled" : "")}
        data-setting-id={id} inert={disabled || undefined}>
        <div className="bd-setting-row">
            <div>
                <div className="bd-setting-name">{name}</div>
                {note && <div className="bd-setting-note">{note}</div>}
            </div>
            {right}
        </div>
        {below}
        {error && <div className="bd-changelog-fixed">{error}</div>}
    </div>;
}
