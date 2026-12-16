// SPDX-License-Identifier: Apache-2.0
// Original components keep their React state. The field context connects
// nested controls to the label, help text and validation on the same form.
import React from "react";
import { input, RadioInput, SettingItem } from "./bd-settings";
import { Checkbox, Select, SearchableSelect, TextArea, TextInput } from "./inputs";

const Context = React.createContext(null);
const space = (value, fallback = 0) => Number.isFinite(value)
    ? Math.min(512, Math.max(0, value)) + "px" : typeof value === "string" ? value : fallback + "px";
const classes = (...parts) => parts.filter(Boolean).join(" ");

export const Stack = React.forwardRef(function Stack({
    direction = "vertical", align, justify, gap = 0, wrap = false, className, style, children, ...props
}, ref) {
    const row = direction === "horizontal" || direction === "row";
    return <div {...props} ref={ref} className={classes("bp-stack", className)}
        data-direction={direction} data-justify={justify} data-align={align}
        style={{ display: "flex", flexDirection: row ? "row" : "column", gap: space(gap),
            alignItems: align, justifyContent: justify, flexWrap: wrap ? "wrap" : "nowrap", ...style }}>
        {children}
    </div>;
});

export function Divider(props) {
    const {className, gap} = props;
    const {style, id, title, role = "separator"} = props;
    const margin = space(gap, 12);
    return <div role={role} id={id} title={title} className={classes("bp-divider", className)}
        style={{ marginTop: margin, marginBottom: margin, height: "1px",
            background: "var(--border-subtle, var(--background-modifier-accent))", ...style }} />;
}

export function FieldSet({label, legend, description, contentGap, children, className, style, disabled, ...props}) {
    const title = legend ?? label;
    return <fieldset {...props} className={classes("bp-fieldset", className)}
        disabled={disabled} inert={disabled || undefined} style={{ margin: 0, padding: 0, ...style }}>
        {title != null && <legend style={{ fontWeight: 600, color: "var(--text-strong)" }}>{title}</legend>}
        {description && <FormText type="description">{description}</FormText>}
        <Stack gap={contentGap ?? 12}>{children}</Stack>
    </fieldset>;
}

export function Field({label, children, description, helperText, errorMessage, controlId,
    disabled, required, className, style, labelClassName, ...props}) {
    const uid = React.useId();
    const id = controlId ?? uid;
    const help = errorMessage ?? helperText ?? description;
    const value = { controlId: id, label, disabled, required, helperTextId: help ? uid + "-help" : undefined };
    return <div {...props} className={classes("bp-field", className)} inert={disabled || undefined}
        style={{ display: "flex", flexDirection: "column", gap: "6px", ...style }}>
        {label && <label htmlFor={id} className={labelClassName}>
            {label}{required && <span aria-hidden="true"> *</span>}
        </label>}
        <Context.Provider value={value}>{typeof children === "function" ? children(value) : children}</Context.Provider>
        {help && <div id={value.helperTextId} role={errorMessage ? "alert" : undefined}
            style={{ color: errorMessage ? "var(--text-danger)" : "var(--text-subtle)", fontSize: "13px" }}>
            {help}
        </div>}
    </div>;
}

export function FormItem({ title, titleClassName, required, ...props }) {
    return <Field {...props} label={title ?? props.label} labelClassName={titleClassName} required={required} />;
}

export function FormText({ type, style, disabled, variant, children, className, ...props }) {
    const kind = type ?? FormText.Types.DEFAULT;
    return <div {...props} data-text-variant={variant} className={classes("bp-form-text", kind, className)}
        style={{ color: kind === "error" ? "var(--text-danger)" : "var(--text-subtle)",
            fontSize: "13px", opacity: disabled ? 0.5 : 1, ...style }}>{children}</div>;
}
FormText.Types = Object.freeze({ DEFAULT: "default", DESCRIPTION: "description", ERROR: "error" });

const Toggle = input("switch");
export function Switch({ checked, innerRef, layout, value, label, description, note, onChange, disabled,
    defaultChecked, className, style, children, hasIcon, switchIconsEnabled, ...props }) {
    const parent = React.useContext(Context);
    const [local, setLocal] = React.useState(!!defaultChecked);
    const locked = !!(disabled || parent?.disabled);
    const title = label ?? children;
    const active = !!(checked ?? value ?? local);
    const button = <Toggle id={props.id ?? parent?.controlId} innerRef={innerRef} value={active}
        disabled={locked} aria-label={props["aria-label"] ?? title ?? parent?.label}
        aria-describedby={props["aria-describedby"] ?? parent?.helperTextId}
        showIcon={hasIcon && switchIconsEnabled !== false}
        onChange={next => {
            if (locked) return;
            onChange?.(next);
            if (checked == null && value == null) setLocal(next);
        }} />;
    return title == null && !description && !note ? button :
        <SettingItem name={title} note={description ?? note} disabled={locked} inline={layout !== "vertical"}
            className={className} style={style}>{button}</SettingItem>;
}

// A group from the shared module supplies the selected option object.
// BdApi.Components.RadioInput independently retains its value-only callback.
export function RadioGroup({options = [], onChange, ...props}) {
    return <RadioInput {...props} options={options}
        onChange={value => onChange?.(options.find(option => Object.is(option.value, value)))} />;
}

// HTML caps heading elements at h6. Retain deeper logical levels for
// accessibility, including nested headings contributed by an addon.
const HeadingDepth = React.createContext(0);
export const Heading = React.forwardRef(function Heading({
    level, tag, className, color, variant, children, style, ...props
}, ref) {
    const depth = React.useContext(HeadingDepth);
    const explicit = tag && /^h[1-6]$/i.test(tag) ? Number(tag[1]) : undefined;
    const rank = Math.max(1, Math.trunc(Number.isFinite(level) ? level : explicit ?? depth + 1));
    const Tag = tag ?? "h" + Math.min(6, rank);
    const weight = variant?.split("/")[1];
    const size = {xs:12, sm:14, md:16, lg:20, xl:24, xxl:32}[variant?.split("/")[0]?.split("-").at(-1)];
    const ink = typeof color === "string" && color.startsWith("header-") ? "var(--" + color + ")" : color;
    return <HeadingDepth.Provider value={rank}>
        <Tag {...props} ref={ref} className={classes("bp-heading", className)} data-text-variant={variant}
            role="heading" aria-level={rank} data-excessive-heading-level={rank > 6 || undefined}
            style={{ fontSize:(size ?? Math.max(14,22-rank*2))+"px", fontWeight:weight==="medium" ? 500 : 600,
                color:ink ?? "var(--header-primary)", ...style }}>{children}</Tag>
    </HeadingDepth.Provider>;
});

export function SwitchItem(props) {
    const title = props.children ?? props.label;
    const note = props.note ?? props.description;
    const border = props.hideBorder ? {borderBottom:"none"} : {};
    return <SettingItem name={title} note={note} title={props.tooltipNote}
        disabled={props.disabled} className={props.className} style={{ ...border, ...props.style }}>
        <Switch value={props.value} onChange={props.onChange} disabled={props.disabled}
            id={props.id} aria-label={props["aria-label"] ?? title} innerRef={props.innerRef}
            hasIcon={props.hasIcon} />
    </SettingItem>;
}

// The Discord component exposes these parts to plugin styles. The range
// input owns the hit area, including the unfilled part of the track.
const sliderCss = [
    ".bp-slider{position:relative;--bar-offset:0px;}",
    ".bp-bar,.bp-barFill,.bp-grabber{position:absolute;pointer-events:none;}",
    ".bp-bar,.bp-barFill{top:10px;height:4px;border-radius:2px;}",
    ".bp-bar{background-color:#ffffff33;}",
    ".bp-barFill,.bp-grabber{background-color:var(--interactive-icon-active);}",
    ".bp-grabber{top:12px;margin-top:-7px;width:10px;height:14px;border-radius:50%;transform:translateX(-50%);}"
].join("\n");

let rangeStyle, ranges = 0;
function attachRangeStyle() {
    if (ranges++ === 0) {
        rangeStyle = document.createElement("style");
        rangeStyle.textContent = sliderCss;
        document.head.insertBefore(rangeStyle, document.head.firstChild);
    }
}
function detachRangeStyle() {
    if (--ranges === 0) {
        rangeStyle.remove();
        rangeStyle = undefined;
    }
}

export class Slider extends React.Component {
    static $$vencordGetWrappedComponent() { return Slider; }
    static getDerivedStateFromProps(props, state) {
        return { value: props.value ?? state.value ?? props.initialValue };
    }
    state = {};
    componentDidMount() { attachRangeStyle(); }
    componentWillUnmount() { detachRangeStyle(); }
    renderMark(marker, index) {
        const { minValue = 0, maxValue = 100, onMarkerRender } = this.props;
        if (!Number.isFinite(marker) || marker < minValue || marker > maxValue) return null;
        const percent = (marker - minValue) / (maxValue - minValue || 1) * 100;
        const label = onMarkerRender?.(marker, index);
        return <span key={index} className="bp-slider-mark" aria-hidden="true"
            style={{ position:"absolute", left:percent+"%", top:"18px", pointerEvents:"none",
                transform:percent===0 ? "none" : percent===100 ? "translateX(-100%)" : "translateX(-50%)",
                fontSize:"12px", color:"var(--text-subtle)" }}>{label ?? String(marker)}</span>;
    }
    render() {
        const { minValue = 0, maxValue = 100, onValueChange, asValueChanges, onValueRender,
            disabled, className, step = 1, "aria-label": label } = this.props;
        const { markers, stickToMarkers } = this.props;
        const stops = stickToMarkers && Array.isArray(markers) && markers.length > 1 &&
            markers.every((v, i) => Number.isFinite(v) && (!i || v > markers[i - 1])) ? markers : undefined;
        const value = this.state.value ?? minValue;
        const progress = Math.max(0, Math.min(1, (value - minValue) / (maxValue - minValue || 1))) * 100 + "%";
        const h = React.createElement;
        return h("div", { className: ["bp-slider", className].filter(Boolean).join(" ") },
            h("div", { className: "bp-bar" }),
            h("div", { className: "bp-barFill", style: { width: progress } }),
            h("div", { className: "bp-grabber", style: { left: progress } }),
            h("input", { type: "range", min: minValue, max: maxValue, value, step: stops ? "any" : step, disabled,
                snapPoints: stops, renderValueHint: onValueRender,
                style: { appearance: "none" }, "aria-label": label, "aria-valuetext": onValueRender?.(value),
                onChange: event => {
                    const next = event.currentTarget.valueAsNumber;
                    this.setState({ value: next });
                    if (event.type === "input") asValueChanges?.(next);
                    else onValueChange?.(next);
                }
            }),
            Array.isArray(markers) && markers.length > 0 && (this.props.onMarkerRender || this.props.renderMarkers) &&
                h("div", { className:"bp-slider-markers", style:{height:"16px"} },
                    markers.slice(0,64).map((marker, index) => this.renderMark(marker,index))),
            markers && !this.props.onMarkerRender && !this.props.renderMarkers && h("div", { style: { fontSize: "13px", textAlign: "center", color: "var(--text-subtle)" } },
                onValueRender?.(value) ?? String(value)));
    }
}
export const Forms = Object.freeze({ FormItem, FormText, FormDivider: Divider, FormSwitch: Switch });
export const formComponents = { Select, SearchableSelect, TextInput, TextArea, Stack, FieldSet, Field, Divider, Switch, RadioGroup, Checkbox, Slider, Heading, SwitchItem };
